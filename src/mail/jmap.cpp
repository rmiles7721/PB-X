/*
 * jmap.cpp - pbxmail's JMAP server: RFC 8620 (JMAP core), RFC 8621 (JMAP
 * for Mail), RFC 8887-free (no WebSocket); HTTPS (JmapsPort) or plain HTTP
 * (JmapPort, for use behind a TLS proxy / tunnel).
 *
 *   GET  /.well-known/jmap, /jmap/session      the session resource
 *   POST /jmap/api/                            method calls
 *   GET  /jmap/download/{account}/{blob}/{name}?accept={type}
 *   POST /jmap/upload/{account}/
 *   GET  /jmap/eventsource/?types=&closeafter=&ping=   push (RFC 8620 7.3)
 *
 * Log in with HTTP Basic (BBS name, alias or address + BBS password);
 * LoginNeedsTLS applies.  One account per user.
 *
 * Mailboxes: Inbox (the user's mail in the email area), Sent (what they
 * wrote there), Drafts (MAIL\JMAP\<user>\DRAFT_<n>.EML) and Trash (always
 * empty: moving a message there deletes it, as in the IMAP server).
 * $seen is ProBoard's "received" flag; $answered and $flagged are kept in
 * MAIL\IMAP\<user>.FLG, shared with the IMAP server.
 * State strings are a checksum of the mailbox; the /changes methods answer
 * cannotCalculateChanges when it moved, so clients fetch again.
 */
#include "mailcore.hpp"
#include "article.hpp"
#include "netconn.hpp"
#include "proboard.hpp"
#include "msgbase.hpp"
#include "pbx_platform.h"
#include "../addons/tgrelay/minijson.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <set>
#include <sys/stat.h>
#include <thread>
#include <dirent.h>

extern std::atomic<bool> g_mailStop;
extern std::atomic<bool> g_kickQueue;
std::string mail_unb64(const std::string& s);              /* servers.cpp */

namespace {   /* the names here (Part, Email ...) are private to this file */

using V = mj::Value;
enum { F_SEEN = 1, F_ANSWERED = 2, F_FLAGGED = 4 };

/* ------------------------------------------------------------- JSON */

static V S(const std::string& s) { V v; v.type = V::String; v.s = s; return v; }
static V N(double n) { V v; v.type = V::Number; v.n = n; return v; }
static V B(bool b) { V v; v.type = V::Bool; v.b = b; return v; }
static V O() { V v; v.type = V::Object; return v; }
static V A() { V v; v.type = V::Array; return v; }
static V Null() { return V(); }

static void
dump(const V& v, std::string& o)
{
   switch(v.type)
   {
      case V::Null: o += "null"; break;
      case V::Bool: o += v.b ? "true" : "false"; break;
      case V::Number: o += v.str(); break;
      case V::String: o += mj::quote(v.s); break;
      case V::Array:
         o += '[';
         for(size_t i = 0; i < v.a.size(); i++) { if(i) o += ','; dump(v.a[i], o); }
         o += ']';
         break;
      case V::Object:
      {
         o += '{';
         bool first = true;
         for(auto& x : v.o) { if(!first) o += ','; first = false; o += mj::quote(x.first); o += ':'; dump(x.second, o); }
         o += '}';
         break;
      }
   }
}
static std::string dumps(const V& v) { std::string o; dump(v, o); return o; }

static std::string ownName(const std::string& user);

/* UTF-8 that JSON can carry (bad bytes -> '?') */
static std::string
clean(const std::string& s)
{
   std::string o;
   for(size_t i = 0; i < s.size();)
   {
      unsigned char c = s[i];
      int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
      bool good = n && i + n <= s.size();
      for(int k = 1; good && k < n; k++) good = (s[i + k] & 0xC0) == 0x80;
      if(good) { o.append(s, i, n); i += n; }
      else { o += '?'; i++; }
   }
   return o;
}

static std::string
utcDate(time_t t)
{
   char b[32];
   struct tm tmv;
#ifdef _WIN32
   gmtime_s(&tmv, &t);
#else
   gmtime_r(&t, &tmv);
#endif
   strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &tmv);
   return b;
}

static time_t
parseUtc(const std::string& s)
{
   struct tm t = {};
   if(sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) return -1;
   t.tm_year -= 1900; t.tm_mon -= 1;
#ifdef _WIN32
   time_t r = _mkgmtime(&t);
#else
   time_t r = timegm(&t);
#endif
   /* an offset (Date type) */
   size_t z = s.find_first_of("+-", 19);
   if(z != std::string::npos && s.size() >= z + 6)
   {
      int sign = s[z] == '-' ? -1 : 1;
      r -= sign * (atoi(s.substr(z + 1, 2).c_str()) * 3600 + atoi(s.substr(z + 4, 2).c_str()) * 60);
   }
   return r;
}

static std::string
hex(unsigned long v)
{
   char b[16];
   snprintf(b, sizeof b, "%08lx", v);
   return b;
}

static std::string
readFile(const std::string& p, bool& ok)
{
   std::string d;
   ok = false;
   if(FILE *f = fopen(p.c_str(), "rb"))
   {
      char b[8192];
      size_t k;
      while((k = fread(b, 1, sizeof b, f)) > 0) d.append(b, k);
      fclose(f);
      ok = true;
   }
   return d;
}

static bool
writeFile(const std::string& p, const std::string& d)
{
   FILE *f = fopen(p.c_str(), "wb");
   if(!f) return false;
   bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
   return fclose(f) == 0 && ok;
}

static std::vector<std::string>
crlfLines(const std::string& d)
{
   std::vector<std::string> v;
   size_t i = 0;
   while(i < d.size())
   {
      size_t e = d.find('\n', i);
      std::string l = d.substr(i, e == std::string::npos ? std::string::npos : e - i);
      if(!l.empty() && l.back() == '\r') l.pop_back();
      v.push_back(l);
      if(e == std::string::npos) break;
      i = e + 1;
   }
   return v;
}

static std::string
urlDecode(const std::string& s)
{
   std::string o;
   for(size_t i = 0; i < s.size(); i++)
   {
      if(s[i] == '%' && i + 2 < s.size()) { o += char(strtol(s.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2; }
      else if(s[i] == '+') o += ' ';
      else o += s[i];
   }
   return o;
}

/* ----------------------------------------------------------- the store */

struct Part
{
   std::string partId, type, charset, name, disposition;
   std::string data;
};

struct Info                       /* one message, parsed */
{
   std::string raw;
   Article art;
   std::vector<Part> parts;
   std::string textPart, htmlPart;          /* part ids */
   std::vector<std::string> attachParts;
};

struct Email
{
   std::string id, box;          /* box: inbox / sent / drafts */
   long num = 0;                 /* BBS message number, or draft number */
   int flags = 0;
   time_t when = 0;
   std::string threadId;
};

static std::mutex g_cacheLock;
static std::map<std::string, std::shared_ptr<Info>> g_cache;   /* "M<num>" -> parsed (BBS messages don't change) */

static void
parseInfo(Info& in)
{
   in.art.parse(crlfLines(in.raw));
   int n = 0;
   mime_walk(in.art, [&](const MimePart& p) {
      Part x;
      x.partId = std::to_string(++n);
      x.type = p.type.empty() ? "text/plain" : p.type;
      x.charset = p.charset;
      x.name = p.filename;
      x.disposition = p.attachment ? "attachment" : "";
      x.data = p.data;
      bool text = x.type == "text/plain" || x.type == "text/html";
      if(text && !p.attachment && x.type == "text/plain" && in.textPart.empty()) in.textPart = x.partId;
      else if(text && !p.attachment && x.type == "text/html" && in.htmlPart.empty()) in.htmlPart = x.partId;
      else in.attachParts.push_back(x.partId);
      in.parts.push_back(x);
   });
}

class Jmap;

class Store
{
public:
   std::string user, lp;
   explicit Store(const std::string& u) : user(u), lp(mail_local_part(u)) {}

   std::string dir() { return g_mail().workDir + "/JMAP/" + lp; }
   std::string flagFile() { return g_mail().workDir + "/IMAP/" + lp + ".FLG"; }
   std::string draftPath(long n) { return dir() + "/DRAFT_" + std::to_string(n) + ".EML"; }

   std::map<long, int> loadExtra()
   {
      std::map<long, int> x;
      if(FILE *f = fopen(flagFile().c_str(), "rt")) { long u; int fl; while(fscanf(f, "%ld %d", &u, &fl) == 2) x[u] = fl; fclose(f); }
      return x;
   }
   void saveExtra(const std::map<long, int>& x)
   {
      pbx_mkdir((g_mail().workDir + "/IMAP").c_str());
      if(FILE *f = fopen(flagFile().c_str(), "wt")) { for(auto& e : x) if(e.second) fprintf(f, "%ld %d\n", e.first, e.second); fclose(f); }
   }

   /* every message the user has, newest last */
   std::vector<Email> list()
   {
      std::vector<Email> v;
      std::map<long, int> extra = loadExtra();
      {
         std::lock_guard<std::mutex> g(g_pbLock);
         MsgArea ma;
         if(ma.read(g_mail().mailArea) && ma.msgBase)
         {
            long hi = ma.highMsg();
            for(long n = ma.lowMsg(); n > 0 && n <= hi; n++)
            {
               Message msg;
               if(!msg.read(n, g_mail().mailArea) || (msg.attr & MSGATTR_DELETED)) continue;
               bool in = !strcasecmp_pbx(trim(msg.to).c_str(), user.c_str());
               bool out = !in && !strcasecmp_pbx(trim(msg.from).c_str(), user.c_str()) && (msg.attr & MSGATTR_LOCAL);
               if(!in && !out) continue;
               Email e;
               e.id = "M" + std::to_string(n);
               e.num = n;
               e.box = in ? "inbox" : "sent";
               e.flags = ((msg.attr & MSGATTR_RECEIVED) || out ? F_SEEN : 0) | (extra.count(n) ? extra[n] : 0);
               struct tm t = {};
               t.tm_year = msg.postDate.year() - 1900;
               t.tm_mon = msg.postDate.month() - 1;
               t.tm_mday = msg.postDate.day();
               t.tm_hour = msg.postTime[0]; t.tm_min = msg.postTime[1]; t.tm_sec = msg.postTime[2];
               t.tm_isdst = -1;
               e.when = mktime(&t);
               v.push_back(e);
            }
            ma.msgBase->close();
         }
      }
      if(DIR *d = opendir(dir().c_str()))
      {
         while(struct dirent *de = readdir(d))
         {
            long n;
            if(sscanf(de->d_name, "DRAFT_%ld.EML", &n) != 1) continue;
            Email e;
            e.id = "D" + std::to_string(n);
            e.num = n;
            e.box = "drafts";
            e.flags = F_SEEN;
            struct stat st;
            e.when = stat(draftPath(n).c_str(), &st) == 0 ? st.st_mtime : time(NULL);
            v.push_back(e);
         }
         closedir(d);
      }
      threads(v);
      return v;
   }

   std::shared_ptr<Info> info(const Email& e)
   {
      if(e.box != "drafts")
      {
         std::lock_guard<std::mutex> g(g_cacheLock);
         auto it = g_cache.find(e.id);
         if(it != g_cache.end()) return it->second;
      }
      auto in = std::make_shared<Info>();
      if(e.box == "drafts") { bool ok; in->raw = readFile(draftPath(e.num), ok); }
      else
      {
         BbsMail m;
         if(mail_read(e.num, m))
            in->raw = mail_to_rfc(m, e.box == "sent" ? (m.kludge("TO-ADDR").empty() ? mail_address_of(m.to) : m.kludge("TO-ADDR")) : mail_address_of(user));
      }
      parseInfo(*in);
      if(e.box != "drafts")
      {
         std::lock_guard<std::mutex> g(g_cacheLock);
         if(g_cache.size() > 500) g_cache.clear();
         g_cache[e.id] = in;
      }
      return in;
   }

   /* threads: Message-ID / In-Reply-To / References among the user's own messages */
   void threads(std::vector<Email>& v)
   {
      std::map<std::string, size_t> byId;
      std::vector<size_t> parent(v.size());
      for(size_t i = 0; i < v.size(); i++)
      {
         parent[i] = i;
         std::string id = trim(info(v[i])->art.get("Message-ID"));
         if(!id.empty() && !byId.count(id)) byId[id] = i;
      }
      std::function<size_t(size_t)> root = [&](size_t i) { while(parent[i] != i) i = parent[i] = parent[parent[i]]; return i; };
      for(size_t i = 0; i < v.size(); i++)
      {
         std::shared_ptr<Info> in = info(v[i]);
         std::string refs = in->art.get("References") + " " + in->art.get("In-Reply-To");
         size_t p = 0;
         while((p = refs.find('<', p)) != std::string::npos)
         {
            size_t q = refs.find('>', p);
            if(q == std::string::npos) break;
            auto it = byId.find(refs.substr(p, q - p + 1));
            if(it != byId.end()) { size_t a = root(i), b = root(it->second); if(a != b) parent[std::max(a, b)] = std::min(a, b); }
            p = q + 1;
         }
      }
      for(size_t i = 0; i < v.size(); i++) v[i].threadId = "T" + v[root(i)].id;
   }

   std::string state(const std::vector<Email>& v)
   {
      std::string s;
      for(const Email& e : v) s += e.id + ":" + std::to_string(e.flags) + ":" + std::to_string(long(e.when)) + ",";
      return hex(crc32_of(s));
   }

   void setSeen(long num, bool on)
   {
      std::lock_guard<std::mutex> g(g_pbLock);
      Message msg;
      if(!msg.read(num, g_mail().mailArea)) return;
      if(on && !(msg.attr & MSGATTR_RECEIVED)) msg.setFlag(MSGATTR_RECEIVED);
      if(!on && (msg.attr & MSGATTR_RECEIVED)) msg.clearFlag(MSGATTR_RECEIVED);
      msg.msgBase()->close();
   }

   long saveDraft(const std::string& raw)
   {
      pbx_mkdir((g_mail().workDir + "/JMAP").c_str());
      pbx_mkdir(dir().c_str());
      long n = 1;
      if(DIR *d = opendir(dir().c_str()))
      {
         while(struct dirent *de = readdir(d)) { long k; if(sscanf(de->d_name, "DRAFT_%ld.EML", &k) == 1 && k >= n) n = k + 1; }
         closedir(d);
      }
      return writeFile(draftPath(n), raw) ? n : 0;
   }

   /* blobs */
   bool blob(const std::string& id, std::string& data, std::string& type, std::string& name)
   {
      type = "application/octet-stream";
      if(id.size() > 1 && id[0] == 'U')
      {
         bool ok;
         data = readFile(dir() + "/" + id + ".BLB", ok);
         return ok;
      }
      std::string eid = id, part;
      if(id[0] == 'P') { size_t u = id.find('_'); if(u == std::string::npos) return false; eid = id.substr(1, u - 1); part = id.substr(u + 1); }
      else if(id[0] == 'B') eid = id.substr(1);
      else return false;
      for(const Email& e : list())
      {
         if(e.id != eid) continue;
         std::shared_ptr<Info> in = info(e);
         if(part.empty()) { data = in->raw; type = "message/rfc822"; name = e.id + ".eml"; return true; }
         for(const Part& p : in->parts)
            if(p.partId == part) { data = p.data; type = p.type; name = p.name; return true; }
      }
      return false;
   }
   std::string upload(const std::string& data)
   {
      pbx_mkdir((g_mail().workDir + "/JMAP").c_str());
      pbx_mkdir(dir().c_str());
      std::string id = "U" + hex(crc32_of(data)) + "-" + std::to_string(data.size());
      return writeFile(dir() + "/" + id + ".BLB", data) ? id : "";
   }
};

/* -------------------------------------------------------- the API */

static std::string
accountIdOf(const std::string& lp)
{
   std::string o = "a";
   for(char c : lp) o += isalnum((unsigned char)c) || c == '-' || c == '_' ? c : '-';
   return o;
}

/* "Name <a@b>, c@d" -> EmailAddress[] */
static V
addresses(const std::string& field)
{
   V out = A();
   std::string cur;
   int q = 0, ang = 0;
   auto flush = [&]() {
      std::string f = trim(cur);
      cur.clear();
      if(f.empty()) return;
      std::string name, addr;
      mail_name_addr(f, name, addr);
      V a = O();
      a.o["email"] = S(clean(addr));
      a.o["name"] = name.empty() || name == addr ? Null() : S(clean(decode_words(name)));
      out.a.push_back(a);
   };
   for(char c : field)
   {
      if(c == '"') q ^= 1;
      else if(c == '<' && !q) ang++;
      else if(c == '>' && !q && ang) ang--;
      if(c == ',' && !q && !ang) { flush(); continue; }
      cur += c;
   }
   flush();
   return out;
}

static V
messageIds(const std::string& f)
{
   V out = A();
   size_t p = 0;
   while((p = f.find('<', p)) != std::string::npos)
   {
      size_t q = f.find('>', p);
      if(q == std::string::npos) break;
      out.a.push_back(S(clean(f.substr(p + 1, q - p - 1))));
      p = q + 1;
   }
   if(out.a.empty()) return Null();
   return out;
}

static std::string
encodeAddrs(const V& list)
{
   std::string o;
   for(const V& a : list.a)
   {
      if(!o.empty()) o += ", ";
      std::string n = a["name"].str(), e = a["email"].str();
      o += n.empty() ? e : encode_words(n) + " <" + e + ">";
   }
   return o;
}

struct MethodError { std::string type, desc; };

class Jmap
{
public:
   Jmap(const std::string& user, const std::string& base) : st(user), base(base) {}
   std::string request(const std::string& body, int& code);
   V session();
   Store st;

private:
   std::string base;
   std::map<std::string, std::string> created;     /* creation id -> id (the whole request) */
   std::vector<V> responses;
   std::string acct() { return accountIdOf(st.lp); }

   bool resolve(V& args, std::string& err);
   void call(const std::string& name, V args, const std::string& callId, const std::set<std::string>& using_);

   V emailGet(const V& a);
   V emailQuery(const V& a);
   V emailSet(const V& a);
   V emailImport(const V& a);
   V mailboxGet(const V& a, const std::vector<Email>& all);
   V threadGet(const V& a);
   V submissionSet(const V& a, const std::string& callId);
   V changes(const V& a, const std::string& stateNow, const char *what);
   V emailObject(const Email& e, const std::set<std::string>& props, const V& a);
   bool matches(const Email& e, const V& f, std::string& err);
   std::string buildRfc(const V& c, std::string& err);
   bool destroyEmail(const std::string& id);
   std::string idOf(const std::string& x) { return !x.empty() && x[0] == '#' && created.count(x.substr(1)) ? created[x.substr(1)] : x; }
};

static const char *CORE = "urn:ietf:params:jmap:core";
static const char *MAILC = "urn:ietf:params:jmap:mail";
static const char *SUBC = "urn:ietf:params:jmap:submission";

V
Jmap::session()
{
   V s = O(), caps = O(), core = O();
   core.o["maxSizeUpload"] = N(double(g_mail().maxSizeKB) * 1024);
   core.o["maxConcurrentUpload"] = N(4);
   core.o["maxSizeRequest"] = N(10000000);
   core.o["maxConcurrentRequests"] = N(4);
   core.o["maxCallsInRequest"] = N(32);
   core.o["maxObjectsInGet"] = N(500);
   core.o["maxObjectsInSet"] = N(500);
   V coll = A(); coll.a.push_back(S("i;ascii-casemap")); coll.a.push_back(S("i;unicode-casemap"));
   core.o["collationAlgorithms"] = coll;
   caps.o[CORE] = core;
   caps.o[MAILC] = O();
   caps.o[SUBC] = O();
   s.o["capabilities"] = caps;
   V ac = O(), a = O(), ac2 = O();
   a.o["name"] = S(mail_address_of(st.user));
   a.o["isPersonal"] = B(true);
   a.o["isReadOnly"] = B(false);
   V mc = O();
   mc.o["maxMailboxesPerEmail"] = N(1);
   mc.o["maxMailboxDepth"] = N(1);
   mc.o["maxSizeMailboxName"] = N(64);
   mc.o["maxSizeAttachmentsPerEmail"] = N(double(g_mail().maxSizeKB) * 1024);
   V so = A();
   for(const char *x : { "receivedAt", "sentAt", "size", "from", "to", "subject" }) so.a.push_back(S(x));
   mc.o["emailQuerySortOptions"] = so;
   mc.o["mayCreateTopLevelMailbox"] = B(false);
   V sc = O();
   sc.o["maxDelayedSend"] = N(0);
   sc.o["submissionExtensions"] = O();
   ac2.o[MAILC] = mc;
   ac2.o[SUBC] = sc;
   a.o["accountCapabilities"] = ac2;
   ac.o[acct()] = a;
   s.o["accounts"] = ac;
   V pa = O();
   pa.o[MAILC] = S(acct());
   pa.o[SUBC] = S(acct());
   s.o["primaryAccounts"] = pa;
   s.o["username"] = S(mail_address_of(st.user));
   s.o["apiUrl"] = S(base + "/jmap/api/");
   s.o["downloadUrl"] = S(base + "/jmap/download/{accountId}/{blobId}/{name}?accept={type}");
   s.o["uploadUrl"] = S(base + "/jmap/upload/{accountId}/");
   s.o["eventSourceUrl"] = S(base + "/jmap/eventsource/?types={types}&closeafter={closeafter}&ping={ping}");
   s.o["state"] = S(hex(crc32_of(st.user + base)));
   return s;
}

/* RFC 8620 3.7: "#name": { resultOf, name, path } */
static bool
pointer(const V& v, const std::string& path, V& out)
{
   if(path.empty() || path == "/") { out = v; return true; }
   if(path[0] != '/') return false;
   size_t e = path.find('/', 1);
   std::string tok = path.substr(1, e == std::string::npos ? std::string::npos : e - 1);
   std::string rest = e == std::string::npos ? "" : path.substr(e);
   for(size_t p; (p = tok.find("~1")) != std::string::npos;) tok.replace(p, 2, "/");
   for(size_t p; (p = tok.find("~0")) != std::string::npos;) tok.replace(p, 2, "~");
   if(v.type == V::Array && tok == "*")
   {
      out = A();
      for(const V& x : v.a)
      {
         V r;
         if(!pointer(x, rest, r)) return false;
         if(r.type == V::Array) for(const V& y : r.a) out.a.push_back(y);
         else out.a.push_back(r);
      }
      return true;
   }
   if(v.type == V::Array) { size_t i = atol(tok.c_str()); return i < v.a.size() && pointer(v.a[i], rest, out); }
   if(v.type == V::Object && v.o.count(tok)) return pointer(v.o.at(tok), rest, out);
   return false;
}

bool
Jmap::resolve(V& args, std::string& err)
{
   std::vector<std::string> refs;
   for(auto& x : args.o) if(!x.first.empty() && x.first[0] == '#') refs.push_back(x.first);
   for(const std::string& k : refs)
   {
      std::string plain = k.substr(1);
      if(args.o.count(plain)) { err = "invalidArguments"; return false; }
      const V& r = args.o[k];
      bool found = false;
      for(const V& resp : responses)
      {
         if(resp.a.size() < 3 || resp.a[2].s != r["resultOf"].s) continue;
         if(resp.a[0].s != r["name"].s) { err = "invalidResultReference"; return false; }
         V out;
         if(!pointer(resp.a[1], r["path"].s, out)) { err = "invalidResultReference"; return false; }
         args.o[plain] = out;
         found = true;
         break;
      }
      if(!found) { err = "invalidResultReference"; return false; }
      args.o.erase(k);
   }
   return true;
}

static V
errorResp(const std::string& type, const std::string& desc = "")
{
   V e = O();
   e.o["type"] = S(type);
   if(!desc.empty()) e.o["description"] = S(desc);
   return e;
}

std::string
Jmap::request(const std::string& body, int& code)
{
   V req;
   code = 400;
   auto problem = [&](const std::string& t, const std::string& d) {
      V p = O();
      p.o["type"] = S("urn:ietf:params:jmap:error:" + t);
      p.o["status"] = N(400);
      p.o["detail"] = S(d);
      return dumps(p);
   };
   if(!mj::parse(body, req)) return problem("notJSON", "The request is not JSON");
   if(req.type != V::Object || req["using"].type != V::Array || req["methodCalls"].type != V::Array) return problem("notRequest", "Not a JMAP request");
   std::set<std::string> using_;
   for(const V& u : req["using"].a)
   {
      if(u.s != CORE && u.s != MAILC && u.s != SUBC) return problem("unknownCapability", "Unknown capability " + u.s);
      using_.insert(u.s);
   }
   if(req["methodCalls"].a.size() > 32)
   {
      V p = O();
      p.o["type"] = S("urn:ietf:params:jmap:error:limit");
      p.o["limit"] = S("maxCallsInRequest");
      p.o["status"] = N(400);
      return dumps(p);
   }
   if(req["createdIds"].type == V::Object) for(auto& x : req["createdIds"].o) created[x.first] = x.second.s;
   for(const V& mc : req["methodCalls"].a)
   {
      if(mc.type != V::Array || mc.a.size() != 3 || mc.a[0].type != V::String || mc.a[1].type != V::Object || mc.a[2].type != V::String)
         return problem("notRequest", "A method call is not [name, arguments, id]");
      call(mc.a[0].s, mc.a[1], mc.a[2].s, using_);
   }
   V out = O(), list = A();
   for(V& r : responses) list.a.push_back(r);
   out.o["methodResponses"] = list;
   out.o["sessionState"] = S(hex(crc32_of(st.user + base)));
   if(req.has("createdIds")) { V c = O(); for(auto& x : created) c.o[x.first] = S(x.second); out.o["createdIds"] = c; }
   code = 200;
   return dumps(out);
}

void
Jmap::call(const std::string& name, V args, const std::string& callId, const std::set<std::string>& using_)
{
   auto respond = [&](const std::string& n, const V& v) { V r = A(); r.a.push_back(S(n)); r.a.push_back(v); r.a.push_back(S(callId)); responses.push_back(r); };
   std::string err;
   if(!resolve(args, err)) { respond("error", errorResp(err)); return; }
   bool mailMethod = name.compare(0, 5, "Core/") != 0;
   bool subMethod = name.compare(0, 16, "EmailSubmission/") == 0 || name.compare(0, 9, "Identity/") == 0;
   if((mailMethod && !using_.count(MAILC) && !subMethod) || (subMethod && !using_.count(SUBC))) { respond("error", errorResp("unknownMethod")); return; }
   if(mailMethod && args["accountId"].s != acct()) { respond("error", errorResp("accountNotFound")); return; }
   try
   {
      if(name == "Core/echo") { respond(name, args); return; }
      std::vector<Email> all = st.list();
      std::string now = st.state(all);
      if(name == "Mailbox/get") { respond(name, mailboxGet(args, all)); return; }
      if(name == "Mailbox/changes" || name == "Email/changes" || name == "Thread/changes" || name == "Identity/changes" || name == "EmailSubmission/changes")
      {
         std::string s = name.compare(0, 9, "Identity/") == 0 ? "1" : name.compare(0, 16, "EmailSubmission/") == 0 ? "0" : now;
         V r = changes(args, s, name.c_str());
         if(r.has("type")) respond("error", r); else respond(name, r);
         return;
      }
      if(name == "Mailbox/query")
      {
         V r = O(), ids = A();
         for(const char *x : { "inbox", "drafts", "sent", "trash" }) ids.a.push_back(S(x));
         r.o["accountId"] = S(acct()); r.o["queryState"] = S(now); r.o["canCalculateChanges"] = B(false);
         r.o["position"] = N(0); r.o["ids"] = ids; r.o["total"] = N(4);
         respond(name, r);
         return;
      }
      if(name == "Mailbox/set")
      {
         V r = O(), nc = O(), nu = O(), nd = O();
         for(auto& x : args["create"].o) nc.o[x.first] = errorResp("forbidden", "Mailboxes can't be created");
         for(auto& x : args["update"].o) nu.o[x.first] = errorResp("forbidden", "Mailboxes can't be changed");
         for(auto& x : args["destroy"].a) nd.o[x.s] = errorResp("forbidden", "Mailboxes can't be removed");
         r.o["accountId"] = S(acct()); r.o["oldState"] = S(now); r.o["newState"] = S(now);
         if(!nc.o.empty()) r.o["notCreated"] = nc;
         if(!nu.o.empty()) r.o["notUpdated"] = nu;
         if(!nd.o.empty()) r.o["notDestroyed"] = nd;
         respond(name, r);
         return;
      }
      if(name == "Email/get") { respond(name, emailGet(args)); return; }
      if(name == "Email/query") { V r = emailQuery(args); respond(r.has("type") ? "error" : name, r); return; }
      if(name == "Email/queryChanges" || name == "Mailbox/queryChanges") { respond("error", errorResp("cannotCalculateChanges")); return; }
      if(name == "Email/set") { V r = emailSet(args); respond(r.has("type") ? "error" : name, r); return; }
      if(name == "Email/import") { V r = emailImport(args); respond(r.has("type") ? "error" : name, r); return; }
      if(name == "Thread/get") { respond(name, threadGet(args)); return; }
      if(name == "SearchSnippet/get")
      {
         V r = O(), l = A();
         for(const V& id : args["emailIds"].a) { V x = O(); x.o["emailId"] = id; x.o["subject"] = Null(); x.o["preview"] = Null(); l.a.push_back(x); }
         r.o["accountId"] = S(acct()); r.o["list"] = l; r.o["notFound"] = A();
         respond(name, r);
         return;
      }
      if(name == "Identity/get")
      {
         V r = O(), l = A(), idn = O();
         idn.o["id"] = S("I1");
         idn.o["name"] = S(clean(cp437_to_utf8(ownName(st.user))));
         idn.o["email"] = S(mail_address_of(st.user));
         idn.o["replyTo"] = Null(); idn.o["bcc"] = Null();
         idn.o["textSignature"] = S(""); idn.o["htmlSignature"] = S("");
         idn.o["mayDelete"] = B(false);
         bool want = args["ids"].type == V::Null;
         V nf = A();
         for(const V& x : args["ids"].a) { if(x.s == "I1") want = true; else nf.a.push_back(x); }
         if(want) l.a.push_back(idn);
         r.o["accountId"] = S(acct()); r.o["state"] = S("1"); r.o["list"] = l; r.o["notFound"] = nf;
         respond(name, r);
         return;
      }
      if(name == "Identity/set")
      {
         V r = O(), nc = O();
         for(auto& x : args["create"].o) nc.o[x.first] = errorResp("forbidden");
         r.o["accountId"] = S(acct()); r.o["oldState"] = S("1"); r.o["newState"] = S("1");
         if(!nc.o.empty()) r.o["notCreated"] = nc;
         respond(name, r);
         return;
      }
      if(name == "EmailSubmission/get")
      {
         V r = O(), nf = A();
         for(const V& x : args["ids"].a) nf.a.push_back(x);
         r.o["accountId"] = S(acct()); r.o["state"] = S("0"); r.o["list"] = A(); r.o["notFound"] = nf;
         respond(name, r);
         return;
      }
      if(name == "EmailSubmission/query")
      {
         V r = O();
         r.o["accountId"] = S(acct()); r.o["queryState"] = S("0"); r.o["canCalculateChanges"] = B(false);
         r.o["position"] = N(0); r.o["ids"] = A(); r.o["total"] = N(0);
         respond(name, r);
         return;
      }
      if(name == "EmailSubmission/set")
      {
         size_t before = responses.size();
         V r = submissionSet(args, callId);
         if(r.has("type")) { respond("error", r); return; }
         /* the implicit Email/set comes after the EmailSubmission/set response */
         std::vector<V> implicit(responses.begin() + before, responses.end());
         responses.resize(before);
         respond(name, r);
         for(V& x : implicit) responses.push_back(x);
         return;
      }
      respond("error", errorResp("unknownMethod"));
   }
   catch(...)
   {
      respond("error", errorResp("serverFail"));
   }
}

V
Jmap::changes(const V& a, const std::string& now, const char *what)
{
   (void)what;
   if(a["sinceState"].s != now) return errorResp("cannotCalculateChanges", "Fetch again");
   V r = O();
   r.o["accountId"] = S(acct());
   r.o["oldState"] = S(now); r.o["newState"] = S(now);
   r.o["hasMoreChanges"] = B(false);
   r.o["created"] = A(); r.o["updated"] = A(); r.o["destroyed"] = A();
   if(!strncmp(what, "Mailbox", 7)) r.o["updatedProperties"] = Null();
   return r;
}

V
Jmap::mailboxGet(const V& a, const std::vector<Email>& all)
{
   struct Box { const char *id, *name, *role; int order; };
   static const Box boxes[] = { { "inbox", "Inbox", "inbox", 1 }, { "drafts", "Drafts", "drafts", 2 }, { "sent", "Sent", "sent", 3 }, { "trash", "Trash", "trash", 4 } };
   V r = O(), l = A(), nf = A();
   std::set<std::string> want;
   bool every = a["ids"].type == V::Null;
   for(const V& x : a["ids"].a) want.insert(x.s);
   for(const Box& b : boxes)
   {
      if(!every && !want.count(b.id)) continue;
      want.erase(b.id);
      long total = 0, unread = 0;
      std::set<std::string> th, uth;
      for(const Email& e : all)
         if(e.box == b.id)
         {
            total++; th.insert(e.threadId);
            if(!(e.flags & F_SEEN)) { unread++; uth.insert(e.threadId); }
         }
      V m = O(), rights = O();
      m.o["id"] = S(b.id); m.o["name"] = S(b.name); m.o["parentId"] = Null(); m.o["role"] = S(b.role);
      m.o["sortOrder"] = N(b.order);
      m.o["totalEmails"] = N(total); m.o["unreadEmails"] = N(unread);
      m.o["totalThreads"] = N(double(th.size())); m.o["unreadThreads"] = N(double(uth.size()));
      bool rw = strcmp(b.id, "sent") != 0;
      rights.o["mayReadItems"] = B(true);
      rights.o["mayAddItems"] = B(!strcmp(b.id, "drafts") || !strcmp(b.id, "trash"));
      rights.o["mayRemoveItems"] = B(true);
      rights.o["maySetSeen"] = B(rw);
      rights.o["maySetKeywords"] = B(rw);
      rights.o["mayCreateChild"] = B(false);
      rights.o["mayRename"] = B(false);
      rights.o["mayDelete"] = B(false);
      rights.o["maySubmit"] = B(!strcmp(b.id, "drafts"));
      m.o["myRights"] = rights;
      m.o["isSubscribed"] = B(true);
      if(a["properties"].type == V::Array)
      {
         V p = O();
         p.o["id"] = m.o["id"];
         for(const V& k : a["properties"].a) if(m.o.count(k.s)) p.o[k.s] = m.o[k.s];
         m = p;
      }
      l.a.push_back(m);
   }
   for(const std::string& x : want) nf.a.push_back(S(x));
   r.o["accountId"] = S(acct()); r.o["state"] = S(st.state(all)); r.o["list"] = l; r.o["notFound"] = nf;
   return r;
}

static V
keywordsOf(const Email& e)
{
   V k = O();
   if(e.flags & F_SEEN) k.o["$seen"] = B(true);
   if(e.flags & F_ANSWERED) k.o["$answered"] = B(true);
   if(e.flags & F_FLAGGED) k.o["$flagged"] = B(true);
   if(e.box == "drafts") k.o["$draft"] = B(true);
   return k;
}

static std::string
preview(const Info& in)
{
   std::string t;
   for(const Part& p : in.parts)
      if(p.partId == in.textPart) t = to_utf8(p.data, p.charset);
      else if(t.empty() && p.partId == in.htmlPart) t = mail_html_text(to_utf8(p.data, p.charset));
   std::string o;
   bool sp = false;
   for(char c : t)
   {
      bool w = c == ' ' || c == '\t' || c == '\r' || c == '\n';
      if(w) { if(!o.empty()) sp = true; continue; }
      if(sp) { o += ' '; sp = false; }
      o += c;
      if(o.size() >= 256) break;
   }
   while(!o.empty() && (o.back() & 0xC0) == 0x80) o.pop_back();
   if(!o.empty() && (unsigned char)o.back() >= 0xC0) o.pop_back();
   return clean(o);
}

V
Jmap::emailObject(const Email& e, const std::set<std::string>& props, const V& a)
{
   std::shared_ptr<Info> in = st.info(e);
   const Article& h = in->art;
   V m = O();
   auto want = [&](const char *p) { return props.count(p) != 0; };
   m.o["id"] = S(e.id);
   if(want("blobId")) m.o["blobId"] = S("B" + e.id);
   if(want("threadId")) m.o["threadId"] = S(e.threadId);
   if(want("mailboxIds")) { V b = O(); b.o[e.box] = B(true); m.o["mailboxIds"] = b; }
   if(want("keywords")) m.o["keywords"] = keywordsOf(e);
   if(want("size")) m.o["size"] = N(double(in->raw.size()));
   if(want("receivedAt")) m.o["receivedAt"] = S(utcDate(e.when));
   if(want("messageId")) m.o["messageId"] = messageIds(h.get("Message-ID"));
   if(want("inReplyTo")) m.o["inReplyTo"] = messageIds(h.get("In-Reply-To"));
   if(want("references")) m.o["references"] = messageIds(h.get("References"));
   for(auto f : { std::make_pair("sender", "Sender"), std::make_pair("from", "From"), std::make_pair("to", "To"), std::make_pair("cc", "Cc"),
                  std::make_pair("bcc", "Bcc"), std::make_pair("replyTo", "Reply-To") })
      if(want(f.first)) m.o[f.first] = h.has(f.second) ? addresses(h.get(f.second)) : Null();
   if(want("subject")) m.o["subject"] = h.has("Subject") ? S(clean(decode_words(h.get("Subject")))) : Null();
   if(want("sentAt")) { time_t t = parse_date(h.get("Date")); m.o["sentAt"] = t > 0 ? S(utcDate(t)) : Null(); }
   if(want("hasAttachment")) m.o["hasAttachment"] = B(!in->attachParts.empty());
   if(want("preview")) m.o["preview"] = S(preview(*in));
   if(want("headers"))
   {
      V hl = A();
      for(auto& f : h.fields) { V x = O(); x.o["name"] = S(clean(f.first)); x.o["value"] = S(clean(" " + f.second)); hl.a.push_back(x); }
      m.o["headers"] = hl;
   }
   for(const std::string& p : props)
   {
      if(p.compare(0, 7, "header:")) continue;
      std::string spec = p.substr(7), form = "asRaw";
      bool every = false;
      if(spec.size() > 4 && spec.compare(spec.size() - 4, 4, ":all") == 0) { every = true; spec.erase(spec.size() - 4); }
      size_t c = spec.find(':');
      if(c != std::string::npos) { form = spec.substr(c + 1); spec.erase(c); }
      V vals = A();
      for(auto& f : h.fields)
      {
         if(strcasecmp_pbx(f.first.c_str(), spec.c_str())) continue;
         V v;
         if(form == "asText") v = S(clean(trim(decode_words(f.second))));
         else if(form == "asAddresses") v = addresses(f.second);
         else if(form == "asMessageIds") v = messageIds(f.second);
         else if(form == "asDate") { time_t t = parse_date(f.second); v = t > 0 ? S(utcDate(t)) : Null(); }
         else v = S(clean(" " + f.second));
         vals.a.push_back(v);
      }
      m.o[p] = every ? vals : vals.a.empty() ? Null() : vals.a.back();
   }
   auto partObj = [&](const Part& p) {
      V x = O();
      x.o["partId"] = S(p.partId);
      x.o["blobId"] = S("P" + e.id + "_" + p.partId);
      x.o["size"] = N(double(p.data.size()));
      x.o["headers"] = A();
      x.o["name"] = p.name.empty() ? Null() : S(clean(p.name));
      x.o["type"] = S(p.type);
      x.o["charset"] = p.type.compare(0, 5, "text/") ? Null() : S(p.charset.empty() ? "us-ascii" : p.charset);
      x.o["disposition"] = p.disposition.empty() ? Null() : S(p.disposition);
      x.o["cid"] = Null(); x.o["language"] = Null(); x.o["location"] = Null();
      return x;
   };
   auto partById = [&](const std::string& id) -> const Part* { for(const Part& p : in->parts) if(p.partId == id) return &p; return nullptr; };
   std::vector<std::string> text, html;
   if(!in->textPart.empty()) text.push_back(in->textPart); else if(!in->htmlPart.empty()) text.push_back(in->htmlPart);
   if(!in->htmlPart.empty()) html.push_back(in->htmlPart); else if(!in->textPart.empty()) html.push_back(in->textPart);
   auto list = [&](const std::vector<std::string>& ids) { V l = A(); for(auto& id : ids) if(const Part *p = partById(id)) l.a.push_back(partObj(*p)); return l; };
   if(want("textBody")) m.o["textBody"] = list(text);
   if(want("htmlBody")) m.o["htmlBody"] = list(html);
   if(want("attachments")) m.o["attachments"] = list(in->attachParts);
   if(want("bodyStructure"))
   {
      if(in->parts.size() == 1) m.o["bodyStructure"] = partObj(in->parts[0]);
      else
      {
         V root = O(), sub = A();
         for(const Part& p : in->parts) sub.a.push_back(partObj(p));
         root.o["partId"] = Null(); root.o["blobId"] = Null(); root.o["type"] = S("multipart/mixed");
         root.o["size"] = N(double(in->raw.size())); root.o["headers"] = A(); root.o["subParts"] = sub;
         m.o["bodyStructure"] = root;
      }
   }
   if(want("bodyValues"))
   {
      V bv = O();
      std::set<std::string> ids;
      if(a["fetchTextBodyValues"].truthy() || a["fetchAllBodyValues"].truthy()) for(auto& x : text) ids.insert(x);
      if(a["fetchHTMLBodyValues"].truthy() || a["fetchAllBodyValues"].truthy()) for(auto& x : html) ids.insert(x);
      size_t maxb = a["maxBodyValueBytes"].num() > 0 ? size_t(a["maxBodyValueBytes"].num()) : 0;
      for(const std::string& id : ids)
      {
         const Part *p = partById(id);
         if(!p || p->type.compare(0, 5, "text/")) continue;
         std::string v = clean(to_utf8(p->data, p->charset));
         bool cut = false;
         if(maxb && v.size() > maxb) { v.resize(maxb); while(!v.empty() && (v.back() & 0xC0) == 0x80) v.pop_back(); if(!v.empty() && (unsigned char)v.back() >= 0xC0) v.pop_back(); cut = true; }
         V x = O();
         x.o["value"] = S(v); x.o["isEncodingProblem"] = B(false); x.o["isTruncated"] = B(cut);
         bv.o[id] = x;
      }
      m.o["bodyValues"] = bv;
   }
   return m;
}

V
Jmap::emailGet(const V& a)
{
   std::set<std::string> props;
   if(a["properties"].type == V::Array) for(const V& p : a["properties"].a) props.insert(p.s);
   else for(const char *p : { "id", "blobId", "threadId", "mailboxIds", "keywords", "size", "receivedAt", "messageId", "inReplyTo", "references",
                              "sender", "from", "to", "cc", "bcc", "replyTo", "subject", "sentAt", "hasAttachment", "preview", "bodyValues",
                              "textBody", "htmlBody", "attachments" }) props.insert(p);
   std::vector<Email> all = st.list();
   V r = O(), l = A(), nf = A();
   if(a["ids"].type == V::Null) { for(const Email& e : all) l.a.push_back(emailObject(e, props, a)); }
   else
      for(const V& id : a["ids"].a)
      {
         std::string x = idOf(id.s);
         auto it = std::find_if(all.begin(), all.end(), [&](const Email& e) { return e.id == x; });
         if(it == all.end()) nf.a.push_back(id); else l.a.push_back(emailObject(*it, props, a));
      }
   r.o["accountId"] = S(acct()); r.o["state"] = S(st.state(all)); r.o["list"] = l; r.o["notFound"] = nf;
   return r;
}

static bool
contains(const std::string& hay, const std::string& needle)
{
   if(needle.empty()) return true;
   return lower(hay).find(lower(needle)) != std::string::npos;
}

bool
Jmap::matches(const Email& e, const V& f, std::string& err)
{
   if(f.type != V::Object) return true;
   if(f.has("operator"))
   {
      std::string op = f["operator"].s;
      bool any = false, all = true;
      for(const V& c : f["conditions"].a) { bool m = matches(e, c, err); any |= m; all &= m; }
      return op == "AND" ? all : op == "OR" ? any : op == "NOT" ? !any : (err = "unsupportedFilter", false);
   }
   for(auto& c : f.o)
   {
      const std::string& k = c.first;
      const V& v = c.second;
      if(k == "inMailbox") { if(e.box != v.s) return false; }
      else if(k == "inMailboxOtherThan") { for(const V& x : v.a) if(x.s == e.box) return false; }
      else if(k == "before") { if(!(e.when < parseUtc(v.s))) return false; }
      else if(k == "after") { if(!(e.when >= parseUtc(v.s))) return false; }
      else if(k == "minSize" || k == "maxSize")
      {
         size_t n = st.info(e)->raw.size();
         if(k == "minSize" ? n < size_t(v.num()) : n >= size_t(v.num())) return false;
      }
      else if(k == "hasKeyword" || k == "notKeyword")
      {
         bool has = keywordsOf(e).has(lower(v.s).c_str());
         if(k == "hasKeyword" ? !has : has) return false;
      }
      else if(k == "allInThreadHaveKeyword" || k == "someInThreadHaveKeyword" || k == "noneInThreadHaveKeyword")
      {
         int n = 0, have = 0;
         for(const Email& x : st.list()) if(x.threadId == e.threadId) { n++; if(keywordsOf(x).has(lower(v.s).c_str())) have++; }
         if(k[0] == 'a' ? have != n : k[0] == 's' ? have == 0 : have != 0) return false;
      }
      else if(k == "hasAttachment") { if(st.info(e)->attachParts.empty() == v.truthy()) return false; }
      else if(k == "from" || k == "to" || k == "cc" || k == "bcc" || k == "subject")
      {
         std::string name = k == "subject" ? "Subject" : k == "from" ? "From" : k == "to" ? "To" : k == "cc" ? "Cc" : "Bcc";
         if(!contains(decode_words(st.info(e)->art.get(name.c_str())), v.s)) return false;
      }
      else if(k == "header")
      {
         if(v.a.empty()) return false;
         const Article& h = st.info(e)->art;
         if(!h.has(v.a[0].s.c_str())) return false;
         if(v.a.size() > 1 && !contains(decode_words(h.get(v.a[0].s.c_str())), v.a[1].s)) return false;
      }
      else if(k == "text" || k == "body")
      {
         std::shared_ptr<Info> in = st.info(e);
         std::string t;
         for(const Part& p : in->parts) if(!p.type.compare(0, 5, "text/")) t += to_utf8(p.data, p.charset) + "\n";
         if(k == "text") t += decode_words(in->art.get("Subject")) + "\n" + in->art.get("From") + "\n" + in->art.get("To") + "\n" + in->art.get("Cc");
         if(!contains(t, v.s)) return false;
      }
      else { err = "unsupportedFilter"; return false; }
   }
   return true;
}

V
Jmap::emailQuery(const V& a)
{
   std::vector<Email> all = st.list();
   std::vector<Email> hit;
   std::string err;
   for(const Email& e : all) if(matches(e, a["filter"], err)) hit.push_back(e);
   if(!err.empty()) return errorResp(err);
   /* sort (default: newest first) */
   std::vector<std::pair<std::string, bool>> keys;
   for(const V& c : a["sort"].a) keys.push_back({ c["property"].s, c.has("isAscending") ? c["isAscending"].truthy() : true });
   if(keys.empty()) keys.push_back({ "receivedAt", false });
   for(auto& k : keys)
      if(k.first != "receivedAt" && k.first != "sentAt" && k.first != "size" && k.first != "from" && k.first != "to" && k.first != "subject")
         return errorResp("unsupportedSort");
   auto keyOf = [&](const Email& e, const std::string& p) -> std::string {
      if(p == "receivedAt") { char b[24]; snprintf(b, sizeof b, "%020lld", (long long)e.when); return b; }
      std::shared_ptr<Info> in = st.info(e);
      if(p == "size") { char b[24]; snprintf(b, sizeof b, "%020zu", in->raw.size()); return b; }
      if(p == "sentAt") { char b[24]; snprintf(b, sizeof b, "%020lld", (long long)parse_date(in->art.get("Date"))); return b; }
      if(p == "subject") return lower(decode_words(in->art.get("Subject")));
      V l = addresses(in->art.get(p == "from" ? "From" : "To"));
      return l.a.empty() ? "" : lower(l.a[0]["name"].type == V::String ? l.a[0]["name"].s : l.a[0]["email"].s);
   };
   std::stable_sort(hit.begin(), hit.end(), [&](const Email& x, const Email& y) {
      for(auto& k : keys)
      {
         std::string kx = keyOf(x, k.first), ky = keyOf(y, k.first);
         if(kx != ky) return k.second ? kx < ky : kx > ky;
      }
      return false;
   });
   if(a["collapseThreads"].truthy())
   {
      std::set<std::string> seen;
      std::vector<Email> c;
      for(const Email& e : hit) if(seen.insert(e.threadId).second) c.push_back(e);
      hit = c;
   }
   long total = long(hit.size()), pos = long(a["position"].num());
   if(a.has("anchor"))
   {
      auto it = std::find_if(hit.begin(), hit.end(), [&](const Email& e) { return e.id == idOf(a["anchor"].s); });
      if(it == hit.end()) return errorResp("anchorNotFound");
      pos = long(it - hit.begin()) + long(a["anchorOffset"].num());
      if(pos < 0) pos = 0;
   }
   else if(pos < 0) { pos += total; if(pos < 0) pos = 0; }
   long lim = a["limit"].type == V::Number ? long(a["limit"].num()) : 1000;
   if(lim < 0) return errorResp("invalidArguments", "limit");
   V ids = A();
   for(long i = pos; i < total && long(ids.a.size()) < lim; i++) ids.a.push_back(S(hit[i].id));
   V r = O();
   r.o["accountId"] = S(acct()); r.o["queryState"] = S(st.state(all)); r.o["canCalculateChanges"] = B(false);
   r.o["position"] = N(pos > total ? total : pos); r.o["ids"] = ids;
   if(a["calculateTotal"].truthy()) r.o["total"] = N(total);
   if(a.has("limit")) r.o["limit"] = N(lim);
   return r;
}

V
Jmap::threadGet(const V& a)
{
   std::vector<Email> all = st.list();
   V r = O(), l = A(), nf = A();
   for(const V& id : a["ids"].a)
   {
      V ids = A();
      for(const Email& e : all) if(e.threadId == id.s) ids.a.push_back(S(e.id));
      if(ids.a.empty()) { nf.a.push_back(id); continue; }
      V t = O();
      t.o["id"] = id; t.o["emailIds"] = ids;
      l.a.push_back(t);
   }
   r.o["accountId"] = S(acct()); r.o["state"] = S(st.state(all)); r.o["list"] = l; r.o["notFound"] = nf;
   return r;
}

bool
Jmap::destroyEmail(const std::string& id)
{
   for(const Email& e : st.list())
   {
      if(e.id != id) continue;
      if(e.box == "drafts") return std::remove(st.draftPath(e.num).c_str()) == 0;
      { std::lock_guard<std::mutex> g(g_cacheLock); g_cache.erase(e.id); }
      bool ok = mail_delete(e.num);
      if(ok) { auto x = st.loadExtra(); if(x.erase(e.num)) st.saveExtra(x); }
      return ok;
   }
   return false;
}

/* the name on mail from this user: the handle */
static std::string
ownName(const std::string& user)
{
   MailIdentity id;
   std::string err;
   return mail_identity(user, id, err) ? id.name : user;
}

/* an Email/set create object -> an RFC 5322 message */
std::string
Jmap::buildRfc(const V& c, std::string& err)
{
   std::string h;
   V from = c["from"];
   if(from.type != V::Array || from.a.empty()) { V f = A(), x = O(); x.o["name"] = S(clean(cp437_to_utf8(ownName(st.user)))); x.o["email"] = S(mail_address_of(st.user)); f.a.push_back(x); from = f; }
   h += "From: " + encodeAddrs(from) + "\r\n";
   for(auto f : { std::make_pair("to", "To"), std::make_pair("cc", "Cc"), std::make_pair("bcc", "Bcc"), std::make_pair("replyTo", "Reply-To") })
      if(c[f.first].type == V::Array && !c[f.first].a.empty()) h += std::string(f.second) + ": " + encodeAddrs(c[f.first]) + "\r\n";
   h += "Subject: " + encode_words(c["subject"].s) + "\r\n";
   time_t sent = c.has("sentAt") ? parseUtc(c["sentAt"].s) : time(NULL);
   h += "Date: " + format_date(sent > 0 ? sent : time(NULL)) + "\r\n";
   std::string mid = c["messageId"].a.empty() ? std::to_string(long(time(NULL))) + "." + std::to_string(rand()) + "@" + g_mail().domain : c["messageId"].a[0].s;
   h += "Message-ID: <" + mid + ">\r\n";
   if(!c["inReplyTo"].a.empty()) { h += "In-Reply-To:"; for(const V& x : c["inReplyTo"].a) h += " <" + x.s + ">"; h += "\r\n"; }
   if(!c["references"].a.empty()) { h += "References:"; for(const V& x : c["references"].a) h += " <" + x.s + ">"; h += "\r\n"; }
   /* the text: textBody's part, else htmlBody's (as text), else the first bodyValue */
   std::string text;
   auto valueOf = [&](const V& parts) -> std::pair<bool, std::string> {
      for(const V& p : parts.a)
      {
         if(p.has("blobId")) { std::string d, t, n; if(st.blob(p["blobId"].s, d, t, n)) return { true, d }; }
         const V& bv = c["bodyValues"][p["partId"].s.c_str()];
         if(bv.type == V::Object) return { p["type"].s == "text/html", bv["value"].s };
      }
      return { false, "" };
   };
   if(c["textBody"].type == V::Array && !c["textBody"].a.empty()) { auto t = valueOf(c["textBody"]); text = t.first && c["textBody"].a[0]["type"].s == "text/html" ? mail_html_text(t.second) : t.second; }
   else if(c["htmlBody"].type == V::Array && !c["htmlBody"].a.empty()) text = mail_html_text(valueOf(c["htmlBody"]).second);
   else if(c["bodyStructure"].type == V::Object)
   {
      const V& bs = c["bodyStructure"];
      std::vector<const V*> leaves;
      std::function<void(const V&)> walk = [&](const V& n) { if(n["subParts"].type == V::Array) for(const V& s : n["subParts"].a) walk(s); else leaves.push_back(&n); };
      walk(bs);
      for(const V *p : leaves)
         if(p->has("partId") && !p->has("disposition") && (*p)["type"].s.compare(0, 5, "text/") == 0)
         {
            std::string v = c["bodyValues"][(*p)["partId"].s.c_str()]["value"].s;
            text = (*p)["type"].s == "text/html" ? mail_html_text(v) : v;
            break;
         }
   }
   else if(c["bodyValues"].type == V::Object && !c["bodyValues"].o.empty()) text = c["bodyValues"].o.begin()->second["value"].s;
   std::vector<std::string> lines;
   for(const std::string& l : crlfLines(text)) lines.push_back(l);
   std::vector<std::pair<std::string, std::string>> files;
   for(const V& at : c["attachments"].a)
   {
      std::string d, t, n;
      if(!st.blob(at["blobId"].s, d, t, n)) { err = "blobNotFound"; return ""; }
      std::string name = at["name"].type == V::String ? at["name"].s : n.empty() ? "attachment" : n;
      files.push_back({ name, d });
   }
   return mail_mime(h, lines, files);
}

V
Jmap::emailSet(const V& a)
{
   std::vector<Email> all = st.list();
   std::string old = st.state(all);
   if(a.has("ifInState") && a["ifInState"].s != old) return errorResp("stateMismatch");
   V r = O(), cr = O(), ncr = O(), up = O(), nup = O(), de = A(), nde = O();
   /* create: a draft (Drafts), or a message filed to the Inbox */
   for(auto& x : a["create"].o)
   {
      const V& c = x.second;
      std::string box;
      for(auto& m : c["mailboxIds"].o) if(m.second.truthy()) box = idOf(m.first);
      if(box != "drafts" && box != "inbox") { ncr.o[x.first] = errorResp("invalidProperties", "mailboxIds: only Drafts or Inbox"); continue; }
      std::string err;
      std::string raw = buildRfc(c, err);
      if(!err.empty()) { V e = errorResp(err); ncr.o[x.first] = e; continue; }
      std::string id;
      if(box == "drafts")
      {
         long n = st.saveDraft(raw);
         if(!n) { ncr.o[x.first] = errorResp("serverFail", "can't save the draft"); continue; }
         id = "D" + std::to_string(n);
      }
      else
      {
         if(!mail_deliver(crlfLines(raw), st.user, err)) { ncr.o[x.first] = errorResp("serverFail", err); continue; }
         std::vector<Email> now = st.list();
         for(const Email& e : now) if(e.box == "inbox") id = e.id;
      }
      created[x.first] = id;
      std::vector<Email> now = st.list();
      V o = O();
      o.o["id"] = S(id); o.o["blobId"] = S("B" + id);
      for(const Email& e : now) if(e.id == id) o.o["threadId"] = S(e.threadId);
      o.o["size"] = N(double(raw.size()));
      cr.o[x.first] = o;
   }
   /* update: keywords and mailboxIds */
   for(auto& x : a["update"].o)
   {
      std::string id = idOf(x.first);
      auto it = std::find_if(all.begin(), all.end(), [&](const Email& e) { return e.id == id; });
      if(it == all.end()) { nup.o[x.first] = errorResp("notFound"); continue; }
      Email e = *it;
      int fl = e.flags;
      bool toTrash = false, bad = false;
      std::string newBox = e.box;
      for(auto& p : x.second.o)
      {
         const std::string& k = p.first;
         if(k == "keywords")
         {
            fl = 0;
            for(auto& w : p.second.o)
            {
               std::string kw = lower(w.first);
               if(!w.second.truthy()) continue;
               if(kw == "$seen") fl |= F_SEEN; else if(kw == "$answered") fl |= F_ANSWERED; else if(kw == "$flagged") fl |= F_FLAGGED;
            }
         }
         else if(k.compare(0, 9, "keywords/") == 0)
         {
            std::string kw = lower(k.substr(9));
            int bit = kw == "$seen" ? F_SEEN : kw == "$answered" ? F_ANSWERED : kw == "$flagged" ? F_FLAGGED : 0;
            if(p.second.truthy()) fl |= bit; else fl &= ~bit;
         }
         else if(k == "mailboxIds")
         {
            std::string b;
            for(auto& m : p.second.o) if(m.second.truthy()) b = idOf(m.first);
            newBox = b;
         }
         else if(k.compare(0, 11, "mailboxIds/") == 0)
         {
            std::string b = idOf(k.substr(11));
            if(p.second.truthy()) newBox = b; else if(b == newBox) newBox = "";
         }
         else { nup.o[x.first] = errorResp("invalidProperties", k + " can't be changed"); bad = true; break; }
      }
      if(bad) continue;
      if(newBox == "trash") toTrash = true;
      else if(newBox != e.box)
      {
         /* a sent draft leaves Drafts: it's gone from here (the BBS keeps the sent copy) */
         if(e.box == "drafts" && newBox == "sent") toTrash = true;
         else { nup.o[x.first] = errorResp("invalidProperties", "mailboxIds"); continue; }
      }
      if(toTrash)
      {
         if(!destroyEmail(e.id)) { nup.o[x.first] = errorResp("serverFail"); continue; }
         up.o[x.first] = Null();
         continue;
      }
      if(e.box != "drafts" && e.box != "sent")
      {
         if((fl & F_SEEN) != (e.flags & F_SEEN)) st.setSeen(e.num, fl & F_SEEN);
         auto extra = st.loadExtra();
         int nx = fl & (F_ANSWERED | F_FLAGGED);
         if((extra.count(e.num) ? extra[e.num] : 0) != nx) { extra[e.num] = nx; st.saveExtra(extra); }
      }
      else if((fl & (F_ANSWERED | F_FLAGGED)) != (e.flags & (F_ANSWERED | F_FLAGGED)) && e.box == "sent")
      {
         auto extra = st.loadExtra();
         extra[e.num] = fl & (F_ANSWERED | F_FLAGGED);
         st.saveExtra(extra);
      }
      up.o[x.first] = Null();
   }
   for(const V& x : a["destroy"].a)
   {
      if(destroyEmail(idOf(x.s))) de.a.push_back(x);
      else nde.o[x.s] = errorResp("notFound");
   }
   r.o["accountId"] = S(acct()); r.o["oldState"] = S(old); r.o["newState"] = S(st.state(st.list()));
   r.o["created"] = cr.o.empty() ? Null() : cr;
   r.o["updated"] = up.o.empty() ? Null() : up;
   r.o["destroyed"] = de.a.empty() ? Null() : de;
   if(!ncr.o.empty()) r.o["notCreated"] = ncr;
   if(!nup.o.empty()) r.o["notUpdated"] = nup;
   if(!nde.o.empty()) r.o["notDestroyed"] = nde;
   return r;
}

V
Jmap::emailImport(const V& a)
{
   std::string old = st.state(st.list());
   if(a.has("ifInState") && a["ifInState"].s != old) return errorResp("stateMismatch");
   V r = O(), cr = O(), ncr = O();
   for(auto& x : a["emails"].o)
   {
      std::string d, t, n;
      if(!st.blob(x.second["blobId"].s, d, t, n)) { ncr.o[x.first] = errorResp("blobNotFound"); continue; }
      std::string box;
      for(auto& m : x.second["mailboxIds"].o) if(m.second.truthy()) box = idOf(m.first);
      std::string id, err;
      if(box == "drafts") { long k = st.saveDraft(d); if(k) id = "D" + std::to_string(k); }
      else if(box == "inbox")
      {
         if(mail_deliver(crlfLines(d), st.user, err)) for(const Email& e : st.list()) if(e.box == "inbox") id = e.id;
      }
      else { ncr.o[x.first] = errorResp("invalidProperties", "mailboxIds: only Drafts or Inbox"); continue; }
      if(id.empty()) { ncr.o[x.first] = errorResp("serverFail", err); continue; }
      created[x.first] = id;
      V o = O();
      o.o["id"] = S(id); o.o["blobId"] = S("B" + id); o.o["size"] = N(double(d.size()));
      for(const Email& e : st.list()) if(e.id == id) o.o["threadId"] = S(e.threadId);
      cr.o[x.first] = o;
   }
   r.o["accountId"] = S(acct()); r.o["oldState"] = S(old); r.o["newState"] = S(st.state(st.list()));
   r.o["created"] = cr.o.empty() ? Null() : cr;
   if(!ncr.o.empty()) r.o["notCreated"] = ncr;
   return r;
}

/* RFC 8621 7.5: send; mail for BBS users is delivered here, the rest goes
   into the send queue like mail from a mail program (SMTP submission) */
V
Jmap::submissionSet(const V& a, const std::string& callId)
{
   V r = O(), cr = O(), ncr = O();
   std::map<std::string, std::string> subToEmail;
   static std::atomic<long> serial(0);
   for(auto& x : a["create"].o)
   {
      const V& c = x.second;
      std::string eid = idOf(c["emailId"].s);
      if(c["identityId"].s != "I1") { ncr.o[x.first] = errorResp("invalidProperties", "identityId"); continue; }
      std::vector<Email> all = st.list();
      auto it = std::find_if(all.begin(), all.end(), [&](const Email& e) { return e.id == eid; });
      if(it == all.end()) { ncr.o[x.first] = errorResp("invalidProperties", "emailId"); continue; }
      std::shared_ptr<Info> in = st.info(*it);
      /* only as yourself (RFC 8621 7.5.1 forbiddenFrom) */
      const std::string me = mail_address_of(st.user);
      auto mine = [&](const std::string& a) { return a.find('@') != std::string::npos && mail_find_user(a) == st.user; };
      V fromList = addresses(in->art.get("From"));
      bool fromOk = !fromList.a.empty();
      for(const V& f : fromList.a) if(!mine(f["email"].s)) fromOk = false;
      if(!fromOk) { ncr.o[x.first] = errorResp("forbiddenFrom", "You can only send as " + me); continue; }
      std::vector<std::string> rcpts;
      if(c["envelope"].type == V::Object)
      {
         if(!mine(c["envelope"]["mailFrom"]["email"].s)) { ncr.o[x.first] = errorResp("forbiddenMailFrom"); continue; }
         for(const V& t : c["envelope"]["rcptTo"].a) rcpts.push_back(t["email"].s);
      }
      else
         for(const char *f : { "To", "Cc", "Bcc" })
            for(const V& t : addresses(in->art.get(f)).a) rcpts.push_back(t["email"].s);
      if(rcpts.empty()) { ncr.o[x.first] = errorResp("noRecipients"); continue; }
      /* the message as it goes out: without Bcc */
      std::vector<std::string> lines;
      bool inHead = true, skipping = false;
      for(const std::string& l : crlfLines(in->raw))
      {
         if(inHead && l.empty()) inHead = false;
         if(inHead && !l.empty() && (l[0] == ' ' || l[0] == '\t') && skipping) continue;
         if(inHead) skipping = lower(l.substr(0, 4)) == "bcc:";
         if(skipping) continue;
         lines.push_back(l);
      }
      mail_use_handles(lines, st.user);
      bool ok = true, queued = false;
      std::string err;
      MailIdentity id;
      if(!mail_sender(st.user, id, err))
      {
         bool outside = false;
         for(const std::string& to : rcpts) if(mail_find_user(to).empty()) outside = true;
         if(outside) { ncr.o[x.first] = errorResp("forbiddenToSend", err); continue; }
      }
      for(const std::string& to : rcpts)
      {
         std::string local = mail_find_user(to);
         bool good = !local.empty() ? mail_deliver(lines, local, err) : to.find('@') != std::string::npos ? (queued = true, mail_queue_outgoing(lines, st.user, to, err)) : (err = "bad address " + to, false);
         if(!good) { ok = false; mail_log("!JMAP %s: %s", to.c_str(), err.c_str()); }
      }
      if(!ok) { ncr.o[x.first] = errorResp("serverFail", err); continue; }
      if(queued) g_kickQueue = true;
      mail_log("JMAP: %s sent \"%s\" to %zu recipient(s)", st.user.c_str(), decode_words(in->art.get("Subject")).c_str(), rcpts.size());
      std::string sid = "S" + std::to_string(long(time(NULL))) + "_" + std::to_string(++serial);
      created[x.first] = sid;
      subToEmail[sid] = eid;
      V o = O();
      o.o["id"] = S(sid); o.o["undoStatus"] = S("final"); o.o["sendAt"] = S(utcDate(time(NULL)));
      cr.o[x.first] = o;
   }
   r.o["accountId"] = S(acct()); r.o["oldState"] = S("0"); r.o["newState"] = S("0");
   r.o["created"] = cr.o.empty() ? Null() : cr;
   if(!ncr.o.empty()) r.o["notCreated"] = ncr;
   /* onSuccessUpdateEmail / onSuccessDestroyEmail: an implicit Email/set */
   if(a["onSuccessUpdateEmail"].type == V::Object || a["onSuccessDestroyEmail"].type == V::Array)
   {
      V es = O(), upd = O(), des = A();
      es.o["accountId"] = S(acct());
      auto emailFor = [&](const std::string& ref) -> std::string {
         std::string sid = ref.size() > 1 && ref[0] == '#' ? (created.count(ref.substr(1)) ? created[ref.substr(1)] : "") : ref;
         return subToEmail.count(sid) ? subToEmail[sid] : "";
      };
      for(auto& u : a["onSuccessUpdateEmail"].o) { std::string e = emailFor(u.first); if(!e.empty()) upd.o[e] = u.second; }
      for(const V& d : a["onSuccessDestroyEmail"].a) { std::string e = emailFor(d.s); if(!e.empty()) des.a.push_back(S(e)); }
      if(!upd.o.empty()) es.o["update"] = upd;
      if(!des.a.empty()) es.o["destroy"] = des;
      if(!upd.o.empty() || !des.a.empty())
      {
         V res = emailSet(es);
         V rr = A(); rr.a.push_back(S("Email/set")); rr.a.push_back(res); rr.a.push_back(S(callId));
         responses.push_back(rr);
      }
   }
   return r;
}

/* ------------------------------------------------------------- HTTP */

struct HttpReq
{
   std::string method, path, query, body;
   std::map<std::string, std::string> h;          /* lower-case names */
   std::string q(const std::string& k) const
   {
      size_t i = 0;
      while(i <= query.size())
      {
         size_t e = query.find('&', i);
         std::string kv = query.substr(i, e == std::string::npos ? std::string::npos : e - i);
         size_t eq = kv.find('=');
         if(urlDecode(kv.substr(0, eq)) == k) return eq == std::string::npos ? "" : urlDecode(kv.substr(eq + 1));
         if(e == std::string::npos) break;
         i = e + 1;
      }
      return "";
   }
};

static bool
readReq(NetConn& c, HttpReq& r, int& err)
{
   std::string l;
   err = 0;
   if(!c.readLine(l)) return false;
   while(l.empty()) if(!c.readLine(l)) return false;
   size_t a = l.find(' '), b = l.rfind(' ');
   if(a == std::string::npos || b <= a) { err = 400; return true; }
   r.method = l.substr(0, a);
   std::string target = l.substr(a + 1, b - a - 1);
   size_t qm = target.find('?');
   r.path = urlDecode(target.substr(0, qm));
   r.query = qm == std::string::npos ? "" : target.substr(qm + 1);
   while(c.readLine(l) && !l.empty())
   {
      size_t col = l.find(':');
      if(col != std::string::npos) r.h[lower(trim(l.substr(0, col)))] = trim(l.substr(col + 1));
   }
   size_t max = size_t(g_mail().maxSizeKB) * 1024 + 1000000;
   if(lower(r.h["transfer-encoding"]).find("chunked") != std::string::npos)
   {
      for(;;)
      {
         if(!c.readLine(l)) return false;
         size_t n = strtoul(l.c_str(), nullptr, 16);
         if(n == 0) { while(c.readLine(l) && !l.empty()) {} break; }
         if(n > max || r.body.size() + n > max) { err = 413; return true; }
         std::string part;
         if(!c.readBytes(n, part)) return false;
         r.body += part;
         c.readLine(l);
      }
   }
   else if(r.h.count("content-length"))
   {
      size_t n = strtoul(r.h["content-length"].c_str(), nullptr, 10);
      if(n > max) { err = 413; return true; }
      if(n && !c.readBytes(n, r.body)) return false;
   }
   return true;
}

static const char *
reason(int code)
{
   switch(code)
   {
      case 200: return "OK"; case 201: return "Created"; case 204: return "No Content";
      case 400: return "Bad Request"; case 401: return "Unauthorized"; case 403: return "Forbidden";
      case 404: return "Not Found"; case 405: return "Method Not Allowed"; case 413: return "Payload Too Large";
      default: return "Error";
   }
}

static bool
respond(NetConn& c, int code, const std::string& type, const std::string& body, const std::string& extra = "")
{
   std::string h = "HTTP/1.1 " + std::to_string(code) + " " + reason(code) + "\r\n";
   h += "Server: PB-X pbxmail\r\n";
   h += "Access-Control-Allow-Origin: *\r\n";
   h += "Cache-Control: no-cache, no-store\r\n";
   if(!type.empty()) h += "Content-Type: " + type + "\r\n";
   h += "Content-Length: " + std::to_string(body.size()) + "\r\n" + extra + "\r\n";
   return c.writeAll(h + body);
}

static std::string
safeName(const std::string& n)
{
   std::string o;
   for(char c : n) o += (c == '"' || c == '\\' || (unsigned char)c < 0x20) ? '_' : c;
   return o;
}

/* RFC 8620 7.3 */
static void
eventSource(NetConn& c, Jmap& j, const HttpReq& r)
{
   int ping = atoi(r.q("ping").c_str());
   if(ping > 0 && ping < 30) ping = 30;
   bool closeAfter = r.q("closeafter") == "state";
   c.writeAll("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\n"
              "Access-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n");
   std::string acct = accountIdOf(j.st.lp), last;
   time_t lastPing = time(NULL);
   bool first = true;
   while(!g_mailStop)
   {
      std::string now = j.st.state(j.st.list());
      if(now != last)
      {
         V ch = O(), ac = O(), sc = O();
         sc.o["Email"] = S(now); sc.o["Mailbox"] = S(now); sc.o["Thread"] = S(now);
         ac.o[acct] = sc;
         ch.o["@type"] = S("StateChange"); ch.o["changed"] = ac;
         if(!c.writeAll("event: state\r\ndata: " + dumps(ch) + "\r\n\r\n")) return;
         if(!first && closeAfter) return;
         last = now;
         first = false;
      }
      if(ping > 0 && time(NULL) - lastPing >= ping)
      {
         if(!c.writeAll("event: ping\r\ndata: {\"interval\":" + std::to_string(ping) + "}\r\n\r\n")) return;
         lastPing = time(NULL);
      }
      std::this_thread::sleep_for(std::chrono::seconds(2));
   }
}

}  // namespace

void
jmap_session(long long sock, std::string peer, bool tls)
{
   NetConn c;
   c.attach(sock, 120);
   c.setPeer(peer);
   if(tls && !c.startServerTls(g_mail().certFile, g_mail().keyFile)) { mail_log("JMAP %s: %s", peer.c_str(), c.error().c_str()); return; }
   for(int n = 0; n < 1000 && !g_mailStop; n++)
   {
      HttpReq r;
      int err;
      if(!readReq(c, r, err)) return;
      if(err) { respond(c, err, "text/plain", reason(err)); return; }
      if(r.method == "OPTIONS")
      {
         respond(c, 204, "", "", "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\nAccess-Control-Allow-Headers: Authorization, Content-Type, Accept\r\nAccess-Control-Max-Age: 86400\r\n");
         continue;
      }
      /* log in: HTTP Basic */
      std::string auth = r.h["authorization"], user;
      if(lower(auth.substr(0, 6)) == "basic ")
      {
         if(!c.isTls() && g_mail().authNeedsTls) { respond(c, 403, "text/plain", "Log in over HTTPS"); return; }
         std::string d = mail_unb64(trim(auth.substr(6)));
         size_t col = d.find(':');
         std::string u = col == std::string::npos ? "" : mail_find_user(d.substr(0, col));
         if(!u.empty() && mail_check_password(u, d.substr(col + 1))) user = u;
         else
         {
            mail_log("failed JMAP login as %s from %s", d.substr(0, col).c_str(), peer.c_str());
            std::this_thread::sleep_for(std::chrono::seconds(2));
         }
      }
      if(user.empty())
      {
         respond(c, 401, "text/plain", "Log in with your BBS name and password", "WWW-Authenticate: Basic realm=\"" + g_mail().domain + "\", charset=\"UTF-8\"\r\n");
         continue;
      }
      std::string base = g_mail().jmapUrl;
      if(base.empty()) base = std::string(c.isTls() ? "https://" : "http://") + (r.h.count("host") ? r.h["host"] : g_mail().domain);
      while(!base.empty() && base.back() == '/') base.pop_back();
      Jmap j(user, base);
      std::string acct = accountIdOf(j.st.lp);
      const std::string& p = r.path;
      if(p == "/.well-known/jmap" || p == "/jmap/session" || p == "/jmap/session/" || p == "/jmap" || p == "/jmap/")
      {
         if(r.method != "GET") { respond(c, 405, "text/plain", "GET"); continue; }
         respond(c, 200, "application/json", dumps(j.session()));
      }
      else if(p == "/jmap/api" || p == "/jmap/api/")
      {
         if(r.method != "POST") { respond(c, 405, "text/plain", "POST"); continue; }
         int code;
         std::string out = j.request(r.body, code);
         respond(c, code, code == 200 ? "application/json" : "application/problem+json", out);
      }
      else if(p.compare(0, 13, "/jmap/upload/") == 0)
      {
         std::string a = p.substr(13);
         if(!a.empty() && a.back() == '/') a.pop_back();
         if(r.method != "POST") { respond(c, 405, "text/plain", "POST"); continue; }
         if(a != acct) { respond(c, 404, "text/plain", "No such account"); continue; }
         if(r.body.size() > size_t(g_mail().maxSizeKB) * 1024) { respond(c, 413, "text/plain", "Too big"); continue; }
         std::string id = j.st.upload(r.body);
         if(id.empty()) { respond(c, 500, "text/plain", "Can't store it"); continue; }
         V o = O();
         o.o["accountId"] = S(acct); o.o["blobId"] = S(id);
         o.o["type"] = S(r.h.count("content-type") ? r.h["content-type"] : "application/octet-stream");
         o.o["size"] = N(double(r.body.size()));
         respond(c, 201, "application/json", dumps(o));
      }
      else if(p.compare(0, 15, "/jmap/download/") == 0)
      {
         std::string rest = p.substr(15);
         size_t s1 = rest.find('/'), s2 = s1 == std::string::npos ? s1 : rest.find('/', s1 + 1);
         if(s2 == std::string::npos || rest.substr(0, s1) != acct) { respond(c, 404, "text/plain", "Not found"); continue; }
         std::string blob = rest.substr(s1 + 1, s2 - s1 - 1), name = rest.substr(s2 + 1), data, type, n2;
         if(!j.st.blob(blob, data, type, n2)) { respond(c, 404, "text/plain", "Not found"); continue; }
         std::string accept = r.q("accept");
         respond(c, 200, accept.empty() ? type : accept, data,
                 "Content-Disposition: attachment; filename=\"" + safeName(name) + "\"\r\nCache-Control: private, immutable, max-age=31536000\r\n");
      }
      else if(p.compare(0, 17, "/jmap/eventsource") == 0)
      {
         c.setTimeout(30);
         eventSource(c, j, r);
         return;
      }
      else respond(c, 404, "text/plain", "Not found");
      if(lower(r.h["connection"]) == "close") return;
   }
}
