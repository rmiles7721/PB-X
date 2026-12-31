/*
 * pbxfedi.cpp - PB-X on the fediverse: follows message areas of other boards
 *
 * The areas and communities of PBX.INI ([Fediverse] Follow = <area> <name@host>)
 * are followed from the board's own account; what they send (pbxweb takes it in)
 * is posted in a local area here.  From the schedule, every few minutes.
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
#include "pbx_dbglog.hpp"
#include "pbx_version.h"
#include "article.hpp"
#include "ftnarc.hpp"
#include "http.hpp"
#include "fedicore.hpp"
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

/* only a local area that goes nowhere: nothing from here may get into a network */
static bool areaOk(const PbxSettings& st, int num, S& why)
{
   MsgArea ma;
   if(!ma.read(num) || !ma.name[0]) { why = "there is no such area"; return false; }
   if(ma.msgKind != MSG_LOCAL) { why = "that is a network area; it must be a local one"; return false; }
   if(ma.msgBaseType != MSGBASE_JAM) { why = "it must be a JAM area"; return false; }
   if(atoi(st.get("Email", "MailArea", "0").c_str()) == num) { why = "that is the area for email"; return false; }
   for(const S& s : st.sections())
      if(s.compare(0, 3, "QWK") == 0 || s.compare(0, 4, "News") == 0)
         for(const S& a : st.getAll(s.c_str(), "Area")) if(atoi(a.c_str()) == num) { why = "[" + s + "] sends that area to a network"; return false; }
   return true;
}

static S msgId(const S& uri) { return uri.size() <= 100 ? uri : "fedi:" + fedi_sha256_hex(uri).substr(0, 40); }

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
         for(const S& l : kl) if(l.compare(0, 7, "MSGID: ") == 0) m.insert({ l.substr(7), msg.num });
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

static void put(char *to, size_t n, const S& s) { snprintf(to, n, "%s", s.substr(0, n - 1).c_str()); }

/* 1 = posted, 0 = had it, -1 = can't write now */
static int post(const FediState& f, const FediPost& p)
{
   S key = seenKey(f.actor, p.id);
   if(g_seen.count(key)) return 0;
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
   put(m.from, sizeof m.from, utf8_to_cp437(p.from));
   put(m.to, sizeof m.to, to);
   put(m.subj, sizeof m.subj, subj);
   time_t w = time_t(p.when);
   struct tm lt = *localtime(&w);
   m.postDate.set(lt.tm_mday, lt.tm_mon + 1, lt.tm_year + 1900);
   m.postTime.set(lt.tm_hour, lt.tm_min, lt.tm_sec);
   S out = "\1MSGID: " + msgId(p.id) + "\r" + (p.reply.empty() ? S() : "\1REPLY: " + msgId(p.reply) + "\r") + "\1PID: PB-X pbxfedi " PBX_VERSION "\r\1CHRS: CP437 2\r";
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
   FILE *o = fopen(pbx_msgtmp.c_str(), "wb");
   if(!o) { say("!can't write MSGTMP"); return -1; }
   bool ok = fwrite(out.data(), 1, out.size(), o) == out.size();
   ok = fclose(o) == 0 && ok;
   /* noted first: a stop between the two loses one message, never posts it twice */
   if(!ok || !addSeen(key)) { remove(pbx_msgtmp.c_str()); say("!can't write in DATA\\FEDI"); return -1; }
   long n = m.msgBase()->appendMsg(m);
   remove(pbx_msgtmp.c_str());
   if(n < 1) { say("!%s: can't write in area %d", p.id.c_str(), f.area); return 0; }
   g_ids[f.area][msgId(p.id)] = n;
   if(up) { Message mine; if(mine.read(n, f.area)) mine.addReply(parent); }
   return 1;
}

static void drop(const FediState& f, const FediPost& p)
{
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
      if((type == "Accept" || type == "Reject") != answers) continue;
      if(answers)
      {
         const mj::Value& o = a["object"];
         S id = o.type == mj::Value::String ? o.s : o["id"].str();
         if(id == s->followId)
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
      else if(s->state == "asked") continue;        /* their Accept is still on its way */
      remove(path.c_str());
   }
   for(auto& c : count) say("%s: %d new", c.first.c_str(), c.second);
   return ok;
}

/* ------------------------------------------------------------------ */

static S follow(const FediState& s, bool undo)
{
   S f = "{\"@context\":\"https://www.w3.org/ns/activitystreams\",\"id\":" + mj::quote(s.followId) + ",\"type\":\"Follow\",\"actor\":" + mj::quote(g.actor()) +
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
         if(s.state == "asked" && now - s.asked > 3 * 86400) { s.asked = now; queue(s.inbox, "asking " + s.handle + " again", follow(s, false)); }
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
      ftn_mkdirs(data + "FEDI"); ftn_mkdirs(g_dir + "IN"); ftn_mkdirs(g_dir + "OUT");
      g_log = fopen((g_dir + "PBXFEDI.LOG").c_str(), "a");
      if(g_log && ftell(g_log) > 1000000) { fclose(g_log); remove((g_dir + "PBXFEDI.OLD").c_str()); rename((g_dir + "PBXFEDI.LOG").c_str(), (g_dir + "PBXFEDI.OLD").c_str()); g_log = fopen((g_dir + "PBXFEDI.LOG").c_str(), "a"); }
   }
   if(!fedi_load(g_dir, g_state)) { say("!can't read FOLLOWS.TXT"); return 2; }
   if(what == "status")
   {
      printf("%s@%s\n", g.name.c_str(), g.host.c_str());
      for(const FediState& s : g_state) printf("  %-40s area %-5d %s\n", s.handle.c_str(), s.area, s.state.c_str());
      printf("  waiting: %d in, %d out\n", int(ftn_list_dir(g_dir + "IN").size()), int(ftn_list_dir(g_dir + "OUT").size()));
      return 0;
   }
   pbx_session_start(sysDos.c_str());
   struct End { ~End() { pbx_session_end(); if(g_log) fclose(g_log); g_log = nullptr; } } end;
   std::set<int> bad;
   int wrong = 0;
   for(const FediFollow& f : g.follow) { S why; if(!areaOk(st, f.area, why)) { say("!%s: area %d: %s", f.handle.c_str(), f.area, why.c_str()); bad.insert(f.area); wrong++; } }
   if(what == "check")
   {
      printf("The board's account: %s@%s\n", g.name.c_str(), g.host.c_str());
      for(const FediFollow& f : g.follow)
      {
         FediState s; S title, why;
         /* unsigned: before the first run nobody knows us */
         if(lookUp(f.handle, s, title, why, !fedi_public_pem(g_dir).empty())) printf("  %s: %s, into area %d\n", f.handle.c_str(), utf8_to_cp437(title.substr(0, 60)).c_str(), f.area);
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
   if(!fedi_make_key(g_dir, why)) { say("!%s", why.c_str()); return 2; }
   if(!ftn_exists(g_dir + "ACTOR.TXT") && !fedi_write(g_dir + "ACTOR.TXT", g.name + "@" + g.host + "\r\n")) { say("!can't write in DATA\\FEDI"); return 2; }
   {
      std::vector<FediFollow> ok;                   /* an area that can't be used: nothing new for it, nothing stops either */
      for(const FediFollow& f : g.follow) { bool old = false; for(const FediState& s : g_state) if(s.handle == f.handle) old = true; if(old || !bad.count(f.area)) ok.push_back(f); }
      g.follow = ok;
   }
   loadSeen();
   newKey();
   wrong += follows();
   takeIn(bad, true);
   for(FediState& s : g_state) if(s.state == "following" && !s.first && !bad.count(s.area)) s.first = firstPosts(s);
   if(!takeIn(bad, false)) wrong++;
   if(!fedi_save(g_dir, g_state)) { say("!can't write FOLLOWS.TXT"); wrong++; }
   sendAll();
   return wrong ? 1 : 0;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxfedi", run, argc, argv, [](const std::string& s) { say("%s", s.c_str()); }); }
