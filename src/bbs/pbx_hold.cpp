/*
 * pbx_hold.cpp - PB-X: uploads that wait for approval (pbx_hold.hpp) and menu
 * function 101, where they are looked at.  docs/UPLOADS.md
 *
 *   101           go through the waiting uploads
 *   101 check     only says how many there are, and nothing when there are none
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "proboard.hpp"
#include "pbx_hooks.hpp"
#include "pbx_desc.hpp"
#include "pbx_hold.hpp"
#include "pbx_browse.hpp"
#include "pbx_msgc.hpp"
#include "pbx_platform.h"
#include "pbx_prompt.hpp"
#include "pbx_settings.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define WIN32_LEAN_AND_MEAN
#define NOUSER                       /* its MSG isn't ProBoard's */
#define NOGDI
#include <windows.h>
#define PBX_SEP "\\"
#define MKDIR(p) _mkdir(p)
#define RMDIR(p) _rmdir(p)
#else
#include <unistd.h>
#include <dirent.h>
#define PBX_SEP "/"
#define MKDIR(p) mkdir(p, 0770)
#define RMDIR(p) rmdir(p)
#endif

typedef std::string S;
bool pbx_view_archive(const char *path, char *areaname);

static S
hostOf(const S& dos)
{
   char h[1024];
   pbx_host_path(dos.c_str(), h, sizeof h);
#ifndef _WIN32
   pbx_resolve_case(h, sizeof h);
#endif
   return h;
}

static S base() { return S(syspath) + "UPLOADS\\HOLD\\"; }
static S folder(int id) { char b[16]; snprintf(b, sizeof b, "%06d", id); return base() + b; }
S PbxHeld::dos() const { return folder(id) + "\\" + name; }

PbxHoldCfg
pbx_hold_cfg()
{
   PbxSettings st;
   st.load(syspath);
   PbxHoldCfg c;
   S v = st.get("Uploads", "Approval", "No");
   c.on = !v.empty() && strchr("YyTt1", v[0]);
   c.level = atoi(st.get("Uploads", "ApproveLevel", "100").c_str());
   c.failedLevel = atoi(st.get("Uploads", "FailedLevel", "255").c_str());
   return c;
}

bool
pbx_file_move(const S& from, const S& to)
{
   struct stat st;
   if(!stat(to.c_str(), &st)) return false;
   if(!rename(from.c_str(), to.c_str())) return true;
   FILE *a = fopen(from.c_str(), "rb"), *b = a ? fopen(to.c_str(), "wb") : nullptr;
   bool ok = b != nullptr;
   std::vector<char> buf(65536);
   size_t n;
   while(ok && (n = fread(buf.data(), 1, buf.size(), a)) > 0) ok = fwrite(buf.data(), 1, n, b) == n;
   if(a && ferror(a)) ok = false;
   if(a) fclose(a);
   if(b && fclose(b)) ok = false;
   if(ok) remove(from.c_str());
   else if(b) remove(to.c_str());
   return ok;
}

static S
one_line(S s)
{
   for(char& c : s) if(c == '\r' || c == '\n') c = ' ';
   return s;
}

bool
pbx_hold_save(const PbxHeld& h)
{
   S p = hostOf(folder(h.id)) + PBX_SEP + "HOLD.INF", t = p + ".tmp";
   FILE *f = fopen(t.c_str(), "wb");
   if(!f) return false;
   fprintf(f, "Name=%s\nDir=%s\nList=%s\nUser=%s\nDate=%s\nFailed=%s\n", h.name.c_str(), h.dir.c_str(), h.list.c_str(),
           one_line(h.user).c_str(), h.date.c_str(), one_line(h.failed).c_str());
   for(const S& l : h.desc) fprintf(f, "Desc=%s\n", one_line(l).c_str());
   bool ok = !ferror(f);
   if(fclose(f)) ok = false;
   if(!ok) { remove(t.c_str()); return false; }
#ifdef _WIN32
   return MoveFileExA(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
   return rename(t.c_str(), p.c_str()) == 0;
#endif
}

static bool
load(PbxHeld& h, int id)
{
   h = PbxHeld();
   h.id = id;
   FILE *f = fopen((hostOf(folder(id)) + PBX_SEP + "HOLD.INF").c_str(), "rb");
   if(!f) return false;
   char b[2048];
   while(fgets(b, sizeof b, f))
   {
      S l = b;
      while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      size_t e = l.find('=');
      if(e == S::npos) continue;
      S k = l.substr(0, e), v = l.substr(e + 1);
      if(k == "Name") h.name = v; else if(k == "Dir") h.dir = v; else if(k == "List") h.list = v;
      else if(k == "User") h.user = v; else if(k == "Date") h.date = v; else if(k == "Failed") h.failed = v;
      else if(k == "Desc") h.desc.push_back(v);
   }
   fclose(f);
   struct stat st;
   if(h.name.empty() || h.name.find_first_of("/\\:") != S::npos || stat(hostOf(h.dos()).c_str(), &st)) return false;
   h.size = (long long)st.st_size;
   return true;
}

static std::vector<int>
numbers()
{
   std::vector<int> v;
   S d = hostOf(base());
   while(d.size() > 1 && (d.back() == '/' || d.back() == '\\')) d.pop_back();
#ifdef _WIN32
   WIN32_FIND_DATAA fd;
   HANDLE h = FindFirstFileA((d + "\\*").c_str(), &fd);
   if(h != INVALID_HANDLE_VALUE)
   {
      do if(isdigit((unsigned char)fd.cFileName[0])) v.push_back(atoi(fd.cFileName)); while(FindNextFileA(h, &fd));
      FindClose(h);
   }
#else
   if(DIR *q = opendir(d.c_str()))
   {
      while(dirent *e = readdir(q)) if(isdigit((unsigned char)e->d_name[0])) v.push_back(atoi(e->d_name));
      closedir(q);
   }
#endif
   std::sort(v.begin(), v.end());
   return v;
}

bool
pbx_hold_add(PbxHeld& h, const S& hostFile)
{
   MKDIR(hostOf(S(syspath) + "UPLOADS").c_str());
   S b = hostOf(base());
   while(b.size() > 1 && (b.back() == '/' || b.back() == '\\')) b.pop_back();
   MKDIR(b.c_str());
   std::vector<int> have = numbers();
   int id = have.empty() ? 1 : have.back() + 1;
   for(int tries = 0; tries < 200; tries++, id++)          /* another node may take the same number: mkdir decides */
      if(!MKDIR(hostOf(folder(id)).c_str()))
      {
         h.id = id;
         time_t t = time(nullptr);
         char d[32];
         strftime(d, sizeof d, "%Y-%m-%d %H:%M", localtime(&t));
         h.date = d;
         if(!pbx_hold_save(h) || !pbx_file_move(hostFile, hostOf(folder(id)) + PBX_SEP + h.name))
         {
            remove((hostOf(folder(id)) + PBX_SEP + "HOLD.INF").c_str());
            RMDIR(hostOf(folder(id)).c_str());
            break;
         }
         LOG(1, "Upload %s waits for approval%s%s", h.name.c_str(), h.failed.empty() ? "" : ": ", h.failed.c_str());
         return true;
      }
   LOG(1, "Upload %s can't be moved to %s", h.name.c_str(), base().c_str());
   return false;
}

std::vector<PbxHeld>
pbx_hold_all(bool failedToo)
{
   std::vector<PbxHeld> v;
   PbxHeld h;
   for(int id : numbers()) if(load(h, id) && (failedToo || h.failed.empty())) v.push_back(h);
   return v;
}

bool
pbx_hold_remove(const PbxHeld& h)
{
   S d = hostOf(folder(h.id));
   bool ok = !remove(hostOf(h.dos()).c_str());
   remove((d + PBX_SEP + "HOLD.INF").c_str());
   RMDIR(d.c_str());
   return ok;
}

bool
pbx_list_append(const S& list, const S& name, const std::vector<S>& desc)
{
   File tf((char *)list.c_str(), fmode_write | fmode_append | fmode_text | fmode_copen);
   if(!tf.opened()) return false;
   tf << form("%-12s ", (char *)name.c_str()) << (desc.empty() ? "" : desc[0].c_str()) << '\n';
   for(size_t i = 1; i < desc.size(); i++) tf << '+' << desc[i].c_str() << '\n';
   return true;
}

bool
pbx_scan_failed(PbxHeld& h, const S& hostFile, bool approval)
{
   if(cfg.virScanFailedAction == VIRSCAN_ACTION_DELETE)
   {
      LOG(1, "Upload %s deleted: %s", h.name.c_str(), h.failed.c_str());
      return !remove(hostFile.c_str());
   }
   FileArea fa;
   if(!approval && cfg.virScanFailedAction == VIRSCAN_ACTION_MOVE && cfg.virScanFailedArea > 0 && fa.read(cfg.virScanFailedArea) && fa.filepath[0])
   {
      S dir = (char *)fa.filepath;
      if(dir.back() != '\\') dir += '\\';
      if(pbx_file_move(hostFile, hostOf(dir + h.name)))
      {
         pbx_list_append(fa.listpath[0] ? S((char *)fa.listpath) : dir + "FILES.BBS", h.name, { S("<FAILED> Uploaded by ") + h.user });
         return true;
      }
   }
   return pbx_hold_add(h, hostFile);
}

bool
pbx_hold_approve(PbxHeld& h, S& why)
{
   S to = hostOf(h.dir + h.name);
   struct stat st;
   if(!stat(to.c_str(), &st)) { why = "there"; return false; }
   if(!pbx_file_move(hostOf(h.dos()), to)) { why = "move"; return false; }
   if(!pbx_list_append(h.list, h.name, h.desc)) { pbx_file_move(to, hostOf(h.dos())); why = "list"; return false; }
   pbx_hold_remove(h);
   pbx_hook_file(h.name, h.dir, h.user, h.desc.empty() ? "" : h.desc[0]);
   LOG(1, "Upload %s of %s approved: %s", h.name.c_str(), h.user.c_str(), h.dir.c_str());
   return true;
}

/* ------------------------------------------------- menu function 101 */

static S up(S s) { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }

static S
area_name(const S& dir)
{
   FileArea fa;
   for(int i = 1; i <= FileArea::highAreaNum(); i++)
      if(fa.read(i) && fa.filepath[0])
      {
         S p = up(fa.filepath);
         if(p.back() != '\\') p += '\\';
         if(p == up(dir)) return std::to_string(i) + " " + (char *)fa.name;
      }
   return dir;
}

static void
show(const PbxHeld& h, int n, int of)
{
   pbx_mc_cls();
   char size[24];
   snprintf(size, sizeof size, "%lld", (h.size + 1023) / 1024);
   pbx_say((char *)S_APP_FILE, { std::to_string(n), std::to_string(of), h.name, size, h.user, h.date, area_name(h.dir) });
   if(!h.failed.empty()) pbx_say((char *)S_APP_FAILED, { h.failed });
   io << '\n';
   int most = std::max(5, int(user.screenLength) - 12), k = 0;
   for(const S& l : h.desc)
   {
      if(++k > most) break;
      S t = ansi_mode ? pbx_desc_show(l, 79)[0] + "\x1b[0m" : pbx_desc_plain(l);
      for(char c : t) io << c;
      io << '\n';
   }
}

void
pbx_approve(char *data)
{
   PbxHoldCfg c = pbx_hold_cfg();
   S d = data ? data : "";
   for(char& x : d) x = char(tolower((unsigned char)x));
   bool check = d.find("check") != S::npos;
   if(user.level < c.level)
   {
      if(!check) { pbx_say((char *)S_APP_LEVEL, {}); io << S_PRESS_ENTER_TO_CONTINUE; }
      return;
   }
   bool failed = user.level >= c.failedLevel;
   std::vector<PbxHeld> v = pbx_hold_all(failed);
   if(check)
   {
      if(!v.empty()) pbx_say((char *)S_APP_COUNT, { std::to_string(v.size()) });
      return;
   }
   size_t at = 0;
   bool redraw = true;
   for(;;)
   {
      if(v.empty()) { pbx_say((char *)S_APP_NONE, {}); io << S_PRESS_ENTER_TO_CONTINUE; return; }
      if(at >= v.size()) at = v.size() - 1;
      PbxHeld& h = v[at];
      if(redraw) show(h, int(at) + 1, int(v.size()));
      redraw = true;
      io << S_APP_KEYS;
      int k = wait_language_hotkeys(K_APP_KEYS);
      io << '\n';
      bool gone = !load(h, h.id);                          /* somebody else was here first */
      if(gone && k != 8) { pbx_say((char *)S_APP_GONE, { h.name }); io << S_PRESS_ENTER_TO_CONTINUE; v.erase(v.begin() + long(at)); continue; }
      switch(k)
      {
         case 0:                                           /* approve */
         {
            if(!h.failed.empty()) { pbx_say((char *)S_APP_ASK_FAILED, { h.failed }); if(!io.ask(0)) break; }
            S why;
            if(pbx_hold_approve(h, why)) { v.erase(v.begin() + long(at)); break; }
            pbx_say((char *)(why == "there" ? S_APP_THERE : S_APP_CANT), { h.name, h.dir });
            io << S_PRESS_ENTER_TO_CONTINUE;
            break;
         }
         case 1:                                           /* delete */
            pbx_say((char *)S_APP_ASK_DELETE, { h.name });
            if(io.ask(0))
            {
               LOG(1, "Upload %s of %s not approved: deleted", h.name.c_str(), h.user.c_str());
               pbx_hold_remove(h);
               v.erase(v.begin() + long(at));
            }
            break;
         case 2:                                           /* another area */
         {
            int n = atoi(pbx_mc_ask((char *)S_APP_ASK_AREA, 5, "").c_str());
            FileArea fa;
            if(n < 1) break;
            if(!fa.read(n) || !fa.filepath[0]) { pbx_say((char *)S_APP_NO_AREA, { std::to_string(n) }); io << S_PRESS_ENTER_TO_CONTINUE; break; }
            h.dir = (char *)fa.filepath;
            if(h.dir.back() != '\\') h.dir += '\\';
            h.list = fa.listpath[0] ? S((char *)fa.listpath) : h.dir + "FILES.BBS";
            pbx_hold_save(h);
            break;
         }
         case 3:                                           /* new description */
         {
            std::vector<S> n;
            while(n.size() < 20)
            {
               S l = pbx_mc_ask((char *)S_APP_ASK_DESC, 60, "");
               if(l.empty()) break;
               n.push_back(l);
            }
            if(!n.empty()) { h.desc = n; pbx_hold_save(h); }
            break;
         }
         case 4:                                           /* what is in it */
            if(!pbx_view_archive(h.dos().c_str(), (char *)"")) { pbx_say((char *)S_APP_NO_VIEW, {}); io << S_PRESS_ENTER_TO_CONTINUE; }
            break;
         case 5: pbx_send_file(hostOf(h.dos())); break;    /* get it */
         case 6: at = at + 1 < v.size() ? at + 1 : 0; break;
         case 7: at = at ? at - 1 : v.size() - 1; break;
         default: return;
      }
   }
}
