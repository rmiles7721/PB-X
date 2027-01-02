/*
 * announce.cpp - PB-X: announcements for the board's social media (announce.hpp)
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
#include "announce.hpp"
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

namespace social {

FILE *g_log = nullptr;
S g_dir;                                     /* DATA\SOCIAL\ or DATA\FACEBOOK\ */
PbxSettings g_st;
S g_board;
bool g_dry = false;                          /* preview: show, keep nothing */

void say(const char *fmt, ...)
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

S strip(S s) { while(!s.empty() && isspace((unsigned char)s.back())) s.pop_back(); while(!s.empty() && isspace((unsigned char)s[0])) s.erase(0, 1); return s; }
S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
S get(const char *k, const char *d) { return strip(g_st.get(pbx_social_net->section, k, d)); }
bool yes(const char *k) { S v = get(k, "No"); return !v.empty() && strchr("YyTt1", v[0]); }

bool readAll(const S& path, S& t)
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
bool writeAll(const S& path, const S& t)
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
std::vector<S> lines(const S& t)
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
time_t made(const S& id)
{
   uint64_t v = 0;
   for(char c : id) v = v << 5 | uint64_t(S("234567abcdefghijklmnopqrstuvwxyz").find(c));
   return time_t((v >> 10) / 1000000);
}

/* Makes a post and notes in the file `name` that it was announced.  The post is held back until that is noted:
   when either can't be written, nothing goes out and it comes again with the next run, so it isn't lost and isn't sent twice. */
static bool make(const char *kind, const S& text, const char *name, const S& state, bool ask = false)
{
   PbxSocial p;
   p.kind = kind; p.ok = !ask && !yes("AskFirst"); p.text = text;
   if(g_dry) { printf("---- %s, %d characters%s\n%s\n", kind, int(text.size()), p.ok ? "" : ", you are asked first", cp437_to_utf8(text).c_str()); return true; }
   const S path = g_dir + name;
   S old;
   const bool had = readAll(path, old);
   if(!pbx_social_add(p, true)) { say("!can't write the post; again with the next run"); return false; }
   if(!writeAll(path, state)) { pbx_social_drop(p); say("!can't write %s; again with the next run", name); return false; }
   if(!pbx_social_release(p))
   {
      pbx_social_drop(p);
      const bool back = had ? writeAll(path, old) : remove(path.c_str()) == 0;
      say("!can't write the post; %s", back ? "again with the next run" : "this post is lost");
      return false;
   }
   say("A post about %s %s", kind, p.ok ? "goes out" : "waits for the sysop");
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
      if(t.size() + 1 + l.size() + (n + 1 < v.size() ? 20 : 0) > pbx_social_net->most) break;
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

S key(const S& name)                         /* by name only: a file that moves to another area isn't new */
{
   uint64_t h = 1469598103934665603ULL;
   for(unsigned char c : name) { h ^= uint64_t(toupper(c)); h *= 1099511628211ULL; }
   char b[20];
   snprintf(b, sizeof b, "%016llx", (unsigned long long)h);
   return b;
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
         desc = desc.substr(pbx_desc_front(desc));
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

/* lines that are new in the board's news file.  It is written for the board, so the sysop sees them first, always */
static bool news(long long now)
{
   S name = get("NewsFile", "NEWS.TXT");
   const char *dd = pbx_data_dir();
   char host[1024];
   if(name.find_first_of("\\/:") == S::npos && dd) snprintf(host, sizeof host, "%s%s", dd, name.c_str());
   else pbx_host_path((name.find_first_of("\\/:") == S::npos ? S(syspath) + name : name).c_str(), host, sizeof host);
#ifndef _WIN32
   pbx_resolve_case(host, sizeof host);
#endif
   struct stat sb;
   S t, old, all;
   if(stat(host, &sb) || !readAll(host, t)) { say("!can't read the news file %s", name.c_str()); return false; }
   if(now - (long long)sb.st_mtime < 600 && now >= (long long)sb.st_mtime && !g_dry) return true;      /* somebody may still be writing it */
   const S path = g_dir + "NEWS.TXT";
   const bool learn = !readAll(path, old);
   if(learn && ftn_exists(path)) { say("!can't read NEWS.TXT"); return false; }
   std::set<S> seen;
   for(const S& l : lines(old)) seen.insert(l);
   S text;
   for(const S& raw : lines(t.substr(0, t.find('\x1a'))))
   {
      S l = pbx_desc_plain(raw), o;
      bool word = false;
      for(size_t i = 0; i < l.size(); i++)
      {
         if(l[i] == '|' && i + 2 < l.size() && isupper((unsigned char)l[i + 1]) && isalnum((unsigned char)l[i + 2])) { i += 2; continue; }      /* a display code */
         const unsigned char c = (unsigned char)l[i];
         if(isalnum(c)) word = true;
         o += c >= 0xB0 && c <= 0xDF ? ' ' : char(c);       /* frames */
      }
      o = strip(o);
      if(!word) { if(!text.empty() && text.back() != '\n') text += "\n"; continue; }
      all += o + "\n";
      if(learn || seen.count(o) || text.size() + o.size() + 1 > pbx_social_net->most) continue;
      text += (text.empty() ? "" : "\n") + o;
   }
   text = strip(text);
   if(all == old && !learn) return true;
   if(learn) { say("News: what is in %s now is known; the next new lines are offered", name.c_str()); return note("NEWS.TXT", all); }
   return text.empty() ? note("NEWS.TXT", all) : make("news", text, "NEWS.TXT", all, true);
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
   if(!good) { say("!PBX.INI [%s] Say = %s: it is <days> <hh:mm> <text>, days like Daily or Mon,Fri", pbx_social_net->section, l.substr(0, 60).c_str()); return false; }
   const int late = t.tm_hour * 60 + t.tm_min - h * 60 - m;
   if(g_dry) return make("a text", text.substr(0, pbx_social_net->most), "", "");
   if(!due || late < 0 || late > 180) return true;            /* the board was off: not in the middle of the night */
   S old, all;
   const S path = g_dir + "SAID.TXT", mark = today + " " + key(l);
   if(!readAll(path, old) && ftn_exists(path)) { say("!can't read SAID.TXT"); return false; }
   for(const S& x : lines(old)) { if(x == mark) return true; if(x.compare(0, 10, today) == 0) all += x + "\n"; }
   return make("a text", text.substr(0, pbx_social_net->most), "SAID.TXT", all + mark + "\n");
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

bool announce()
{
   const time_t now = time(nullptr);
   const struct tm t = *localtime(&now);
   char today[16];
   strftime(today, sizeof today, "%Y-%m-%d", &t);
   bool ok = true;
   for(const S& l : g_st.getAll(pbx_social_net->section, "Say")) if(!strip(l).empty()) ok = sayIt(strip(l), t, today) && ok;
   ok = calls(today, now) && ok;
   if(pbx_social_net->news && yes("News")) ok = news(now) && ok;
   else if(!g_dry) remove((g_dir + "NEWS.TXT").c_str());
   int h = 18, m = 0;
   if(sscanf(get("Time", "18:00").c_str(), "%2d:%2d", &h, &m) != 2 || h < 0 || h > 23 || m < 0 || m > 59) { say("!PBX.INI [%s] Time isn't a time like 18:00; 18:00 it is", pbx_social_net->section); h = 18; m = 0; }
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

/* text for the callers' screens: no emoji, no control characters; letters that code page 437 doesn't have are ? */
S plain(const S& u)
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

/* a run that was stopped in the middle of make() */
void dropHeld()
{
   std::vector<S> v;
   if(DIR *d = opendir((g_dir + "Q").c_str())) { while(struct dirent *e = readdir(d)) { S n = e->d_name; if(n.size() == 18 && n.compare(13, 5, ".HOLD") == 0) v.push_back(n); } closedir(d); }
   for(const S& n : v) { say("!the last run was stopped while it made an announcement; %s removed", n.c_str()); remove((g_dir + "Q" + SEP + n).c_str()); }
}

int setUp(int argc, char **argv, const char *tool, const std::vector<S>& words, const char *usage, S& what)
{
   pbx_log_args(argc, argv);
   S sysDir, sysDos;
   for(int i = 1; i < argc; i++)
   {
      S a = argv[i];
      if(a.size() > 2 && a[0] == '-' && toupper((unsigned char)a[1]) == 'D') sysDir = a.substr(2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'S') sysDos = a.substr(2);
      else if(what.empty() && std::find(words.begin(), words.end(), a) != words.end()) what = a;
      else { printf("%s %s - %s", tool, PBX_VERSION, usage); return 0; }
   }
   if(sysDir.empty()) { char c[1024]; if(getcwd(c, sizeof c)) sysDir = c; }
   if(!sysDir.empty() && sysDir.back() != '/' && sysDir.back() != '\\') sysDir += SEP;
   if(chdir(sysDir.c_str()) != 0) { fprintf(stderr, "%s: can't change to %s\n", tool, sysDir.c_str()); return 2; }
#ifdef _WIN32
   if(sysDos.empty()) sysDos = sysDir;
#else
   if(sysDos.empty()) { sysDos = "C:\\PB\\"; pbx_map_dir("C:\\PB", sysDir.c_str()); }
#endif
   if(sysDos.back() != '\\') sysDos += '\\';
   pbx_set_data_dir(sysDos.c_str());
   if(!g_st.load(sysDos.c_str())) { fprintf(stderr, "%s: can't read PBX.INI\n", tool); return 2; }
   S up = tool;
   for(char& c : up) c = char(toupper((unsigned char)c));
   pbx_dbg_init(sysDos.c_str(), up.c_str());
   strcpy(syspath, sysDos.c_str());
   static QuietConsole console;
   pbx_session_console = &console;
   readconfig();
   g_board = get("Title");
   if(g_board.empty()) g_board = strip(cfg.bbsname);
   g_dir = pbx_social_folder();
   return -1;
}

void openLog(const char *name)
{
   ftn_mkdirs(g_dir.substr(0, g_dir.size() - 1)); ftn_mkdirs(g_dir + "Q");
   const S log = g_dir + name + ".LOG", old = g_dir + name + ".OLD";
   g_log = fopen(log.c_str(), "a");
   if(g_log && ftell(g_log) > 1000000) { fclose(g_log); remove(old.c_str()); rename(log.c_str(), old.c_str()); g_log = fopen(log.c_str(), "a"); }
}

}
