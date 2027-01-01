/*
 * pbxsky.cpp - PB-X: the board's own Bluesky account
 *
 * From the schedule, every few minutes: makes the announcements that are
 * switched on (new files, badges, new doors, texts at set times) and sends the
 * posts that may go out.  What callers write waits for the sysop (menu function
 * 103, src/bbs/pbx_social.cpp).  docs/BLUESKY.md
 *
 * A post has its name over there before it is sent, and sending means "put it
 * there under this name": again after a lost answer doesn't make a second one.
 * The app password is never in a log.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <set>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_socialflag.hpp"
#include "pbx_dbglog.hpp"
#include "pbx_desc.hpp"
#include "pbx_public.hpp"
#include "pbx_social.hpp"
#include "pbx_version.h"
#include "article.hpp"
#include "ftnarc.hpp"
#include "http.hpp"
#include "minijson.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOUSER                                              /* its MSG isn't ours */
#include <windows.h>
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
static S g_dir;                                     /* DATA\SOCIAL\ */
static PbxSettings g_st;
static S g_board;
static bool g_dry = false;                          /* preview: show, keep nothing */
static const int PER_RUN = 5;
static const int CALL_OLD = 1800;                   /* seconds: who came longer ago isn't news */
static const int KEEP_DAYS = 3;                     /* what couldn't be sent for so long isn't news any more */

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

static S strip(S s) { while(!s.empty() && isspace((unsigned char)s.back())) s.pop_back(); while(!s.empty() && isspace((unsigned char)s[0])) s.erase(0, 1); return s; }
static S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static S get(const char *k, const char *d = "") { return strip(g_st.get("Bluesky", k, d)); }
static bool yes(const char *k) { S v = get(k, "No"); return !v.empty() && strchr("YyTt1", v[0]); }

static bool readAll(const S& path, S& t)
{
   t.clear();
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return false;
   char b[8192]; size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0) t.append(b, n);
   const bool ok = !ferror(f);
   fclose(f);
   return ok;
}
/* whole or not at all */
static bool writeAll(const S& path, const S& t)
{
   if(g_dry) return true;
   FILE *f = fopen((path + ".new").c_str(), "wb");
   if(!f) return false;
   bool ok = fwrite(t.data(), 1, t.size(), f) == t.size();
   ok = fclose(f) == 0 && ok;
   if(!ok) { remove((path + ".new").c_str()); return false; }
#ifdef _WIN32
   if(MoveFileExA((path + ".new").c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
#else
   if(rename((path + ".new").c_str(), path.c_str()) == 0) return true;
#endif
   remove((path + ".new").c_str());
   return false;
}
static std::vector<S> lines(const S& t)
{
   std::vector<S> v;
   for(size_t a = 0; a < t.size();)
   {
      size_t e = t.find('\n', a); if(e == S::npos) e = t.size();
      S l = t.substr(a, e - a);
      while(!l.empty() && l.back() == '\r') l.pop_back();
      v.push_back(l);
      a = e + 1;
   }
   return v;
}

/* ------------------------------------------------------------------ */
/* announcements                                                       */
/* ------------------------------------------------------------------ */

/* when it was made is in its name */
static time_t made(const S& id)
{
   uint64_t v = 0;
   for(char c : id) v = v << 5 | uint64_t(S("234567abcdefghijklmnopqrstuvwxyz").find(c));
   return time_t((v >> 10) / 1000000);
}

/* Makes a post and notes in the file `name` that it was announced.  The post is held back until that is noted:
   when either can't be written, nothing goes out and it comes again with the next run, so it isn't lost and isn't sent twice. */
static bool make(const char *kind, const S& text, const char *name, const S& state)
{
   PbxSocial p;
   p.kind = kind; p.ok = !yes("AskFirst"); p.text = text;
   if(g_dry) { printf("---- %s, %d characters%s\n%s\n", kind, int(text.size()), p.ok ? "" : ", you are asked first", cp437_to_utf8(text).c_str()); return true; }
   const S path = g_dir + name;
   S old;
   const bool had = readAll(path, old);
   if(!pbx_social_add(p, true)) { say("!can't write in DATA\\SOCIAL\\Q; again with the next run"); return false; }
   if(!writeAll(path, state)) { pbx_social_drop(p); say("!can't write %s; again with the next run", name); return false; }
   if(!pbx_social_release(p))
   {
      pbx_social_drop(p);
      const bool back = had ? writeAll(path, old) : remove(path.c_str()) == 0;
      say("!can't write in DATA\\SOCIAL\\Q; %s", back ? "again with the next run" : "this post is lost");
      return false;
   }
   say("A post about %s %s", kind, p.ok ? "goes out" : "waits for the sysop (menu function 103)");
   return true;
}
static bool note(const char *name, const S& state)
{
   if(writeAll(g_dir + name, state)) return true;
   say("!can't write %s", name);
   return false;
}

/* as many of the lines as fit, and how many there are more */
static S list(const S& head, const std::vector<S>& v)
{
   S t = head;
   size_t n = 0;
   for(; n < v.size(); n++)
   {
      S l = v[n].size() > 80 ? v[n].substr(0, 77) + "..." : v[n];
      if(t.size() + 1 + l.size() + (n + 1 < v.size() ? 20 : 0) > PBX_SOCIAL_MAX) break;
      t += "\n" + l;
   }
   if(n < v.size()) t += "\n... and " + std::to_string(v.size() - n) + " more";
   return t;
}

static bool wild(const char *p, const char *s)
{
   for(; *p; p++, s++)
   {
      if(*p == '*') { for(;; s++) { if(wild(p + 1, s)) return true; if(!*s) return false; } }
      if(!*s || (*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*s))) return false;
   }
   return !*s;
}

static int areaLevel() { return pbx_social_number(g_st, "AreaLevel", cfg.newuserlevel, 0, 65535); }

static S key(const S& name)                         /* by name only: a file that moves to another area isn't new */
{
   uint64_t h = 1469598103934665603ULL;
   for(unsigned char c : name) { h ^= uint64_t(toupper(c)); h *= 1099511628211ULL; }
   char b[20];
   snprintf(b, sizeof b, "%016llx", (unsigned long long)h);
   return b;
}

/* a description without what the list may have in front of it: "MM-DD-YYYY  size [n] ", "size [n] " or "[n] "
   (n = how often it was taken).  Without the [n] it is all description. */
static S bare(const S& d)
{
   auto digits = [&](size_t i) { while(i < d.size() && isdigit((unsigned char)d[i])) i++; return i; };
   auto blanks = [&](size_t i) { while(i < d.size() && (d[i] == ' ' || d[i] == '\t')) i++; return i; };
   size_t i = 0, e;
   if(digits(0) == 2 && d[2] == '-' && digits(3) == 5 && d[5] == '-' && digits(6) == 10 && blanks(10) > 10) i = blanks(10);
   if((e = digits(i)) > i && blanks(e) > e) i = blanks(e);
   if(i >= d.size() || d[i] != '[' || (e = digits(i + 1)) == i + 1 || e >= d.size() || d[e] != ']') return d;
   return strip(d.substr(e + 1));
}

/* false: the state can't be kept, so nothing is announced */
static bool newFiles(long long now)
{
   struct stat sb;
   char host[1024];
   pbx_host_path((S(syspath) + "FILECFG.PRO").c_str(), host, sizeof host);
#ifndef _WIN32
   pbx_resolve_case(host, sizeof host);
#endif
   if(stat(host, &sb)) return true;                 /* no file areas: opening it would end the program */
   S t;
   const S path = g_dir + "FILES.TXT";
   std::set<S> seen;
   long long last = 0;
   if(readAll(path, t)) { std::vector<S> v = lines(t); if(!v.empty()) last = atoll(v[0].c_str()); for(size_t i = 1; i < v.size(); i++) if(v[i].size() == 16) seen.insert(v[i]); }
   else if(ftn_exists(path)) { say("!can't read FILES.TXT"); return false; }
   const bool learn = !last || now - last > 8 * 86400LL;      /* just switched on: what is there isn't new */
   std::vector<S> skip;
   { S a = get("SkipAreas", "*crack*;*adult*;*xxx*"); while(!a.empty()) { size_t e = a.find(';'); skip.push_back(strip(a.substr(0, e))); a = e == S::npos ? S() : a.substr(e + 1); } }
   std::vector<S> add, show;
   const int level = areaLevel();
   AccessFlags none;
   FileArea fa;
   for(int i = 1; i <= FileArea::highAreaNum(); i++)
   {
      if(!fa.read(i) || !fa.filepath[0]) continue;
      bool open = fa.newFiles() && fa.level <= level && !memcmp(&fa.flags, &none, sizeof none);
      for(const S& w : skip) if(!w.empty() && wild(w.c_str(), (const char *)fa.name)) open = false;
      S dir = (char *)fa.filepath;
      if(dir.back() != '\\') dir += '\\';
      pbx_host_path((fa.listpath[0] ? S((char *)fa.listpath) : dir + "FILES.BBS").c_str(), host, sizeof host);
#ifndef _WIN32
      pbx_resolve_case(host, sizeof host);
#endif
      if(!readAll(host, t)) continue;
      for(const S& l : lines(t.substr(0, t.find('\x1a'))))
      {
         if(l.empty() || strchr(" \t-;*+|!", l[0])) continue;
         size_t e = l[0] == '"' ? l.find('"', 1) : l.find_first_of(" \t");
         S name = l[0] == '"' ? l.substr(1, e == S::npos ? e : e - 1) : l.substr(0, e), desc = e == S::npos ? S() : strip(l.substr(l[0] == '"' ? e + 1 : e));
         const S k = key(name);
         if(name.empty() || seen.count(k)) continue;
         if(!learn)
         {
            pbx_host_path((dir + name).c_str(), host, sizeof host);
#ifndef _WIN32
            pbx_resolve_case(host, sizeof host);
#endif
            if(stat(host, &sb)) continue;           /* not there yet */
         }
         seen.insert(k);
         add.push_back(k);
         if(learn || !open) continue;
         desc = bare(desc);
         desc = strip(pbx_desc_plain(desc));
         show.push_back(name + (desc.empty() ? "" : ": " + desc));
      }
   }
   S all = std::to_string(now) + "\n";
   for(const S& k : seen) all += k + "\n";
   if((learn || show.empty()) && !note("FILES.TXT", all)) return false;
   if(learn) { say("New files: %d files are known now; the next new ones are announced", int(seen.size())); return true; }
   if(show.empty()) return true;
   return make("files", list(std::to_string(show.size()) + (show.size() == 1 ? " new file on " : " new files on ") + g_board + ":", show), "FILES.TXT", all);
}

static bool badges()
{
   const char *dd = pbx_data_dir();
   char host[1024];
   if(!dd) pbx_host_path(FileName(syspath, "BADGES.TXT"), host, sizeof host);
   S t, at;
   readAll(dd ? S(dd) + "BADGES.TXT" : S(host), t);
   const S path = g_dir + "BADGES.POS";
   const bool learn = !readAll(path, at);
   if(learn && ftn_exists(path)) { say("!can't read BADGES.POS"); return false; }
   size_t from = size_t(atoll(at.c_str()));
   if(from > t.size()) from = t.size();             /* the file is a new one */
   const size_t end = t.rfind('\n') == S::npos ? 0 : t.rfind('\n') + 1;
   if(end == from && !learn) return true;
   const S pos = std::to_string(end) + "\n";
   if(learn) return note("BADGES.POS", pos);
   std::vector<S> v;
   PbxSettings st;
   st.load(syspath);
   for(const S& l : lines(t.substr(from, end > from ? end - from : 0)))
   {
      size_t a = l.find('\t'), e = a == S::npos ? a : l.find('\t', a + 1);
      if(e == S::npos) continue;
      User u;
      if(pbx_social_asks(st) && (!u.search((char *)l.substr(a + 1, e - a - 1).c_str()) || !pbx_social_allowed(st, u.aFlags))) continue;      /* said no, or wasn't asked */
      v.push_back(pbx_public_name(l.substr(a + 1, e - a - 1).c_str()) + ": " + l.substr(e + 1));
   }
   return v.empty() ? note("BADGES.POS", pos) : make("badges", list("New badges for callers of " + g_board + ":", v), "BADGES.POS", pos);
}

/* games that are new in the door list (docs/DOORLIST.md) */
static bool newDoors()
{
   const char *dd = pbx_data_dir();
   char host[1024];
   if(!dd) pbx_host_path(FileName(syspath, "DOORLIST.DAT"), host, sizeof host);
   S t, old;
   if(!readAll(dd ? S(dd) + "DOORLIST.DAT" : S(host), t)) return true;
   const S path = g_dir + "DOORS.TXT";
   const bool learn = !readAll(path, old);
   if(learn && ftn_exists(path)) { say("!can't read DOORS.TXT"); return false; }
   std::set<S> seen;
   for(const S& l : lines(old)) seen.insert(l);
   std::vector<S> v;
   bool hidden = false, more = false;
   for(const S& l : lines(t))
   {
      std::vector<S> f;
      for(size_t a = 0; a <= l.size();) { size_t e = l.find('\t', a); if(e == S::npos) e = l.size(); f.push_back(l.substr(a, e - a)); a = e + 1; }
      if(f[0] == "C") { S x; for(size_t i = 2; i < f.size(); i++) x += f[i] + " "; hidden = f.size() > 4 && f[4].find('H') != S::npos; if(f.size() > 2 && f[2] != "-" && f[2].size() > 1 && atoi(f[2].c_str() + 1) > areaLevel()) hidden = true; }
      if(f[0] != "G" || f.size() < 2 || f[1].empty() || f[1] == "-" || !seen.insert(low(f[1])).second) continue;
      more = true;
      const S acc = f.size() > 4 ? f[4] : S("-");
      if(hidden || (acc.size() > 1 && acc[0] == 's' && atoi(acc.c_str() + 1) > areaLevel()) || acc.find('f') != S::npos) continue;
      const S by = f.size() > 3 && f[3] != "-" ? f[3] : S();
      v.push_back(f[1] + (by.empty() ? "" : " by " + by));
   }
   S all;
   for(const S& s : seen) all += s + "\n";
   if(learn || v.empty()) return !(more || learn) || note("DOORS.TXT", all);
   return make("doors", list("New to play on " + g_board + ":", v), "DOORS.TXT", all);
}

/* Say = <days> <hh:mm> <text> */
static bool sayIt(const S& l, const struct tm& t, const S& today)
{
   size_t a = l.find(' '), e = a == S::npos ? a : l.find(' ', a + 1);
   int h = -1, m = -1;
   char junk;
   S days = low(l.substr(0, a)), text = e == S::npos ? S() : strip(l.substr(e));
   static const char *names[] = { "sun", "mon", "tue", "wed", "thu", "fri", "sat" };
   bool good = a != S::npos && sscanf(l.substr(a + 1, e == S::npos ? e : e - a - 1).c_str(), "%2d:%2d%c", &h, &m, &junk) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60 && !text.empty();
   bool due = days == "daily";
   if(!due) for(S r = days; good && !r.empty();)
   {
      const S d = r.substr(0, r.find(','));
      r = r.size() > d.size() ? r.substr(d.size() + 1) : S();
      int w = -1;
      for(int i = 0; i < 7; i++) if(d == names[i]) w = i;
      if(w < 0) good = false; else if(w == t.tm_wday) due = true;
   }
   if(!good) { say("!PBX.INI [Bluesky] Say = %s: it is <days> <hh:mm> <text>, days like Daily or Mon,Fri", l.substr(0, 60).c_str()); return false; }
   const int late = t.tm_hour * 60 + t.tm_min - h * 60 - m;
   if(g_dry) return make("a text", text.substr(0, PBX_SOCIAL_MAX), "", "");
   if(!due || late < 0 || late > 180) return true;            /* the board was off: not in the middle of the night */
   S old, all;
   const S path = g_dir + "SAID.TXT", mark = today + " " + key(l);
   if(!readAll(path, old) && ftn_exists(path)) { say("!can't read SAID.TXT"); return false; }
   for(const S& x : lines(old)) { if(x == mark) return true; if(x.compare(0, 10, today) == 0) all += x + "\n"; }
   return make("a text", text.substr(0, PBX_SOCIAL_MAX), "SAID.TXT", all + mark + "\n");
}

/* logons and logoffs: what the nodes left in Q\*.CALL becomes one post a run.  CALLS.TXT: "D <day> <posts that day>",
   "P <on|off> <time> <handle>" for who was in a post lately, "E <id>" for what is in a post already */
static bool calls(const S& today, long long now)
{
   std::vector<PbxSocial> ev = pbx_social_all(".CALL");
   if(ev.empty()) return true;
   const long long gap = pbx_social_number(g_st, "CallGap", 60, 0, 65535) * 60LL;
   const int most = pbx_social_number(g_st, "CallsPerDay", 20, 0, 999);
   const S path = g_dir + "CALLS.TXT";
   S t;
   if(!readAll(path, t) && ftn_exists(path)) { say("!can't read CALLS.TXT"); return false; }
   int n = 0;
   std::set<S> done, lately;
   S keep;
   for(const S& l : lines(t))
   {
      if(l.compare(0, 2, "D ") == 0 && l.compare(2, 10, today) == 0 && l.size() > 13) n = atoi(l.c_str() + 13);
      if(l.compare(0, 2, "E ") == 0) done.insert(l.substr(2));
      if(l.compare(0, 2, "P ") == 0)
      {
         const size_t a = l.find(' ', 2), b = a == S::npos ? a : l.find(' ', a + 1);
         const long long at = b == S::npos ? 0 : atoll(l.c_str() + a + 1);
         if(at && at <= now && now - at < gap) { keep += l + "\n"; lately.insert(l.substr(2, a - 2) + " " + l.substr(b + 1)); }
      }
   }
   std::vector<S> show;
   S ids;
   for(const PbxSocial& e : ev)
   {
      if(done.count(e.id)) continue;
      const long long at = made(e.id);
      if(now - at > CALL_OLD || at - now > CALL_OLD || (e.kind != "on" && e.kind != "off") || !yes(e.kind == "on" ? "Logon" : "Logoff")) continue;
      if(gap && !lately.insert(e.kind + " " + low(e.who)).second) continue;       /* a dropped line, or calling again and again */
      show.push_back(e.who + (e.kind == "on" ? " logged on" : " logged off"));
      keep += "P " + e.kind + " " + std::to_string(at) + " " + low(e.who) + "\n";
      ids += "E " + e.id + "\n";
   }
   if(!show.empty() && n >= most) { say("Logons: %d posts today already, that is enough", n); show.clear(); }
   if(!show.empty())
   {
      const S text = show.size() == 1 ? show[0] + (show[0].compare(show[0].size() - 3, 3, " on") == 0 ? " to " : " from ") + g_board : list("Callers of " + g_board + ":", show);
      if(!make("calls", text, "CALLS.TXT", "D " + today + " " + std::to_string(n + 1) + "\n" + keep + ids)) return false;
   }
   if(!g_dry) for(const PbxSocial& e : ev) pbx_social_call_done(e.id);
   return true;
}

static bool announce()
{
   const time_t now = time(nullptr);
   const struct tm t = *localtime(&now);
   char today[16];
   strftime(today, sizeof today, "%Y-%m-%d", &t);
   bool ok = true;
   for(const S& l : g_st.getAll("Bluesky", "Say")) if(!strip(l).empty()) ok = sayIt(strip(l), t, today) && ok;
   ok = calls(today, now) && ok;
   int h = 18, m = 0;
   if(sscanf(get("Time", "18:00").c_str(), "%2d:%2d", &h, &m) != 2 || h < 0 || h > 23 || m < 0 || m > 59) { say("!PBX.INI [Bluesky] Time isn't a time like 18:00; 18:00 it is"); h = 18; m = 0; }
   /* once a day; what was switched on since then learns what is there at once */
   S last;
   readAll(g_dir + "DAILY.TXT", last);
   const bool due = g_dry || (strip(last) != today && t.tm_hour * 60 + t.tm_min >= h * 60 + m);
   auto first = [&](const char *f) { return !g_dry && !ftn_exists(g_dir + f); };
   bool day = true;
   if(yes("NewFiles") && (due || first("FILES.TXT"))) day = newFiles(now) && day;
   if(yes("Badges") && (due || first("BADGES.POS"))) day = badges() && day;
   if(yes("NewDoors") && (due || first("DOORS.TXT"))) day = newDoors() && day;
   if(due && day) day = note("DAILY.TXT", S(today) + "\n");          /* not when something failed: each has its own list, so nothing comes twice */
   ok = day && ok;
   /* off: what happens now isn't news when it is switched on again */
   if(!yes("NewFiles") && !g_dry) remove((g_dir + "FILES.TXT").c_str());
   if(!yes("Badges") && !g_dry) remove((g_dir + "BADGES.POS").c_str());
   if(!yes("NewDoors") && !g_dry) remove((g_dir + "DOORS.TXT").c_str());
   return ok;
}

/* ------------------------------------------------------------------ */
/* Bluesky (the AT Protocol)                                           */
/* ------------------------------------------------------------------ */

static S g_did, g_token, g_handle;

static S server()
{
   S s = get("Server", "https://bsky.social");
   if(s.empty()) s = "https://bsky.social";
   while(!s.empty() && s.back() == '/') s.pop_back();
   return s;
}

/* 0 = no answer */
static int call(const S& what, const S& body, mj::Value& v, S& why)
{
   std::vector<S> h = { "Accept: application/json", "User-Agent: PB-X/" PBX_VERSION };
   if(!body.empty()) h.push_back("Content-Type: application/json");
   if(!g_token.empty()) h.push_back("Authorization: Bearer " + g_token);
   int st = 0;
   S t;
   v = mj::Value();
   if(!http_post(server() + "/xrpc/" + what, body, 30, st, t, why, nullptr, &h)) return 0;
   if(t.size() > 2000000 || !mj::Parser(t).parse(v)) v = mj::Value();
   if(st >= 200 && st < 300) return st;
   why = "the server answered " + std::to_string(st);
   if(!v["error"].str().empty()) why += ", " + v["error"].str().substr(0, 60);
   return st;
}

static S dump(const mj::Value& v)
{
   switch(v.type)
   {
      case mj::Value::Bool: return v.b ? "true" : "false";
      case mj::Value::Number: { char b[40]; if(v.n == double((long long)v.n)) snprintf(b, sizeof b, "%lld", (long long)v.n); else snprintf(b, sizeof b, "%.17g", v.n); return b; }
      case mj::Value::String: return mj::quote(v.s);
      case mj::Value::Array: { S o; for(const mj::Value& x : v.a) o += (o.empty() ? "" : ",") + dump(x); return "[" + o + "]"; }
      case mj::Value::Object: { S o; for(const auto& x : v.o) o += (o.empty() ? "" : ",") + mj::quote(x.first) + ":" + dump(x.second); return "{" + o + "}"; }
      default: return "null";
   }
}

/* 1 in, 0 not now, -1 refused */
static int logIn(S& why)
{
   S who = low(get("Handle")), pw = get("AppPassword");
   if(!who.empty() && who[0] == '@') who.erase(0, 1);
   if(who.empty() || pw.empty()) { why = "the account's name or its app password is missing (pbxcfg, Networks, Bluesky)"; return -1; }
   if(server().compare(0, 8, "https://") != 0 && !getenv("PBXSKY_TEST")) { why = "the server's address must start with https://"; return -1; }
   mj::Value v;
   g_token.clear();
   const int st = call("com.atproto.server.createSession", "{\"identifier\":" + mj::quote(who) + ",\"password\":" + mj::quote(pw) + "}", v, why);
   if(st >= 200 && st < 300 && v["did"].str().compare(0, 4, "did:") == 0 && !v["accessJwt"].str().empty())
   {
      g_did = v["did"].str(); g_token = v["accessJwt"].str(); g_handle = v["handle"].str();
      return 1;
   }
   if(st >= 200 && st < 300) why = "that isn't an answer of a Bluesky server";
   return st == 400 || st == 401 || st == 403 ? -1 : 0;
}

static S isoTime(time_t t) { struct tm g = *gmtime(&t); char b[40]; strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S.000Z", &g); return b; }

static S record(const PbxSocial& p)
{
   const S t = cp437_to_utf8(p.text);
   S facets;
   for(size_t a = 0; (a = t.find("http", a)) != S::npos;)          /* addresses in the text can be clicked */
   {
      size_t e = t.find_first_of(" \n\"<>", a);
      if(e == S::npos) e = t.size();
      while(e > a && strchr(".,;:!?)'", t[e - 1])) e--;
      const S u = t.substr(a, e - a);
      if(u.compare(0, 8, "https://") == 0 ? u.size() > 11 : u.compare(0, 7, "http://") == 0 && u.size() > 10)
         facets += (facets.empty() ? "" : ",") + S("{\"index\":{\"byteStart\":") + std::to_string(a) + ",\"byteEnd\":" + std::to_string(e) +
                   "},\"features\":[{\"$type\":\"app.bsky.richtext.facet#link\",\"uri\":" + mj::quote(u) + "}]}";
      a = std::max(e, a + 4);
   }
   S o = "{\"$type\":\"app.bsky.feed.post\",\"text\":" + mj::quote(t) + ",\"createdAt\":" + mj::quote(isoTime(made(p.id)));
   const S lang = get("Language", "en"), link = get("Link");
   if(!lang.empty()) o += ",\"langs\":[" + mj::quote(lang) + "]";
   if(!facets.empty()) o += ",\"facets\":[" + facets + "]";
   if(link.compare(0, 8, "https://") == 0 || link.compare(0, 7, "http://") == 0)        /* a card under the text */
      o += ",\"embed\":{\"$type\":\"app.bsky.embed.external\",\"external\":{\"uri\":" + mj::quote(link) + ",\"title\":" + mj::quote(cp437_to_utf8(g_board)) +
           ",\"description\":" + mj::quote(cp437_to_utf8(get("LinkText"))) + "}}";
   return o + "}";
}

/* Bluesky asks programs that post to say so in the profile.  Once; the rest of the profile stays */
static void label()
{
   S t, why;
   if(readAll(g_dir + "BOT.TXT", t) && strip(t) == g_did) return;
   mj::Value v;
   const int st = call("com.atproto.repo.getRecord?repo=" + g_did + "&collection=app.bsky.actor.profile&rkey=self", "", v, why);
   mj::Value p = v["value"];
   const bool none = st == 400 && v["error"].str() == "RecordNotFound";
   if(!none && (st < 200 || st > 299 || p.type != mj::Value::Object)) { say("!can't read the profile: %s; again next time", why.c_str()); return; }
   bool there = false;
   for(const mj::Value& x : p["labels"]["values"].a) if(x["val"].str() == "bot") there = true;
   if(!there)
   {
      mj::Value n = p["labels"];
      S vals;
      for(const mj::Value& x : n["values"].a) vals += dump(x) + ",";
      S o = "{\"$type\":\"app.bsky.actor.profile\",\"labels\":{\"$type\":\"com.atproto.label.defs#selfLabels\",\"values\":[" + vals + "{\"val\":\"bot\"}]}";
      for(const auto& x : p.o) if(x.first != "$type" && x.first != "labels") o += "," + mj::quote(x.first) + ":" + dump(x.second);
      if(none) o += ",\"displayName\":" + mj::quote(cp437_to_utf8(g_board.substr(0, 60)));
      o += "}";
      const S cid = v["cid"].str();
      mj::Value r;
      const int s2 = call("com.atproto.repo.putRecord", "{\"repo\":" + mj::quote(g_did) + ",\"collection\":\"app.bsky.actor.profile\",\"rkey\":\"self\",\"swapRecord\":" + (cid.empty() ? S("null") : mj::quote(cid)) + ",\"record\":" + o + "}", r, why);
      if(s2 < 200 || s2 > 299) { say("!can't put the bot label on the profile: %s; again next time", why.c_str()); return; }
      say("The profile says now that a program posts here");
   }
   writeAll(g_dir + "BOT.TXT", g_did + "\n");
}

static S settingsKey() { return key(low(get("Handle")) + "\n" + get("AppPassword") + "\n" + server()); }

static bool sendAll()
{
   std::vector<PbxSocial> v = pbx_social_all();
   v.erase(std::remove_if(v.begin(), v.end(), [](const PbxSocial& p) { return !p.ok; }), v.end());
   if(v.empty()) return true;
   const long long now = time(nullptr);
   /* refused: not again and again with a wrong password */
   S t, why;
   const S stop = g_dir + "REFUSED.TXT";
   if(readAll(stop, t) && t.compare(0, 16, settingsKey()) == 0 && now - atoll(t.c_str() + 17) < 6 * 3600) { say("%d posts wait: Bluesky refused the account's name or app password", int(v.size())); return false; }
   const int in = logIn(why);
   if(in < 1)
   {
      say("!Can't log in at Bluesky: %s", why.c_str());
      if(in < 0) writeAll(stop, settingsKey() + " " + std::to_string(now) + "\n");
      return false;
   }
   remove(stop.c_str());
   writeAll(g_dir + "DID.TXT", g_did + "\n");       /* pbxweb shows it: for a name of our own */
   label();
   int n = 0;
   for(const PbxSocial& p : v)
   {
      if(n >= PER_RUN) { say("More than %d posts: the rest goes with the next run", PER_RUN); break; }
      mj::Value r;
      const int st = call("com.atproto.repo.putRecord", "{\"repo\":" + mj::quote(g_did) + ",\"collection\":\"app.bsky.feed.post\",\"rkey\":" + mj::quote(p.id) + ",\"record\":" + record(p) + "}", r, why);
      if(st >= 200 && st < 300)
      {
         n++;
         if(FILE *f = fopen((g_dir + "SENT.TXT").c_str(), "ab")) { fprintf(f, "%s\t%s\t%s\thttps://bsky.app/profile/%s/post/%s\r\n", p.date.c_str(), p.kind.c_str(), p.who.c_str(), g_did.c_str(), p.id.c_str()); fclose(f); }
         say("Posted: %s, %s", p.kind.c_str(), p.text.substr(0, p.text.find('\n')).substr(0, 60).c_str());
         pbx_social_remove(p);
         continue;
      }
      if(st == 400 || st == 413) { say("!Bluesky doesn't take the post \"%s\": %s.  Thrown away", p.text.substr(0, 40).c_str(), why.c_str()); pbx_social_remove(p); continue; }
      say("!Not sent: %s; again with the next run", why.c_str());
      return false;
   }
   return true;
}

/* ------------------------------------------------------------------ */
/* what is on the account, for menu function 103 "read"                */
/* ------------------------------------------------------------------ */

static const size_t FEED_POSTS = 20;

/* text for the callers' screens: no emoji, no control characters; letters that code page 437 doesn't have are ? */
static S plain(const S& u)
{
   S o;
   bool gone = false;
   for(size_t i = 0; i < u.size();)
   {
      const unsigned char c = (unsigned char)u[i];
      const size_t n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 0;
      if(!n || i + n > u.size()) { i++; continue; }
      unsigned cp = n == 1 ? c : c & (0xFF >> (n + 1));
      for(size_t k = 1; k < n; k++) cp = cp << 6 | ((unsigned char)u[i + k] & 63);
      const S one = u.substr(i, n);
      i += n;
      if(cp == '\n')
      {
         while(!o.empty() && o.back() == ' ') o.pop_back();
         if(o.size() < 2 || o.compare(o.size() - 2, 2, "\n\n") != 0) o += '\n';
         gone = false;
         continue;
      }
      if(cp < 32 || (cp >= 127 && cp < 160)) continue;
      const S s = n == 1 ? one : utf8_to_cp437(one);
      const bool sign = (cp >= 0x2000 && cp < 0x2C00) || cp == 0x3030 || cp == 0x303D || cp == 0x3297 || cp == 0x3299 || (cp >= 0xE000 && cp < 0xF900) || (cp >= 0xFE00 && cp < 0xFE10) || cp >= 0x1F000;
      if(n > 1 && s == "?" && sign) { gone = true; continue; }
      if(gone && s == " " && (o.empty() || o.back() == ' ' || o.back() == '\n')) continue;      /* one space where an emoji was */
      if(!s.empty()) gone = false;
      o += s;
   }
   return strip(o);
}

static bool webAddress(const S& u)
{
   if(u.size() > 500 || (u.compare(0, 8, "https://") != 0 && u.compare(0, 7, "http://") != 0)) return false;
   for(unsigned char c : u) if(c <= 32 || c > 126) return false;
   return true;
}

static S media(const mj::Value& e)
{
   const S t = e["$type"].str();
   S o;
   if(t == "app.bsky.embed.images")
      for(const mj::Value& x : e["images"].a)
      {
         S alt = plain(x["alt"].str());
         std::replace(alt.begin(), alt.end(), '\n', ' ');
         o += alt.empty() ? "\n[Picture]" : "\n[Picture: " + (alt.size() > 200 ? alt.substr(0, 197) + "..." : alt) + "]";
      }
   else if(t == "app.bsky.embed.video") o = "\n[Video]";
   else if(t == "app.bsky.embed.record") o = "\n[About another post]";
   else if(t == "app.bsky.embed.recordWithMedia") o = media(e["media"]) + "\n[About another post]";
   else if(t == "app.bsky.embed.external" && webAddress(e["external"]["uri"].str()) && e["external"]["uri"].str() != get("Link")) o = "\n" + e["external"]["uri"].str();
   return o;
}

static S feedText(const mj::Value& r)
{
   S t = r["text"].str();
   /* bsky.app shortens addresses: the whole one is beside the text.  From the end, so the places before stay right */
   std::vector<std::pair<std::pair<size_t, size_t>, S>> links;
   for(const mj::Value& f : r["facets"].a)
   {
      const double a = f["index"]["byteStart"].n, e = f["index"]["byteEnd"].n;
      for(const mj::Value& x : f["features"].a)
         if(x["$type"].str() == "app.bsky.richtext.facet#link" && webAddress(x["uri"].str()) && a >= 0 && e > a && e <= double(t.size())) links.push_back({ { size_t(a), size_t(e) }, x["uri"].str() });
   }
   std::sort(links.begin(), links.end());
   size_t end = t.size();
   for(size_t i = links.size(); i--;)
   {
      const size_t a = links[i].first.first, e = links[i].first.second;
      if(e > end) continue;
      end = a;
      const S seen = t.substr(a, e - a), uri = links[i].second;
      if(seen == uri) continue;
      S start = seen;
      if(start.size() > 3 && (start.compare(start.size() - 3, 3, "...") == 0 || start.compare(start.size() - 3, 3, "\xE2\x80\xA6") == 0)) start.erase(start.size() - 3);
      const S bare = uri.substr(uri.find("://") + 3);
      if(bare.compare(0, start.size(), start) == 0 || uri.compare(0, start.size(), start) == 0 || bare.compare(0, start.size() + 4, "www." + start) == 0) t.replace(a, e - a, uri);
      else t.insert(e, " (" + uri + ")");
   }
   S m = media(r["embed"]), o = plain(t);
   if(m.size() > 1 && o.find(m.substr(1)) != S::npos) m.clear();
   o = strip(o + m);
   return o.empty() ? "[No text]" : o;
}

/* The account's own posts, newest first, straight from its server: that needs no login.  Without its answers to others.
   -1 = not now: what was there stays.  keep = false: only count */
static int fetchFeed(bool keep)
{
   S who = low(get("Handle")), why;
   if(!who.empty() && who[0] == '@') who.erase(0, 1);
   if(who.empty() || who.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-:") != S::npos || (server().compare(0, 8, "https://") != 0 && !getenv("PBXSKY_TEST"))) return -1;
   mj::Value v;
   const int st = call("com.atproto.repo.listRecords?repo=" + who + "&collection=app.bsky.feed.post&limit=100", "", v, why);
   const bool good = st >= 200 && st < 300;
   if(!good || v["records"].type != mj::Value::Array) { say("!Can't read the account's posts: %s; callers see the ones from before", good ? "that isn't an answer of a Bluesky server" : why.c_str()); return -1; }
   std::vector<std::pair<S, S>> posts;
   for(const mj::Value& x : v["records"].a)
   {
      const S uri = x["uri"].str(), id = uri.substr(uri.rfind('/') + 1), up = x["value"]["reply"]["parent"]["uri"].str();
      if(uri.compare(0, 5, "at://") != 0 || id.size() != 13 || id.find_first_not_of("234567abcdefghijklmnopqrstuvwxyz") != S::npos) continue;
      const size_t mine = uri.find('/', 5) + 1;
      if(!up.empty() && up.compare(0, mine, uri, 0, mine) != 0) continue;
      posts.push_back({ id, feedText(x["value"]) });
   }
   std::sort(posts.rbegin(), posts.rend());
   if(posts.size() > FEED_POSTS) posts.resize(FEED_POSTS);
   S o = "Time=" + std::to_string((long long)time(nullptr)) + "\nHandle=" + who + "\n";
   for(const auto& p : posts)
   {
      o += "Post=" + std::to_string((long long)made(p.first)) + "\n";
      for(const S& l : lines(p.second)) o += "Text=" + l + "\n";
   }
   if(keep && !writeAll(g_dir + PBX_SOCIAL_FEED, o + "End=\n")) say("!can't write %s; again with the next run", PBX_SOCIAL_FEED);
   return int(posts.size());
}

/* a run that was stopped in the middle of make() */
static void dropHeld()
{
   std::vector<S> v;
   if(DIR *d = opendir((g_dir + "Q").c_str())) { while(struct dirent *e = readdir(d)) { S n = e->d_name; if(n.size() == 18 && n.compare(13, 5, ".HOLD") == 0) v.push_back(n); } closedir(d); }
   for(const S& n : v) { say("!the last run was stopped while it made an announcement; %s removed", n.c_str()); remove((g_dir + "Q" + SEP + n).c_str()); }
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
      else if((a == "check" || a == "status" || a == "preview") && what.empty()) what = a;
      else
      {
         printf("pbxsky %s - PB-X on Bluesky\nusage: pbxsky [-D<dir>] [check | preview | status]\n"
                "  check:   log in, post nothing\n"
                "  preview: what today's announcements would be now; posts and keeps nothing\n"
                "  status:  what waits\nsettings: pbxcfg, Networks, Bluesky; docs/BLUESKY.md\n", PBX_VERSION);
         return 0;
      }
   }
   if(sysDir.empty()) { char c[1024]; if(getcwd(c, sizeof c)) sysDir = c; }
   if(!sysDir.empty() && sysDir.back() != '/' && sysDir.back() != '\\') sysDir += SEP;
   if(chdir(sysDir.c_str()) != 0) { fprintf(stderr, "pbxsky: can't change to %s\n", sysDir.c_str()); return 2; }
#ifdef _WIN32
   if(sysDos.empty()) sysDos = sysDir;
#else
   if(sysDos.empty()) { sysDos = "C:\\PB\\"; pbx_map_dir("C:\\PB", sysDir.c_str()); }
#endif
   if(sysDos.back() != '\\') sysDos += '\\';
   pbx_set_data_dir(sysDos.c_str());
   if(!g_st.load(sysDos.c_str())) { fprintf(stderr, "pbxsky: can't read PBX.INI\n"); return 2; }
   pbx_dbg_init(sysDos.c_str(), "PBXSKY");
   strcpy(syspath, sysDos.c_str());
   static QuietConsole console;
   pbx_session_console = &console;
   readconfig();
   g_board = get("Title");
   if(g_board.empty()) g_board = strip(cfg.bbsname);
   g_dir = pbx_social_folder();
   if(what == "check")
   {
      S why;
      if(logIn(why) < 1) { say("!Can't log in at Bluesky: %s", why.c_str()); return 1; }
      printf("Logged in as %s (%s).  Posts are %s.\n", g_handle.c_str(), g_did.c_str(), yes("Enabled") ? "switched on" : "switched off");
      const int n = fetchFeed(false);
      if(n < 0) return 1;
      printf("Callers can see %d posts of the account (menu function 103, read).\n", n);
      return 0;
   }
   if(what == "status")
   {
      int ok = 0, wait = 0;
      for(const PbxSocial& p : pbx_social_all()) (p.ok ? ok : wait)++;
      printf("Bluesky is %s: %d to send, %d waiting for the sysop\n", yes("Enabled") ? "on" : "off", ok, wait);
      return 0;
   }
   if(!yes("Enabled") && what.empty()) { say("Bluesky is switched off (pbxcfg, Networks, Bluesky)"); return 0; }
   g_dry = what == "preview";
   if(!g_dry)
   {
      ftn_mkdirs(g_dir.substr(0, g_dir.size() - 1)); ftn_mkdirs(g_dir + "Q");
      g_log = fopen((g_dir + "PBXSKY.LOG").c_str(), "a");
      if(g_log && ftell(g_log) > 1000000) { fclose(g_log); remove((g_dir + "PBXSKY.OLD").c_str()); rename((g_dir + "PBXSKY.LOG").c_str(), (g_dir + "PBXSKY.OLD").c_str()); g_log = fopen((g_dir + "PBXSKY.LOG").c_str(), "a"); }
   }
   pbx_session_start(sysDos.c_str());
   struct End { ~End() { pbx_session_end(); if(g_log) fclose(g_log); g_log = nullptr; } } end;
   if(g_dry) return announce() ? 0 : 1;
   FtnLock locked(g_dir + "PBXSKY.RUN");
   if(!locked.ok) { say("!another pbxsky is running"); return 3; }
   dropHeld();
   for(const PbxSocial& p : pbx_social_all())         /* also one that waited for the sysop too long */
      if(p.kind == "calls" && time(nullptr) - made(p.id) > 2 * CALL_OLD) { say("Thrown away: a post about logons that is an hour old"); pbx_social_remove(p); }
   for(const PbxSocial& p : pbx_social_all())
      if(p.ok && time(nullptr) - made(p.id) > KEEP_DAYS * 86400LL && p.kind != "caller") { say("!Thrown away, it couldn't be sent for %d days: %s", KEEP_DAYS, p.kind.c_str()); pbx_social_remove(p); }
   bool ok = announce();
   ok = sendAll() && ok;
   fetchFeed(true);                                  /* after sending: the new ones are in it */
   return ok ? 0 : 1;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxsky", run, argc, argv, [](const std::string& s) { say("%s", s.c_str()); }); }
