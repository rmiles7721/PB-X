/*
 * pbxweb - PB-X: the pages of the board's web site
 *
 * Started and watched by pbxd ([Web] in PBX.INI).  pbxd owns the ports: it
 * does TLS, the allow / deny lists, bans and limits and the web terminal's
 * callers, and passes every other request on to this program, on a local port,
 * with a key only the two know (environment PBXWEB_KEY) and the caller's
 * address.  Pages are the files in WEB\PAGES (template.hpp), everything in
 * WEB\WWW is given as it is.
 *
 *   pbxweb -D<dir> -P<port>
 *
 * docs/WEB.md.  Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_MsgBase
#define Use_LinkedList
#include "pbx_desc.hpp"
#include "pbx_dbglog.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <sys/stat.h>
#include "netconn.hpp"
#include "proboard.hpp"
#include "pbx_areaorder.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_socialflag.hpp"
#include "pbx_msgc.hpp"
#include "pbx_upload.hpp"
#include "pbx_hold.hpp"
#include "pbx_callerset.hpp"
#include "bbsdata.hpp"
#include "pbx_dbglog.hpp"
#include "pbx_reload.hpp"
#include "pbx_watch.hpp"
#include "pbx_badges.hpp"
#include "pbx_hooks.hpp"
#include "pbx_social.hpp"
#include "pbx_public.hpp"
#include "bbsfiles.hpp"
#include "ansiscreen.hpp"
#include "template.hpp"
#include "webos.hpp"
#include "wiki.hpp"
#include "fedicore.hpp"
#include "pbx_rssfeed.hpp"
#include "pbx_themes.hpp"
#ifdef _WIN32
#  include <direct.h>
#  define chdir _chdir
#else
#  include <unistd.h>
#endif
#undef min
#undef max

typedef std::string S;
bool is_freefile(char *fname);
bool file_in_index(FileName fn);
std::string pbx_userx_get(const std::string& key, const std::string& def);
void pbx_userx_set(const std::string& key, const std::string& value);
extern int num_limits;

static std::mutex g_bbs;                 /* the message / user code: one request at a time */
static std::atomic<bool> g_stop(false);

/* ------------------------------------------------------------------ */
/* settings, log                                                       */
/* ------------------------------------------------------------------ */

struct WebSettings
{
   S name, sysop, host, root, pages, key, logFile, termName;
   bool guestLists = true, loginTls = true, messages = true, files = true, post = true, termFirst = false;
   int level = 0, sessionMinutes = 60, perPage = 40, linesPerPage = 100;
   int emailArea = 0;
   bool uploads = true, signUp = false;
   int uploadLevel = 0, uploadArea = 0, signUpsPerDay = 3;
   long long uploadMost = 50LL << 20;
   bool wiki = false, watch = false;
   int wikiLevel = 25, wikiPerHour = 30;
};
/* the ones in use.  New ones are a new object; the old one stays, requests may still be reading it */
static std::atomic<const WebSettings *> g_settings(new WebSettings);
static const WebSettings& g() { return *g_settings; }

static bool yes(const S& v, bool d) { return v.empty() ? d : strchr("YyTt1", v[0]) != nullptr; }
static S lower(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static S U(const char *s) { return cp437_to_utf8_web(s); }
static S U(const S& s) { return cp437_to_utf8_web(s); }
static bool same(const char *a, const S& b) { return !strcasecmp(a, b.c_str()); }

static void wlog(const char *fmt, ...)
{
   static std::mutex mx;
   char b[800], t[32];
   va_list va; va_start(va, fmt); vsnprintf(b, sizeof b, fmt, va); va_end(va);
   for(char *p = b; *p; p++) if((unsigned char)*p < 32) *p = '?';       /* nothing a visitor sends can fake a line */
   time_t now = time(nullptr);
   std::lock_guard<std::mutex> l(mx);
   strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S", localtime(&now));
   if(FILE *f = fopen(g().logFile.c_str(), "ab")) { fprintf(f, "%s  %s\r\n", t, b); fclose(f); }
}

/* ------------------------------------------------------------------ */
/* requests                                                            */
/* ------------------------------------------------------------------ */

struct Req
{
   S method, path, peer, host;
   bool tls = false;
   std::map<S, S> h, q, form, cookie;
   S upTemp, upName;                   /* a file that came with the form: where it is, its name (UTF-8) */
   long long upSize = 0;
   bool upTooBig = false;
   S arg(const S& k) const { auto i = form.find(k); if(i != form.end()) return i->second; i = q.find(k); return i == q.end() ? "" : i->second; }
   long num(const S& k, long d = 0) const { S v = arg(k); return v.empty() ? d : atol(v.c_str()); }
};
struct Resp
{
   int code = 200;
   S type = "text/html; charset=utf-8", body, extra;
   S file, fileName;                   /* a file to send (host path) */
   long long fileSize = 0;
   bool cache = false;
};

struct Session
{
   S user, csrf, peer, pwMark;
   long record = -1;
   time_t last = 0;
   bool needCode = false;              /* password right, the authenticator code still to come */
   int codeTries = 0;
};
static std::map<S, Session> g_sess;
static std::mutex g_sessMx;

static S randomHex(int bytes)
{
   std::random_device rd;
   S o; char b[4];
   for(int i = 0; i < bytes; i++) { snprintf(b, sizeof b, "%02x", unsigned(rd() & 0xFF)); o += b; }
   return o;
}

static S urlDecode(const S& s, bool plus = true)
{
   S o;
   for(size_t i = 0; i < s.size(); i++)
      if(s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2]))
      { o += char(strtol(s.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2; }
      else o += (plus && s[i] == '+') ? ' ' : s[i];
   return o;
}
static S urlEncode(const S& s)
{
   S o; char b[8];
   for(unsigned char c : s) if(isalnum(c) || strchr("-_.~", c)) o += char(c); else { snprintf(b, sizeof b, "%%%02X", c); o += b; }
   return o;
}
static void parseForm(const S& s, std::map<S, S>& m)
{
   size_t i = 0;
   while(i < s.size())
   {
      size_t e = s.find('&', i); if(e == S::npos) e = s.size();
      S kv = s.substr(i, e - i);
      size_t q = kv.find('=');
      if(!kv.empty()) m[urlDecode(kv.substr(0, q))] = q == S::npos ? "" : urlDecode(kv.substr(q + 1));
      i = e + 1;
   }
}

/* ------------------------------------------------------------------ */
/* pages                                                               */
/* ------------------------------------------------------------------ */

static S pageFile(const S& name)
{
   S d;
   for(char c : name) if(!isalnum((unsigned char)c) && c != '_' && c != '-') return "";
   bbs_read_file(bbs_host(g().pages + name + ".HTML"), d);
   return d;
}

static void page(Resp& r, const S& name, Vars& v, Session *se)
{
   v["bbs"] = g().name;
   v["sysop"] = g().sysop;
   v["page"] = name;
   {
      static const std::map<S, S> under = { { "areas", "messages" }, { "list", "messages" }, { "read", "messages" }, { "post", "messages" }, { "fileareas", "files" }, { "search", "files" }, { "upload", "files" }, { "signup", "login" }, { "code", "login" }, { "callers", "home" }, { "wikiedit", "wiki" }, { "wikihistory", "wiki" }, { "wikidiff", "wiki" }, { "wikilist", "wiki" } };
      auto u = under.find(name);
      v["at_" + (u == under.end() ? name : u->second)] = "1";              /* the menu shows where the visitor is */
   }
   v["host"] = g().host;
   v["year"] = [] { time_t t = time(nullptr); char b[8]; strftime(b, sizeof b, "%Y", localtime(&t)); return S(b); }();
   if(g().messages) v["has_messages"] = "1";
   if(g().files) v["has_files"] = "1";
   if(g().signUp) v["can_sign_up"] = "1";
   if(g().wiki) v["has_wiki"] = "1";
   if(g().watch) v["has_watch"] = "1";
   if(se && !se->needCode) { v["user"] = U(se->user); v["csrf"] = se->csrf; }
   if(g().guestLists || (se && !se->needCode)) v["lists"] = "1";
   S t = pageFile(name);
   if(t.empty()) { r.code = 500; r.type = "text/plain; charset=utf-8"; r.body = "The page " + name + ".html is missing in WEB\\PAGES.\n"; return; }
   v["content"] = template_fill(t, v, pageFile);
   S l = pageFile("layout");
   r.body = l.empty() ? v["content"] : template_fill(l, v, pageFile);
}

static void message(Resp& r, int code, const S& text, Session *se)      /* the page "message": a line for the visitor */
{
   Vars v;
   /* the texts are in WEB\PAGES\TEXTS.INI (name = text) so every one can be changed */
   v["text"] = text;
   v["title"] = "";
   page(r, "message", v, se);
   r.code = code;
}

static S text(const char *name)
{
   static std::mutex mx;
   static std::map<S, S> t;
   static time_t read = 0;
   std::lock_guard<std::mutex> l(mx);
   if(time(nullptr) - read > 30)
   {
      read = time(nullptr);
      t.clear();
      S d;
      bbs_read_file(bbs_host(g().pages + "TEXTS.INI"), d);
      size_t i = 0;
      while(i < d.size())
      {
         size_t e = d.find('\n', i); if(e == S::npos) e = d.size();
         S line = bbs_trim(d.substr(i, e - i));
         i = e + 1;
         size_t q = line.find('=');
         if(line.empty() || line[0] == ';' || q == S::npos) continue;
         t[lower(bbs_trim(line.substr(0, q)))] = bbs_trim(line.substr(q + 1));
      }
   }
   auto it = t.find(lower(name));
   if(it != t.end()) return it->second;
   if(!strcmp(name, "NotVerified")) return "Internet mail is only for callers with a verified email address. Verify yours on the BBS, then send this again. Mail to other callers here works without it.";      /* a TEXTS.INI from before */
   return name;
}

static void redirect(Resp& r, const S& to) { r.code = 303; r.extra += "Location: " + to + "\r\n"; r.body.clear(); }

/* ------------------------------------------------------------------ */
/* the visitor's account                                               */
/* ------------------------------------------------------------------ */



/* g_bbs held: `user` becomes this visitor (nobody: level 0, no flags) */
static bool become(Session *se) { return se && !se->needCode ? become(se->record, se->user, se->pwMark, g().level) : become(-1, "", "", 0); }


/* wrong logins from one address: after 10 in 15 minutes it waits */
static std::map<S, std::vector<time_t>> g_fails;
static bool tooMany(const S& ip)
{
   std::lock_guard<std::mutex> l(g_sessMx);
   auto& v = g_fails[ip];
   time_t now = time(nullptr);
   v.erase(std::remove_if(v.begin(), v.end(), [&](time_t t) { return now - t > 900; }), v.end());
   return v.size() >= 10;
}
static void failed(const S& ip, Resp& r)
{
   { std::lock_guard<std::mutex> l(g_sessMx); g_fails[ip].push_back(time(nullptr)); if(g_fails.size() > 5000) g_fails.clear(); }
   r.extra += "X-PBX-Login-Failed: 1\r\n";              /* pbxd counts it for its bans */
}

static bool otherSite(const Req& q)      /* a form sent from another web site */
{
   auto o = q.h.find("origin");
   return o != q.h.end() && o->second != "null" && o->second.find("://") != S::npos && lower(o->second.substr(o->second.find("://") + 3)) != lower(q.host);
}

static void startSession(const Req& q, Resp& r, User& u, bool needCode)
{
   Session s;
   s.user = u.name; s.record = u.record; s.csrf = randomHex(16); s.peer = q.peer; s.last = time(nullptr); s.pwMark = pwMark(u); s.needCode = needCode;
   S id = randomHex(32);
   {
      std::lock_guard<std::mutex> l(g_sessMx);
      time_t now = time(nullptr);
      for(auto i = g_sess.begin(); i != g_sess.end();) if(now - i->second.last > g().sessionMinutes * 60L) i = g_sess.erase(i); else ++i;
      if(g_sess.size() > 2000) g_sess.clear();
      g_sess[id] = s;
   }
   r.extra += "Set-Cookie: pbxweb=" + id + "; Path=/; HttpOnly; SameSite=Lax" + (q.tls ? "; Secure" : "") + "\r\n";
}

static void login(const Req& q, Resp& r, Session *se)
{
   Vars v;
   S back = q.arg("back");
   if(back.empty() || back[0] != '/' || back.compare(0, 2, "//") == 0 || back.find_first_of("\\\r\n") != S::npos) back = "/";
   v["back"] = back;
   const bool here = q.peer == "127.0.0.1" || q.peer == "::1";          /* on this computer nothing goes over a wire */
   if(g().loginTls && !q.tls && !here) { message(r, 403, text("LoginNeedsTls"), nullptr); return; }
   if(q.method != "POST") { page(r, "login", v, se); return; }
   if(otherSite(q)) { message(r, 403, text("WrongSite"), nullptr); return; }
   if(tooMany(q.peer)) { message(r, 429, text("TooManyLogins"), nullptr); return; }
   S name = bbs_trim(utf8_to_cp437_web(q.arg("name"))), pw = utf8_to_cp437_web(q.arg("password"));
   if(name.size() > 35 || pw.size() > 100) { name.clear(); }
   User u;
   bool found = false;
   {
      std::lock_guard<std::mutex> l(g_bbs);
      char n[36]; snprintf(n, sizeof n, "%s", name.c_str());
      found = !name.empty() && (u.search(n) || u.search(n, TRUE, FALSE, TRUE)) && !(u.uFlags & UFLAG_DELETED);
   }
   bool ok = false;
   if(found) ok = u.checkPassword(pw.c_str());         /* slow on purpose: not under the lock */
   else { User x; x.setPassword("nobody"); }            /* the same time when there's no such user */
   if(ok && !mayLogin(u, g().level)) { wlog("%s: %s may not log in here (level, locked or local only)", q.peer.c_str(), u.name); message(r, 403, text("NoWebAccess"), nullptr); return; }
   if(!ok)
   {
      failed(q.peer, r);
      wlog("%s: wrong login as \"%s\"", q.peer.c_str(), name.c_str());
      if(found)
      {
         std::lock_guard<std::mutex> l(g_bbs);
         user = u; user_recnr = u.record;
         msgbase.open();
         pbx_count_wrong_password();
         msgbase.close();
      }
      std::this_thread::sleep_for(std::chrono::seconds(1));
      v["error"] = text("WrongLogin");
      v["name"] = q.arg("name").substr(0, 60);
      page(r, "login", v, nullptr);
      r.code = 401;
      return;
   }
   int tfa;
   {
      std::lock_guard<std::mutex> l(g_bbs);
      user = u; user_recnr = u.record;
      tfa = pbx_2fa_state();
      if(u.failedLogins && tfa != 1) { User w; if(w.read(u.record)) { w.setFailedLogins(0); w.write(FALSE); } }
   }
   if(tfa == 2) { message(r, 403, text("TwoFactorSetup"), nullptr); return; }
   startSession(q, r, u, tfa == 1);
   if(tfa == 1) { redirect(r, "/code?back=" + urlEncode(back)); return; }
   wlog("%s: %s logged in", q.peer.c_str(), u.name);
   redirect(r, back);
}

static void codePage(const Req& q, Resp& r, const S& id, Session *se)
{
   Vars v;
   S back = q.arg("back");
   if(back.empty() || back[0] != '/' || back.compare(0, 2, "//") == 0 || back.find_first_of("\\\r\n") != S::npos) back = "/";
   v["back"] = back;
   if(!se) { redirect(r, "/login"); return; }
   if(!se->needCode) { redirect(r, back); return; }
   if(q.method != "POST") { page(r, "code", v, nullptr); return; }
   bool ok = false;
   S code;
   for(char c : q.arg("code")) if(isdigit((unsigned char)c)) code += c;
   {
      std::lock_guard<std::mutex> l(g_bbs);
      User u;
      if(u.read(se->record) && same(u.name, se->user)) { user = u; user_recnr = se->record; ok = pbx_2fa_code_ok(code); if(ok && u.failedLogins) { u.setFailedLogins(0); u.write(FALSE); } }
   }
   std::lock_guard<std::mutex> l(g_sessMx);
   auto it = g_sess.find(id);
   if(it == g_sess.end()) { redirect(r, "/login"); return; }
   if(ok)
   {
      /* a new cookie: the one from before the code is worth nothing now */
      Session s = it->second; s.needCode = false;
      g_sess.erase(it);
      S nid = randomHex(32);
      g_sess[nid] = s;
      r.extra += "Set-Cookie: pbxweb=" + nid + "; Path=/; HttpOnly; SameSite=Lax" + (q.tls ? "; Secure" : "") + "\r\n";
      wlog("%s: %s logged in (with code)", q.peer.c_str(), s.user.c_str());
      redirect(r, back);
      return;
   }
   wlog("%s: wrong code for %s", q.peer.c_str(), it->second.user.c_str());
   r.extra += "X-PBX-Login-Failed: 1\r\n";
   if(++it->second.codeTries >= 3) { g_sess.erase(it); redirect(r, "/login"); return; }
   v["error"] = text("WrongCode");
   page(r, "code", v, nullptr);
   r.code = 401;
}

/* ------------------------------------------------------------------ */
/* signing up                                                          */
/* ------------------------------------------------------------------ */

/* the question on the page, by the key hidden in the form: each works once,
   for the address that got it, after 3 seconds and within an hour */
struct Asked { int answer = 0; time_t when = 0; S peer; };
static std::map<S, Asked> g_asked;
static std::map<S, std::vector<time_t>> g_signed;         /* accounts made from an address */

static void ask(Vars& v, const S& peer)
{
   std::random_device rd;
   Asked a;
   int x = 2 + int(rd() % 12), y = 1 + int(rd() % 9);
   a.answer = x + y; a.when = time(nullptr); a.peer = peer;
   S k = randomHex(16);
   std::lock_guard<std::mutex> l(g_sessMx);
   for(auto i = g_asked.begin(); i != g_asked.end();) if(a.when - i->second.when > 3600) i = g_asked.erase(i); else ++i;
   if(g_asked.size() > 5000) g_asked.clear();
   g_asked[k] = a;
   v["key"] = k; v["sum_a"] = std::to_string(x); v["sum_b"] = std::to_string(y);
}
static bool answered(const Req& q)
{
   std::lock_guard<std::mutex> l(g_sessMx);
   auto i = g_asked.find(q.arg("key"));
   if(i == g_asked.end()) return false;
   Asked a = i->second;
   g_asked.erase(i);
   time_t t = time(nullptr) - a.when;
   return a.peer == q.peer && t >= 3 && t <= 3600 && bbs_trim(q.arg("answer")) == std::to_string(a.answer);
}

static S nameCase(S s)                   /* as the login prompt does it */
{
   for(size_t i = 0; i < s.size(); i++)
      if((unsigned char)s[i] < 128) s[i] = char(!i || strchr(" .-", s[i - 1]) ? toupper((unsigned char)s[i]) : tolower((unsigned char)s[i]));
   return s;
}
static bool nameTaken(const S& n)
{
   User u;
   char b[36];
   for(int alias = 0; alias < 2; alias++)
   {
      snprintf(b, sizeof b, "%s", n.c_str());
      if(alias ? u.search(b, TRUE, FALSE, TRUE) : u.search(b)) return true;
   }
   return false;
}
static bool badName(const S& n)          /* TRASHCAN.CTL, and names that mean something */
{
   static const char *const no[] = { "all", "sysop", "guest", "new", "root", "admin", "system", "everyone", nullptr };
   for(int i = 0; no[i]; i++) if(same(no[i], n)) return true;
   for(char c : n) if((unsigned char)c < 32 || strchr(";@<>\"/\\|*?=,:", c)) return true;
   S d;
   bbs_read_file(bbs_host(bbs_dos + "TRASHCAN.CTL"), d);
   size_t i = 0;
   while(i < d.size()) { size_t e = d.find('\n', i); if(e == S::npos) e = d.size(); if(same(bbs_trim(d.substr(i, e - i)).c_str(), n) && !n.empty()) return true; i = e + 1; }
   return false;
}

static void signUpPage(const Req& q, Resp& r, Session *se)
{
   const bool here = q.peer == "127.0.0.1" || q.peer == "::1";
   if(!g().signUp || !cfg.newuserlevel) { message(r, 404, text("NoSignUp"), se); return; }
   if(se) { redirect(r, "/account"); return; }
   if(g().loginTls && !q.tls && !here) { message(r, 403, text("LoginNeedsTls"), nullptr); return; }
   if(q.method == "POST" && otherSite(q)) { message(r, 403, text("WrongSite"), nullptr); return; }

   PbxSettings st;
   st.load(bbs_dos.c_str());
   S err;
   auto field = [&](const char *n, size_t most) {
      S s = bbs_trim(utf8_to_cp437_web(q.arg(n)));
      for(char& c : s) if((unsigned char)c < 32 || c == 127) c = ' ';
      if(s.size() > most) s.resize(most);
      return bbs_trim(s);
   };
   const S mailAsk = lower(st.get("NewUsers", "AskEmail", "No"));
   const bool askMail = !mailAsk.empty() && mailAsk[0] == 'y';
   std::vector<std::pair<S, S>> themes;               /* as the theme picker before the login has them */
   for(const std::string& n : st.themes.empty() ? pbx_lang_names(syspath) : st.themes)
   {
      LanguageFile lf;
      File f(pbx_lang_pbl(syspath, n.c_str()).c_str());
      if(n == "_DEFAULT" || !f.opened() || f.read(&lf, sizeof lf) != sizeof lf || !lf.avail) continue;
      themes.push_back({ n, lf.name[0] ? S(lf.name) : S(n) });
   }

   if(q.method == "POST")
   {
      {
         std::lock_guard<std::mutex> l(g_sessMx);
         auto& v = g_signed[q.peer];
         time_t now = time(nullptr);
         v.erase(std::remove_if(v.begin(), v.end(), [&](time_t t) { return now - t > 86400; }), v.end());
         if(g().signUpsPerDay > 0 && int(v.size()) >= g().signUpsPerDay) err = text("TooManySignUps");
      }
      S name = nameCase(field("name", 35)), alias = cfg.allowalias ? nameCase(field("alias", 30)) : S();
      S pw = utf8_to_cp437_web(q.arg("password")), mail = askMail ? bbs_trim(q.arg("email")) : S();
      S city = field("city", 25), state = field("state", 25), country = field("country", 25), phone = field("phone", 15), birth = bbs_trim(q.arg("birthdate"));
      while(name.find("  ") != S::npos) name.erase(name.find("  "), 1);
      Date born;
      born.set(0, 0, 0);
      int y = 0, m = 0, d = 0;
      bool date = sscanf(birth.c_str(), "%4d-%2d-%2d", &y, &m, &d) == 3 && y >= 1900 && y < 2100 && m >= 1 && m <= 12 && d >= 1 && d <= 31;
      if(date) { born.set(d, m, y - 1900); date = born.ok() && born - Date(TODAY) < 0; }

      if(!err.empty()) ;
      else if(!q.arg("website").empty()) { wlog("%s: sign-up by a program refused", q.peer.c_str()); err = text("WrongAnswer"); }      /* people don't see that field */
      else if(!answered(q)) err = text("WrongAnswer");
      else if(name.size() < 2 || badName(name)) err = text("BadName");
      else if(!cfg.allowoneword && name.find(' ') == S::npos) err = text("TwoWords");
      else if(!alias.empty() && badName(alias)) err = text("BadName");
      else if(int(pw.size()) < std::max<int>(1, cfg.min_passlength)) err = text("PasswordTooShort");
      else if(pw.size() > 15) err = text("PasswordTooLong");
      else if(q.arg("password") != q.arg("again")) err = text("PasswordsDiffer");
      else if(same(name.c_str(), pw)) err = text("PasswordIsName");
      else if(!mail.empty() && (mail.size() > 60 || !pbx_good_address(mail) || mail.find_first_of("<>\",;\r\n") != S::npos)) err = text("BadEmail");
      else if(city.size() < 3) err = text("NoCity");
      else if(cfg.askstate && state.size() < 2) err = text("NoState");
      else if(cfg.askcountry && country.size() < 2) err = text("NoCountry");
      else if(cfg.askvoicephone && phone.size() < 6) err = text("NoPhone");
      else if(cfg.askBirthDay && (birth.empty() ? cfg.askBirthDay == 1 : !date)) err = text("BadDate");
      if(err.empty())
      {
         User u;
         {
            std::lock_guard<std::mutex> l(g_bbs);
            if(nameTaken(name) || (!alias.empty() && nameTaken(alias))) err = text("NameTaken");
            else
            {
               u.newUser();
               snprintf(u.name, sizeof u.name, "%s", name.c_str());
               snprintf(u.alias, sizeof u.alias, "%s", alias.c_str());
               snprintf(u.city, sizeof u.city, "%s", city.c_str());
               if(cfg.askstate) snprintf(u.state, sizeof u.state, "%s", state.c_str());
               if(cfg.askcountry) snprintf(u.country, sizeof u.country, "%s", country.c_str());
               if(cfg.askvoicephone) snprintf(u.voicePhone, sizeof u.voicePhone, "%s", phone.c_str());
               S th = cfg.defaultLanguage;
               for(auto& t : themes) if(same(t.first.c_str(), q.arg("theme"))) th = t.first;
               snprintf(u.language, sizeof u.language, "%s", th.c_str());
               if(cfg.europe) u.dateFormat = 2;
               if(cfg.asksex) u.sex = q.arg("sex") == "2" ? 2 : 1;
               if(date && cfg.askBirthDay) u.birthDate = born;
               u.screenLength = 24;
               u.uFlags |= UFLAG_ANSI | UFLAG_FSED | UFLAG_CLEAR | UFLAG_PAUSE | UFLAG_HOTKEYS;
               u.fileArea = 1; u.msgArea = 1;
               u.level = cfg.newuserlevel; u.logLevel = cfg.newuserloglevel; u.aFlags = cfg.newuserflags;
               u.lastDate.today(); u.lastTime.now(); u.firstDate.today(); u.lastNewFilesCheck.today();
               if(!mail.empty()) u.setEmail(mail.c_str());
               u.setPassword(pw.c_str());
               if(!u.write(TRUE)) err = text("Failed");
               else
               {
                  LOG(1, "New user created on the web site: %s", u.name);
                  char b[36]; snprintf(b, sizeof b, "%s", name.c_str());
                  if(!u.search(b)) err = text("Failed");
               }
            }
         }
         if(err.empty())
         {
            { std::lock_guard<std::mutex> l(g_sessMx); g_signed[q.peer].push_back(time(nullptr)); if(g_signed.size() > 5000) g_signed.clear(); }
            wlog("%s: new user %s", q.peer.c_str(), u.name);
            pbx_hook("NewUser", { { "who", pbx_public_name(u.name) } });
            if(!mayLogin(u, g().level)) { message(r, 200, text("SignedUpWait"), nullptr); return; }
            startSession(q, r, u, false);
            redirect(r, "/account?done=Welcome");
            return;
         }
      }
   }
   Vars v;
   v["error"] = err;
   for(const char *n : { "name", "alias", "email", "city", "state", "country", "phone", "birthdate" }) v[n] = q.arg(n).substr(0, 80);
   if(cfg.allowalias) v["ask_alias"] = "1";
   if(askMail) v["ask_email"] = "1";
   if(askMail && atoi(st.get("Email", "MailArea", "0").c_str()) > 0 && !st.get("Email", "Domain").empty()) { v["email_why"] = "1"; v["mail_domain"] = U(bbs_trim(st.get("Email", "Domain"))); }
   if(cfg.askstate) v["ask_state"] = "1";
   if(cfg.askcountry) v["ask_country"] = "1";
   if(cfg.askvoicephone) v["ask_phone"] = "1";
   if(cfg.askBirthDay) v["ask_birthdate"] = "1";
   if(cfg.askBirthDay == 1) v["need_birthdate"] = "1";
   if(cfg.asksex) v["ask_sex"] = "1";
   if(q.arg("sex") == "2") v["sex_2"] = "1";
   if(!cfg.allowoneword) v["two_words"] = "1";
   v["password_min"] = std::to_string(std::max<int>(1, cfg.min_passlength));
   if(themes.size() > 1) v["has_themes"] = "1";
   if(themes.size() > 1)
      for(auto& t : themes)
      {
         Vars& x = v.add("themes");
         x["theme"] = t.first;
         x["theme_name"] = U(t.second);
         if(same(t.first.c_str(), q.arg("theme").empty() ? S(cfg.defaultLanguage) : q.arg("theme"))) x["chosen"] = "1";
      }
   ask(v, q.peer);
   page(r, "signup", v, nullptr);
   if(!err.empty()) r.code = 400;
}

/* ------------------------------------------------------------------ */
/* messages                                                            */
/* ------------------------------------------------------------------ */

static S groupName(const char *file, int n)
{
   if(!n) return "";
   File f(FileName(syspath, file));
   AreaGroup ag;
   if(!f.opened()) return "";
   f.seek(long(n - 1) * long(sizeof ag));
   if(f.read(&ag, sizeof ag) != sizeof ag) return "";
   return bbs_trim(ag.name);
}

static bool readable(MsgArea& ma) { return pbx_mc_can_read(ma) && (!ma.minAge || age() >= ma.minAge || ma.sysopAccess()); }

static S msgDate(Message& m)
{
   char b[40];
   snprintf(b, sizeof b, "%d %s %d %02d:%02d", m.postDate[0], months_short[m.postDate[1] <= 12 ? m.postDate[1] : 0], m.postDate.year(), m.postTime[0], m.postTime[1]);
   return b;
}

/* the groups on the page: by name, "All ..." first, the areas of every group last */
static std::vector<int> groupOrder(const std::map<int, std::vector<Vars>>& by, bool files)
{
   std::vector<int> v;
   for(int g : pbx_groups_by_name(files)) if(by.count(g)) v.push_back(g);
   for(auto& x : by) if(std::find(v.begin(), v.end(), x.first) == v.end()) v.push_back(x.first);
   return v;
}

static void areasPage(Resp& r, Session *se)
{
   Vars v;
   std::map<int, std::vector<Vars>> by;
   for(int a : pbx_msgareas_by_name())
   {
      MsgArea ma;
      if(!ma.read(a) || !ma.name[0] || !readable(ma)) continue;
      Vars x;
      x["area"] = std::to_string(a);
      x["name"] = U(bbs_trim(ma.name));
      long n = ma.numMsgs();
      x["count"] = std::to_string(n);
      if(n > 0 && ma.lastRead(user_recnr) < ma.highMsg()) x["new"] = "1";
      by[ma.allGroups ? 0 : ma.groups[0]].push_back(x);
   }
   for(int gn : groupOrder(by, false))
   {
      auto& x = *by.find(gn);
      Vars& gr = v.add("groups");
      S n = groupName("MGROUPS.PB", x.first);
      gr["group"] = n.empty() ? text("GeneralGroup") : U(n);
      gr.lists["areas"] = x.second;
   }
   page(r, "areas", v, se);
}

static void listPage(const Req& q, Resp& r, Session *se, int area)
{
   MsgArea ma;
   if(!ma.read(area) || !readable(ma)) { message(r, 404, text("NoSuchArea"), se); return; }
   Vars v;
   v["area"] = std::to_string(area);
   v["name"] = U(bbs_trim(ma.name));
   if(g().post && pbx_mc_can_write(ma)) v["can_post"] = "1";
   long low = ma.lowMsg(), high = ma.highMsg(), from = q.num("from", high), last = ma.lastRead(user_recnr);
   if(from > high) from = high;
   int got = 0, looked = 0;
   long n = from;
   Message m;
   if(m.setArea(area))
      for(; n >= std::max(1L, low) && got < g().perPage && looked < 3000; n--, looked++)
      {
         if(!m.read(n, area) || m.num != n || (m.attr & MSGATTR_DELETED) || !m.readAccess()) continue;
         Vars& x = v.add("messages");
         x["num"] = std::to_string(n);
         x["area"] = std::to_string(area);
         x["from"] = U(bbs_trim(m.from)); x["to"] = U(bbs_trim(m.to));
         x["subject"] = bbs_trim(m.subj).empty() ? text("NoSubject") : U(bbs_trim(m.subj));
         x["date"] = msgDate(m);
         if(n > last) x["new"] = "1";
         if(pbx_mc_to_me(m)) x["mine"] = "1";
         if(m.attr & MSGATTR_PRIVATE) x["private"] = "1";
         got++;
      }
   if(n >= std::max(1L, low)) v["older"] = std::to_string(n);
   if(from < high) v["newer"] = std::to_string(std::min(high, from + g().perPage));
   page(r, "list", v, se);
}

/* message text as HTML: colours when it has them, else plain lines with quotes and links marked */
static S bodyHtml(const std::vector<S>& lines, bool pipes)
{
   bool ansi = false, codes = false;
   for(const S& l : lines)
   {
      if(l.find("\x1b[") != S::npos) ansi = true;
      for(size_t i = pipes ? l.find('|') : S::npos; i != S::npos && i + 2 < l.size(); i = l.find('|', i + 1))
         if(isdigit((unsigned char)l[i + 1]) && isdigit((unsigned char)l[i + 2]) && l[i + 1] < '4') codes = true;
   }
   S o;
   if(ansi || codes)
   {
      AnsiScreen s(ansi ? 80 : 160, codes, 2000);
      s.colorsOnly = true;
      for(const S& l : lines) s.feed(l + "\r\n");
      return s.html(0, s.lastRow());
   }
   for(const S& l : lines)
   {
      size_t gt = l.find('>');
      bool quote = gt != S::npos && gt < 6 && l.substr(0, gt).find_first_of("<(") == S::npos;
      S e = html_escape(U(l)), out;
      size_t i = 0;
      while(i < e.size())
      {
         size_t a = e.find("http", i);
         while(a != S::npos && e.compare(a, 7, "http://") != 0 && e.compare(a, 8, "https://") != 0) a = e.find("http", a + 4);
         if(a == S::npos) { out += e.substr(i); break; }
         size_t z = a;
         while(z < e.size() && (unsigned char)e[z] > 32 && e.compare(z, 4, "&lt;") != 0 && e.compare(z, 4, "&gt;") != 0 && e.compare(z, 6, "&quot;") != 0) z++;
         while(z > a && strchr(".,;:!?)]'", e[z - 1])) z--;
         S u = e.substr(a, z - a);
         out += e.substr(i, a - i) + "<a href=\"" + u + "\" rel=\"noopener nofollow ugc\" target=\"_blank\">" + u + "</a>";
         i = z;
      }
      o += quote ? "<span class=\"quote\">" + out + "</span>\n" : out + "\n";
   }
   return o;
}

static long nextMsg(int area, long n, int step, long low, long high)
{
   Message m;
   for(int k = 0; k < 2000; k++)
   {
      n += step;
      if(n < std::max(1L, low) || n > high) return 0;
      if(m.read(n, area) && m.num == n && !(m.attr & MSGATTR_DELETED) && m.readAccess()) return n;
   }
   return 0;
}

static void readPage(Resp& r, Session *se, int area, long num)
{
   MsgArea ma;
   Message m;
   if(!ma.read(area) || !readable(ma) || !m.read(num, area) || m.num != num || (m.attr & MSGATTR_DELETED) || !m.readAccess())
   { message(r, 404, text("NoSuchMessage"), se); return; }
   Vars v;
   v["area"] = std::to_string(area); v["num"] = std::to_string(num);
   v["name"] = U(bbs_trim(ma.name));
   v["from"] = U(bbs_trim(m.from)); v["to"] = U(bbs_trim(m.to)); v["subject"] = U(bbs_trim(m.subj)); v["date"] = msgDate(m);
   if(m.attr & MSGATTR_PRIVATE) v["private"] = "1";
   v["body"] = bodyHtml(pbx_mc_text(m, false, 100000), pbx_mc_codes(ma));
   if(g().post && pbx_mc_can_write(ma)) v["can_reply"] = "1";
   if(se && user_recnr >= 0)
   {
      if(num > ma.lastRead(user_recnr)) ma.setLastRead(user_recnr, num);
      if(pbx_mc_to_me(m) && !(m.attr & MSGATTR_RECEIVED)) m.setFlag(MSGATTR_RECEIVED);
   }
   long low = ma.lowMsg(), high = ma.highMsg(), p = nextMsg(area, num, -1, low, high), n = nextMsg(area, num, 1, low, high);
   if(p) v["previous"] = std::to_string(p);
   if(n) v["next"] = std::to_string(n);
   page(r, "read", v, se);
}

/* mail to (or from) the visitor: private messages, netmail and the email area */
static void mailPage(const Req& q, Resp& r, Session *se)
{
   bool sent = q.arg("box") == "sent";
   struct Item { long long key; Vars x; };
   std::vector<Item> items;
   for(int a = 1; a <= MsgArea::highAreaNum(); a++)
   {
      MsgArea ma;
      if(!ma.read(a) || !readable(ma)) continue;
      bool email = a == g().emailArea, net = ma.msgKind == MSG_NET;
      if(!email && !net && (ma.msgType == MSG_PUB || ma.msgType == MSG_TOALL)) continue;
      long low = std::max(1L, ma.lowMsg());
      Message m;
      int looked = 0;
      for(long n = ma.highMsg(); n >= low && looked < 5000; n--, looked++)
      {
         if(!m.read(n, a) || m.num != n || (m.attr & MSGATTR_DELETED) || !m.readAccess()) continue;
         if(!(sent ? pbx_mc_from_me(m) : pbx_mc_to_me(m)) || (!email && !net && !(m.attr & MSGATTR_PRIVATE))) continue;
         Item it;
         it.key = ((((long long)(m.postDate.year()) * 12 + m.postDate[1]) * 31 + m.postDate[0]) * 24 + m.postTime[0]) * 60 + m.postTime[1];
         Vars& x = it.x;
         x["num"] = std::to_string(n); x["area"] = std::to_string(a); x["name"] = U(bbs_trim(ma.name));
         x["from"] = U(bbs_trim(m.from)); x["to"] = U(bbs_trim(m.to));
         x["subject"] = bbs_trim(m.subj).empty() ? text("NoSubject") : U(bbs_trim(m.subj)); x["date"] = msgDate(m);
         if(!sent && !(m.attr & MSGATTR_RECEIVED)) x["new"] = "1";
         items.push_back(it);
      }
   }
   std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.key > b.key; });
   Vars v;
   if(sent) v["sent"] = "1";
   for(size_t i = 0; i < items.size() && i < 200; i++) v.lists["messages"].push_back(items[i].x);
   MsgArea ea;
   if(g().post && g().emailArea && ea.read(g().emailArea) && pbx_mc_can_write(ea)) v["email_area"] = std::to_string(g().emailArea);
   page(r, "mail", v, se);
}

static std::vector<S> wrap(const S& t)
{
   std::vector<S> out;
   size_t i = 0;
   while(i <= t.size())
   {
      size_t e = t.find('\n', i); if(e == S::npos) e = t.size();
      S l = t.substr(i, e - i);
      if(!l.empty() && l.back() == '\r') l.pop_back();
      for(char& c : l) if((unsigned char)c < 32 && c != '\t') c = ' ';        /* no kludge lines, no escape codes */
      size_t p; while((p = l.find('\t')) != S::npos) l.replace(p, 1, "   ");
      size_t gt = l.find('>');
      bool quote = gt != S::npos && gt < 6;
      while(!quote && l.size() > 78)
      {
         size_t c = l.rfind(' ', 78);
         if(c == S::npos || c < 30) c = l.find(' ', 78);          /* a long word (a link) stays whole */
         if(c == S::npos) break;
         out.push_back(l.substr(0, c));
         l.erase(0, c + 1);
      }
      out.push_back(l);
      i = e + 1;
   }
   while(!out.empty() && bbs_trim(out.back()).empty()) out.pop_back();
   return out;
}

static void postPage(const Req& q, Resp& r, Session *se, int area)
{
   MsgArea ma;
   if(!g().post || !ma.read(area) || !pbx_mc_can_write(ma) || (!readable(ma))) { message(r, 403, text("NoPosting"), se); return; }
   long re = q.num("reply");
   Message orig;
   bool isReply = re > 0 && orig.read(re, area) && orig.num == re && !(orig.attr & MSGATTR_DELETED) && orig.readAccess();
   int target = isReply && ma.replyBoard ? ma.replyBoard : area;
   MsgArea ta;
   if(!ta.read(target) || !pbx_mc_can_write(ta)) { target = area; ta.read(area); }
   bool net = ta.msgKind == MSG_NET, email = target == g().emailArea;
   Vars v;
   v["area"] = std::to_string(area); v["name"] = U(bbs_trim(ta.name));
   if(isReply) v["reply"] = std::to_string(re);
   if(ta.flags == 2 && user.alias[0]) v["ask_alias"] = U(user.alias);
   if(ta.msgType == MSG_BOTH) v["ask_private"] = "1";
   if(ta.msgType == MSG_TOALL) v["to_all"] = "1";
   if(net && !isReply) v["ask_address"] = "1";
   auto form = [&](const S& err)
   {
      v["error"] = err;
      v["to"] = q.method == "POST" ? q.arg("to") : isReply ? U(bbs_trim(orig.from)) : ta.msgType == MSG_PVT || net || email ? "" : "All";
      S subj = isReply ? U(bbs_trim(orig.subj)) : "";
      if(isReply && lower(subj.substr(0, 3)) != "re:") subj = "Re: " + subj;
      v["subject"] = q.method == "POST" ? q.arg("subject") : subj;
      v["address"] = q.arg("address");
      if((q.method == "POST" && !q.arg("private").empty()) || (q.method != "POST" && isReply && (orig.attr & MSGATTR_PRIVATE))) v["private"] = "1";
      if(q.method == "POST") v["text"] = q.arg("text");
      else if(isReply)
      {
         S ini, t;
         bool sp = true;
         for(char c : S(orig.from)) { if(c == ' ') sp = true; else if(sp) { if(ini.size() < 3) ini += c; sp = false; } }
         for(const S& l : pbx_mc_text(orig, false, 72)) { S p; bool esc = false; for(char c : l) { if(c == 27) { esc = true; continue; } if(esc) { if(isalpha((unsigned char)c)) esc = false; continue; } p += c; } t += (bbs_trim(p).empty() ? S() : ini + "> " + p) + "\n"; }
         v["text"] = U(t) + "\n";
      }
      page(r, "post", v, se);
      if(!err.empty()) r.code = 400;
   };
   if(q.method != "POST") { form(""); return; }

   S to = bbs_trim(utf8_to_cp437_web(q.arg("to"))), subj = bbs_trim(utf8_to_cp437_web(q.arg("subject")));
   for(S *p : { &to, &subj }) for(char& c : *p) if((unsigned char)c < 32) c = ' ';
   if(ta.msgType == MSG_TOALL) to = "All";
   if(to.empty()) { form(text("NoTo")); return; }
   if(subj.empty()) { form(text("NoSubjectGiven")); return; }
   std::vector<S> lines = wrap(utf8_to_cp437_web(q.arg("text")));
   if(lines.empty()) { form(text("NoText")); return; }
   if(pbx_mail_leaves(target, to, isReply ? &orig : nullptr) && !pbx_internet_mail_ok()) { form(text("NotVerified")); return; }
   if(!email && !net && to.find('@') != S::npos) { form(text("NotAnEmailArea")); return; }

   Message msg(target);
   snprintf(msg.from, sizeof msg.from, "%s", ta.flags == 3 && user.alias[0] ? user.alias : ta.flags == 2 && user.alias[0] && !q.arg("alias").empty() ? user.alias : user.name);
   snprintf(msg.to, sizeof msg.to, "%s", to.c_str());
   snprintf(msg.subj, sizeof msg.subj, "%s", subj.substr(0, 63).c_str());
   if(ta.msgType == MSG_PVT || net || email || (ta.msgType == MSG_BOTH && !q.arg("private").empty())) msg.attr |= MSGATTR_PRIVATE;
   if(net)
   {
      if(isReply && orig.areaNum() == target) { msg.destZone = orig.origZone; msg.destNet = orig.origNet; msg.destNode = orig.origNode; msg.destPoint = orig.pointNum(0); }
      else
      {
         int z = 0, n = 0, f = 0, p = 0;
         if(sscanf(q.arg("address").c_str(), "%d:%d/%d.%d", &z, &n, &f, &p) < 3 || z < 1) { form(text("BadAddress")); return; }
         msg.destZone = z; msg.destNet = n; msg.destNode = f; msg.destPoint = p;
      }
      if(cfg.killsent) msg.attr |= MSGATTR_KILL;
   }
   FILE *f = fopen("MSGTMP", "wb");
   if(!f) { form(text("SaveFailed")); return; }
   for(const S& l : lines) fprintf(f, "%s\r\n", l.c_str());
   fclose(f);
   pbx_add_signature("MSGTMP", target);
   if(to.find('@') != S::npos && to.size() > sizeof msg.to - 1) pbx_msg_add_kludges.push_back("TO-ADDR: " + to);
   else if(isReply) pbx_mail_reply_to(msg, orig);
   msg.postDate.today();
   msg.postTime.now();
   long nr = msg.add();
   remove("MSGTMP");
   if(nr < 1) { form(text("SaveFailed")); return; }
   if(isReply && target == area) msg.addReply(orig);
   long shown = msg.msgBase()->msgNum(*msg.msgArea, nr);
   User u;
   if(u.read(user_recnr) && same(u.name, se->user)) { u.msgsPosted++; u.write(FALSE); }
   pbx_hook_post(*msg.msgArea, user.name, msg.subj, msg.attr & MSGATTR_PRIVATE);
   wlog("%s: %s posted message %ld in area %d", q.peer.c_str(), user.name, shown, target);
   redirect(r, "/messages/" + std::to_string(target) + "/" + std::to_string(shown));
}

/* ------------------------------------------------------------------ */
/* files                                                               */
/* ------------------------------------------------------------------ */

static bool mayUpload() { return g().uploads && user_recnr >= 0 && user.level >= g().uploadLevel; }





static S sizeText(long long n)
{
   char b[32];
   if(n < 1024) snprintf(b, sizeof b, "%lld B", n);
   else if(n < 1024 * 1024) snprintf(b, sizeof b, "%.0f KB", double(n) / 1024);
   else if(n < 1024LL * 1024 * 1024) snprintf(b, sizeof b, "%.1f MB", double(n) / 1048576);
   else snprintf(b, sizeof b, "%.2f GB", double(n) / 1073741824.0);
   return b;
}

/* the files of an area with the uploaders' handles: lists from before have real names */
static std::vector<Entry> shownFiles(FileArea& fa, std::map<S, S>& known)
{
   std::vector<Entry> v = fileList(fa);
   auto fix = [&](S& l)
   {
      static const S head = "[Uploader: ";
      size_t a = l.find(head), b = a == S::npos ? a : l.find(']', a);
      if(b == S::npos) return;
      a += head.size();
      S n = bbs_trim(l.substr(a, b - a));
      auto k = known.find(n);
      if(k == known.end()) k = known.emplace(n, pbx_public_name(n.c_str())).first;
      l.replace(a, b - a, k->second);
   };
   for(Entry& e : v) { fix(e.desc); for(S& l : e.more) fix(l); }
   return v;
}

static void fileVars(Vars& x, FileArea& fa, int area, const Entry& e)
{
   x["area"] = std::to_string(area);
   x["area_name"] = U(bbs_trim(fa.name));
   x["file"] = U(e.name);
   x["link"] = "/files/" + std::to_string(area) + "/" + urlEncode(U(e.name));
   x["description"] = U(e.desc);
   if(!e.more.empty())
   {
      AnsiScreen s(100, true, 200);
      for(const S& l : e.more) s.feed(l + "\r\n");
      x["more"] = s.html(0, s.lastRow());
   }
   long long n; time_t t;
   if(!filePath(fa, e.name, n, t).empty())
   {
      char b[32]; strftime(b, sizeof b, "%Y-%m-%d", localtime(&t));
      x["size"] = sizeText(n); x["date"] = b; x["here"] = "1";
   }
}

static void fileAreasPage(Resp& r, Session *se)
{
   Vars v;
   std::map<int, std::vector<Vars>> by;
   for(int a : pbx_fileareas_by_name())
   {
      FileArea fa;
      if(!fa.read(a) || !fa.name[0] || !canGet(fa)) continue;
      Vars x;
      x["area"] = std::to_string(a);
      x["name"] = U(bbs_trim(fa.name));
      by[fa.allGroups ? 0 : fa.groups[0]].push_back(x);
   }
   if(mayUpload()) v["can_upload"] = "1";
   for(int gn : groupOrder(by, true))
   {
      auto& x = *by.find(gn);
      Vars& gr = v.add("groups");
      S n = groupName("FGROUPS.PB", x.first);
      gr["group"] = n.empty() ? text("GeneralGroup") : U(n);
      gr.lists["areas"] = x.second;
   }
   page(r, "fileareas", v, se);
}

static void filesPage(const Req& q, Resp& r, Session *se, int area)
{
   FileArea fa;
   if(!fa.read(area) || !canGet(fa)) { message(r, 404, text("NoSuchArea"), se); return; }
   std::map<S, S> known;
   std::vector<Entry> e = shownFiles(fa, known);
   Vars v;
   v["area"] = std::to_string(area);
   v["name"] = U(bbs_trim(fa.name));
   v["count"] = std::to_string(e.size());
   long pg = std::max(1L, q.num("page", 1)), pages = std::max(1L, long(e.size() + size_t(g().linesPerPage) - 1) / g().linesPerPage);
   if(pg > pages) pg = pages;
   for(size_t i = size_t((pg - 1) * g().linesPerPage); i < e.size() && i < size_t(pg * g().linesPerPage); i++) fileVars(v.add("files"), fa, area, e[i]);
   v["page_number"] = std::to_string(pg); v["pages"] = std::to_string(pages);
   if(pg > 1) v["previous"] = std::to_string(pg - 1);
   if(pg < pages) v["next"] = std::to_string(pg + 1);
   page(r, "files", v, se);
}

static void searchPage(const Req& q, Resp& r, Session *se)
{
   Vars v;
   S w = bbs_trim(q.arg("q")).substr(0, 60);
   v["q"] = w;
   if(!w.empty())
   {
      PbxQuery query;
      query.parse(utf8_to_cp437_web(w));
      int hits = 0;
      std::map<S, S> known;
      auto start = std::chrono::steady_clock::now();
      for(int a = 1; a <= FileArea::highAreaNum() && hits < 200; a++)
      {
         FileArea fa;
         if(!fa.read(a) || !canGet(fa)) continue;
         if(std::chrono::steady_clock::now() - start > std::chrono::seconds(8)) { v["cut"] = "1"; break; }
         for(const Entry& e : shownFiles(fa, known))
         {
            S t = e.name + " " + e.desc;
            for(const S& l : e.more) t += " " + l;
            if(!query.match(t)) continue;
            fileVars(v.add("files"), fa, a, e);
            if(++hits >= 200) { v["cut"] = "1"; break; }
         }
      }
      v["searched"] = "1";
      v["count"] = std::to_string(hits);
   }
   page(r, "search", v, se);
}

static void downloadFile(const Req& q, Resp& r, Session *se, int area, const S& nameU)
{
   FileArea fa;
   if(!fa.read(area) || !canGet(fa)) { message(r, 404, text("NoSuchArea"), se); return; }
   S name = utf8_to_cp437_web(nameU), path;
   long long size = 0; time_t when;
   for(const Entry& e : fileList(fa)) if(!strcasecmp(e.name.c_str(), name.c_str())) { name = e.name; path = filePath(fa, e.name, size, when); break; }
   if(path.empty()) { message(r, 404, text("NoSuchFile"), se); return; }
   if(const char *no = downloadRefused(fa, name, size)) { message(r, 403, text(no), se); return; }
   if(q.method == "HEAD") { r.file = path; r.fileSize = size; r.fileName = U(name); return; }
   bookDownload(fa, area, name, size);
   wlog("%s: %s downloads %s (area %d, %ld KB)", q.peer.c_str(), user.name, name.c_str(), area, long((size + 1023) / 1024));
   r.file = path; r.fileSize = size; r.fileName = U(name);
}

/* ------------------------------------------------------------------ */
/* uploads: the same checks as on the BBS (ul.cpp, docs/UPLOADS.md)    */
/* ------------------------------------------------------------------ */





static void uploadPage(const Req& q, Resp& r, Session *se, int scan, const S& virus)
{
   S dir, list, area, err, done;
   if(!mayUpload() || !uploadPlace(g().uploadArea, dir, list, area)) { message(r, 403, text("NoUploads"), se); return; }
   if(q.method == "POST")
   {
      S name = uploadName(q.upName);
      std::vector<S> desc;
      int stored = 0;
      if(q.upTooBig) err = text("UploadTooBig");
      else if(q.upTemp.empty() || !q.upSize) err = text("NoFileGiven");
      else if(dos_getdiskfreespace(toupper(dir[0]) - 'A' + 1) < 1024L * cfg.uploadspace) err = text("DiskFull");
      else if(uploadDupe(dir, name)) err = text("UploadDupe");
      else if(scan)
      {
         LOG(1, "Upload (web) %s by %s refused%s%s", name.c_str(), user.name, virus.empty() ? "" : ": ", virus.c_str());
         wlog("%s: %s uploads %s: refused %s", q.peer.c_str(), user.name, name.c_str(), virus.c_str());
         uploadRefused(q.upTemp, dir, list, name, scan < 0 ? "not scanned" : virus);
         err = text(scan < 0 ? "NotScanned" : "UploadInfected");
      }
      else
      {
         for(S l : wrap(utf8_to_cp437_web(q.arg("description"))))
         {
            for(char& c : l) if((unsigned char)c < 32 || c == 127) c = ' ';
            while(!l.empty() && l.back() == ' ') l.pop_back();
            for(; l.size() > 60; l.erase(0, 60)) desc.push_back(l.substr(0, 60));
            if(!l.empty()) desc.push_back(l);
         }
         if(desc.size() > 20) desc.resize(20);
         if(desc.empty())
         {
            S named = bbs_dos + "WEB\\TMP\\" + "d_" + randomHex(4) + "_" + name;                /* the unpacker goes by the extension */
            if(!rename(q.upTemp.c_str(), bbs_host(named).c_str())) { desc = pbx_file_description(named.c_str()); rename(bbs_host(named).c_str(), q.upTemp.c_str()); }
         }
         if(desc.empty()) err = text("NoDescription");
         else if(!(stored = uploadStore(q.upTemp, dir, list, name, desc, pbx_tags(utf8_to_cp437_web(q.arg("tags")).substr(0, 60)), q.upSize, "web"))) err = text("Failed");
      }
      if(err.empty())
      {
         wlog("%s: %s uploads %s (%lld bytes)", q.peer.c_str(), user.name, name.c_str(), q.upSize);
         redirect(r, S("/files/upload?") + (stored == 2 ? "held=" : "done=") + urlEncode(U(name)));
         return;
      }
   }
   Vars v;
   v["error"] = err;
   v["done_file"] = q.method == "POST" ? S() : q.arg("done").substr(0, 80);
   v["held_file"] = q.method == "POST" ? S() : q.arg("held").substr(0, 80);
   v["area_name"] = U(area);
   v["description"] = q.arg("description"); v["tags"] = q.arg("tags");
   v["most"] = sizeText(g().uploadMost); v["most_bytes"] = std::to_string(g().uploadMost); v["too_big"] = text("UploadTooBig"); v["no_answer"] = text("UploadBroken");
   page(r, "upload", v, se);
   if(!err.empty()) r.code = 400;
}

/* the body of the upload form, written to disk while it comes in.  Fields before the
   file; without the right form key nothing is kept.  false: the connection is gone */
static bool receiveUpload(NetConn& c, long long& left, Req& q)
{
   S type = q.h["content-type"], b;
   size_t p = type.find("boundary=");
   if(lower(type).compare(0, 19, "multipart/form-data") != 0 || p == S::npos) return false;
   b = type.substr(p + 9);
   if(!b.empty() && b[0] == '"') b = b.substr(1, b.find('"', 1) - 1); else b = b.substr(0, b.find(';'));
   if(b.empty() || b.size() > 100) return false;
   S csrf;
   {
      std::lock_guard<std::mutex> l(g_sessMx);
      auto it = g_sess.find(q.cookie.count("pbxweb") ? q.cookie["pbxweb"] : S());
      if(it != g_sess.end() && !it->second.needCode && time(nullptr) - it->second.last <= g().sessionMinutes * 60L) csrf = it->second.csrf;
   }
   if(csrf.empty()) return false;
   const S mark = "\r\n--" + b;
   S buf = "\r\n", part, name, field;
   FILE *f = nullptr;
   enum { SEEK, HEAD, DATA } at = SEEK;
   bool ok = true, more = true;
   while(more)
   {
      if(left > 0)
      {
         S k;
         size_t n = size_t(std::min<long long>(left, 16384));
         if(!c.readBytes(n, k)) { ok = false; break; }
         buf += k; left -= (long long)n;
      }
      else more = false;
      for(;;)
      {
         if(at == HEAD)
         {
            size_t e = buf.find("\r\n\r\n");
            if(e == S::npos) { if(buf.size() > 8000) { ok = false; more = false; } break; }
            S h = buf.substr(0, e);
            buf.erase(0, e + 4);
            auto value = [&](const char *k) { size_t a = h.find(S(k) + "=\""); if(a == S::npos) return S(); a += strlen(k) + 2; return h.substr(a, h.find('"', a) - a); };
            name = value("; name"); field.clear();
            if(h.find("; filename=") != S::npos && name == "file" && q.upTemp.empty())
            {
               q.upName = value("; filename");
               if(!q.upName.empty())
               {
                  if(q.form["csrf"] != csrf) return false;
                  q.upTemp = bbs_host(bbs_dos + "WEB\\TMP\\up" + randomHex(8) + ".tmp");
                  f = fopen(q.upTemp.c_str(), "wb");
                  if(!f) return false;
               }
            }
            at = DATA;
         }
         size_t e = buf.find(mark);
         size_t take = e != S::npos ? e : buf.size() > mark.size() ? buf.size() - mark.size() : 0;
         if(at == DATA && take)
         {
            if(f)
            {
               if(q.upSize + (long long)take > g().uploadMost) q.upTooBig = true;
               else if(fwrite(buf.data(), 1, take, f) != take) { ok = false; more = false; }
               q.upSize += (long long)take;
            }
            else if(field.size() < 20000) field.append(buf, 0, take);
         }
         buf.erase(0, take);
         if(e == S::npos) break;
         if(buf.size() < mark.size() + 2 && left > 0) break;                  /* "--" (the end) or a new line */
         if(at == DATA) { if(f) { fclose(f); f = nullptr; } else if(!name.empty()) q.form[name] = field; }
         buf.erase(0, mark.size());
         if(buf.compare(0, 2, "--") == 0 || !ok) { at = SEEK; buf.clear(); break; }
         size_t nl = buf.find("\r\n");
         buf.erase(0, nl == S::npos ? buf.size() : nl + 2);
         at = HEAD;
      }
   }
   if(f) { fclose(f); ok = false; }            /* the end never came */
   return ok;
}

/* ------------------------------------------------------------------ */
/* the front page, static files                                        */
/* ------------------------------------------------------------------ */

static void addRows(Vars& v, const char *list, const std::vector<BbsRow>& rows, std::initializer_list<const char *> names)
{
   v.lists[list];
   for(const BbsRow& row : rows)
   {
      Vars& x = v.add(list);
      size_t k = 0;
      for(const char *n : names) { if(k < row.size()) x[n] = U(row[k]); k++; }
   }
}

/* the newest badges: hidden and deleted users aren't in it */
static void badgeNews(Vars& v)
{
   if(!pbx_badges_on()) return;
   for(const PbxBadgeNews& b : pbx_badge_news(60))
   {
      User u;
      if(!u.search((char *)b.realName.c_str()) || (u.uFlags & (UFLAG_DELETED | UFLAG_HIDDEN | UFLAG_GUEST))) continue;
      v["has_badges"] = "1";
      Vars& x = v.add("badges");
      x["name"] = U(pbx_public_name(u.name)); x["badge"] = U(b.badge);
      x["date"] = b.date.size() == 8 ? b.date.substr(0, 4) + "-" + b.date.substr(4, 2) + "-" + b.date.substr(6) : "";
      if(v.lists["badges"].size() >= 10) break;
   }
}

static std::vector<S> pictures() { return webos_files(bbs_host(g().root + "PICTURES"), ".png"); }

static void board(Vars& v, Session *se, int callers)
{
   if(!g().guestLists && (!se || se->needCode)) return;
   addRows(v, "online", bbs_online(), { "node", "name", "city", "doing" });
   addRows(v, "callers", bbs_last_callers(callers), { "name", "city", "time", "date", "node" });
   addRows(v, "doors", bbs_top_doors(10), { "rank", "door", "plays", "last" });
   addRows(v, "top_callers", bbs_top_users("callers", 10), { "rank", "name", "number", "city" });
   addRows(v, "top_posters", bbs_top_users("posters", 10), { "rank", "name", "number", "city" });
   v["calls_today"] = std::to_string(bbs_calls_today());
   badgeNews(v);
   for(const S& p : pictures())
   {
      Vars& x = v.add("pictures");
      struct stat st;
      long long t = stat(bbs_host(g().root + "PICTURES\\" + p).c_str(), &st) ? 0 : (long long)st.st_mtime;
      x["picture"] = "/pictures/" + urlEncode(p) + "?" + std::to_string(t);     /* a new one is fetched at once */
      x["title"] = p.substr(0, p.size() - 4);
   }
}

/* LINKS.INI, HOME.INI in WEB\PAGES: [section] and "name = address | text | picture";
   pictures are in WEB\WWW\BANNERS */
static void linkFile(Vars& v, const char *file, const char *only, const char *list)
{
   S d, sec;
   bbs_read_file(bbs_host(g().pages + file), d);
   if(d.compare(0, 3, "\xEF\xBB\xBF") == 0) d.erase(0, 3);
   size_t i = 0;
   Vars *cur = nullptr;
   while(i < d.size())
   {
      size_t e = d.find('\n', i); if(e == S::npos) e = d.size();
      S l = bbs_trim(d.substr(i, e - i));
      i = e + 1;
      if(l.empty() || l[0] == ';') continue;
      if(l[0] == '[') { sec = bbs_trim(l.substr(1, l.find(']') - 1)); if(!only) { cur = &v.add(list); (*cur)["section"] = sec; } continue; }
      if(only && !same(only, sec)) continue;
      size_t q = l.find(" = ");
      if(q == S::npos) q = l.find('=');
      if(q == S::npos || (!only && !cur)) continue;
      S rest = l.substr(l.compare(q, 3, " = ") == 0 ? q + 3 : q + 1), part[3];
      size_t a = 0;
      for(int k = 0; k < 3 && a <= rest.size(); k++) { size_t b = rest.find('|', a); if(b == S::npos) b = rest.size(); part[k] = bbs_trim(rest.substr(a, b - a)); a = b + 1; }
      S low = lower(part[0].substr(0, 8));
      bool web = low.compare(0, 7, "http://") == 0 || low == "https://" || low.compare(0, 6, "ftp://") == 0;
      if(!web && !part[0].empty() && part[0][0] != '/' && part[0][0] != '#' && low.compare(0, 7, "telnet:") != 0) part[0] = "https://" + part[0];
      Vars& x = only ? v.add(list) : cur->add("links");
      x["name"] = bbs_trim(l.substr(0, q));
      x["url"] = part[0]; x["text"] = part[1];
      if(!part[2].empty()) x["picture"] = "/banners/" + urlEncode(part[2]);
      if(!part[0].empty() && part[0][0] != '/' && part[0][0] != '#') x["outside"] = "1";
   }
}

/* the news feeds pbxrss keeps ([RSS Feed n] with Web = Yes) */
static void feeds(Vars& v, size_t max)
{
   PbxSettings st;
   st.load(bbs_dos.c_str());
   for(const PbxRssFeed& f : pbx_rss_feeds(st))
   {
      if(!f.web || f.level > user.level) continue;
      std::vector<PbxRssItem> it = pbx_rss_load(f);
      if(it.empty()) continue;
      Vars& x = v.add("feeds");
      x["feed"] = f.name;
      for(size_t i = 0; i < it.size() && i < max; i++)
      {
         Vars& y = x.add("items");
         y["title"] = it[i].title;
         y["url"] = it[i].link;
         if(it[i].date) { char b[24]; time_t t = time_t(it[i].date); strftime(b, sizeof b, "%d %b", localtime(&t)); y["date"] = b; }
      }
   }
}

/* ------------------------------------------------------------------ */
/* the visitor's own account                                           */
/* ------------------------------------------------------------------ */

static S dateText(const Date& d) { Date x = d; if(!x[0] || !x[1] || x[1] > 12) return ""; char b[24]; snprintf(b, sizeof b, "%d %s %d", x[0], months_short[x[1]], x.year()); return b; }
static S kbText(double kb) { char b[32]; if(kb >= 1048576) snprintf(b, sizeof b, "%.1f GB", kb / 1048576); else if(kb >= 1024) snprintf(b, sizeof b, "%.1f MB", kb / 1024); else snprintf(b, sizeof b, "%.0f KB", kb); return b; }

static void accountPage(const Req& q, Resp& r, Session *se, const S& id)
{
   Vars v;
   S err, done;
   if(q.method == "POST")
   {
      S what = q.arg("what");
      User u;
      if(!u.read(user_recnr) || !same(u.name, se->user)) { message(r, 500, text("Failed"), se); return; }
      bool online = bbs_is_online(user.name);
      auto passwordRight = [&] {
         if(tooMany(q.peer)) { err = text("TooManyLogins"); return false; }
         if(u.checkPassword(utf8_to_cp437_web(q.arg("password")).c_str())) return true;
         failed(q.peer, r);
         wlog("%s: %s gave a wrong password on the account page", q.peer.c_str(), user.name);
         err = text("WrongPassword");
         return false;
      };
      if(what == "password")
      {
         S n = utf8_to_cp437_web(q.arg("new"));
         if(!passwordRight()) ;
         else if(n != utf8_to_cp437_web(q.arg("again"))) err = text("PasswordsDiffer");
         else if(int(n.size()) < std::max<int>(1, cfg.min_passlength)) err = text("PasswordTooShort");
         else if(n.size() > 15) err = text("PasswordTooLong");
         else
         {
            u.setPassword(n.c_str());
            u.lastPwdChange.today();
            u.write(FALSE);
            User w;
            if(w.read(user_recnr))
            {
               std::lock_guard<std::mutex> l(g_sessMx);
               auto it = g_sess.find(id);
               if(it != g_sess.end()) it->second.pwMark = pwMark(w);       /* this visitor stays; other browsers are logged out */
            }
            wlog("%s: %s changed the password", q.peer.c_str(), user.name);
            done = text("PasswordChanged");
         }
      }
      else if(what == "email")
      {
         S a = bbs_trim(q.arg("email"));
         if(!passwordRight()) ;
         else if(!a.empty() && (a.size() > 60 || !pbx_good_address(a) || a.find_first_of("<>\",;\r\n") != S::npos)) err = text("BadEmail");
         else { user = u; pbx_set_email(a); user.write(FALSE); wlog("%s: %s changed the email address", q.peer.c_str(), user.name); done = text("Saved"); }
      }
      else if(what == "city")
      {
         S c = bbs_trim(utf8_to_cp437_web(q.arg("city")));
         for(char& ch : c) if((unsigned char)ch < 32) ch = ' ';
         if(online) err = text("OnlineNow");                 /* the node would write its own copy back */
         else if(c.empty()) err = text("NoCity");
         else { snprintf(u.city, sizeof u.city, "%s", c.c_str()); u.write(FALSE); user = u; done = text("Saved"); }
      }
      else if(what == "settings")
      {
         for(int i = 0; pbx_caller_set_name(i); i++)
            if(i == PBX_SET_HD) continue;                                            /* set on the terminal (menu function 94) */
            else if(i == PBX_SET_BLUESKY && q.arg("has_bluesky").empty()) continue;       /* not on the page: stays */
            else if(i == PBX_SET_BLUESKY && !q.arg("has_social").empty() && q.arg("set_social").empty()) continue;      /* nothing of theirs is posted then */
            else if(pbx_caller_set(i) != !q.arg(S("set_") + pbx_caller_set_name(i)).empty()) pbx_caller_set_to(i, !pbx_caller_set(i));
         done = text("Saved");
         PbxSettings st;
         st.load(syspath);
         if(const S how = q.arg("echo_notice"); !how.empty() && pbx_echo_notices_on(st))      /* not on the page: stays */
         {
            const int n = how == "off" ? PBX_ECHO_OFF : how == "now" ? PBX_ECHO_NOW : how == "daily" ? PBX_ECHO_DAILY : -1;
            if(n == PBX_ECHO_OFF || (n > 0 && u.email[0] && (u.pbxFlags & PBXU_VERIFIED))) pbx_echo_notice_set(n);
         }
         const bool social = !q.arg("set_social").empty();
         if(!q.arg("has_social").empty() && pbx_social_asks(st) && pbx_social_flag(st) && u.email[0] && (u.pbxFlags & PBXU_VERIFIED) && social != pbx_has_social(st, u.aFlags))
         {
            if(online) { done.clear(); err = text("OnlineNow"); }        /* the node would write its own copy back */
            else { pbx_set_social(st, u, social); u.write(FALSE); user = u; wlog("%s: %s switched social media %s", q.peer.c_str(), user.name, social ? "on" : "off"); }
         }
      }
      else if(what == "signature")
      {
         size_t most = 0;
         pbx_signature(&most);
         std::vector<S> l = wrap(utf8_to_cp437_web(q.arg("signature")));
         if(l.size() > most) err = text("SignatureTooLong");
         else if(!pbx_set_signature(l)) err = text("SaveFailed");
         else done = text("Saved");
      }
      if(err.empty() && !done.empty()) { redirect(r, "/account?done=" + urlEncode(what == "password" ? "PasswordChanged" : "Saved")); return; }
   }
   else if(q.arg("done") == "PasswordChanged" || q.arg("done") == "Saved" || q.arg("done") == "Welcome") done = text(q.arg("done").c_str());
   v["error"] = err; v["done"] = done;
   v["name"] = U(user.name); v["alias"] = U(user.alias); v["city"] = q.arg("what") == "city" ? q.arg("city") : U(user.city); v["email"] = U(user.email);
   if(user.email[0]) v[(user.pbxFlags & PBXU_VERIFIED) ? "verified" : "unverified"] = "1";
   v["level"] = std::to_string(user.level);
   v["calls"] = std::to_string(user.timesCalled); v["posts"] = std::to_string(user.msgsPosted);
   v["first_call"] = dateText(user.firstDate); v["last_call"] = dateText(user.lastDate);
   v["uploads"] = std::to_string(user.numUploads); v["upload_size"] = kbText(user.kbUploaded);
   v["downloads"] = std::to_string(user.numDownloads); v["download_size"] = kbText(user.kbDownloaded);
   char hm[40]; snprintf(hm, sizeof hm, "%lu:%02lu", (unsigned long)user.totalTimeUsed / 60, (unsigned long)user.totalTimeUsed % 60);
   v["time_online"] = hm;
   if(!(user.uFlags & UFLAG_IGNORE)) v["download_limit"] = kbText(double(download_limit));
   v["expires"] = dateText(user.expDate);
   if(pbx_badges_on())
      for(const PbxBadge& b : pbx_badge_rules())
      {
         S d = pbx_badge_date(user_recnr, b);
         if(d.size() != 8) continue;
         v["has_badges"] = "1";
         Vars& x = v.add("badges");
         x["badge"] = U(b.name); x["text"] = U(b.text); x["date"] = d.substr(0, 4) + "-" + d.substr(4, 2) + "-" + d.substr(6);
      }
   v["password_min"] = std::to_string(std::max<int>(1, cfg.min_passlength));
   v["two_factor"] = pbx_2fa_state() == 1 ? "1" : "";
   for(int i = 0; pbx_caller_set_name(i); i++) if(pbx_caller_set(i)) v[S("set_") + pbx_caller_set_name(i)] = "1";
   {
      PbxSettings st;
      st.load(syspath);
      auto on = [&](const char *k) { S x = st.get("Bluesky", k, "No"); return !x.empty() && strchr("YyTt1", x[0]); };
      if(on("Enabled") && (on("Logon") || on("Logoff")) && pbx_social_allowed(st, user.aFlags)) v["bluesky_calls"] = "1";
      if(pbx_social_asks(st) && pbx_social_flag(st) && user.email[0] && (user.pbxFlags & PBXU_VERIFIED)) v["social"] = "1";
      if(pbx_has_social(st, user.aFlags)) v["set_social"] = "1";
      if(pbx_echo_notices_on(st) && user.email[0] && (user.pbxFlags & PBXU_VERIFIED))
      {
         v["echo_notices"] = "1";
         static const char *HOW[] = { "echo_off", "echo_now", "echo_daily" };
         v[HOW[pbx_echo_notice_of(user_recnr)]] = "1";
      }
      if(atoi(st.get("Email", "MailArea", "0").c_str()) > 0) v["mail_domain"] = U(bbs_trim(st.get("Email", "Domain")));
   }
   size_t most = 0;
   S sig;
   for(const S& l : pbx_signature(&most)) sig += U(l) + "\n";
   v["signature"] = q.arg("what") == "signature" ? q.arg("signature") : sig;
   v["signature_lines"] = std::to_string(most);
   page(r, "account", v, se);
   if(!err.empty()) r.code = 400;
}

static const std::map<S, const char *> MIME = {
   { "html", "text/html; charset=utf-8" }, { "htm", "text/html; charset=utf-8" }, { "js", "application/javascript" }, { "css", "text/css" },
   { "png", "image/png" }, { "gif", "image/gif" }, { "jpg", "image/jpeg" }, { "jpeg", "image/jpeg" }, { "webp", "image/webp" }, { "ico", "image/x-icon" },
   { "svg", "image/svg+xml" }, { "woff", "font/woff" }, { "woff2", "font/woff2" }, { "ttf", "font/ttf" }, { "txt", "text/plain; charset=utf-8" },
   { "json", "application/json" }, { "mp3", "audio/mpeg" }, { "wav", "audio/wav" }, { "ogg", "audio/ogg" }, { "pdf", "application/pdf" },
   { "zip", "application/zip" }, { "wasm", "application/wasm" }, { "apk", "application/vnd.android.package-archive" } };

static bool staticFile(const Req& q, Resp& r)
{
   S p = q.path;
   if(p.find_first_of(S("\\:\0", 3)) != S::npos) return false;
   S full = g().root, part;
   if(p.back() == '/') p += "index.html";
   for(size_t i = 0; i <= p.size(); i++)
   {
      if(i < p.size() && p[i] != '/') { part += p[i]; continue; }
      if(!part.empty())
      {
         if(part[0] == '.' || part.back() == '.' || part.back() == ' ') return false;
         full += (full.back() == '\\' ? "" : "\\") + part;
         part.clear();
      }
   }
   size_t dot = full.rfind('.');
   if(dot == S::npos) return false;
   S ext = lower(full.substr(dot + 1));
   auto it = MIME.find(ext);
   if(it == MIME.end()) return false;
   S h = bbs_host(full);
   struct stat st;
   if(stat(h.c_str(), &st) || (st.st_mode & S_IFMT) != S_IFREG) return false;
   char tag[64]; snprintf(tag, sizeof tag, "\"%llx-%llx\"", (long long)st.st_mtime, (long long)st.st_size);
   r.extra += S("ETag: ") + tag + "\r\n";
   auto inm = q.h.find("if-none-match");
   r.cache = ext != "html" && ext != "htm" && ext != "js" && ext != "css";
   r.type = it->second;
   if(inm != q.h.end() && inm->second == tag) { r.code = 304; return true; }
   r.file = h; r.fileSize = st.st_size;
   return true;
}

/* ------------------------------------------------------------------ */
/* the wiki (wiki.hpp): everybody reads, callers from WikiLevel write   */
/* ------------------------------------------------------------------ */

static Wiki g_wiki;
struct WikiGuest { int level = 0; bool sysop = false, may = false; S handle; };
static const size_t WIKI_TEXT = 60000, WIKI_TITLE = 100, WIKI_NOTE = 200;

static S wikiDate(time_t t) { char b[32]; strftime(b, sizeof b, "%Y-%m-%d %H:%M", localtime(&t)); return b; }

/* a version as a line of a list; the one before it gives the size of the change */
static void wikiRow(Vars& x, const WikiPage& p, size_t i, bool sysop)
{
   const WikiRev& v = p.revs[i];
   x["slug"] = p.slug; x["title"] = p.last().title; x["rev"] = std::to_string(v.num);
   x["when"] = wikiDate(v.when); x["by"] = v.by;
   if(p.locked) x["locked"] = "1";
   if(v.hidden) x["hidden"] = "1";
   if(v.hidden && !sysop) return;
   x["note"] = v.note; x["open"] = "1";
   long d = long(v.bytes) - (i ? long(p.revs[i - 1].bytes) : 0);
   x["size"] = (d > 0 ? "+" : "") + std::to_string(d);
   if(!i) x["first"] = "1";
   else if(!p.revs[i - 1].hidden || sysop) x["before"] = std::to_string(p.revs[i - 1].num);
}

static void wikiSearch(Vars& v, const S& q)
{
   PbxQuery query;
   query.parse(wiki_fold(q));
   struct Hit { int rank; const WikiPage *p; size_t at, n; };
   std::vector<Hit> hits;
   for(auto& i : g_wiki.pages)
   {
      const WikiPage& p = i.second;
      if(p.deleted || query.terms.empty()) continue;
      S title = wiki_fold(p.last().title), body = wiki_fold(p.body);
      Hit h = { 0, &p, S::npos, 0 };
      bool ok = false;
      for(const auto& t : query.terms)
      {
         size_t a = title.find(t.s), b = body.find(t.s);
         if((a != S::npos || b != S::npos) == t.no) { ok = false; break; }
         if(t.no) continue;
         ok = true;
         if(a != S::npos) h.rank += title == t.s ? 1000 : 100;
         int n = 0;
         for(size_t k = b; k != S::npos && n < 20; k = body.find(t.s, k + t.s.size())) n++;
         h.rank += n;
         if(h.at == S::npos && b != S::npos) { h.at = b; h.n = t.s.size(); }
      }
      if(ok) hits.push_back(h);
   }
   std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.rank > b.rank; });
   v["count"] = std::to_string(hits.size());
   for(size_t i = 0; i < hits.size() && i < 100; i++)
   {
      const Hit& h = hits[i];
      const S& b = h.p->body;
      Vars& x = v.add("pages");
      x["slug"] = h.p->slug; x["title"] = h.p->last().title;
      size_t at = h.at == S::npos ? 0 : h.at, from = at > 80 ? at - 80 : 0, to = std::min(b.size(), at + h.n + 120);
      while(from < at && (b[from] & 0xC0) == 0x80) from++;
      while(to < b.size() && (b[to] & 0xC0) == 0x80) to++;
      x["left"] = (from ? "..." : "") + b.substr(from, at - from); x["hit"] = b.substr(at, h.n);
      x["right"] = b.substr(at + h.n, to - at - h.n) + (to < b.size() ? "..." : "");
   }
   if(hits.size() > 100) v["cut"] = "1";
}

static void wikiList(const Req& q, Resp& r, Session *se, const WikiGuest& w, Vars& v, const S& what)
{
   std::vector<const WikiPage *> list;
   v["list_" + what] = "1";
   if(what == "recent")
   {
      std::vector<std::pair<const WikiPage *, size_t>> all;
      for(auto& i : g_wiki.pages) if(!i.second.deleted) for(size_t k = 0; k < i.second.revs.size(); k++) all.push_back({ &i.second, k });
      std::stable_sort(all.begin(), all.end(), [](const std::pair<const WikiPage *, size_t>& a, const std::pair<const WikiPage *, size_t>& b)
                       { const WikiRev &x = a.first->revs[a.second], &y = b.first->revs[b.second]; return x.when != y.when ? x.when > y.when : x.num > y.num; });
      size_t pages = std::max<size_t>(1, (all.size() + 49) / 50), pg = size_t(std::min(long(pages), std::max(1L, q.num("page", 1))));
      for(size_t i = (pg - 1) * 50; i < all.size() && i < pg * 50; i++) wikiRow(v.add("changes"), *all[i].first, all[i].second, w.sysop);
      if(pg > 1) v["newer"] = std::to_string(pg - 1);
      if(pg < pages) v["older"] = std::to_string(pg + 1);
   }
   else if(what == "search") { S s = wiki_clean(q.arg("q"), 100); v["q"] = s; if(!s.empty()) { v["searched"] = "1"; wikiSearch(v, s); } }
   else if(what == "wanted")
   {
      std::map<S, std::vector<const WikiPage *>> from;
      for(auto& i : g_wiki.pages) if(!i.second.deleted) for(const S& l : i.second.links) { WikiPage *p = g_wiki.find(l); if(!p) from[l].push_back(&i.second); }
      std::vector<std::pair<S, std::vector<const WikiPage *>>> s(from.begin(), from.end());
      std::stable_sort(s.begin(), s.end(), [](const std::pair<S, std::vector<const WikiPage *>>& a, const std::pair<S, std::vector<const WikiPage *>>& b) { return a.second.size() > b.second.size(); });
      for(size_t i = 0; i < s.size() && i < 500; i++)
      {
         Vars& x = v.add("wanted");
         x["slug"] = s[i].first;
         for(size_t k = 0; k < s[i].second.size() && k < 5; k++) { Vars& y = x.add("from"); y["slug"] = s[i].second[k]->slug; y["title"] = s[i].second[k]->last().title; }
         if(s[i].second.size() > 5) x["more"] = std::to_string(s[i].second.size() - 5);
      }
   }
   else
   {
      std::set<S> linked;
      if(what == "orphans")
         for(auto& i : g_wiki.pages) if(!i.second.deleted) for(const S& l : i.second.links) { WikiPage *p = g_wiki.find(l); if(p && p != &i.second) linked.insert(p->slug); }
      for(auto& i : g_wiki.pages) if(i.second.deleted == (what == "deleted") && (what != "orphans" || (i.first != "home" && !linked.count(i.first)))) list.push_back(&i.second);
      std::stable_sort(list.begin(), list.end(), [](const WikiPage *a, const WikiPage *b) { return wiki_fold(a->last().title) < wiki_fold(b->last().title); });
      for(const WikiPage *p : list) wikiRow(v.add("pages"), *p, p->revs.size() - 1, w.sysop);
      v["count"] = std::to_string(list.size());
   }
   page(r, "wikilist", v, se);
}

static void wikiLines(Vars& v, const S& a, const S& b)
{
   for(const WikiDiff& d : wiki_diff(a, b))
   {
      Vars& x = v.add("lines");
      x["kind"] = d.kind == '+' ? "add" : d.kind == '-' ? "del" : d.kind == '@' ? "where" : "same";
      x["text"] = d.kind == '@' ? d.text : d.kind + d.text;
   }
}

static bool wikiTooFast(const S& name, bool count)         /* changes of one caller in the last hour */
{
   static std::map<S, std::vector<time_t>> done;
   auto& d = done[name];
   time_t now = time(nullptr);
   d.erase(std::remove_if(d.begin(), d.end(), [&](time_t t) { return now - t > 3600; }), d.end());
   if(count) d.push_back(now);
   return g().wikiPerHour > 0 && int(d.size()) >= g().wikiPerHour;
}

/* g_wiki.mx held */
static void wikiPages(const Req& q, Resp& r, Session *se, const WikiGuest& w)
{
   std::vector<S> part;
   for(size_t i = 6; i <= q.path.size();) { size_t e = std::min(q.path.size(), q.path.find('/', i)); part.push_back(q.path.substr(i, e - i)); i = e + 1; }
   const bool post = q.method == "POST", home = part.empty() || part[0].empty();
   S first = home ? "home" : part[0], act = part.size() > 1 ? part[1] : "";
   Vars v;
   if(w.may) v["can_edit"] = "1";
   if(!se) v["log_in"] = "1";
   if(w.sysop) v["wiki_sysop"] = "1";
   auto say = [&](int code, const char *t) { message(r, code, text(t), se); };
   auto mayWrite = [&]
   {
      if(!se) { redirect(r, "/login?back=" + urlEncode(q.path)); return false; }
      if(!w.may) { say(403, "WikiLevel"); return false; }
      return true;
   };
   if(part.size() > 2 || (post && home)) { say(404, "NoSuchPage"); return; }

   if(part.size() == 1 && (first == "all" || first == "recent" || first == "search" || first == "wanted" || first == "orphans" || (first == "deleted" && w.sysop))) { wikiList(q, r, se, w, v, first); return; }
   if(part.size() == 1 && first == "new")
   {
      if(!mayWrite()) return;
      S t = wiki_clean(q.arg("title"), WIKI_TITLE), s = wiki_slug(t);
      if(!s.empty()) { WikiPage *p = g_wiki.find(s); redirect(r, "/wiki/" + (p ? p->slug : s + "/edit?title=" + urlEncode(t))); return; }
      v["new"] = "1";
      page(r, "wikiedit", v, se);
      return;
   }

   S slug = wiki_slug(first);
   if(slug.empty()) { say(404, "NoSuchPage"); return; }
   WikiPage *p = g_wiki.find(slug);
   if(!post && (slug != first || (p && p->slug != slug)))              /* another way to write it, or its old address */
   {
      S t = q.arg("title");
      redirect(r, "/wiki/" + (p ? p->slug : slug) + (act.empty() ? "" : "/" + act) + (p || t.empty() ? "" : "?title=" + urlEncode(t)));
      return;
   }
   if(p) slug = p->slug;
   if(p && p->deleted && !w.sysop) { say(404, "WikiDeleted"); return; }
   v["slug"] = slug;
   if(slug == "home") v["is_home"] = "1";
   const S here = "/wiki/" + slug;
   if(p)
   {
      v["title"] = p->last().title; v["rev"] = std::to_string(p->last().num); v["when"] = wikiDate(p->last().when); v["by"] = p->last().by;
      if(p->locked) v["locked"] = "1";
      if(p->deleted) v["deleted"] = "1";
      if(p->locked && !w.sysop) v.v.erase("can_edit");
   }

   if(act == "edit")
   {
      if(!mayWrite()) return;
      if(p && p->locked && !w.sysop) { say(403, "WikiLocked"); return; }
      if(p && p->deleted) { say(403, "WikiDeleted"); return; }
      S title, body, note, err;
      int now = p ? p->last().num : 0, base = now;
      if(!post) { title = p ? p->last().title : wiki_clean(q.arg("title"), WIKI_TITLE); if(p) body = p->body; }
      else
      {
         title = wiki_clean(q.arg("title"), WIKI_TITLE); note = wiki_clean(q.arg("note"), WIKI_NOTE); base = int(q.num("base"));
         body = wiki_clean(q.arg("body"), WIKI_TEXT + 1, true);
         if(!q.arg("preview").empty()) { v["preview"] = "1"; v["preview_html"] = g_wiki.html(body.substr(0, WIKI_TEXT)); }
         else if(title.empty() || (!p && wiki_slug(title).empty())) err = text("WikiNoTitle");
         else if(body.empty()) err = text("NoText");
         else if(body.size() > WIKI_TEXT) err = text("WikiTooLong");
         else if(p && title == p->last().title && body == p->body) { redirect(r, here); return; }
         else if(base != now)
         {
            /* somebody else saved it meanwhile: show what they changed, keep this text, and let the visitor put them together */
            err = text("WikiChanged");
            S was;
            if(p && base > 0 && p->rev(base) && !p->rev(base)->hidden) g_wiki.text(*p, base, was);
            if(p) wikiLines(v, was, p->body);
            base = now;
         }
         else if(!w.sysop && wikiTooFast(se->user, false)) err = text("WikiTooFast");
         else
         {
            WikiRev n;
            n.when = time(nullptr); n.title = title; n.note = note; n.by = w.handle; n.name = U(se->user);
            if(g_wiki.save(slug, n, body))
            {
               wikiTooFast(se->user, true);
               wlog("%s: %s saved the wiki page %s, version %d", q.peer.c_str(), se->user.c_str(), slug.c_str(), now + 1);
               redirect(r, here);
               return;
            }
            wlog("wiki: %s could not be saved", slug.c_str());
            err = text("SaveFailed");
         }
      }
      if(!p) v["is_new"] = "1";
      v["error"] = err; v["title"] = title; v["body"] = body; v["note"] = note; v["base"] = std::to_string(base);
      v["title_most"] = std::to_string(WIKI_TITLE); v["note_most"] = std::to_string(WIKI_NOTE); v["body_most"] = std::to_string(WIKI_TEXT);
      page(r, "wikiedit", v, se);
      if(!err.empty()) r.code = base != int(q.num("base")) ? 409 : 400;
      return;
   }

   if(!p)
   {
      if(!act.empty() || post) { say(404, "NoSuchPage"); return; }
      S t = wiki_clean(q.arg("title"), WIKI_TITLE);
      v["missing"] = "1"; v["title"] = t.empty() ? slug : t; v["new_title"] = urlEncode(t);
      page(r, "wiki", v, se);
      if(slug != "home") r.code = 404;
      return;
   }

   if(post)
   {
      int n = int(q.num("rev"));
      const WikiRev *x = p->rev(n);
      bool ok = false;
      S to = here, did = act;
      if(act == "revert")
      {
         if(!mayWrite()) return;
         if(p->locked && !w.sysop) { say(403, "WikiLocked"); return; }
         if(!w.sysop && wikiTooFast(se->user, false)) { say(429, "WikiTooFast"); return; }
         S body;
         if(!x || p->deleted || (x->hidden && !w.sysop) || !g_wiki.text(*p, n, body)) { say(404, "WikiNoRev"); return; }
         if(x == &p->last()) { redirect(r, here); return; }
         WikiRev v2;
         v2.when = time(nullptr); v2.title = x->title; v2.by = w.handle; v2.name = U(se->user); v2.note = text("WikiReverted") + " " + std::to_string(n);
         ok = g_wiki.save(slug, v2, body);
         if(ok) wikiTooFast(se->user, true);
         did = "revert to " + std::to_string(n);
      }
      else if(!w.sysop) { say(403, "WikiSysop"); return; }
      else if(act == "lock" || act == "unlock") ok = g_wiki.set(*p, "lock", act == "lock" ? "1" : "0");
      else if(act == "delete" || act == "restore") ok = g_wiki.set(*p, "delete", act == "delete" ? "1" : "0");
      else if(act == "hide" || act == "show")
      {
         if(!x || (act == "hide" && x == &p->last())) { say(400, "WikiHideLast"); return; }
         ok = g_wiki.set(*p, act, std::to_string(n));
         to += "/history"; did += " version " + std::to_string(n);
      }
      else if(act == "rename")
      {
         S s = wiki_slug(q.arg("to"));
         WikiPage *o = g_wiki.find(s);
         if(s.empty() || (o && o != p) || s == slug) { say(400, "WikiNameTaken"); return; }
         ok = g_wiki.rename(slug, s);
         to = "/wiki/" + s; did = "rename to " + s;
      }
      else if(act == "erase")
      {
         if(!p->deleted || q.arg("sure").empty()) { say(400, "WikiNotSure"); return; }
         ok = g_wiki.erase(slug);
         to = "/wiki/deleted";
      }
      else { say(404, "NoSuchPage"); return; }
      wlog("%s: %s, wiki page %s: %s%s", q.peer.c_str(), se->user.c_str(), slug.c_str(), did.c_str(), ok ? "" : " FAILED");
      if(ok) redirect(r, to); else say(500, "SaveFailed");
      return;
   }

   if(act.empty())
   {
      int n = int(q.num("rev", p->last().num));
      const WikiRev *x = p->rev(n);
      S body;
      if(!x || (x->hidden && !w.sysop) || !g_wiki.text(*p, n, body)) { say(404, "WikiNoRev"); return; }
      if(x != &p->last()) { v["old"] = std::to_string(n); v["title"] = x->title; v["when"] = wikiDate(x->when); v["by"] = x->by; }
      v["body"] = g_wiki.html(body);
      page(r, "wiki", v, se);
      return;
   }
   if(act == "history")
   {
      for(size_t i = p->revs.size(); i-- > 0;)
      {
         Vars& x = v.add("revs");
         wikiRow(x, *p, i, w.sysop);
         if(i + 1 == p->revs.size()) x["current"] = "1";
         if(i + 2 == p->revs.size()) x["pick_a"] = "1";
      }
      if(p->revs.size() > 1) v["several"] = "1";
      page(r, "wikihistory", v, se);
      return;
   }
   if(act == "diff")
   {
      int a = int(q.num("a")), b = int(q.num("b", p->last().num));
      if(a > b) std::swap(a, b);
      const WikiRev *ra = p->rev(a), *rb = p->rev(b);
      S ta, tb;
      if(!rb || (a && !ra) || ((rb->hidden || (ra && ra->hidden)) && !w.sysop) || !g_wiki.text(*p, b, tb) || (ra && !g_wiki.text(*p, a, ta))) { say(404, "WikiNoRev"); return; }
      v["a"] = std::to_string(a); v["b"] = std::to_string(b);
      if(ra) { v["a_when"] = wikiDate(ra->when); v["a_by"] = ra->by; }
      v["b_when"] = wikiDate(rb->when); v["b_by"] = rb->by; v["b_note"] = rb->note;
      if(ra && ra->title != rb->title) { v["a_title"] = ra->title; v["b_title"] = rb->title; }
      wikiLines(v, ta, tb);
      page(r, "wikidiff", v, se);
      return;
   }
   say(404, "NoSuchPage");
}

/* ------------------------------------------------------------------ */

/* /watch: who is on and what they do, for everybody (also inside a page of the sites under FrameSites).
   /watch/now is only the changing part (WATCHNOW.HTML), which WATCH.JS asks for every few seconds: one
   look at the board serves everybody who watches */
static void watchPage(const S& p, Resp& r)
{
   static std::mutex mx;
   static Vars seen;
   static time_t when = 0;
   Vars v;
   {
      std::lock_guard<std::mutex> l(mx);
      if(time(nullptr) - when >= 5 || time(nullptr) < when)
      {
         std::lock_guard<std::mutex> l2(g_bbs);
         Vars n;
         std::vector<BbsRow> on = bbs_online();
         n["count"] = std::to_string(on.size());
         if(!on.empty()) n[on.size() == 1 ? "one" : "more"] = "1";
         n["calls_today"] = std::to_string(bbs_calls_today());
         if(g().guestLists)                               /* PublicLists = No: only the numbers */
         {
            n["names"] = "1";
            for(BbsRow& row : on) row.erase(row.begin() + 2);      /* not the city, live */
            addRows(n, "online", on, { "node", "name", "doing" });
            badgeNews(n);
            addRows(n, "callers", bbs_last_callers(8), { "name", "city", "time", "date" });
         }
         seen = n;
         when = time(nullptr);
      }
      v = seen;
   }
   v["bbs"] = g().name;
   v["telnet"] = g().termName;
   time_t t = time(nullptr);
   char b[16]; strftime(b, sizeof b, "%H:%M:%S", localtime(&t));
   v["clock"] = b;
   S page = pageFile(p == "/watch" ? "watch" : "watchnow");
   if(page.empty()) { message(r, 404, text("NoSuchPage"), nullptr); return; }
   r.body = template_fill(page, v, pageFile);
}

static void handle(const Req& q, Resp& r)
{
   if(g().watch && q.method != "POST" && (q.path == "/watch" || q.path == "/watch/now")) { watchPage(q.path, r); return; }   /* before the login: watching doesn't keep one alive */
   S id;
   Session copy, *se = nullptr;
   {
      auto c = q.cookie.find("pbxweb");
      if(c != q.cookie.end())
      {
         std::lock_guard<std::mutex> l(g_sessMx);
         auto it = g_sess.find(c->second);
         if(it != g_sess.end())
         {
            if(time(nullptr) - it->second.last > g().sessionMinutes * 60L) g_sess.erase(it);
            else { it->second.last = time(nullptr); copy = it->second; se = &copy; id = c->second; }
         }
      }
   }
   const S& p = q.path;
   if(p == "/login") { login(q, r, se); return; }
   if(p == "/code") { codePage(q, r, id, se); return; }
   bool in = se && !se->needCode;
   if(p == "/signup") { signUpPage(q, r, in ? se : nullptr); return; }
   if(q.method == "POST" && (!in || q.arg("csrf") != se->csrf)) { message(r, 403, text("FormTooOld"), in ? se : nullptr); return; }
   if(p == "/logout")
   {
      if(q.method == "POST") { std::lock_guard<std::mutex> l(g_sessMx); g_sess.erase(id); wlog("%s: %s logged out", q.peer.c_str(), copy.user.c_str()); }
      r.extra += "Set-Cookie: pbxweb=; Path=/; HttpOnly; Max-Age=0\r\n";
      redirect(r, "/");
      return;
   }
   if(p == "/terminal") { Vars v; v["cols"] = q.arg("cols"); S t = pageFile("terminal"); if(t.empty()) { message(r, 404, text("NoSuchPage"), in ? se : nullptr); return; }
                          v["bbs"] = g().name; v["host"] = g().host; v["telnet"] = g().termName; r.body = template_fill(t, v, pageFile); return; }
   if(p == "/" && g().termFirst && q.arg("home").empty() && !in) { redirect(r, "/terminal"); return; }

   if(g().wiki && (p == "/wiki" || p.compare(0, 6, "/wiki/") == 0))
   {
      WikiGuest w;
      if(in)
      {
         std::lock_guard<std::mutex> l(g_bbs);
         in = become(se);
         w.level = user.level;
         w.sysop = in && pbx_sees_invisible();
         w.may = in && (w.sysop || user.level >= g().wikiLevel);
         w.handle = user.alias[0] ? U(user.alias) : PBX_NO_HANDLE;
      }
      if(se && !se->needCode && !in) { std::lock_guard<std::mutex> l(g_sessMx); g_sess.erase(id); }
      std::lock_guard<std::mutex> l(g_wiki.mx);
      wikiPages(q, r, in ? se : nullptr, w);
      return;
   }

   bool msgs = p == "/messages" || p.compare(0, 10, "/messages/") == 0, mail = p == "/mail";
   bool files = p == "/files" || p.compare(0, 7, "/files/") == 0;
   bool account = p == "/account";
   if(p != "/" && p != "/callers" && p != "/links" && !account && !msgs && !mail && !files)
   {
      if(q.method != "POST" && staticFile(q, r)) return;
      message(r, 404, text("NoSuchPage"), in ? se : nullptr);
      return;
   }
   if(((msgs || mail) && !g().messages) || (files && !g().files)) { message(r, 404, text("NoSuchPage"), in ? se : nullptr); return; }

   int scan = 0;
   S virus;
   if(p == "/files/upload" && in && !q.upTemp.empty() && !q.upTooBig && q.upSize)
   {
      S dir, list, area;
      bool noScan;
      { std::lock_guard<std::mutex> l(g_bbs); noScan = uploadPlace(g().uploadArea, dir, list, area) && pbx_no_scan(dir); FileArea::close(); }
      if(!noScan) scan = scanUpload(q.upTemp, bbs_dos + "WEB\\TMP\\" + q.upTemp.substr(q.upTemp.find_last_of("/\\") + 1), virus);
   }

   std::lock_guard<std::mutex> l(g_bbs);
   if(!become(in ? se : nullptr) && in)
   {
      std::lock_guard<std::mutex> l2(g_sessMx);
      g_sess.erase(id);                                     /* deleted, locked, or a new password */
      in = false;
   }
   if(!in) se = nullptr;
   if((msgs || mail || files || account) && !in) { redirect(r, "/login?back=" + urlEncode(p)); return; }
   if(p == "/links") { Vars v; linkFile(v, "LINKS.INI", nullptr, "sections"); feeds(v, 8); page(r, "links", v, se); return; }
   if(p == "/" || p == "/callers")
   {
      Vars v;
      board(v, se, p == "/" ? 10 : 50);
      if(p == "/") { linkFile(v, "HOME.INI", "Banners", "banners"); linkFile(v, "HOME.INI", "Games", "games"); v["telnet"] = g().termName; }
      page(r, p == "/" ? "home" : "callers", v, se);
      return;
   }
   if(account)
   {
      try { accountPage(q, r, se, id); }
      catch(PbxExit&) { message(r, 500, text("Failed"), se); }
      catch(std::exception& e) { message(r, 500, text("Failed"), se); wlog("%s: account: %s", q.peer.c_str(), e.what()); }
      return;
   }

   int area = 0; long num = 0; S rest;
   {
      size_t a = p.find('/', 1);
      if(a != S::npos) { area = atoi(p.c_str() + a + 1); size_t b = p.find('/', a + 1); if(b != S::npos) { rest = p.substr(b + 1); num = atol(rest.c_str()); } }
   }
   msgbase.open();
   try
   {
      if(mail) mailPage(q, r, se);
      else if(msgs)
      {
         if(!area) areasPage(r, se);
         else if(rest == "post") postPage(q, r, se, area);
         else if(num > 0) readPage(r, se, area, num);
         else listPage(q, r, se, area);
      }
      else if(p == "/files/search") searchPage(q, r, se);
      else if(p == "/files/upload") uploadPage(q, r, se, scan, virus);
      else if(!area) fileAreasPage(r, se);
      else if(!rest.empty()) downloadFile(q, r, se, area, rest);
      else filesPage(q, r, se, area);
   }
   catch(PbxExit&) { message(r, 500, text("Failed"), se); wlog("%s: %s ended with an error", q.peer.c_str(), p.c_str()); }
   catch(std::exception& e) { message(r, 500, text("Failed"), se); wlog("%s: %s: %s", q.peer.c_str(), p.c_str(), e.what()); }
   msgbase.close();
   FileArea::close();
}

/* PB-X on the fediverse (docs/FEDIVERSE.md): for other servers, not for browsers.  true = answered */
static std::atomic<const FediCfg *> g_fediCfg(new FediCfg);
static const FediCfg& g_fedi() { return *g_fediCfg; }
static S g_fediDir;
static bool fedi(Req& q, const S& target, const S& body, Resp& r)
{
   if(q.path == "/.well-known/atproto-did" && q.method != "POST")       /* Bluesky asks whose name this host is (docs/BLUESKY.md) */
   {
      if(!fedi_read(pbx_social_folder() + "DID.TXT", r.body) || r.body.compare(0, 4, "did:") != 0) { r.code = 404; r.body = "Not here\n"; }
      else while(!r.body.empty() && (unsigned char)r.body.back() <= ' ') r.body.pop_back();
      r.type = "text/plain";
      return true;
   }
   if(!g_fedi().on || (q.path.compare(0, 6, "/fedi/") != 0 && q.path != "/.well-known/webfinger")) return false;
   const bool post = q.method == "POST";
   const S list = "{\"@context\":\"https://www.w3.org/ns/activitystreams\",\"id\":" + mj::quote(g_fedi().base() + q.path) + ",\"type\":\"OrderedCollection\",\"totalItems\":0,\"orderedItems\":[]}";
   r.type = "application/activity+json";
   if(q.path == "/fedi/inbox" && post)
   {
      S why;
      r.type = "text/plain";
      r.code = fedi_inbox(g_fedi(), g_fediDir, target, q.h, body, why);
      r.body = r.code == 202 ? "" : "Not accepted\n";
      if(!why.empty()) wlog("%s: fediverse: %d, %s", q.peer.c_str(), r.code, why.c_str());
      return true;
   }
   if(post) r.code = 405;
   else if(q.path == "/.well-known/webfinger") { r.body = fedi_webfinger(g_fedi(), q.arg("resource")); r.type = "application/jrd+json"; }
   else if(q.path == "/fedi/board") r.body = fedi_actor_json(g_fedi(), g_fediDir);
   else if(q.path.compare(0, 8, "/fedi/p/") == 0)
   {
      S f = fedi_object_file(g_fediDir, q.path.substr(8));
      if(!f.empty() && fedi_read(f, r.body) && r.body.find("\"type\":\"Tombstone\"") != S::npos) r.code = 410;
   }
   else if(q.path == "/fedi/outbox" || q.path == "/fedi/followers") r.body = list;
   if(r.body.empty()) { if(r.code == 200) r.code = 404; r.type = "text/plain"; r.body = "Not here\n"; }
   return true;
}

/* ------------------------------------------------------------------ */
/* HTTP (from pbxd only)                                               */
/* ------------------------------------------------------------------ */

static const char *reason(int c)
{
   switch(c) { case 200: return "OK"; case 202: return "Accepted"; case 303: return "See Other"; case 304: return "Not Modified"; case 400: return "Bad Request"; case 401: return "Unauthorized";
               case 403: return "Forbidden"; case 404: return "Not Found"; case 409: return "Conflict"; case 410: return "Gone"; case 405: return "Method Not Allowed"; case 413: return "Payload Too Large"; case 429: return "Too Many Requests"; case 503: return "Service Unavailable"; default: return "Error"; }
}

static void serve(long long s)
{
   NetConn c;
   c.attach(s, 60);
   c.setMaxLine(20000);
   S l;
   if(!c.readLine(l)) return;
   Req q;
   size_t a = l.find(' '), b = l.rfind(' ');
   if(a == S::npos || b <= a) return;
   q.method = l.substr(0, a);
   S target = l.substr(a + 1, b - a - 1);
   while(c.readLine(l) && !l.empty())
   {
      size_t k = l.find(':');
      if(k != S::npos) q.h[lower(bbs_trim(l.substr(0, k)))] = bbs_trim(l.substr(k + 1));
   }
   if(q.h["x-pbx-key"] != g().key || g().key.empty()) return;       /* not pbxd */
   q.peer = q.h["x-pbx-peer"]; q.tls = q.h["x-pbx-tls"] == "1"; q.host = q.h["host"];
   size_t qm = target.find('?');
   q.path = urlDecode(target.substr(0, qm), false);
   if(q.path.empty() || q.path[0] != '/') q.path = "/";
   if(q.path.size() > 1 && q.path.back() == '/' && q.path.find('.') == S::npos) q.path.pop_back();
   if(qm != S::npos) parseForm(target.substr(qm + 1), q.q);
   {
      S ck = q.h["cookie"]; size_t i = 0;
      while(i < ck.size())
      {
         size_t e = ck.find(';', i); if(e == S::npos) e = ck.size();
         S kv = bbs_trim(ck.substr(i, e - i)); size_t k = kv.find('=');
         if(k != S::npos) q.cookie[kv.substr(0, k)] = kv.substr(k + 1);
         i = e + 1;
      }
   }
   Resp r;
   size_t n = size_t(strtoul(q.h["content-length"].c_str(), nullptr, 10));
   struct Temp { S& f; ~Temp() { if(!f.empty()) remove(f.c_str()); } } temp = { q.upTemp };       /* what wasn't moved goes */
   static std::atomic<int> receiving(0);
   if(q.method == "POST" && q.path == "/files/upload" && g().uploads && g().files)
   {
      long long left = (long long)n;
      bool room = ++receiving <= 8;
      bool ok = room && receiveUpload(c, left, q);
      S drop;
      while(left > 0 && c.readBytes(size_t(std::min<long long>(left, 16384)), drop)) left -= 16384;      /* or the answer gets lost */
      receiving--;
      if(ok) handle(q, r);
      else message(r, room ? 403 : 429, text(room ? "FormTooOld" : "UploadsBusy"), nullptr);
   }
   else if(q.method != "GET" && q.method != "HEAD" && q.method != "POST") { r.code = 405; r.body = "Not allowed\n"; r.type = "text/plain"; }
   else if(n > 300000) { r.code = 413; r.body = "Too big\n"; r.type = "text/plain"; }
   else
   {
      S body;
      if(n && !c.readBytes(n, body)) return;
      if(!fedi(q, target, body, r))
      {
         if(q.method == "POST") parseForm(body, q.form);
         handle(q, r);
      }
   }
   bool head = q.method == "HEAD";
   S h = "HTTP/1.1 " + std::to_string(r.code) + " " + reason(r.code) + "\r\nContent-Type: " + r.type + "\r\n" + r.extra;
   h += r.cache ? "Cache-Control: public, max-age=86400\r\n" : "Cache-Control: no-cache\r\n";
   if(!r.fileName.empty())
   {
      S ascii; for(char ch : r.fileName) ascii += (unsigned char)ch < 32 || (unsigned char)ch > 126 || ch == '"' || ch == '\\' ? '_' : ch;
      h += "Content-Disposition: attachment; filename=\"" + ascii + "\"; filename*=UTF-8''" + urlEncode(r.fileName) + "\r\n";
      size_t t = h.find("Content-Type: "); h.replace(t, h.find("\r\n", t) - t, "Content-Type: application/octet-stream");
   }
   if(!r.file.empty())
   {
      FILE *f = fopen(r.file.c_str(), "rb");
      if(!f) { c.writeAll("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"); return; }
      c.writeAll(h + "Content-Length: " + std::to_string(r.fileSize) + "\r\nConnection: close\r\n\r\n");
      if(!head)
      {
         S buf(65536, 0);
         long long left = r.fileSize;
         while(left > 0)
         {
            size_t k = fread(&buf[0], 1, size_t(std::min<long long>(left, (long long)buf.size())), f);
            if(!k || !c.writeAll(buf.substr(0, k))) break;
            left -= (long long)k;
         }
      }
      fclose(f);
      return;
   }
   if(r.code == 304) { c.writeAll(h + "Connection: close\r\n\r\n"); return; }
   c.writeAll(h + "Content-Length: " + std::to_string(r.body.size()) + "\r\nConnection: close\r\n\r\n" + (head ? "" : r.body));
}

static void onSignal(int) { g_stop = true; }

static S g_key;                          /* only pbxd and pbxweb know it */

/* at the start, and when pbxcfg has saved others (g_bbs held then) */
static void useSettings(const PbxSettings& st)
{
   WebSettings n;
   auto get = [&](const char *k, const char *d) { return bbs_trim(st.get("Web", k, d)); };
   n.key = g_key;
   n.name = get("Title", "");
   {
      User s;                                               /* the sysop's handle; the name in pbxcfg when it isn't a user's, or without one */
      n.sysop = U(s.search(cfg.sysopname) && same(s.name, S(cfg.sysopname)) && s.alias[0] ? s.alias : cfg.sysopname);
   }
   if(n.name.empty()) n.name = cfg.bbsname[0] ? U(cfg.bbsname) : "PB-X BBS";
   n.host = get("HostName", "");
   n.termName = get("TelnetAddress", "");
   auto dir = [&](const S& v, const char *d) { S p = v.empty() ? bbs_dos + d : v; if(p.back() != '\\') p += '\\'; return p; };
   n.root = dir(get("Root", ""), "WEB\\WWW");
   n.pages = dir(get("Pages", ""), "WEB\\PAGES");
   n.guestLists = yes(get("PublicLists", ""), true);
   n.loginTls = yes(get("LoginNeedsTLS", ""), true);
   n.messages = yes(get("Messages", ""), true);
   n.files = yes(get("Files", ""), true);
   n.post = yes(get("Posting", ""), true);
   n.termFirst = lower(get("FrontPage", "Home")) == "terminal";
   n.level = atoi(get("LoginLevel", "0").c_str());
   n.sessionMinutes = std::max(5, atoi(get("SessionMinutes", "60").c_str()));
   n.uploads = yes(get("Uploads", ""), true);
   n.uploadLevel = atoi(get("UploadLevel", "0").c_str());
   n.uploadArea = atoi(get("UploadArea", "0").c_str());
   n.uploadMost = std::max(1LL, atoll(get("MaxUploadMB", "50").c_str())) << 20;
   n.signUp = yes(get("SignUp", ""), false);
   n.signUpsPerDay = atoi(get("SignUpsPerDay", "3").c_str());
   n.wiki = yes(get("Wiki", ""), false);
   n.watch = yes(get("Watch", ""), false);
   n.wikiLevel = st.number("Web", "WikiLevel", 25, 0, 65535);
   n.wikiPerHour = atoi(get("WikiChangesPerHour", "30").c_str());
   n.emailArea = atoi(st.get("Email", "MailArea", "0").c_str());
   FediCfg fc = fedi_config(st, cfg.bbsname[0] ? U(cfg.bbsname) : n.name);
   g_fediDir = bbs_data + "FEDI" + bbs_data.back();
   S logs = bbs_dos + "LOGS\\";
   pbx_mkdir(logs.c_str());
   S lf = get("LogFile", "");
   n.logFile = bbs_host(lf.empty() ? logs + "WEB.LOG" : lf);
   g_settings = new WebSettings(n);
   fedi_same_name(fc, g_fediDir);
   if(fc.on && !fc.wrong.empty()) { wlog("fediverse switched off: PBX.INI [Fediverse]: %s", fc.wrong.c_str()); fc.on = false; }
   g_fediCfg = new FediCfg(fc);
   static bool wikiOpen = false;
   if(n.wiki && !wikiOpen)
   {
      wikiOpen = true;
      S w = bbs_data + "WIKI";
      pbx_mkdir(w.c_str());
      g_wiki.open(w + bbs_data.back(), [](const S& s) { wlog("%s", s.c_str()); });
   }
}

int main(int argc, char **argv)
{
   pbx_log_args(argc, argv);
   S sysDir, dosDir;
   int port = 0;
   for(int i = 1; i < argc; i++)
   {
      S a = argv[i];
      if(a.size() > 2 && a[0] == '-' && a[1] == 'D') sysDir = a.substr(2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'S') dosDir = a.substr(2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'P') port = atoi(a.c_str() + 2);
      else { printf("pbxweb - the pages of PB-X's web server.  pbxd starts it ([Web] in PBX.INI, docs/WEB.md).\n"); return 0; }
   }
   const char *key = getenv("PBXWEB_KEY");
   if(!port || !key || !*key) { fprintf(stderr, "pbxweb: is started by pbxd ([Web] in PBX.INI)\n"); return 2; }
   S why;
   if(!bbs_start(sysDir, dosDir, "PBXWEB", why)) { fprintf(stderr, "pbxweb: %s\n", why.c_str()); return 2; }
   g_key = key;
   PbxWatch watch;                       /* before they are read */
   watch.add(bbs_host(bbs_dos + "CONFIG.PRO"));
   watch.add(bbs_host(bbs_dos + "LIMITS.PRO"));
   {
      PbxSettings st;
      watch.add(st.load(bbs_dos.c_str()) ? st.path : bbs_data + "PBX.INI");
      st.load(bbs_dos.c_str());
      pbx_read_limits();
      if(num_limits < 1) num_limits = 1;
      useSettings(st);
   }
   /* its own folder for MSGTMP: pbxmail and the nodes write theirs elsewhere */
   S tmp = bbs_dos + "WEB\\TMP";
   pbx_mkdir((bbs_dos + "WEB").c_str());
   pbx_mkdir(tmp.c_str());
   if(chdir(bbs_host(tmp).c_str())) { fprintf(stderr, "pbxweb: can't use %s\n", tmp.c_str()); return 2; }
   msgbase.close();

   netconn_startup();
   signal(SIGINT, onSignal);
   signal(SIGTERM, onSignal);
   long long ls = webos_listen(port);
   if(ls < 0) { wlog("can't use the local port %d", port); return 3; }
   wlog("pbxweb started: %s", g().name.c_str());
   static std::atomic<int> busy(0);
   while(!g_stop)
   {
      if(const unsigned w = watch.poll())
      {
         std::lock_guard<std::mutex> l(g_bbs);
         PbxSettings st;
         if(w & 1) pbx_reload_config();
         if(w & 2) pbx_read_limits();
         if(st.load(bbs_dos.c_str()))
         {
            pbx_log_reload(bbs_dos.c_str());
            useSettings(st);
            wlog("new settings");
         }
         for(int i = 0; i < 3; i++) if(w & (1u << i)) watch.still(i);     /* written again meanwhile: once more */
      }
      long long s = webos_accept(ls, 1000);
      if(s < 0) continue;
      if(busy >= 100) { webos_close(s); continue; }
      busy++;
      std::thread([s] { try { serve(s); } catch(...) {} busy--; }).detach();
   }
   wlog("pbxweb ended");
   return 0;
}
