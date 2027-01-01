/*
 * pbxfedi.cpp - PB-X on the fediverse: follows message areas of other boards
 *
 * The areas and communities of PBX.INI ([Fediverse] Follow = <area> <name@host>)
 * are followed from the board's own account; what they send (pbxweb takes it in)
 * is posted in a local area here.  With the word post behind it, what callers write
 * in that area goes to the other board, from the board's one account.  With the word
 * bridge the area is an echo that starts here: linked boards read and write there too.
 * From the schedule, every few minutes.
 * docs/FEDIVERSE.md
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#define Use_MsgBase
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_jampack.hpp"
#include "pbx_public.hpp"
#include "pbx_dbglog.hpp"
#include "pbx_version.h"
#include "article.hpp"
#include "ftnarc.hpp"
#include "ftncfg.hpp"
#include "scanner.hpp"
#include "http.hpp"
#include "fedicore.hpp"
void pbx_ftn_signal(const char *name);               /* msg.cpp: tells pbxd that mail waits */
#ifdef _WIN32
#  include <direct.h>
#  define getcwd _getcwd
#  define chdir _chdir
static const char SEP = '\\';
#else
#  include <unistd.h>
static const char SEP = '/';
#endif

typedef std::string S;
static FILE *g_log = nullptr;
static FediCfg g;
static S g_dir;                                     /* DATA\FEDI\ */
static std::vector<FediState> g_state;
static const int PER_RUN = 200;                     /* messages of one run: the rest waits for the next */
static const int OUT_RUN = 5;                       /* what goes to one area in a run: bbs-rs drops more than 5 a minute from one account */
static const int OUT_DAYS = 7;                      /* older than this: it doesn't go out any more */

static void say(const char *fmt, ...)
{
   char b[2048];
   va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
   for(char *p = b; *p; p++) if((unsigned char)*p < 32) *p = ' ';
   printf("%s\n", b); fflush(stdout);
   pbx_logf(pbx_log_guess(b), "%s", b);
   if(g_log)
   {
      char t[32]; time_t now = time(nullptr);
      strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S ", localtime(&now));
      fprintf(g_log, "%s%s\n", t, b); fflush(g_log);
   }
}

class QuietConsole : public PbxConsole
{
public:
   void out(const S&) override {}
   void log(int, const char *text) override { pbx_logf(PBXL_VERBOSE, "[pb] %s", text); }
};

/* ------------------------------------------------------------------ */
/* other servers                                                       */
/* ------------------------------------------------------------------ */

/* http_post that ends after a minute, also when the other side keeps sending */
static bool ask(const S& url, const S& body, int secs, int& status, S& reply, S& why, const std::vector<S>& headers)
{
   HttpCancel *c = http_cancel_new();
   std::mutex mx;
   std::condition_variable cv;
   bool done = false;
   std::thread watch([&] {
      std::unique_lock<std::mutex> l(mx);
      if(!cv.wait_for(l, std::chrono::seconds(60), [&] { return done; })) http_cancel(c);
   });
   bool ok = http_post(url, body, secs, status, reply, why, c, &headers);
   { std::lock_guard<std::mutex> l(mx); done = true; }
   cv.notify_all();
   watch.join();
   http_cancel_free(c);
   return ok;
}

/* signed when the board has a key: some servers want that.  Never follows an address to elsewhere */
static bool get(const S& url, mj::Value& v, S& why, bool sign)
{
   std::vector<S> h;
   S t;
   int st = 0;
   if(fedi_url_host(url).empty()) { why = "not a secure address: " + url.substr(0, 100); return false; }
   if(!sign) h.push_back("Accept: application/jrd+json, application/json");
   else if(!fedi_sign(g, g_dir, url, "", h, why)) return false;
   h.push_back("User-Agent: PB-X/" PBX_VERSION);
   if(!ask(url, "", 30, st, t, why, h)) return false;
   if(st != 200) { why = "the server answered " + std::to_string(st); return false; }
   if(!fedi_parse(t, v)) { why = "the answer isn't JSON"; return false; }
   return true;
}

/* name@host -> its address, and who that is */
static bool lookUp(const S& handle, FediState& s, S& title, S& why, bool sign)
{
   S name, host;
   if(!fedi_handle(handle, name, host)) { why = "not a name@host"; return false; }
   mj::Value w;
   if(!get((fedi_test() ? "http://" : "https://") + host + "/.well-known/webfinger?resource=acct:" + name + "@" + host, w, why, false)) return false;
   std::vector<S> found;
   for(const mj::Value& l : w["links"].a)
   {
      S t = l["type"].str();
      if(l["rel"].str() != "self" || (t.find("activity+json") == S::npos && t.find("ld+json") == S::npos) || !fedi_same_host(l["href"].str(), host)) continue;
      /* a person and a community can have one name: Lemmy says which is which */
      bool group = l["properties"]["https://www.w3.org/ns/activitystreams#type"].str() == "Group";
      found.insert(group ? found.begin() : found.end(), l["href"].str());
   }
   if(found.empty()) { why = "the server doesn't know it"; return false; }
   for(const S& u : found)
   {
      mj::Value a;
      if(!get(u, a, why, sign)) continue;
      if(a["id"].str() != u) { why = "it says it is somebody else"; continue; }
      if(a["type"].str() != "Group") { why = "that is a " + a["type"].str().substr(0, 30) + ", not a message area or community"; continue; }
      const mj::Value& k = a["publicKey"];
      s.key = fedi_pem_key(k["publicKeyPem"].str());
      s.keyId = k["id"].str();
      s.actor = u; s.inbox = a["inbox"].str(); s.outbox = a["outbox"].str();
      if(s.key.empty() || k["owner"].str() != u || !fedi_same_host(s.keyId, host)) { why = "no key we can use"; continue; }
      if(!fedi_same_host(s.inbox, host)) { why = "no inbox"; continue; }
      if(!fedi_same_host(s.outbox, host)) s.outbox.clear();
      title = a["name"].str();
      s.handle = handle;
      return true;
   }
   return false;
}

/* OUT\*.AP: address, tries, next try, what it is; then the text */
static bool queue(const S& to, const S& what, const S& json)
{
   static int n = 0;
   char f[60];
   snprintf(f, sizeof f, "%012lld%05d", (long long)time(nullptr), n++);
   return fedi_write(g_dir + "OUT" + SEP + f + ".AP", to + "\t0\t0\t" + what + "\n" + json);
}

static void sendAll()
{
   std::vector<S> files = ftn_list_dir(g_dir + "OUT");
   std::sort(files.begin(), files.end());
   long long now = time(nullptr);
   for(const S& f : files)
   {
      S path = g_dir + "OUT" + SEP + f, t, why, reply;
      if(f.size() < 4 || f.compare(f.size() - 3, 3, ".AP") != 0 || !fedi_read(path, t)) continue;
      size_t nl = t.find('\n'), a = t.find('\t'), b = a == S::npos ? a : t.find('\t', a + 1), c = b == S::npos ? b : t.find('\t', b + 1);
      if(nl == S::npos || c == S::npos || c > nl) { say("!%s can't be read, thrown away", f.c_str()); remove(path.c_str()); continue; }
      S to = t.substr(0, a), what = t.substr(c + 1, nl - c - 1), body = t.substr(nl + 1);
      int tries = atoi(t.c_str() + a + 1) + 1, st = 0;
      if(atoll(t.c_str() + b + 1) > now) continue;
      std::vector<S> h;
      bool ok = fedi_sign(g, g_dir, to, body, h, why);
      h.push_back("User-Agent: PB-X/" PBX_VERSION);
      ok = ok && ask(to, body, 30, st, reply, why, h);
      if(ok && st >= 200 && st < 300) { say("Sent: %s", what.c_str()); remove(path.c_str()); continue; }
      if(ok) why = "the server answered " + std::to_string(st);
      /* 10 tries in about 4 days: 5 minutes, 15, 45 ... a day */
      if(tries >= 10) { say("!Given up after %d tries: %s: %s", tries, what.c_str(), why.c_str()); remove(path.c_str()); continue; }
      long long wait = 300;
      for(int i = 1; i < tries; i++) wait = std::min(86400LL, wait * 3);
      say("!%s: %s; again in %lld minutes", what.c_str(), why.c_str(), wait / 60);
      fedi_write(path, to + "\t" + std::to_string(tries) + "\t" + std::to_string(now + wait) + "\t" + what + "\n" + body);
   }
}

/* ------------------------------------------------------------------ */
/* message areas                                                       */
/* ------------------------------------------------------------------ */

/* the echoes of the lines with the word bridge that can be used */
struct Bridge { S tag, addr, origin; bool linked = false; };
static std::map<int, Bridge> g_bridge;
static const Bridge *bridge(int area) { auto i = g_bridge.find(area); return i == g_bridge.end() ? nullptr : &i->second; }
static FtnConfig g_ftn;

static S value(const std::vector<S>& kl, const char *name)
{
   const size_t n = strlen(name);
   for(const S& l : kl) if(l.compare(0, n, name) == 0 && l.compare(n, 2, ": ") == 0) return l.substr(n + 2);
   return "";
}
static bool ourAddr(const S& msgid)
{
   FtnAddr a;
   return a.parse(msgid.substr(0, msgid.find(' '))) && a.zone && g_ftn.isOurs(a);
}
/* mail that another board wrote: its MSGID isn't ours and it didn't come over the bridge */
static bool foreign(Message& m, const std::vector<S>& kl)
{
   if(!m.testFlag(MSGATTR_ECHOMAIL) || m.testFlag(MSGATTR_LOCAL)) return false;
   const S id = value(kl, "MSGID");
   return value(kl, "FEDI").empty() && value(kl, "PID").find("pbxfedi") == S::npos && value(kl, "TID").find("pbxfedi") == S::npos &&
          id.find("://") == S::npos && id.compare(0, 5, "fedi:") != 0 && !ourAddr(id);
}

/* an echo may only be bridged when it is our own: an echo of a network would put other
   people's mail on the internet, and theirs in the network.  BRIDGED.TXT has the ones
   that were found to be new; later they have mail of other boards, of course */
static S bridgeKey(const S& tag, const S& handle) { return tag + "\t" + handle + "\n"; }
static bool bridgeOk(MsgArea& ma, const FediFollow& f, S& why)
{
   static int loaded = -1;
   if(loaded < 0) loaded = g_ftn.load(syspath);
   if(ma.msgKind != MSG_ECHO || !ma.tag[0]) { why = "for a bridge it must be an echomail area with a tag"; return false; }
   if(!loaded) { why = "FTN.INI can't be read"; return false; }
   const FtnEcho *e = g_ftn.echoForArea(f.area);
   if(!e || stricmp(e->tag.c_str(), ma.tag)) { why = S("the echo ") + ma.tag + " isn't in the list of echoes with this area (pbxcfg, FidoNet, Echoes)"; return false; }
   if(ma.aka >= g_ftn.akas.size() || !g_ftn.akas[ma.aka].zone) { why = "that area has no network address (Use AKA)"; return false; }
   bool linked = false;
   for(const FtnAddr& a : e->links)
   {
      const FtnLink *l = g_ftn.link(a);
      if(l && l->uplink) { why = "the echo " + e->tag + " comes from " + a.str() + ", an uplink; only an echo that starts here can be bridged"; return false; }
      if(l && l->active) linked = true;
   }
   S t;
   fedi_read(g_dir + "BRIDGED.TXT", t);
   if(("\n" + t).find("\n" + bridgeKey(e->tag, f.handle)) == S::npos)
   {
      if(!e->links.empty()) { why = "other boards have the echo " + e->tag + " already; a bridge starts with a new one, without links"; return false; }
      for(long low = ma.lowMsg(), n = ma.highMsg(); n >= low && n > 0; n--)
      {
         Message m;
         std::vector<S> kl;
         if(m.read(n, f.area) && m.num == n && !m.testFlag(MSGATTR_DELETED) && m.msgBase()->readKludges(m, kl) && foreign(m, kl)) { why = "there is mail of other boards in the echo " + e->tag + "; a bridge starts with a new one"; return false; }
      }
   }
   Bridge b;
   b.tag = e->tag; b.addr = g_ftn.akas[ma.aka].str(false, false); b.origin = ma.origin[0] ? ma.origin : cfg.originline; b.linked = linked;
   g_bridge[f.area] = b;
   return true;
}

/* only a local area that goes nowhere: nothing from here may get into a network.  Or the
   echo of a bridge */
static bool areaOk(const PbxSettings& st, const FediFollow& f, S& why)
{
   const int num = f.area;
   MsgArea ma;
   if(!ma.read(num) || !ma.name[0]) { why = "there is no such area"; return false; }
   if(!f.bridge && ma.msgKind != MSG_LOCAL) { why = "that is a network area; it must be a local one"; return false; }
   if(ma.msgBaseType != MSGBASE_JAM) { why = "it must be a JAM area"; return false; }
   if(atoi(st.get("Email", "MailArea", "0").c_str()) == num) { why = "that is the area for email"; return false; }
   for(const S& s : st.sections())
      if(s.compare(0, 3, "QWK") == 0 || s.compare(0, 4, "News") == 0)
         for(const S& a : st.getAll(s.c_str(), "Area")) if(atoi(a.c_str()) == num) { why = "[" + s + "] sends that area to a network"; return false; }
   return !f.bridge || bridgeOk(ma, f, why);
}

/* the address of a message from here.  Made from who wrote it and when, never from its
   number; with the board's secret, or somebody could try real names on it */
static S g_secret;
static S localId(const char *from, const S& when) { return fedi_sha256_hex(g_secret + "\n" + from + "\n" + when).substr(0, 24); }
static S stamp(const Message& m)
{
   Date d = m.postDate; Time t = m.postTime;
   char b[40];
   snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d:%02d", int(d.year()), int(d.month()), int(d.day()), int(t.hour()), int(t[1]), int(t[2]));
   return b;
}
static S stamp(uint32_t jam) { time_t t = time_t(jam); struct tm g0 = *gmtime(&t); char b[40]; strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &g0); return b; }

/* the same for a message of another board, by its MSGID */
static S foreignId(const S& tag, const S& msgid) { return fedi_sha256_hex(g_secret + "\necho " + tag + "\n" + msgid).substr(0, 24); }

static S msgId(const S& uri) { return uri.size() <= 100 ? uri : "fedi:" + fedi_sha256_hex(uri).substr(0, 40); }

/* in an echo a MSGID is an address and eight digits; the whole address goes along as FEDI */
static S echoId(const Bridge& b, const S& uri) { return b.addr + " " + fedi_sha256_hex(uri).substr(0, 8); }

/* by MSGID, never by a number: the bases are packed every night */
static std::map<int, std::map<S, long>> g_ids;
static long findMsg(int area, const S& uri)
{
   auto i = g_ids.find(area);
   if(i == g_ids.end())
   {
      std::map<S, long>& m = g_ids[area];
      MsgArea ma;
      if(!ma.read(area)) return 0;
      long low = ma.lowMsg(), n = ma.highMsg();
      for(int k = 0; n >= low && n > 0 && k < 20000; n--, k++)
      {
         Message msg;
         std::vector<S> kl;
         if(!msg.read(n, area) || msg.testFlag(MSGATTR_DELETED) || !msg.msgBase()->readKludges(msg, kl)) continue;
         const S id = value(kl, "MSGID"), from = value(kl, "FEDI");
         if(!id.empty()) m.insert({ id, msg.num });
         if(!from.empty()) m.insert({ msgId(from), msg.num });
         else if(bridge(area) && !id.empty() && foreign(msg, kl)) m.insert({ msgId(fedi_post_url(g, foreignId(bridge(area)->tag, id))), msg.num });
         if(id.empty() && msg.testFlag(MSGATTR_LOCAL) && !msg.testFlag(MSGATTR_PRIVATE)) m.insert({ msgId(fedi_post_url(g, localId(msg.from, stamp(msg)))), msg.num });
      }
      i = g_ids.find(area);
   }
   auto f = i->second.find(msgId(uri));
   return f == i->second.end() ? 0 : f->second;
}

/* what was posted before, also when the sysop deleted it here: SEEN.TXT */
static std::set<S> g_seen;
static std::vector<S> g_seenList;
static S seenKey(const S& group, const S& uri) { return fedi_sha256_hex(group + "\n" + uri).substr(0, 32); }
static void loadSeen()
{
   S t;
   if(!fedi_read(g_dir + "SEEN.TXT", t)) return;
   for(size_t p = 0; p < t.size();)
   {
      size_t e = t.find('\n', p); if(e == S::npos) e = t.size();
      if(e - p == 32) { g_seenList.push_back(t.substr(p, 32)); g_seen.insert(g_seenList.back()); }
      p = e + 1;
   }
   if(g_seenList.size() <= 250000) return;
   t.clear();
   g_seenList.erase(g_seenList.begin(), g_seenList.end() - 200000);
   g_seen = std::set<S>(g_seenList.begin(), g_seenList.end());
   for(const S& s : g_seenList) t += s + "\n";
   fedi_write(g_dir + "SEEN.TXT", t);
}
static bool addSeen(const S& k)
{
   FILE *f = fopen((g_dir + "SEEN.TXT").c_str(), "ab");
   if(!f) return false;
   bool ok = fputs((k + "\n").c_str(), f) >= 0;
   ok = fclose(f) == 0 && ok;
   if(ok) g_seen.insert(k);
   return ok;
}

/* SENT.TXT: id, the area over there, when, the MSGID in the echo; the same with "-" when it
   was taken back.  Written before anything is sent: a stop between the two loses one
   message, never sends it twice */
struct Sent { S group, msgid; bool gone = false; };
static std::map<S, Sent> g_sent;

static void put(char *to, size_t n, const S& s) { snprintf(to, n, "%s", s.substr(0, n - 1).c_str()); }

static bool g_mail = false;                          /* something for pbxtoss to send */

/* who an address with only a number is.  Asked once: NAMES.TXT has address, name, when.  Only the server the post is from is
   asked; when it doesn't say, the number stays and it is asked again a day later */
static S nameOf(const FediPost& p)
{
   static std::map<S, std::pair<S, long long>> known;
   static bool loaded = false;
   static int bad = 0, asked = 0;
   if(p.actor.empty() || !fedi_same_host(p.actor, fedi_url_host(p.id))) return p.from;
   const S file = g_dir + "NAMES.TXT";
   if(!loaded)
   {
      loaded = true;
      S t;
      fedi_read(file, t);
      for(size_t i = 0; i < t.size();)
      {
         size_t e = t.find('\n', i); if(e == S::npos) e = t.size();
         const S l = t.substr(i, e - i);
         i = e + 1;
         const size_t a = l.find('\t'), b = a == S::npos ? a : l.find('\t', a + 1);
         if(b != S::npos) known[l.substr(0, a)] = { l.substr(a + 1, b - a - 1), atoll(l.c_str() + b + 1) };
      }
   }
   const long long now = time(nullptr);
   auto k = known.find(p.actor);
   if(k != known.end() && !k->second.first.empty()) return k->second.first;
   if((k != known.end() && now - k->second.second < 86400) || bad >= 3 || asked >= 20) return p.from;
   asked++;
   mj::Value v;
   S why, n;
   if(get(p.actor, v, why, true)) n = fedi_actor_name(v, p.actor); else bad++;
   known[p.actor] = { n, now };
   if(FILE *f = fopen(file.c_str(), "ab")) { fprintf(f, "%s\t%s\t%lld\n", p.actor.c_str(), n.c_str(), now); fclose(f); }
   return n.empty() ? p.from : n;
}

/* 1 = posted, 0 = had it, -1 = can't write now */
static int post(const FediState& f, const FediPost& p)
{
   if(!fedi_post_id(g, p.id).empty()) return 0;     /* our own, told to everybody there */
   S key = seenKey(f.actor, p.id);
   if(g_seen.count(key)) return 0;
   const Bridge *b = bridge(f.area);
   if(b && findMsg(f.area, p.id)) { addSeen(key); return 0; }        /* it came over the echo: somebody else has a bridge too */
   Message m;
   if(!m.setArea(f.area)) { say("!can't open area %d", f.area); return -1; }
   S to = "All", subj = utf8_to_cp437(p.subject);
   long up = p.reply.empty() ? 0 : findMsg(f.area, p.reply);
   Message parent;
   if(up && parent.read(up, f.area))
   {
      to = parent.from;
      if(subj.empty()) { subj = parent.subj; if(subj.compare(0, 4, "Re: ") != 0) subj = "Re: " + subj; }
   }
   else up = 0;
   if(subj.empty())
   {
      subj = utf8_to_cp437(p.text.substr(0, p.text.find('\n')));
      if(subj.size() > 60) { size_t c = subj.rfind(' ', 57); subj = subj.substr(0, c == S::npos || c < 20 ? 57 : c) + "..."; }
      if(!p.reply.empty()) subj = "Re: " + subj;
   }
   put(m.from, sizeof m.from, utf8_to_cp437(nameOf(p)));
   put(m.to, sizeof m.to, to);
   put(m.subj, sizeof m.subj, subj);
   time_t w = time_t(p.when);
   struct tm lt = *localtime(&w);
   m.postDate.set(lt.tm_mday, lt.tm_mon + 1, lt.tm_year + 1900);
   m.postTime.set(lt.tm_hour, lt.tm_min, lt.tm_sec);
   S id = msgId(p.id), re = p.reply.empty() ? S() : msgId(p.reply);
   if(b)
   {
      id = echoId(*b, p.id);
      const S ours = fedi_post_id(g, p.reply);
      if(!re.empty()) { auto s = g_sent.find(ours); re = ours.empty() ? echoId(*b, p.reply) : s == g_sent.end() ? S() : s->second.msgid; }
      FtnAddr a;
      a.parse(b->addr);
      m.origZone = m.destZone = a.zone; m.origNet = m.destNet = a.net; m.origNode = m.destNode = a.node; m.origPoint = m.destPoint = a.point;
      m.attr = MSGATTR_ECHOMAIL | MSGATTR_LOCAL;    /* pbxtoss sends it to the links, once */
   }
   S out = "\1MSGID: " + id + "\r" + (re.empty() ? S() : "\1REPLY: " + re + "\r") + "\1PID: PB-X pbxfedi " PBX_VERSION "\r\1CHRS: CP437 2\r";
   if(b) out += "\1FEDI: " + p.id + "\r";
   S text = utf8_to_cp437(p.text + "\n\n" + p.link + "\n"), line;
   bool cut = false;
   for(char c : text)
   {
      if(c != '\n') { if((unsigned char)c >= 32) line += c; continue; }
      if(line.compare(0, 3, "---") == 0 || line.compare(0, 10, " * Origin:") == 0 || line.compare(0, 8, "SEEN-BY:") == 0) line.insert(0, " ");
      while(line.size() > 78)
      {
         size_t k = line.rfind(' ', 78);
         if(k == S::npos || k < 20) k = line.find(' ', 78);
         if(k == S::npos) break;
         out += line.substr(0, k) + "\r";
         line.erase(0, k + 1);
      }
      if(out.size() > 60000) { cut = true; break; }
      out += line + "\r";
      line.clear();
   }
   if(cut) out += "[The rest was too long]\r\r" + p.link + "\r";
   if(b) out += "--- PB-X " PBX_VERSION "\r * Origin: " + b->origin.substr(0, 55) + " (" + b->addr + ")\r";
   FILE *o = fopen(pbx_msgtmp.c_str(), "wb");
   if(!o) { say("!can't write MSGTMP"); return -1; }
   bool ok = fwrite(out.data(), 1, out.size(), o) == out.size();
   ok = fclose(o) == 0 && ok;
   /* noted first: a stop between the two loses one message, never posts it twice */
   if(ok && !b && msgId(p.id) != p.id)                    /* the MSGID is short: an answer needs the whole address */
   {
      FILE *l = fopen((g_dir + "LONGIDS.TXT").c_str(), "ab");
      ok = l && fputs((msgId(p.id) + "\t" + p.id + "\n").c_str(), l) >= 0;
      if(l) ok = fclose(l) == 0 && ok;
   }
   if(!ok || !addSeen(key)) { remove(pbx_msgtmp.c_str()); say("!can't write in DATA\\FEDI"); return -1; }
   long n = m.msgBase()->appendMsg(m);
   remove(pbx_msgtmp.c_str());
   if(n < 1) { say("!%s: can't write in area %d", p.id.c_str(), f.area); return 0; }
   g_ids[f.area][msgId(p.id)] = n;
   if(b)
   {
      g_ids[f.area][id] = n;
      FILE *l = fopen(ftn_host(g_ftn, S(syspath) + "ECHOTOSS.LOG").c_str(), "ab");
      if(!l || fprintf(l, "%s\n", b->tag.c_str()) < 0) say("!can't write ECHOTOSS.LOG: area %d goes out with the next message in it", f.area);
      if(l) fclose(l);
      if(b->linked) g_mail = true;
   }
   if(up) { Message mine; if(mine.read(n, f.area)) mine.addReply(parent); }
   return 1;
}

static void drop(const FediState& f, const FediPost& p)
{
   if(!fedi_post_id(g, p.id).empty()) return;       /* what was written here stays here, whatever they do with it */
   addSeen(seenKey(f.actor, p.id));                 /* the post may still be on its way */
   long n = findMsg(f.area, p.id);
   Message m;
   if(!n || !m.read(n, f.area)) return;
   m.remove();
   g_ids[f.area].erase(msgId(p.id));
   say("%s: a message was taken back, deleted in area %d", f.handle.c_str(), f.area);
}

/* the newest posts of an area that was just joined */
static bool firstPosts(FediState& f)
{
   if(f.outbox.empty() || g.first < 1) return true;
   mj::Value v;
   S why;
   if(!get(f.outbox, v, why, true)) { say("!%s: no first posts: %s", f.handle.c_str(), why.c_str()); return true; }
   std::vector<FediPost> posts;
   for(const mj::Value& x : v["orderedItems"].a) { FediPost p; if(fedi_announced(x, f.actor, p) == FEDI_POST) posts.push_back(p); }
   std::stable_sort(posts.begin(), posts.end(), [](const FediPost& a, const FediPost& b) { return a.when < b.when; });
   int n = 0;
   for(size_t i = posts.size() > size_t(g.first) ? posts.size() - g.first : 0; i < posts.size(); i++) { int r = post(f, posts[i]); if(r < 0) return false; n += r; }
   say("%s: the first %d posts are in area %d", f.handle.c_str(), n, f.area);
   return true;
}

/* answers: only whether they let us in */
static bool takeIn(const std::set<int>& bad, bool answers)
{
   std::vector<S> files = ftn_list_dir(g_dir + "IN");
   std::sort(files.begin(), files.end());
   std::map<S, int> count;
   int n = 0;
   bool ok = true;
   for(const S& f : files)
   {
      S path = g_dir + "IN" + SEP + f, t;
      if(f.size() < 4 || f.compare(f.size() - 3, 3, ".AP") != 0 || !fedi_read(path, t)) continue;
      size_t nl = t.find('\n');
      FediState *s = nullptr;
      for(FediState& x : g_state) if(nl != S::npos && x.actor == t.substr(0, nl)) s = &x;
      mj::Value a;
      if(!s || !fedi_parse(t.substr(nl + 1), a)) { remove(path.c_str()); continue; }        /* not followed any more */
      S type = a["type"].str();
      if(answers && type == "Announce" && s->state == "asked")          /* they only send us posts when they took us */
      {
         FediPost p;
         if(fedi_announced(a, s->actor, p) != FEDI_NOTHING) { s->state = "following"; say("%s: their posts come in, we follow it now", s->handle.c_str()); }
         continue;
      }
      if((type == "Accept" || type == "Reject") != answers) continue;
      if(answers)
      {
         const mj::Value& o = a["object"];
         S id = o.type == mj::Value::String ? o.s : o["id"].str();
         if(id == s->followId || id.compare(0, s->followId.size() + 1, s->followId + "-") == 0)
         {
            S now = type == "Accept" ? "following" : "refused";
            if(s->state != now) say("%s%s: %s", type == "Accept" ? "" : "!", s->handle.c_str(), type == "Accept" ? "they accepted, we follow it now" : "they refused us");
            s->state = now;
         }
      }
      else if(!bad.count(s->area) && s->state == "following")
      {
         if(n >= PER_RUN) { say("More than %d messages: the rest comes with the next run", PER_RUN); break; }
         FediPost p;
         int k = fedi_announced(a, s->actor, p);
         if(k == FEDI_DELETE) drop(*s, p);
         if(k == FEDI_POST) { int r = post(*s, p); if(r < 0) { ok = false; break; } if(r) { n++; count[s->handle]++; } }
      }
      else if(bad.count(s->area) || s->state == "asked") continue;        /* the area can't be used now, or their Accept is still on its way */
      remove(path.c_str());
   }
   for(auto& c : count) say("%s: %d new", c.first.c_str(), c.second);
   return ok;
}

/* ------------------------------------------------------------------ */
/* what callers write                                                  */
/* ------------------------------------------------------------------ */

static bool loadSent()
{
   S t;
   if(!fedi_read(g_dir + "SENT.TXT", t)) return false;
   for(size_t p = 0; p < t.size();)
   {
      size_t e = t.find('\n', p); if(e == S::npos) e = t.size();
      S l = t.substr(p, e - p);
      p = e + 1;
      size_t a = l.find('\t'), b = a == S::npos ? a : l.find('\t', a + 1);
      if(a != 24) continue;
      Sent& s = g_sent[l.substr(0, a)];
      S grp = l.substr(a + 1, b == S::npos ? b : b - a - 1);
      const size_t c = b == S::npos ? b : l.find('\t', b + 1);
      if(grp == "-") s.gone = true; else { s.group = grp; if(c != S::npos) s.msgid = l.substr(c + 1); }
   }
   return true;
}
static bool addSent(const S& id, const S& group, const S& msgid = "")
{
   FILE *f = fopen((g_dir + "SENT.TXT").c_str(), "ab");
   if(!f) return false;
   bool ok = fputs((id + "\t" + group + "\t" + std::to_string((long long)time(nullptr)) + (msgid.empty() ? S() : "\t" + msgid) + "\n").c_str(), f) >= 0;
   ok = fclose(f) == 0 && ok;
   if(ok) { Sent& s = g_sent[id]; if(group == "-") s.gone = true; else { s.group = group; s.msgid = msgid; } }
   return ok;
}

/* the clock of a JAM base: local time as if it were UTC */
static long long jamTime(long long t)
{
   time_t x = time_t(t);
   struct tm l = *localtime(&x);
#ifdef _WIN32
   return (long long)_mkgmtime(&l);
#else
   return (long long)timegm(&l);
#endif
}

static long long written(const Message& m)
{
   Date d = m.postDate; Time t = m.postTime;
   struct tm l;
   memset(&l, 0, sizeof l);
   l.tm_year = d.year() - 1900; l.tm_mon = d.month() - 1; l.tm_mday = d.day();
   l.tm_hour = t.hour(); l.tm_min = t[1]; l.tm_sec = t[2]; l.tm_isdst = -1;
   return (long long)mktime(&l);
}

/* only what a caller wrote: feeds, ads and programs post under other names */
static bool callerName(const char *name, S& handle)
{
   _User u;
   if(!name[0]) return false;
   if(!(u.search((char *)name) && !stricmp(u.name, name)) && !(u.search((char *)name, true, false, true) && !stricmp(u.alias, name))) return false;
   handle = pbx_public_name(name);
   return !handle.empty();
}

/* somebody on another board: the first name and a letter.  Many use their real names in
   echomail, and this goes on the internet */
static S foreignName(const S& from)
{
   S n = from.substr(0, from.find('@')), o;
   for(char c : n) if((unsigned char)c >= 32) o += c;
   while(!o.empty() && o.back() == ' ') o.pop_back();
   while(!o.empty() && o[0] == ' ') o.erase(0, 1);
   const size_t a = o.find(' '), z = o.rfind(' ');
   if(a != S::npos) o = o.substr(0, a) + " " + o[z + 1] + ".";
   return o.empty() ? S("Somebody") : o;
}

/* text of an echo -> UTF-8, as its CHRS says */
static S charset(const std::vector<S>& kl)
{
   S c = value(kl, "CHRS");
   if(c.empty()) c = value(kl, "CHARSET");
   c = c.substr(0, c.find(' '));
   if(!stricmp(c.c_str(), "UTF-8") || !stricmp(c.c_str(), "UTF8")) return "utf-8";
   if(!stricmp(c.c_str(), "LATIN-1") || !stricmp(c.c_str(), "ISO-8859-1") || !stricmp(c.c_str(), "CP1252")) return "iso-8859-1";
   return "cp437";
}

/* the tear line and what comes after it aren't the writer's */
static void noOrigin(S& t)
{
   auto line = [&](const char *what) { const size_t p = t.rfind(what); return p != S::npos && (!p || t[p - 1] == '\n') ? p : S::npos; };
   size_t p = line(" * Origin:");
   if(p == S::npos) return;
   t.erase(p);
   p = line("---");
   if(p != S::npos && t.find('\n', p) + 1 >= t.size() && (t.compare(p, 4, "--- ") == 0 || t.compare(p, 4, "---\n") == 0)) t.erase(p);
}

static S bodyOf(Message& m, const S& cs = "cp437", bool echo = false)
{
   S all, o;
   char buf[4096];
   while(all.size() < 200000)
   {
      word n = m.readText(buf, long(all.size()), sizeof buf);
      if(!n) break;
      all.append(buf, n);
   }
   for(size_t i = 0; i < all.size(); i++)
   {
      unsigned char c = (unsigned char)all[i];
      if(c == 1) { while(i < all.size() && all[i] != '\r') i++; continue; }
      if(c == 27)                                   /* colours and the like */
      {
         if(i + 1 < all.size() && all[i + 1] == '[') { i += 2; while(i < all.size() && ((unsigned char)all[i] < 0x40 || (unsigned char)all[i] > 0x7E)) i++; }
         continue;
      }
      if(c == '\r') { while(!o.empty() && o.back() == ' ') o.pop_back(); o += '\n'; }
      else if(c == '\t') o += ' ';
      else if(c >= 32) o += char(c);
   }
   if(echo) noOrigin(o);
   while(!o.empty() && (o.back() == '\n' || o.back() == ' ')) o.pop_back();
   if(o.size() > 50000)
   {
      size_t n = 50000;
      while(cs == "utf-8" && n && (o[n] & 0xC0) == 0x80) n--;
      o = o.substr(0, n) + "\n[The rest was too long]";
   }
   return to_utf8(o, cs);
}

/* the message that this one answers.  PB-X hangs an answer behind the last one of the
   thread, so the link alone isn't it: it is the nearest one by the person it is to */
static long answered(const Message& m, int area)
{
   long n = m.prev;
   for(int k = 0; n > 0 && k < 200; k++)
   {
      Message p;
      if(!p.read(n, area) || p.num != n) break;
      if(!stricmp(p.from, m.to)) return n;
      if(p.prev >= n) break;
      n = p.prev;
   }
   return m.prev;
}

/* an echo says with a MSGID what is answered */
static S echoAnswers(int area, const S& re)
{
   if(re.empty()) return "";
   for(const auto& s : g_sent) if(s.second.msgid == re) return s.second.gone || s.second.group.empty() ? S() : fedi_post_url(g, s.first);
   findMsg(area, re);                               /* reads the area */
   auto i = g_ids[area].find(re);
   Message p;
   std::vector<S> kl;
   return i != g_ids[area].end() && p.read(i->second, area) && p.num == i->second && p.msgBase()->readKludges(p, kl) ? value(kl, "FEDI") : S();
}

/* what a message answers, as the other board knows it; "" = nothing they have */
static S answers(Message& m, int area)
{
   Message p;
   std::vector<S> kl;
   const long up = answered(m, area);
   if(up < 1 || !p.read(up, area) || p.num != up || !p.msgBase()->readKludges(p, kl)) return "";
   if(!value(kl, "FEDI").empty()) return value(kl, "FEDI");
   if(bridge(area) && foreign(p, kl)) return echoAnswers(area, value(kl, "MSGID"));
   for(const S& l : kl)
   {
      if(l.compare(0, 7, "MSGID: ") != 0) continue;
      S id = l.substr(7), t;
      if(!fedi_url_host(id).empty()) return id;
      if(id.compare(0, 5, "fedi:") != 0 || !fedi_read(g_dir + "LONGIDS.TXT", t)) return "";
      size_t a = t.find(id + "\t");
      if(a == S::npos) return "";
      a += id.size() + 1;
      return t.substr(a, t.find('\n', a) - a);
   }
   S id = p.testFlag(MSGATTR_LOCAL) ? localId(p.from, stamp(p)) : S();
   auto s = g_sent.find(id);
   return s == g_sent.end() || s->second.gone || s->second.group.empty() ? S() : fedi_post_url(g, id);
}

/* a message that was deleted here (not one that got too old) is taken back there */
static bool takeBack(const FediState& f)
{
   MsgArea ma;
   if(!ma.read(f.area)) return true;
   char host[1024];
   jamMsgBase->close();
   std::vector<JamGone> gone;
   S why;
   pbx_host_path(ma.path, host, sizeof host);
#ifndef _WIN32
   pbx_resolve_case(host, sizeof host);
#endif
   if(!jam_deleted(host, gone, why)) { if(!why.empty()) say("!area %d: %s", f.area, why.c_str()); return why.empty(); }
   const long long now = jamTime(time(nullptr));
   for(const JamGone& d : gone)
   {
      const Bridge *b = bridge(f.area);
      if(!d.local && (!b || d.msgid.empty())) continue;
      const S id = d.local ? localId(d.from.c_str(), stamp(d.written)) : foreignId(b->tag, d.msgid), url = fedi_post_url(g, id);
      auto s = g_sent.find(id);
      if(s == g_sent.end() || s->second.gone || s->second.group != f.actor) continue;
      if(findMsg(f.area, url)) continue;            /* it is still there */
      const long days = long(now / 86400 - (d.processed > 86400 ? d.processed : d.written) / 86400);
      if((ma.msgKillDays && days >= ma.msgKillDays) || (ma.rcvKillDays && days >= ma.rcvKillDays)) continue;
      if(ma.maxMsgs && ma.numMsgs() >= ma.maxMsgs && d.num < ma.lowMsg()) continue;
      if(!addSent(id, "-") || !fedi_write(fedi_object_file(g_dir, id), fedi_tombstone_json(g, id))) { say("!can't write in DATA\\FEDI"); return false; }
      for(const S& o : ftn_list_dir(g_dir + "OUT"))         /* still waiting: it may not arrive after this */
      {
         S t, path = g_dir + "OUT" + SEP + o;
         if(fedi_read(path, t) && t.find(mj::quote(url + "#create")) != S::npos) remove(path.c_str());
      }
      queue(f.inbox, "taking back a message in " + f.handle, fedi_delete_json(g, id, f.actor));
   }
   return true;
}

/* what pbxtoss calls it in the echo: an answer from another board has that */
static S ownMsgId(Message& m, const Bridge& b) { FtnAddr a; a.parse(b.addr); return ftn_own_msgid(m, b.tag, a); }

static bool sendOut(const FediState& f)
{
   MsgArea ma;
   if(!ma.read(f.area)) return true;
   const long long now = time(nullptr), from = std::max(f.since, now - OUT_DAYS * 86400LL), old = jamTime(from) - 86400;
   const long long ready = jamTime(now) - (fedi_test() ? 0 : 120);         /* two minutes to think again */
   const Bridge *b = bridge(f.area);
   std::vector<long> v;
   long low = ma.lowMsg(), n = ma.highMsg();
   for(int k = 0; n >= low && n > 0 && k < 20000; n--, k++)
   {
      Message m;
      if(!m.read(n, f.area) || m.num != n) continue;
      if(m.arrived > 86400 && (long long)m.arrived < old) break;
      if((long long)m.arrived > ready || !(m.testFlag(MSGATTR_LOCAL) || (b && m.testFlag(MSGATTR_ECHOMAIL))) || m.testFlag(MSGATTR_DELETED) || m.testFlag(MSGATTR_PRIVATE)) continue;
      const long long w = written(m);
      if(w <= from || w > now + 86400 || (m.testFlag(MSGATTR_LOCAL) && g_sent.count(localId(m.from, stamp(m))))) continue;
      v.push_back(n);
   }
   std::reverse(v.begin(), v.end());                /* oldest first: an answer after what it answers */
   int sent = 0;
   for(long num : v)
   {
      Message m;
      std::vector<S> kl;
      FediOut o;
      S handle;
      if(!m.read(num, f.area) || m.num != num || !m.msgBase()->readKludges(m, kl)) continue;
      const S msgid = value(kl, "MSGID"), cs = charset(kl);
      const bool theirs = b && !msgid.empty() && foreign(m, kl);        /* without a MSGID nobody could tell it from another one */
      if(theirs)
      {
         o.id = foreignId(b->tag, msgid);
         if(g_sent.count(o.id)) continue;
         o.text = bodyOf(m, cs, false);
         bool back = false;                         /* our own, sent again by something that made a new message of it */
         for(size_t p = 0; p < o.text.size() && !back;)
         {
            size_t e = o.text.find('\n', p); if(e == S::npos) e = o.text.size();
            if(e - p > 10 && !fedi_url_host(o.text.substr(p, e - p)).empty() && findMsg(f.area, o.text.substr(p, e - p))) back = true;
            p = e + 1;
         }
         const size_t at = o.text.rfind("\n * Origin: ");
         S origin = at == S::npos ? S() : o.text.substr(at + 12);
         FtnAddr a;
         const size_t par = origin.rfind('('), end = par == S::npos ? par : origin.find(')', par);
         if(back || (end != S::npos && a.parse(origin.substr(par + 1, end - par - 1)) && g_ftn.isOurs(a))) continue;
         handle = foreignName(m.from);
         o.board = at == S::npos ? "another board" : origin.substr(0, origin.find('\n')).substr(0, 160);
         o.text = bodyOf(m, cs, true);
      }
      else if(!msgid.empty() || !m.testFlag(MSGATTR_LOCAL) || !callerName(m.from, handle)) continue;       /* from elsewhere, or not a caller's */
      if(sent >= OUT_RUN) { say("%s: more than %d messages, the rest goes with the next run", f.handle.c_str(), OUT_RUN); break; }
      if(!theirs) { o.id = localId(m.from, stamp(m)); o.board = g.title; o.text = bodyOf(m, "cp437", b != nullptr); }
      o.group = f.actor; o.handle = to_utf8(handle, theirs ? cs : S("cp437"));
      o.subject = to_utf8(m.subj, theirs ? cs : S("cp437")); o.reply = theirs ? echoAnswers(f.area, value(kl, "REPLY")) : answers(m, f.area);
      o.when = std::min(written(m), now);
      if(o.text.empty()) continue;
      if(o.subject.empty() && o.reply.empty()) o.subject = "(no subject)";
      if(!addSent(o.id, f.actor, theirs ? msgid : b ? ownMsgId(m, *b) : S()) || !fedi_write(fedi_object_file(g_dir, o.id), fedi_object_json(g, o)) ||
         !queue(f.inbox, "a message of " + handle + " to " + f.handle, fedi_create_json(g, o))) { say("!can't write in DATA\\FEDI"); return false; }
      sent++;
   }
   return true;
}

/* the word post or bridge in PBX.INI: from now on, never what is there already */
static bool posting(bool fresh)
{
   for(const FediFollow& f : g.follow)
   {
      const Bridge *b = f.bridge ? bridge(f.area) : nullptr;
      S t;
      if(!b) continue;
      fedi_read(g_dir + "BRIDGED.TXT", t);
      if(("\n" + t).find("\n" + bridgeKey(b->tag, f.handle)) == S::npos && !fedi_write(g_dir + "BRIDGED.TXT", t + bridgeKey(b->tag, f.handle))) return false;
   }
   for(FediState& s : g_state)
   {
      bool want = false;
      for(const FediFollow& f : g.follow) if(f.handle == s.handle) want = f.post;
      if(!want) { if(s.since) say("%s: what callers write stays here from now on", s.handle.c_str()); s.since = 0; }
      else if(!s.since || fresh) { s.since = time(nullptr); say("%s: what callers write in area %d from now on goes there", s.handle.c_str(), s.area); }
   }
   return true;
}

/* ------------------------------------------------------------------ */

/* a new id each time: Lemmy throws away what has one it saw before.  Who follows whom
   is what counts there, so asking again never makes a second follow */
static S follow(const FediState& s, bool undo)
{
   const S id = s.followId + (undo || !s.again ? S() : "-" + std::to_string(s.again));
   S f = "{\"@context\":\"https://www.w3.org/ns/activitystreams\",\"id\":" + mj::quote(id) + ",\"type\":\"Follow\",\"actor\":" + mj::quote(g.actor()) +
         ",\"to\":[" + mj::quote(s.actor) + "],\"object\":" + mj::quote(s.actor) + "}";
   if(!undo) return f;
   return "{\"@context\":\"https://www.w3.org/ns/activitystreams\",\"id\":" + mj::quote(s.followId + "-undo") + ",\"type\":\"Undo\",\"actor\":" + mj::quote(g.actor()) +
          ",\"to\":[" + mj::quote(s.actor) + "],\"object\":" + f + "}";
}

/* PBX.INI against what we follow */
static int follows()
{
   int bad = 0;
   long long now = time(nullptr);
   for(size_t i = 0; i < g_state.size();)
   {
      FediState& s = g_state[i];
      const FediFollow *want = nullptr;
      for(const FediFollow& f : g.follow) if(f.handle == s.handle) want = &f;
      if(want)
      {
         if(want->area != s.area) { say("%s: from now on in area %d", s.handle.c_str(), want->area); s.area = want->area; }
         i++;
         continue;
      }
      say("%s: not in PBX.INI any more, we stop following it", s.handle.c_str());
      queue(s.inbox, "no longer following " + s.handle, follow(s, true));
      g_state.erase(g_state.begin() + long(i));
   }
   for(const FediFollow& f : g.follow)
   {
      bool have = false;
      for(const FediState& s : g_state) if(s.handle == f.handle) have = true;
      if(have) continue;
      FediState s;
      S title, why;
      if(!lookUp(f.handle, s, title, why, true)) { say("!%s: %s", f.handle.c_str(), why.c_str()); bad++; continue; }
      s.area = f.area; s.state = "asked"; s.asked = now;
      s.followId = g.base() + "/fedi/follow/" + fedi_sha256_hex(s.actor + std::to_string(now)).substr(0, 24);
      /* kept first: their answer can come before the request ends */
      g_state.push_back(s);
      if(!fedi_save(g_dir, g_state) || !queue(s.inbox, "asking to follow " + s.handle, follow(s, false))) { say("!can't write in DATA\\FEDI"); return bad + 1; }
      say("%s (%s) into area %d", s.handle.c_str(), utf8_to_cp437(title.substr(0, 60)).c_str(), s.area);
   }
   return bad;
}

/* no answer: again after 15 minutes, 45, about 2 hours, 7, 20, then every 3 days.  A Lemmy
   server loses its first answer to a board that it didn't know yet */
static void askAgain()
{
   const long long now = time(nullptr);
   for(FediState& s : g_state)
   {
      if(s.state != "asked") continue;
      long long wait = 900;
      for(int i = 0; i < s.again && wait < 3 * 86400; i++) wait *= 3;
      if(now - s.asked < std::min(wait, 3 * 86400LL)) continue;
      bool waiting = false;                         /* the last one didn't even get there: sendAll goes on with it */
      for(const S& f : ftn_list_dir(g_dir + "OUT"))
      {
         S t;
         if(fedi_read(g_dir + "OUT" + SEP + f, t) && t.find("\"" + s.followId) != S::npos) waiting = true;
      }
      if(waiting) continue;
      s.asked = now; s.again++;
      queue(s.inbox, "asking " + s.handle + " again", follow(s, false));
   }
}

static void newKey()
{
   S h;
   if(!fedi_read(g_dir + "NEWKEY.TXT", h)) return;
   remove((g_dir + "NEWKEY.TXT").c_str());
   h = h.substr(0, h.find('\n'));
   for(FediState& s : g_state)
   {
      if(s.handle != h) continue;
      FediState n; S title, why;
      if(!lookUp(h, n, title, why, true)) { say("!%s sent something with a wrong signature; %s", h.c_str(), why.c_str()); return; }
      if(n.actor != s.actor) { say("!%s has another address now: take it out of PBX.INI for one run to follow the new one", h.c_str()); return; }
      if(n.key != s.key || n.keyId != s.keyId) say("%s has a new key", h.c_str());
      s.key = n.key; s.keyId = n.keyId; s.inbox = n.inbox; s.outbox = n.outbox;
   }
}

static int run(int argc, char **argv)
{
   pbx_log_args(argc, argv);
   S sysDir, sysDos, what;
   for(int i = 1; i < argc; i++)
   {
      S a = argv[i];
      if(a.size() > 2 && a[0] == '-' && toupper((unsigned char)a[1]) == 'D') sysDir = a.substr(2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'S') sysDos = a.substr(2);
      else if((a == "check" || a == "status") && what.empty()) what = a;
      else
      {
         printf("pbxfedi %s - PB-X on the fediverse\nusage: pbxfedi [-D<dir>] [check | status]\n"
                "  check:  look at the settings and at what would be followed, tell nobody\n"
                "  status: what we follow\nsettings: pbxcfg, Networks, Fediverse; docs/FEDIVERSE.md\n", PBX_VERSION);
         return 0;
      }
   }
   if(sysDir.empty()) { char c[1024]; if(getcwd(c, sizeof c)) sysDir = c; }
   if(!sysDir.empty() && sysDir.back() != '/' && sysDir.back() != '\\') sysDir += SEP;
   if(chdir(sysDir.c_str()) != 0) { fprintf(stderr, "pbxfedi: can't change to %s\n", sysDir.c_str()); return 2; }
#ifdef _WIN32
   if(sysDos.empty()) sysDos = sysDir;
#else
   if(sysDos.empty()) { sysDos = "C:\\PB\\"; pbx_map_dir("C:\\PB", sysDir.c_str()); }
#endif
   if(sysDos.back() != '\\') sysDos += '\\';
   PbxSettings st;
   pbx_set_data_dir(sysDos.c_str());
   if(!st.load(sysDos.c_str())) { fprintf(stderr, "pbxfedi: can't read PBX.INI\n"); return 2; }       /* or it would stop following everything */
   pbx_dbg_init(sysDos.c_str(), "PBXFEDI");
   S data = pbx_data_dir() ? pbx_data_dir() : sysDir;
   if(data.back() != '/' && data.back() != '\\') data += SEP;
   g_dir = data + "FEDI" + SEP;
   strcpy(syspath, sysDos.c_str());
   static QuietConsole console;
   pbx_session_console = &console;
   readconfig();
   g = fedi_config(st, cp437_to_utf8(cfg.bbsname));
   fedi_same_name(g, g_dir);
   if(!g.on) { say("The fediverse is switched off (pbxcfg, Networks, Fediverse)"); return what.empty() ? 0 : 1; }
   if(!g.wrong.empty()) { say("!PBX.INI [Fediverse]: %s", g.wrong.c_str()); return 1; }

   if(what.empty())
   {
      ftn_mkdirs(data + "FEDI"); ftn_mkdirs(g_dir + "IN"); ftn_mkdirs(g_dir + "OUT"); ftn_mkdirs(g_dir + "P");
      g_log = fopen((g_dir + "PBXFEDI.LOG").c_str(), "a");
      if(g_log && ftell(g_log) > 1000000) { fclose(g_log); remove((g_dir + "PBXFEDI.OLD").c_str()); rename((g_dir + "PBXFEDI.LOG").c_str(), (g_dir + "PBXFEDI.OLD").c_str()); g_log = fopen((g_dir + "PBXFEDI.LOG").c_str(), "a"); }
   }
   if(!fedi_load(g_dir, g_state)) { say("!can't read FOLLOWS.TXT"); return 2; }
   if(what == "status")
   {
      printf("%s@%s\n", g.name.c_str(), g.host.c_str());
      for(const FediState& s : g_state) printf("  %-40s area %-5d %s%s\n", s.handle.c_str(), s.area, s.state.c_str(), s.since ? ", callers can post" : "");
      printf("  waiting: %d in, %d out\n", int(ftn_list_dir(g_dir + "IN").size()), int(ftn_list_dir(g_dir + "OUT").size()));
      return 0;
   }
   pbx_session_start(sysDos.c_str());
   struct End { ~End() { pbx_session_end(); if(g_log) fclose(g_log); g_log = nullptr; } } end;
   std::set<int> bad;
   int wrong = 0;
   for(const FediFollow& f : g.follow) { S why; if(!areaOk(st, f, why)) { say("!%s: area %d: %s", f.handle.c_str(), f.area, why.c_str()); bad.insert(f.area); wrong++; } }
   if(what == "check")
   {
      printf("The board's account: %s@%s\n", g.name.c_str(), g.host.c_str());
      for(const FediFollow& f : g.follow)
      {
         FediState s; S title, why;
         /* unsigned: before the first run nobody knows us */
         if(lookUp(f.handle, s, title, why, !fedi_public_pem(g_dir).empty())) printf("  %s: %s, into area %d%s\n", f.handle.c_str(), utf8_to_cp437(title.substr(0, 60)).c_str(), f.area, f.bridge ? "; a bridge: both ways, linked boards too" : f.post ? "; what callers write there goes out" : "");
         else { printf("  %s: %s\n", f.handle.c_str(), why.c_str()); wrong++; }
      }
      return wrong ? 1 : 0;
   }
   S lock = g_dir + "PBXFEDI.RUN";
   FtnLock locked(lock);
   if(!locked.ok) { say("!another pbxfedi is running (or left %s.bsy)", lock.c_str()); return 3; }
   if(!fedi_load(g_dir, g_state)) { say("!can't read FOLLOWS.TXT"); return 2; }
   if(chdir(g_dir.c_str())) { say("!can't use %s", g_dir.c_str()); return 2; }          /* its own MSGTMP */

   if(g.follow.empty() && g_state.empty()) { say("Nothing to follow yet: add one in pbxcfg (Networks, Fediverse)"); return 0; }
   S why;
   bool fresh = !ftn_exists(g_dir + "BOARD.KEY");            /* without the key or SENT.TXT nobody knows what went out before */
   if(!fedi_make_key(g_dir, why)) { say("!%s", why.c_str()); return 2; }
   if(!ftn_exists(g_dir + "ACTOR.TXT") && !fedi_write(g_dir + "ACTOR.TXT", g.name + "@" + g.host + "\r\n")) { say("!can't write in DATA\\FEDI"); return 2; }
   {
      std::vector<FediFollow> ok;                   /* an area that can't be used: nothing new for it, nothing stops either */
      for(const FediFollow& f : g.follow) { bool old = false; for(const FediState& s : g_state) if(s.handle == f.handle) old = true; if(old || !bad.count(f.area)) ok.push_back(f); }
      g.follow = ok;
   }
   if(!fedi_read(g_dir + "BOARD.KEY", g_secret)) { say("!can't read BOARD.KEY"); return 2; }
   g_secret = fedi_sha256_hex(g_secret);
   if(!loadSent())
   {
      if(ftn_exists(g_dir + "SENT.TXT") || !fedi_write(g_dir + "SENT.TXT", "")) { say("!can't use SENT.TXT"); return 2; }
      fresh = true;
   }
   loadSeen();
   newKey();
   wrong += follows();
   takeIn(bad, true);
   askAgain();
   for(FediState& s : g_state) if(s.state == "following" && !s.first && !bad.count(s.area)) s.first = firstPosts(s);
   if(!takeIn(bad, false)) wrong++;
   if(!posting(fresh)) { say("!can't write in DATA\\FEDI"); return 2; }
   if(!fedi_save(g_dir, g_state)) { say("!can't write FOLLOWS.TXT"); return 1; }            /* before anything goes out: since when */
   for(const FediState& s : g_state)
      if(s.state == "following" && !bad.count(s.area) && (!takeBack(s) || (s.since && !sendOut(s)))) wrong++;
   if(!fedi_save(g_dir, g_state)) { say("!can't write FOLLOWS.TXT"); wrong++; }
   if(g_mail) pbx_ftn_signal("FTNPOST.SEM");           /* as when a caller wrote it: pbxd sends it as FTN.INI says */
   sendAll();
   return wrong ? 1 : 0;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxfedi", run, argc, argv, [](const std::string& s) { say("%s", s.c_str()); }); }
