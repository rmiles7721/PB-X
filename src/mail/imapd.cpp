/*
 * imapd.cpp - pbxmail's IMAP server (RFC 9051 / RFC 3501 IMAP4rev1;
 * STARTTLS, implicit TLS on 993, IDLE RFC 2177, UIDPLUS-free, LITERAL+ RFC 7888,
 * ID RFC 2971, NAMESPACE RFC 2342, UNSELECT RFC 3691, MOVE RFC 6851)
 *
 * Folders:
 *   INBOX  the user's messages in the email area
 *   Sent   the messages the user wrote there (read only; APPENDs to it are
 *          accepted and dropped - the BBS already has the message)
 *   Trash  always empty (a COPY/MOVE to it just deletes from INBOX)
 * UIDs are the message numbers (JAM numbers are never reused).  \Seen is
 * ProBoard's "received" flag; \Answered and \Flagged are kept in
 * MAIL\IMAP\<user>.FLG; \Deleted until EXPUNGE.
 */
#include "mailcore.hpp"
#include "article.hpp"
#include "netconn.hpp"
#include "proboard.hpp"
#include "msgbase.hpp"
#include "pbx_platform.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <set>
#include <thread>

extern std::atomic<bool> g_mailStop;
std::string mail_authenticate_imap(NetConn& c, const std::string& mech, const std::string& initial);   /* servers.cpp */
bool        mail_tls_ready();

enum { F_SEEN = 1, F_ANSWERED = 2, F_FLAGGED = 4, F_DELETED = 8 };

/* ---------------------------------------------------------- the tokenizer */

struct Tok
{
   enum { ATOM, STR, LIST, END } type = END;
   std::string s;
   std::vector<Tok> list;
};

class Parser
{
public:
   Parser(NetConn& c, const std::string& l) : c(c), line(l) {}
   bool next(Tok& t)
   {
      skip();
      t = Tok();
      if(pos >= line.size()) { t.type = Tok::END; return true; }
      char ch = line[pos];
      if(ch == '(')
      {
         pos++;
         t.type = Tok::LIST;
         for(;;)
         {
            skip();
            if(pos >= line.size()) return false;
            if(line[pos] == ')') { pos++; return true; }
            Tok x;
            if(!next(x)) return false;
            t.list.push_back(x);
         }
      }
      if(ch == '"')
      {
         pos++;
         t.type = Tok::STR;
         while(pos < line.size() && line[pos] != '"')
         {
            if(line[pos] == '\\' && pos + 1 < line.size()) pos++;
            t.s += line[pos++];
         }
         pos++;
         return true;
      }
      if(ch == '{')
      {
         size_t e = line.find('}', pos);
         if(e == std::string::npos || e + 1 != line.size()) return false;
         std::string n = line.substr(pos + 1, e - pos - 1);
         bool plus = !n.empty() && n.back() == '+';
         long len = atol(n.c_str());
         if(len < 0 || len > 50L * 1024 * 1024) return false;
         if(!plus) c.writeLine("+ Ready for literal data");
         std::string data;
         if(!c.readBytes(size_t(len), data)) return false;
         std::string rest;
         if(!c.readLine(rest)) return false;
         line = line.substr(0, pos) + rest;      /* the line continues after the literal */
         t.type = Tok::STR;
         t.s = data;
         return true;
      }
      /* an atom; "BODY[HEADER.FIELDS (A B)]<0.100>" is one, brackets included */
      t.type = Tok::ATOM;
      int depth = 0;
      while(pos < line.size())
      {
         char x = line[pos];
         if(x == '[') depth++;
         if(x == ']') depth--;
         if(depth <= 0 && (x == ' ' || x == '(' || x == ')')) break;
         t.s += x;
         pos++;
      }
      return !t.s.empty();
   }
   std::string rest() { skip(); return line.substr(pos); }
private:
   NetConn& c;
   std::string line;
   size_t pos = 0;
   void skip() { while(pos < line.size() && line[pos] == ' ') pos++; }
};

static std::string
up(std::string s)
{
   for(char& ch : s) ch = char(toupper((unsigned char)ch));
   return s;
}

static std::string
quote(const std::string& s)
{
   bool lit = false;
   for(unsigned char ch : s) if(ch == '\r' || ch == '\n' || ch > 126) lit = true;
   if(lit) return "{" + std::to_string(s.size()) + "}\r\n" + s;
   std::string o = "\"";
   for(char ch : s) { if(ch == '"' || ch == '\\') o += '\\'; o += ch; }
   return o + "\"";
}

static std::string
nstring(const std::string& s)
{
   return s.empty() ? "NIL" : quote(s);
}

/* ---------------------------------------------------------- MIME tree */

struct Part
{
   std::string head, body;          /* raw, CRLF lines */
   std::string type = "text", sub = "plain";
   std::vector<std::pair<std::string, std::string>> params;
   std::string id, desc, cte = "7bit", disp, dispFile;
   std::vector<Part> kids;
   size_t lines = 0;
};

static std::string
header(const std::string& head, const char *name)
{
   std::string n = up(name) + ":";
   size_t i = 0;
   while(i < head.size())
   {
      size_t e = head.find("\r\n", i);
      if(e == std::string::npos) e = head.size();
      std::string l = head.substr(i, e - i);
      if(up(l.substr(0, n.size())) == n)
      {
         std::string v = l.substr(n.size());
         size_t j = e + 2;
         while(j < head.size() && (head[j] == ' ' || head[j] == '\t'))
         {
            size_t k = head.find("\r\n", j);
            if(k == std::string::npos) k = head.size();
            v += " " + trim(head.substr(j, k - j));
            j = k + 2;
         }
         return trim(v);
      }
      i = e + 2;
   }
   return "";
}

static void
parseParams(const std::string& v, std::string& main, std::vector<std::pair<std::string, std::string>>& p)
{
   size_t sc = v.find(';');
   main = trim(v.substr(0, sc));
   while(sc != std::string::npos)
   {
      size_t eq = v.find('=', sc);
      if(eq == std::string::npos) break;
      std::string k = trim(v.substr(sc + 1, eq - sc - 1));
      std::string val;
      size_t i = eq + 1;
      while(i < v.size() && v[i] == ' ') i++;
      if(i < v.size() && v[i] == '"')
      {
         size_t e = v.find('"', i + 1);
         val = v.substr(i + 1, e == std::string::npos ? std::string::npos : e - i - 1);
         sc = e == std::string::npos ? std::string::npos : v.find(';', e);
      }
      else
      {
         size_t e = v.find(';', i);
         val = trim(v.substr(i, e == std::string::npos ? std::string::npos : e - i));
         sc = e;
      }
      if(!k.empty()) p.push_back({ k, val });
   }
}

static void
parsePart(const std::string& raw, Part& p, bool defaultMessage = false)
{
   size_t hb = raw.find("\r\n\r\n");
   if(raw.compare(0, 2, "\r\n") == 0) { p.head = ""; p.body = raw.substr(2); }
   else if(hb == std::string::npos) { p.head = raw; p.body = ""; }
   else { p.head = raw.substr(0, hb + 2); p.body = raw.substr(hb + 4); }
   (void)defaultMessage;
   std::string ct = header(p.head, "Content-Type"), main;
   if(!ct.empty())
   {
      parseParams(ct, main, p.params);
      size_t sl = main.find('/');
      if(sl != std::string::npos) { p.type = lower(main.substr(0, sl)); p.sub = lower(main.substr(sl + 1)); }
   }
   if(p.params.empty() && p.type == "text") p.params.push_back({ "charset", "us-ascii" });
   std::string cte = header(p.head, "Content-Transfer-Encoding");
   if(!cte.empty()) p.cte = lower(cte);
   p.id = header(p.head, "Content-ID");
   p.desc = header(p.head, "Content-Description");
   std::string cd = header(p.head, "Content-Disposition");
   if(!cd.empty())
   {
      std::vector<std::pair<std::string, std::string>> dp;
      parseParams(cd, p.disp, dp);
      for(auto& x : dp) if(lower(x.first) == "filename") p.dispFile = x.second;
   }
   for(char ch : p.body) if(ch == '\n') p.lines++;
   if(p.type == "multipart")
   {
      std::string b;
      for(auto& x : p.params) if(lower(x.first) == "boundary") b = x.second;
      if(b.empty()) return;
      std::string d = "--" + b;
      size_t i = p.body.find(d);
      while(i != std::string::npos)
      {
         size_t s = p.body.find("\r\n", i);
         if(s == std::string::npos || p.body.compare(i + d.size(), 2, "--") == 0) break;
         s += 2;
         size_t e = p.body.find("\r\n" + d, s);
         if(e == std::string::npos) break;
         Part k;
         parsePart(p.body.substr(s, e - s), k);
         p.kids.push_back(k);
         i = e + 2;
      }
   }
}

static std::string
paramList(const std::vector<std::pair<std::string, std::string>>& p)
{
   if(p.empty()) return "NIL";
   std::string o = "(";
   for(size_t i = 0; i < p.size(); i++) o += (i ? " " : "") + quote(up(p[i].first)) + " " + quote(p[i].second);
   return o + ")";
}

static std::string
bodystructure(const Part& p, bool ext)
{
   if(p.type == "multipart" && !p.kids.empty())
   {
      std::string o = "(";
      for(const Part& k : p.kids) o += bodystructure(k, ext);
      o += " " + quote(up(p.sub));
      if(ext) o += " " + paramList(p.params) + " NIL NIL NIL";
      return o + ")";
   }
   std::string o = "(" + quote(up(p.type)) + " " + quote(up(p.sub)) + " " + paramList(p.params) + " " +
                   nstring(p.id) + " " + nstring(p.desc) + " " + quote(up(p.cte)) + " " + std::to_string(p.body.size());
   if(p.type == "text") o += " " + std::to_string(p.lines);
   if(ext)
   {
      o += " NIL ";
      if(!p.disp.empty()) o += "(" + quote(up(p.disp)) + " " + (p.dispFile.empty() ? "NIL" : "(\"FILENAME\" " + quote(p.dispFile) + ")") + ")";
      else o += "NIL";
      o += " NIL NIL";
   }
   return o + ")";
}

static std::string
addrList(const std::string& v)
{
   if(v.empty()) return "NIL";
   std::string o = "(";
   std::string cur;
   int q = 0, a = 0;
   std::vector<std::string> items;
   for(char ch : v)
   {
      if(ch == '"') q ^= 1;
      if(ch == '<') a = 1;
      if(ch == '>') a = 0;
      if(ch == ',' && !q && !a) { items.push_back(cur); cur.clear(); } else cur += ch;
   }
   if(!trim(cur).empty()) items.push_back(cur);
   for(const std::string& it : items)
   {
      std::string name, addr;
      mail_name_addr(it, name, addr);
      if(name == addr) name.clear();
      size_t at = addr.find('@');
      o += "(" + nstring(name) + " NIL " + nstring(addr.substr(0, at)) + " " + nstring(at == std::string::npos ? "" : addr.substr(at + 1)) + ")";
   }
   return o + ")";
}

static std::string
envelope(const std::string& head)
{
   std::string from = header(head, "From");
   std::string sender = header(head, "Sender"), reply = header(head, "Reply-To");
   return "(" + nstring(header(head, "Date")) + " " + nstring(header(head, "Subject")) + " " + addrList(from) + " " +
          addrList(sender.empty() ? from : sender) + " " + addrList(reply.empty() ? from : reply) + " " +
          addrList(header(head, "To")) + " " + addrList(header(head, "Cc")) + " " + addrList(header(head, "Bcc")) + " " +
          nstring(header(head, "In-Reply-To")) + " " + nstring(header(head, "Message-ID")) + ")";
}

/* BODY[section] contents */
static bool
section(const Part& root, const std::string& sec, std::string& out)
{
   const Part *p = &root;
   std::string s = sec;
   bool top = true;
   while(!s.empty() && isdigit((unsigned char)s[0]))
   {
      size_t dot = s.find('.');
      int n = atoi(s.c_str());
      if(p->type == "multipart") { if(n < 1 || size_t(n) > p->kids.size()) return false; p = &p->kids[n - 1]; }
      else if(n != 1) return false;
      top = false;
      s = dot == std::string::npos ? "" : s.substr(dot + 1);
   }
   std::string u = up(s);
   if(u.empty()) { out = top ? p->head + "\r\n" + p->body : p->body; return true; }
   if(u == "TEXT") { out = p->body; return true; }
   if(u == "HEADER" || u == "MIME") { out = p->head + "\r\n"; return true; }
   if(u.compare(0, 13, "HEADER.FIELDS") == 0)
   {
      bool notf = u.compare(0, 17, "HEADER.FIELDS.NOT") == 0;
      size_t l = u.find('('), r = u.find(')');
      std::set<std::string> want;
      if(l != std::string::npos && r != std::string::npos)
      {
         std::string names = u.substr(l + 1, r - l - 1);
         size_t i = 0;
         while(i < names.size()) { size_t e = names.find(' ', i); std::string w = names.substr(i, e - i); if(!w.empty()) want.insert(w); if(e == std::string::npos) break; i = e + 1; }
      }
      out.clear();
      size_t i = 0;
      const std::string& h = p->head;
      while(i < h.size())
      {
         size_t e = h.find("\r\n", i);
         if(e == std::string::npos) e = h.size();
         size_t j = e + 2;
         while(j < h.size() && (h[j] == ' ' || h[j] == '\t')) { size_t k = h.find("\r\n", j); if(k == std::string::npos) k = h.size(); j = k + 2; }
         std::string field = h.substr(i, std::min(j, h.size()) - i);
         std::string name = up(field.substr(0, field.find(':')));
         if(want.count(name) != notf) out += field;
         i = j;
      }
      out += "\r\n";
      return true;
   }
   return false;
}

/* ---------------------------------------------------------- the session */

struct Msg { long uid; int flags; bool recent; };

class ImapSession
{
public:
   ImapSession(long long sock, const std::string& peer, bool tls) : peer(peer)
   {
      c.attach(sock, 1800);
      c.setPeer(peer);
      implicitTls = tls;
   }
   void run();
private:
   NetConn c;
   std::string peer, user, folder;
   bool implicitTls, readOnly = false, selected = false;
   std::vector<Msg> box;                             /* sequence number = index + 1 */
   std::map<long, std::string> cache;                /* uid -> message */
   std::map<long, int> extra;                        /* uid -> \Answered | \Flagged (file) */
   std::set<long> deleted;

   bool send(const std::string& s) { return c.writeAll(s + "\r\n"); }
   std::string flagFile() { return g_mail().workDir + "/IMAP/" + mail_local_part(user) + ".FLG"; }
   void loadExtra()
   {
      extra.clear();
      if(FILE *f = fopen(flagFile().c_str(), "rt")) { long u; int fl; while(fscanf(f, "%ld %d", &u, &fl) == 2) extra[u] = fl; fclose(f); }
   }
   void saveExtra()
   {
      pbx_mkdir((g_mail().workDir + "/IMAP").c_str());
      if(FILE *f = fopen(flagFile().c_str(), "wt")) { for(auto& x : extra) if(x.second) fprintf(f, "%ld %d\n", x.first, x.second); fclose(f); }
   }
   std::vector<Msg> scan(const std::string& f)
   {
      std::vector<Msg> v;
      std::string uf = up(f);
      if(uf == "TRASH") return v;
      std::lock_guard<std::mutex> g(g_pbLock);
      MsgArea ma;
      if(!ma.read(g_mail().mailArea) || !ma.msgBase) return v;
      long hi = ma.highMsg();
      for(long n = ma.lowMsg(); n > 0 && n <= hi; n++)
      {
         Message msg;
         if(!msg.read(n, g_mail().mailArea) || (msg.attr & MSGATTR_DELETED)) continue;
         bool mine = uf == "INBOX" ? !strcasecmp_pbx(trim(msg.to).c_str(), user.c_str())
                                    : !strcasecmp_pbx(trim(msg.from).c_str(), user.c_str()) && (msg.attr & MSGATTR_LOCAL);
         if(!mine) continue;
         int fl = (msg.attr & MSGATTR_RECEIVED) || uf == "SENT" ? F_SEEN : 0;
         v.push_back({ n, fl, false });
      }
      ma.msgBase->close();
      return v;
   }
   int flagsOf(const Msg& m) { return m.flags | (extra.count(m.uid) ? extra[m.uid] : 0) | (deleted.count(m.uid) ? F_DELETED : 0); }
   std::string flagStr(const Msg& m)
   {
      int f = flagsOf(m);
      std::string o;
      auto add = [&](const char *x) { o += (o.empty() ? "" : " "); o += x; };
      if(f & F_SEEN) add("\\Seen");
      if(f & F_ANSWERED) add("\\Answered");
      if(f & F_FLAGGED) add("\\Flagged");
      if(f & F_DELETED) add("\\Deleted");
      if(m.recent) add("\\Recent");
      return "(" + o + ")";
   }
   const std::string& messageOf(long uid)
   {
      auto it = cache.find(uid);
      if(it != cache.end()) return it->second;
      BbsMail m;
      std::string r;
      if(mail_read(uid, m)) r = mail_to_rfc(m, up(folder) == "SENT" ? m.kludge("TO-ADDR").empty() ? mail_address_of(m.to) : m.kludge("TO-ADDR") : mail_address_of(user));
      if(cache.size() > 200) cache.clear();
      return cache[uid] = r;
   }
   void setSeen(long uid, bool on)
   {
      std::lock_guard<std::mutex> g(g_pbLock);
      Message msg;
      if(!msg.read(uid, g_mail().mailArea)) return;
      if(on && !(msg.attr & MSGATTR_RECEIVED)) msg.setFlag(MSGATTR_RECEIVED);
      if(!on && (msg.attr & MSGATTR_RECEIVED)) msg.clearFlag(MSGATTR_RECEIVED);
      msg.msgBase()->close();
   }
   bool seqSet(const std::string& s, bool uidMode, std::vector<size_t>& idx)
   {
      idx.clear();
      if(box.empty()) return true;
      long maxv = uidMode ? box.back().uid : long(box.size());
      size_t i = 0;
      while(i <= s.size())
      {
         size_t e = s.find(',', i);
         std::string r = s.substr(i, e == std::string::npos ? std::string::npos : e - i);
         size_t c2 = r.find(':');
         auto val = [&](const std::string& x) { return x == "*" ? maxv : atol(x.c_str()); };
         long a = val(r.substr(0, c2)), b = c2 == std::string::npos ? a : val(r.substr(c2 + 1));
         if(a > b) std::swap(a, b);
         for(size_t k = 0; k < box.size(); k++)
         {
            long v = uidMode ? box[k].uid : long(k + 1);
            if(v >= a && v <= b && std::find(idx.begin(), idx.end(), k) == idx.end()) idx.push_back(k);
         }
         if(e == std::string::npos) break;
         i = e + 1;
      }
      std::sort(idx.begin(), idx.end());
      return true;
   }
   bool searchKey(const std::vector<Tok>& t, size_t& i, size_t k);
   void fetch(const std::string& tag, const std::string& set, const Tok& items, bool uidMode);
   void store(const std::string& tag, const std::string& set, const std::string& what, const Tok& fl, bool uidMode);
   void expunge(bool quiet, const std::vector<size_t> *only = nullptr);
   void idle(const std::string& tag);
   bool select(const std::string& f, bool ro);
};

bool
ImapSession::select(const std::string& f0, bool ro)
{
   std::string f = up(f0) == "INBOX" ? "INBOX" : f0;
   std::string uf = up(f);
   if(uf != "INBOX" && uf != "SENT" && uf != "TRASH") return false;
   folder = uf == "INBOX" ? "INBOX" : uf == "SENT" ? "Sent" : "Trash";
   readOnly = ro || uf != "INBOX";
   deleted.clear();
   cache.clear();
   loadExtra();
   box = scan(folder);
   long next = box.empty() ? 1 : box.back().uid + 1;
   int unseen = 0;
   for(size_t i = 0; i < box.size(); i++) if(!(flagsOf(box[i]) & F_SEEN)) { unseen = int(i + 1); break; }
   send("* " + std::to_string(box.size()) + " EXISTS");
   send("* 0 RECENT");
   send("* FLAGS (\\Answered \\Flagged \\Deleted \\Seen)");
   send(std::string("* OK [PERMANENTFLAGS (") + (readOnly ? "" : "\\Answered \\Flagged \\Deleted \\Seen") + ")] Limited");
   if(unseen) send("* OK [UNSEEN " + std::to_string(unseen) + "] First unseen");
   send("* OK [UIDVALIDITY " + std::to_string(1000 + g_mail().mailArea) + "] UIDs valid");
   send("* OK [UIDNEXT " + std::to_string(next) + "] Predicted next UID");
   selected = true;
   return true;
}

/* one search key at t[i]; advances i */
bool
ImapSession::searchKey(const std::vector<Tok>& t, size_t& i, size_t k)
{
   if(i >= t.size()) return true;
   const Tok& x = t[i++];
   const Msg& m = box[k];
   int f = flagsOf(m);
   if(x.type == Tok::LIST)
   {
      size_t j = 0;
      bool all = true;
      while(j < x.list.size()) if(!searchKey(x.list, j, k)) all = false;
      return all;
   }
   std::string u = up(x.s);
   auto arg = [&]() { return i < t.size() ? t[i++].s : std::string(); };
   auto msgDate = [&]()
   {
      BbsMail bm;
      mail_read(m.uid, bm);
      struct tm tm = *localtime(&bm.when);
      return (tm.tm_year + 1900) * 10000 + (tm.tm_mon + 1) * 100 + tm.tm_mday;
   };
   auto dateArg = [&]()
   {
      std::string d = arg();
      static const char *M[] = { "JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC" };
      int dd = 0, yy = 0, mm = 0;
      char mon[8] = "";
      sscanf(d.c_str(), "%d-%3s-%d", &dd, mon, &yy);
      for(int q = 0; q < 12; q++) if(up(mon) == M[q]) mm = q + 1;
      return yy * 10000 + mm * 100 + dd;
   };
   auto contains = [&](const std::string& hay, const std::string& needle) { return lower(hay).find(lower(needle)) != std::string::npos; };
   const std::string& raw = (u == "FROM" || u == "TO" || u == "CC" || u == "SUBJECT" || u == "BODY" || u == "TEXT" || u == "HEADER" ||
                             u == "LARGER" || u == "SMALLER") ? messageOf(m.uid) : cache[0];
   std::string head = raw.substr(0, raw.find("\r\n\r\n") + 2);
   if(u == "ALL") return true;
   if(u == "SEEN") return f & F_SEEN;
   if(u == "UNSEEN") return !(f & F_SEEN);
   if(u == "DELETED") return f & F_DELETED;
   if(u == "UNDELETED") return !(f & F_DELETED);
   if(u == "ANSWERED") return f & F_ANSWERED;
   if(u == "UNANSWERED") return !(f & F_ANSWERED);
   if(u == "FLAGGED") return f & F_FLAGGED;
   if(u == "UNFLAGGED") return !(f & F_FLAGGED);
   if(u == "RECENT" || u == "NEW") return false;
   if(u == "OLD") return true;
   if(u == "DRAFT") return false;
   if(u == "UNDRAFT") return true;
   if(u == "FROM" || u == "TO" || u == "CC" || u == "SUBJECT") return contains(header(head, u.c_str()), arg());
   if(u == "BODY") return contains(raw.substr(head.size()), arg());
   if(u == "TEXT") return contains(raw, arg());
   if(u == "HEADER") { std::string n = arg(), v = arg(); return contains(header(head, n.c_str()), v); }
   if(u == "LARGER") return raw.size() > size_t(atol(arg().c_str()));
   if(u == "SMALLER") return raw.size() < size_t(atol(arg().c_str()));
   if(u == "SINCE" || u == "SENTSINCE") return msgDate() >= dateArg();
   if(u == "BEFORE" || u == "SENTBEFORE") return msgDate() < dateArg();
   if(u == "ON" || u == "SENTON") return msgDate() == dateArg();
   if(u == "NOT") return !searchKey(t, i, k);
   if(u == "OR") { bool a = searchKey(t, i, k); bool b = searchKey(t, i, k); return a || b; }
   if(u == "UID") { std::vector<size_t> idx; seqSet(arg(), true, idx); return std::find(idx.begin(), idx.end(), k) != idx.end(); }
   if(u == "KEYWORD") { arg(); return false; }
   if(u == "UNKEYWORD") { arg(); return true; }
   if(!u.empty() && (isdigit((unsigned char)u[0]) || u[0] == '*'))
   { std::vector<size_t> idx; seqSet(u, false, idx); return std::find(idx.begin(), idx.end(), k) != idx.end(); }
   return true;
}

void
ImapSession::fetch(const std::string& tag, const std::string& set, const Tok& items0, bool uidMode)
{
   std::vector<size_t> idx;
   seqSet(set, uidMode, idx);
   /* macros */
   std::vector<std::string> items;
   if(items0.type == Tok::LIST) for(auto& x : items0.list) items.push_back(x.s);
   else
   {
      std::string u = up(items0.s);
      if(u == "ALL") items = { "FLAGS", "INTERNALDATE", "RFC822.SIZE", "ENVELOPE" };
      else if(u == "FAST") items = { "FLAGS", "INTERNALDATE", "RFC822.SIZE" };
      else if(u == "FULL") items = { "FLAGS", "INTERNALDATE", "RFC822.SIZE", "ENVELOPE", "BODY" };
      else items = { items0.s };
   }
   if(uidMode && std::find_if(items.begin(), items.end(), [](const std::string& s) { return up(s) == "UID"; }) == items.end())
      items.insert(items.begin(), "UID");
   for(size_t k : idx)
   {
      Msg& m = box[k];
      std::string out = "* " + std::to_string(k + 1) + " FETCH (";
      bool first = true, markSeen = false;
      auto add = [&](const std::string& s) { out += (first ? "" : " ") + s; first = false; };
      for(const std::string& it : items)
      {
         std::string u = up(it);
         if(u == "UID") add("UID " + std::to_string(m.uid));
         else if(u == "FLAGS") add("FLAGS " + flagStr(m));
         else if(u == "RFC822.SIZE") add("RFC822.SIZE " + std::to_string(messageOf(m.uid).size()));
         else if(u == "INTERNALDATE")
         {
            BbsMail bm;
            mail_read(m.uid, bm);
            char b[64];
            struct tm tm = *localtime(&bm.when);
            strftime(b, sizeof b, "%d-%b-%Y %H:%M:%S", &tm);
            std::string tz = format_date(bm.when);
            add("INTERNALDATE \"" + std::string(b) + " " + tz.substr(tz.size() - 5) + "\"");
         }
         else if(u == "ENVELOPE")
         {
            const std::string& r = messageOf(m.uid);
            add("ENVELOPE " + envelope(r.substr(0, r.find("\r\n\r\n") + 2)));
         }
         else if(u == "BODYSTRUCTURE" || u == "BODY")
         {
            Part p;
            parsePart(messageOf(m.uid), p, true);
            add(u + " " + bodystructure(p, u == "BODYSTRUCTURE"));
         }
         else if(u == "RFC822" || u == "RFC822.HEADER" || u == "RFC822.TEXT")
         {
            const std::string& r = messageOf(m.uid);
            size_t hb = r.find("\r\n\r\n");
            std::string d = u == "RFC822" ? r : u == "RFC822.HEADER" ? r.substr(0, hb + 4) : r.substr(hb + 4);
            add(u + " {" + std::to_string(d.size()) + "}\r\n" + d);
            if(u != "RFC822.HEADER") markSeen = true;
         }
         else if(u.compare(0, 5, "BODY[") == 0 || u.compare(0, 10, "BODY.PEEK[") == 0)
         {
            bool peek = u.compare(0, 10, "BODY.PEEK[") == 0;
            size_t lb = it.find('['), rb = it.rfind(']');
            std::string sec = it.substr(lb + 1, rb - lb - 1);
            std::string partial = it.substr(rb + 1);
            Part p;
            parsePart(messageOf(m.uid), p, true);
            std::string d;
            if(!section(p, sec, d)) d.clear();
            std::string name = "BODY[" + sec + "]";
            if(!partial.empty() && partial[0] == '<')
            {
               long off = atol(partial.c_str() + 1);
               size_t dot = partial.find('.');
               long len = dot == std::string::npos ? long(d.size()) : atol(partial.c_str() + dot + 1);
               d = off < long(d.size()) ? d.substr(size_t(off), size_t(len)) : "";
               name += "<" + std::to_string(off) + ">";
            }
            add(name + " {" + std::to_string(d.size()) + "}\r\n" + d);
            if(!peek) markSeen = true;
         }
      }
      if(markSeen && !readOnly && !(flagsOf(m) & F_SEEN))
      {
         setSeen(m.uid, true);
         m.flags |= F_SEEN;
         if(std::find_if(items.begin(), items.end(), [](const std::string& s) { return up(s) == "FLAGS"; }) == items.end())
            add("FLAGS " + flagStr(m));
      }
      send(out + ")");
   }
   send(tag + " OK " + (uidMode ? "UID " : "") + "FETCH completed");
}

void
ImapSession::store(const std::string& tag, const std::string& set, const std::string& what0, const Tok& fl, bool uidMode)
{
   if(readOnly) { send(tag + " NO [READ-ONLY] Mailbox is read-only"); return; }
   std::string what = up(what0);
   bool silent = what.find(".SILENT") != std::string::npos;
   int mode = what[0] == '+' ? 1 : what[0] == '-' ? -1 : 0;
   int bits = 0;
   std::vector<Tok> list = fl.type == Tok::LIST ? fl.list : std::vector<Tok>{ fl };
   for(auto& t : list)
   {
      std::string u = up(t.s);
      if(u == "\\SEEN") bits |= F_SEEN;
      else if(u == "\\ANSWERED") bits |= F_ANSWERED;
      else if(u == "\\FLAGGED") bits |= F_FLAGGED;
      else if(u == "\\DELETED") bits |= F_DELETED;
   }
   std::vector<size_t> idx;
   seqSet(set, uidMode, idx);
   for(size_t k : idx)
   {
      Msg& m = box[k];
      int cur = flagsOf(m);
      int now = mode > 0 ? cur | bits : mode < 0 ? cur & ~bits : bits;
      if((now ^ cur) & F_SEEN) { setSeen(m.uid, now & F_SEEN); m.flags = (m.flags & ~F_SEEN) | (now & F_SEEN); }
      extra[m.uid] = now & (F_ANSWERED | F_FLAGGED);
      if(now & F_DELETED) deleted.insert(m.uid); else deleted.erase(m.uid);
      if(!silent) send("* " + std::to_string(k + 1) + " FETCH (" + (uidMode ? "UID " + std::to_string(m.uid) + " " : "") + "FLAGS " + flagStr(m) + ")");
   }
   saveExtra();
   send(tag + " OK STORE completed");
}

void
ImapSession::expunge(bool quiet, const std::vector<size_t> *only)
{
   for(size_t k = box.size(); k-- > 0;)
   {
      if(!deleted.count(box[k].uid)) continue;
      if(only && std::find(only->begin(), only->end(), k) == only->end()) continue;
      mail_delete(box[k].uid);
      deleted.erase(box[k].uid);
      extra.erase(box[k].uid);
      box.erase(box.begin() + long(k));
      if(!quiet) send("* " + std::to_string(k + 1) + " EXPUNGE");
   }
   saveExtra();
}

void
ImapSession::idle(const std::string& tag)
{
   send("+ idling");
   c.setTimeout(10);
   std::string l;
   for(;;)
   {
      if(c.readLine(l)) { if(up(trim(l)) == "DONE") break; continue; }
      if(!c.timedOut() || g_mailStop) { c.setTimeout(1800); return; }
      c.clearError();
      std::vector<Msg> now = scan(folder);
      if(now.size() > box.size() || (!now.empty() && !box.empty() && now.back().uid > box.back().uid))
      {
         for(auto& m : now) if(m.uid > (box.empty() ? 0 : box.back().uid)) box.push_back(m);
         send("* " + std::to_string(box.size()) + " EXISTS");
      }
   }
   c.setTimeout(1800);
   send(tag + " OK IDLE terminated");
}

void
ImapSession::run()
{
   if(implicitTls && !c.startServerTls(g_mail().certFile, g_mail().keyFile)) { mail_log("IMAPS %s: %s", peer.c_str(), c.error().c_str()); return; }
   auto caps = [&]()
   {
      std::string s = "IMAP4rev1 LITERAL+ IDLE ID NAMESPACE UNSELECT MOVE CHILDREN";
      if(!c.isTls() && mail_tls_ready()) s += " STARTTLS";
      if(c.isTls() || !g_mail().authNeedsTls) s += " AUTH=PLAIN AUTH=LOGIN";
      else s += " LOGINDISABLED";
      return s;
   };
   send("* OK [CAPABILITY " + caps() + "] PB-X pbxmail IMAP ready");
   std::string l;
   while(c.readLine(l))
   {
      Parser p(c, l);
      Tok tagT, cmdT;
      if(!p.next(tagT) || tagT.type != Tok::ATOM || !p.next(cmdT) || cmdT.type != Tok::ATOM) { send("* BAD Command syntax"); continue; }
      std::string tag = tagT.s, cmd = up(cmdT.s);
      bool uidMode = false;
      if(cmd == "UID")
      {
         Tok x;
         if(!p.next(x)) { send(tag + " BAD"); continue; }
         cmd = up(x.s);
         uidMode = true;
      }
      std::vector<Tok> a;
      Tok t;
      bool okp = true;
      while((okp = p.next(t)) && t.type != Tok::END) a.push_back(t);
      if(!okp) { send(tag + " BAD Arguments"); continue; }
      auto arg = [&](size_t i) { return i < a.size() ? a[i].s : std::string(); };

      if(cmd == "CAPABILITY") { send("* CAPABILITY " + caps()); send(tag + " OK CAPABILITY completed"); continue; }
      if(cmd == "NOOP" || cmd == "CHECK")
      {
         if(selected)
         {
            std::vector<Msg> now = scan(folder);
            if(!now.empty() && (box.empty() || now.back().uid > box.back().uid))
            {
               for(auto& m : now) if(m.uid > (box.empty() ? 0 : box.back().uid)) box.push_back(m);
               send("* " + std::to_string(box.size()) + " EXISTS");
            }
         }
         send(tag + " OK " + cmd + " completed");
         continue;
      }
      if(cmd == "LOGOUT") { send("* BYE PB-X pbxmail logging out"); send(tag + " OK LOGOUT completed"); return; }
      if(cmd == "ID") { send("* ID (\"name\" \"PB-X pbxmail\")"); send(tag + " OK ID completed"); continue; }
      if(cmd == "STARTTLS")
      {
         if(c.isTls() || !mail_tls_ready()) { send(tag + " BAD STARTTLS not available"); continue; }
         send(tag + " OK Begin TLS negotiation now");
         if(!c.startServerTls(g_mail().certFile, g_mail().keyFile)) return;
         continue;
      }
      if(user.empty())
      {
         std::string who;
         if(cmd == "LOGIN" || cmd == "AUTHENTICATE")
         {
            if(!c.isTls() && g_mail().authNeedsTls) { send(tag + " NO [PRIVACYREQUIRED] Use STARTTLS first"); continue; }
            if(cmd == "LOGIN")
            {
               who = mail_find_user(arg(0));
               if(who.empty() || !mail_check_password(who, arg(1)))
               {
                  mail_log("failed IMAP login as %s from %s", arg(0).c_str(), peer.c_str());
                  std::this_thread::sleep_for(std::chrono::seconds(2));
                  send(tag + " NO [AUTHENTICATIONFAILED] Invalid credentials");
                  continue;
               }
            }
            else
            {
               who = mail_authenticate_imap(c, arg(0), arg(1));
               if(who.empty()) { send(tag + " NO [AUTHENTICATIONFAILED] Invalid credentials"); continue; }
            }
            user = who;
            mail_log("IMAP login %s from %s", user.c_str(), peer.c_str());
            send(tag + " OK [CAPABILITY " + caps() + "] Logged in");
            continue;
         }
         send(tag + " NO Log in first");
         continue;
      }
      if(cmd == "NAMESPACE") { send("* NAMESPACE ((\"\" \"/\")) NIL NIL"); send(tag + " OK NAMESPACE completed"); continue; }
      if(cmd == "LIST" || cmd == "LSUB")
      {
         std::string pat = arg(1);
         if(pat.empty() && cmd == "LIST") { send("* LIST (\\Noselect) \"/\" \"\""); send(tag + " OK LIST completed"); continue; }
         struct F { const char *n, *attr; } fs[] = { { "INBOX", "\\HasNoChildren" }, { "Sent", "\\HasNoChildren \\Sent" }, { "Trash", "\\HasNoChildren \\Trash" } };
         for(auto& f : fs)
         {
            std::string u = up(pat);
            bool match = u == "*" || u == "%" || u == up(f.n) || (u.size() && u.back() == '*' && up(f.n).compare(0, u.size() - 1, u.substr(0, u.size() - 1)) == 0);
            if(match) send("* " + cmd + " (" + f.attr + ") \"/\" " + quote(f.n));
         }
         send(tag + " OK " + cmd + " completed");
         continue;
      }
      if(cmd == "SUBSCRIBE" || cmd == "UNSUBSCRIBE") { send(tag + " OK " + cmd + " completed"); continue; }
      if(cmd == "CREATE" || cmd == "DELETE" || cmd == "RENAME") { send(tag + " NO [CANNOT] This server has fixed folders: INBOX, Sent, Trash"); continue; }
      if(cmd == "STATUS")
      {
         std::string f = up(arg(0));
         if(f != "INBOX" && f != "SENT" && f != "TRASH") { send(tag + " NO [NONEXISTENT] No such folder"); continue; }
         std::string save = user;
         std::vector<Msg> v = scan(f);
         loadExtra();
         int unseen = 0;
         for(auto& m : v) if(!(m.flags & F_SEEN)) unseen++;
         std::string o;
         if(a.size() > 1)
            for(auto& it : a[1].list)
            {
               std::string u = up(it.s);
               if(u == "MESSAGES") o += " MESSAGES " + std::to_string(v.size());
               else if(u == "RECENT") o += " RECENT 0";
               else if(u == "UNSEEN") o += " UNSEEN " + std::to_string(unseen);
               else if(u == "UIDNEXT") o += " UIDNEXT " + std::to_string(v.empty() ? 1 : v.back().uid + 1);
               else if(u == "UIDVALIDITY") o += " UIDVALIDITY " + std::to_string(1000 + g_mail().mailArea);
            }
         send("* STATUS " + quote(f == "INBOX" ? "INBOX" : f == "SENT" ? "Sent" : "Trash") + " (" + trim(o) + ")");
         send(tag + " OK STATUS completed");
         continue;
      }
      if(cmd == "APPEND")
      {
         std::string f = up(arg(0));
         if(f == "SENT" || f == "TRASH" || f == "DRAFTS") { send(tag + " OK APPEND completed (the BBS keeps its own copy)"); continue; }
         send(tag + " NO [CANNOT] Messages can't be added to " + arg(0));
         continue;
      }
      if(cmd == "SELECT" || cmd == "EXAMINE")
      {
         if(!select(arg(0), cmd == "EXAMINE")) { selected = false; send(tag + " NO [NONEXISTENT] No such folder"); continue; }
         send(tag + " OK [" + std::string(readOnly ? "READ-ONLY" : "READ-WRITE") + "] " + cmd + " completed");
         continue;
      }
      if(!selected) { send(tag + " BAD Select a folder first"); continue; }
      if(cmd == "CLOSE") { if(!readOnly) expunge(true); selected = false; send(tag + " OK CLOSE completed"); continue; }
      if(cmd == "UNSELECT") { selected = false; send(tag + " OK UNSELECT completed"); continue; }
      if(cmd == "EXPUNGE")
      {
         if(readOnly) { send(tag + " NO [READ-ONLY]"); continue; }
         if(uidMode) { std::vector<size_t> idx; seqSet(arg(0), true, idx); expunge(false, &idx); }
         else expunge(false);
         send(tag + " OK EXPUNGE completed");
         continue;
      }
      if(cmd == "SEARCH")
      {
         size_t i = 0;
         if(i < a.size() && up(a[i].s) == "CHARSET") i += 2;
         std::string res;
         for(size_t k = 0; k < box.size(); k++)
         {
            size_t j = i;
            bool all = true;
            while(j < a.size()) if(!searchKey(a, j, k)) all = false;
            if(all) res += " " + std::to_string(uidMode ? box[k].uid : long(k + 1));
         }
         send("* SEARCH" + res);
         send(tag + " OK " + (uidMode ? "UID " : "") + "SEARCH completed");
         continue;
      }
      if(cmd == "FETCH") { if(a.size() < 2) { send(tag + " BAD"); continue; } fetch(tag, arg(0), a[1], uidMode); continue; }
      if(cmd == "STORE") { if(a.size() < 3) { send(tag + " BAD"); continue; } store(tag, arg(0), arg(1), a[2], uidMode); continue; }
      if(cmd == "COPY" || cmd == "MOVE")
      {
         std::string f = up(arg(1));
         if(f != "TRASH" && f != "SENT" && f != "INBOX") { send(tag + " NO [TRYCREATE] No such folder"); continue; }
         std::vector<size_t> idx;
         seqSet(arg(0), uidMode, idx);
         /* to Trash: the message goes (MOVE) or is marked for deletion (COPY, the way mail programs "delete") */
         if(f == "TRASH" && !readOnly)
         {
            for(size_t k : idx) deleted.insert(box[k].uid);
            if(cmd == "MOVE") expunge(false, &idx);
         }
         send(tag + " OK " + cmd + " completed");
         continue;
      }
      if(cmd == "IDLE") { idle(tag); continue; }
      send(tag + " BAD Unknown command");
   }
}

void
imap_session(long long sock, std::string peer, bool tls)
{
   ImapSession s(sock, peer, tls);
   s.run();
}
