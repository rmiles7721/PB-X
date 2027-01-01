/*
 * pbx_social.cpp - PB-X: posts for the board's Bluesky account (pbx_social.hpp)
 * and menu function 103.  docs/BLUESKY.md
 *
 *   103           the sysop: what waits, or a new post when nothing does; others: a new post
 *   103 write     a new post
 *   103 read      the newest posts on the account, as pbxsky saw them last
 *   103 check     tells the sysop how many wait, and nothing when none do
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_social.hpp"
#include "pbx_callerset.hpp"
#include "pbx_msgc.hpp"
#include "pbx_platform.h"
#include "pbx_prompt.hpp"
#include "pbx_public.hpp"
#include "pbx_settings.hpp"
#include "pbx_socialflag.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#include <process.h>
#define WIN32_LEAN_AND_MEAN
#define NOUSER                                              /* its MSG isn't ours */
#include <windows.h>
#define GETPID _getpid
#define SEP "\\"
#else
#include <unistd.h>
#define GETPID getpid
#define SEP "/"
#endif

typedef std::string S;
static const int OF_ONE = 3;                                /* this many of one caller may wait */

S
pbx_social_folder()
{
   const char *dd = pbx_data_dir();
   if(dd) return S(dd) + "SOCIAL" SEP;
   char host[1024];
   pbx_host_path(FileName(syspath, "SOCIAL"), host, sizeof host);
   return S(host) + SEP;
}
static S file(const S& id, const char *ext = ".POST") { return pbx_social_folder() + "Q" SEP + id + ext; }

/* only when it isn't there yet.  Not fopen "wx": Windows' msvcrt.dll refuses the x */
static FILE *
createNew(const S& path)
{
#ifdef _WIN32
   int fd = _open(path.c_str(), _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
   FILE *f = fd < 0 ? nullptr : _fdopen(fd, "wb");
   if(fd >= 0 && !f) _close(fd);
#else
   int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
   FILE *f = fd < 0 ? nullptr : fdopen(fd, "wb");
   if(fd >= 0 && !f) close(fd);
#endif
   return f;
}

static bool
putOver(const S& from, const S& to)
{
#ifdef _WIN32
   return MoveFileExA(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
   return rename(from.c_str(), to.c_str()) == 0;
#endif
}

int
pbx_social_number(const PbxSettings& st, const char *key, int def, int from, int to)
{
   return st.number("Bluesky", key, def, from, to);
}

static bool
good(const S& id) { return id.size() == 13 && id.find_first_not_of("234567abcdefghijklmnopqrstuvwxyz") == S::npos; }

/* the kind of name Bluesky wants for a post (a "TID"): microseconds, then ten bits of our own */
static S
newId()
{
   static std::atomic<unsigned> n(0);
   uint64_t v = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
   v = (v << 10 | ((unsigned(GETPID()) * 31 + n++) & 1023)) & 0x7FFFFFFFFFFFFFFFULL;
   S s(13, '2');
   for(int i = 12; i >= 0; i--, v >>= 5) s[size_t(i)] = "234567abcdefghijklmnopqrstuvwxyz"[v & 31];
   return s;
}

static S one(S s) { for(char& c : s) if((unsigned char)c < 32) c = ' '; return s; }

static bool
write(const PbxSocial& p, bool fresh, const char *ext = ".POST")
{
   const S to = file(p.id, ext), t = fresh ? to : to + ".tmp";
   FILE *f = fresh ? createNew(t) : fopen(t.c_str(), "wb");
   if(!f) return false;
   fprintf(f, "State=%s\nKind=%s\nWho=%s\nOwner=%s\nDate=%s\n", p.ok ? "ok" : "wait", p.kind.c_str(), one(p.who).c_str(), one(p.owner).c_str(), p.date.c_str());
   for(size_t a = 0; a <= p.text.size();)
   {
      size_t e = p.text.find('\n', a);
      if(e == S::npos) e = p.text.size();
      fprintf(f, "Text=%s\n", one(p.text.substr(a, e - a)).c_str());
      a = e + 1;
   }
   fprintf(f, "End=\n");
   bool ok = !ferror(f);
   if(fclose(f)) ok = false;
   if(!ok) { remove(t.c_str()); return false; }
   return fresh || putOver(t, to);
}

static bool
add(PbxSocial& p, const char *ext)
{
   S d = pbx_social_folder();
   pbx_mkdir(d.substr(0, d.size() - 1).c_str());
   pbx_mkdir((d + "Q").c_str());
   time_t t = time(nullptr);
   char b[32];
   strftime(b, sizeof b, "%Y-%m-%d %H:%M", localtime(&t));
   p.date = b;
   for(int i = 0; i < 50; i++) { p.id = newId(); if(write(p, true, ext)) return true; }
   LOG(1, "Bluesky: can't write in %s", d.c_str());
   return false;
}

bool pbx_social_add(PbxSocial& p, bool hold) { return add(p, hold ? ".HOLD" : ".POST"); }
bool pbx_social_save(const PbxSocial& p) { return good(p.id) && write(p, false); }
bool pbx_social_release(const PbxSocial& p) { return good(p.id) && putOver(file(p.id, ".HOLD"), file(p.id)); }
bool pbx_social_drop(const PbxSocial& p) { return good(p.id) && remove(file(p.id, ".HOLD").c_str()) == 0; }
bool pbx_social_remove(const PbxSocial& p) { return good(p.id) && remove(file(p.id).c_str()) == 0; }

bool
pbx_social_load(PbxSocial& p, const S& id, const char *ext)
{
   p = PbxSocial();
   FILE *f = good(id) ? fopen(file(id, ext).c_str(), "rb") : nullptr;
   if(!f) return false;
   char b[4096];
   bool first = true, whole = false;
   while(fgets(b, sizeof b, f))
   {
      S l = b;
      while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      size_t e = l.find('=');
      if(e == S::npos) continue;
      S k = l.substr(0, e), v = l.substr(e + 1);
      if(k == "State") p.ok = v == "ok"; else if(k == "Kind") p.kind = v; else if(k == "Who") p.who = v;
      else if(k == "Owner") p.owner = v; else if(k == "Date") p.date = v; else if(k == "End") whole = true;
      else if(k == "Text") { p.text += (first ? "" : "\n") + v; first = false; }
   }
   fclose(f);
   p.id = id;
   return whole && !p.text.empty();                         /* another node may still be writing it */
}

std::vector<PbxSocial>
pbx_social_all(const char *ext)
{
   std::vector<S> ids;
   if(DIR *d = opendir((pbx_social_folder() + "Q").c_str()))
   {
      while(struct dirent *e = readdir(d)) { S n = e->d_name; if(n.size() == 18 && n.compare(13, 5, ext) == 0) ids.push_back(n.substr(0, 13)); }
      closedir(d);
   }
   std::sort(ids.begin(), ids.end());
   std::vector<PbxSocial> v;
   PbxSocial p;
   for(const S& i : ids) if(pbx_social_load(p, i, ext)) v.push_back(p);
   return v;
}

bool pbx_social_call_done(const S& id) { return good(id) && remove(file(id, ".CALL").c_str()) == 0; }

void
pbx_social_call(bool on)
{
   if(pbx_invisible || user_recnr < 0 || (user.uFlags & UFLAG_GUEST)) return;
   PbxSettings st;
   st.load(syspath);
   auto yes = [&](const char *k) { S v = st.get("Bluesky", k, "No"); return !v.empty() && strchr("YyTt1", v[0]); };
   if(!yes("Enabled") || !yes(on ? "Logon" : "Logoff") || user.level < pbx_social_number(st, "CallLevel", st.get("Bluesky", "CallLevel", "").empty() ? 0 : 255, 0, 65535)) return;
   if(!pbx_caller_set(PBX_SET_BLUESKY) || !pbx_social_allowed(st, user.aFlags)) return;      /* only who wants it */
   PbxSocial p;
   p.who = pbx_public_name(user.name);
   if(p.who == PBX_NO_HANDLE) return;
   p.ok = true; p.kind = on ? "on" : "off"; p.text = "-";
   add(p, ".CALL");
}

/* ------------------------------------------------- menu function 103 */

static void
showText(const S& t)
{
   for(char c : t) { if(c == '\n') io << '\n'; else io << c; }
   io << '\n';
}

static S
askText(size_t most)
{
   S t;
   for(int n = 0; n < 10 && t.size() < most; n++)
   {
      const int left = int(most - t.size()) - (t.empty() ? 0 : 1);
      if(left < 1) break;
      S l = pbx_mc_ask(pbx_fill((char *)S_SKY_LINE, { std::to_string(left) }).c_str(), std::min(left, 70), "");
      if(l.find_first_not_of(' ') == S::npos) break;
      t += (t.empty() ? "" : "\n") + l;
   }
   return t;
}

static void
compose(bool sysop)
{
   const S who = pbx_public_name(user.name);
   if(!sysop)
   {
      int n = 0;
      for(const PbxSocial& p : pbx_social_all()) if(!stricmp(p.owner.c_str(), user.name)) n++;
      if(n >= OF_ONE) { pbx_say((char *)S_SKY_FULL, { std::to_string(n) }); io << S_PRESS_ENTER_TO_CONTINUE; return; }
   }
   const S by = sysop ? S() : "\n- " + who + ", " + cfg.bbsname;
   const size_t most = PBX_SOCIAL_MAX - std::min(by.size(), size_t(200));
   pbx_mc_cls();
   pbx_say((char *)S_SKY_HEAD, { std::to_string(most) });
   PbxSocial p;
   p.text = askText(most);
   if(p.text.empty()) return;
   p.text += by;
   p.who = who; p.owner = user.name; p.kind = "caller"; p.ok = sysop;
   io << '\n';
   showText(p.text);
   io << (sysop ? S_SKY_ASK_NOW : S_SKY_ASK);
   if(!io.ask(0)) return;
   const bool ok = pbx_social_add(p);
   if(ok) LOG(1, "Bluesky: a post %s", sysop ? "to send" : "for the sysop to look at");
   io << (!ok ? S_SKY_CANT : sysop ? S_SKY_OKAY : S_SKY_THANKS);
   io << S_PRESS_ENTER_TO_CONTINUE;
}

static S
when(long long t)
{
   time_t w = time_t(t);
   char b[32];
   strftime(b, sizeof b, "%Y-%m-%d %H:%M", localtime(&w));
   return b;
}

static void
feed()
{
   S handle;
   long long seen = 0;
   std::vector<std::pair<long long, S>> posts;
   if(FILE *f = fopen((pbx_social_folder() + PBX_SOCIAL_FEED).c_str(), "rb"))
   {
      char b[4096];
      while(fgets(b, sizeof b, f))
      {
         S l = b;
         while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
         if(l.compare(0, 5, "Time=") == 0) seen = atoll(l.c_str() + 5);
         else if(l.compare(0, 7, "Handle=") == 0) handle = l.substr(7);
         else if(l.compare(0, 5, "Post=") == 0) posts.push_back({ atoll(l.c_str() + 5), S() });
         else if(l.compare(0, 5, "Text=") == 0 && !posts.empty()) posts.back().second += l.substr(5) + "\n";
      }
      fclose(f);
   }
   if(!pbx_mc_screen("SKY_FEED")) pbx_say((char *)S_SKY_FEED_HEAD, { handle });
   if(posts.empty()) { io << S_SKY_FEED_NONE; io << S_PRESS_ENTER_TO_CONTINUE; return; }
   if(time(nullptr) - seen > 3600) pbx_say((char *)S_SKY_FEED_OLD, { when(seen) });      /* Bluesky or pbxsky didn't answer since */
   linecounter(ansi_mode ? std::min(int(SCREEN.getY()), pbx_mc_rows() / 2) : 4);         /* without ANSI nobody knows where the cursor is */
   for(const auto& p : posts)
   {
      pbx_say((char *)S_SKY_FEED_POST, { when(p.first) });
      if(linecounter() || linecounter()) return;
      for(const S& l : pbx_wrapped(p.second, pbx_mc_cols() - 1)) { pbx_mc_raw(l); io << "\r\n"; if(linecounter()) return; }
   }
   io << S_PRESS_ENTER_TO_CONTINUE;
}

static std::vector<PbxSocial>
waiting()
{
   std::vector<PbxSocial> v = pbx_social_all();
   v.erase(std::remove_if(v.begin(), v.end(), [](const PbxSocial& p) { return p.ok; }), v.end());
   return v;
}

void
pbx_social(char *data)
{
   PbxSettings st;
   st.load(syspath);
   S on = st.get("Bluesky", "Enabled", "No"), d = data ? data : "";
   for(char& x : d) x = char(tolower((unsigned char)x));
   const bool check = d.find("check") != S::npos, sysop = user.level >= pbx_social_number(st, "ApproveLevel", 255, 1, 65535);
   if(user_recnr < 0 || (user.uFlags & UFLAG_GUEST)) return;
   if(on.empty() || !strchr("YyTt1", on[0])) { if(!check) { io << S_SKY_OFF; io << S_PRESS_ENTER_TO_CONTINUE; } return; }
   if(!sysop && !pbx_social_allowed(st, user.aFlags)) { if(!check) { io << S_SOCIAL_NEEDED; io << S_PRESS_ENTER_TO_CONTINUE; } return; }
   if(d.find("read") != S::npos) { feed(); return; }
   std::vector<PbxSocial> v;
   if(sysop) v = waiting();
   if(check) { if(!v.empty()) pbx_say((char *)S_SKY_COUNT, { std::to_string(v.size()) }); return; }
   if(v.empty() || d.find("write") != S::npos) { compose(sysop); return; }
   size_t at = 0;
   for(;;)
   {
      if(v.empty()) { io << S_SKY_NONE; io << S_PRESS_ENTER_TO_CONTINUE; return; }
      if(at >= v.size()) at = v.size() - 1;
      PbxSocial& p = v[at];
      pbx_mc_cls();
      pbx_say((char *)S_SKY_SHOW, { std::to_string(at + 1), std::to_string(v.size()), p.who.empty() ? p.kind : p.who, p.date, std::to_string(p.text.size()) });
      showText(p.text);
      io << S_SKY_KEYS;
      int k = wait_language_hotkeys(K_SKY_KEYS);
      io << '\n';
      PbxSocial now;
      if(k != 5 && (!pbx_social_load(now, p.id) || now.ok)) { io << S_SKY_GONE; io << S_PRESS_ENTER_TO_CONTINUE; v.erase(v.begin() + long(at)); continue; }      /* another sysop was here first */
      switch(k)
      {
         case 0:                                            /* approve */
            p.ok = true;
            if(!pbx_social_save(p)) { p.ok = false; io << S_SKY_CANT; io << S_PRESS_ENTER_TO_CONTINUE; break; }
            LOG(1, "Bluesky: post of %s approved", p.who.empty() ? p.kind.c_str() : p.who.c_str());
            v.erase(v.begin() + long(at));
            break;
         case 1:                                            /* delete */
            io << S_SKY_ASK_DELETE;
            if(!io.ask(0)) break;
            LOG(1, "Bluesky: post of %s not approved: deleted", p.who.empty() ? p.kind.c_str() : p.who.c_str());
            pbx_social_remove(p);
            v.erase(v.begin() + long(at));
            break;
         case 2:                                            /* other words */
         {
            S t = askText(PBX_SOCIAL_MAX);
            if(!t.empty()) { p.text = t; if(!pbx_social_save(p)) { io << S_SKY_CANT; io << S_PRESS_ENTER_TO_CONTINUE; } }
            break;
         }
         case 3: at = at + 1 < v.size() ? at + 1 : 0; break;
         case 4: at = at ? at - 1 : v.size() - 1; break;
         default: return;
      }
   }
}
