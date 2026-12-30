/*
 * bbsfiles.cpp - PB-X: file areas, downloads and uploads for the programs that
 * serve them outside a node: pbxweb (web pages) and pbxftp (FTP).
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <vector>
#include <sys/stat.h>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_desc.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_msgc.hpp"
#include "pbx_upload.hpp"
#include "pbx_hold.hpp"
#include "bbsdata.hpp"
#include "bbsfiles.hpp"
#include "ansiscreen.hpp"
#undef min
#undef max

typedef std::string S;
bool is_freefile(char *fname);
bool file_in_index(FileName fn);
std::string pbx_userx_get(const std::string& key, const std::string& def);
void pbx_userx_set(const std::string& key, const std::string& value);

static S lower(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static bool same(const char *a, const S& b) { return !strcasecmp(a, b.c_str()); }

int age()
{
   Date b = user.birthDate, t(TODAY);
   if(!b[0] || !b[1]) return 0;
   int a = t.year() - b.year();
   if(t[1] < b[1] || (t[1] == b[1] && t[0] < b[0])) a--;
   return a;
}

bool mayLogin(User& u, int level) { return u.name[0] && !(u.uFlags & (UFLAG_DELETED | UFLAG_GUEST | UFLAG_LOCALONLY)) && u.level > 0 && !(u.pbxFlags & PBXU_LOCKED) && u.level >= level; }

/* the password as other programs may remember it: changes with it */
S pwMark(User& u)
{
   S s((const char *)u.pwHash, sizeof u.pwHash);
   s += std::to_string(u.passWordCRC);
   unsigned long long h = 1469598103934665603ULL;
   for(unsigned char c : s) h = (h ^ c) * 1099511628211ULL;
   return std::to_string(h);
}

/* `user` becomes this caller (record -1: nobody).  false: gone, locked, a new password */
bool become(long record, const S& name, const S& mark, int level)
{
   User none;
   user = none;
   user_recnr = -1;
   if(record < 0) return false;
   User u;
   if(!u.read(record) || !same(u.name, name) || !mayLogin(u, level) || pwMark(u) != mark) return false;
   user = u;
   user_recnr = int(record);
   /* an account that ran out has its lower level here too */
   if(user.expDate[0] && user.expDate - Date(TODAY) <= 0 && user.expLevel < user.level)
   {
      user.level = user.expLevel;
      for(int f = 1; f <= 32; f++) { if(user.expFlagsOn.getflag(f)) user.aFlags.setflag(f); if(user.expFlagsOff.getflag(f)) user.aFlags.clearflag(f); }
   }
   if(!(user.lastDate == Date(TODAY))) user.kbToday = 0;
   adjust_limits();
   return true;
}

std::vector<Entry> fileList(FileArea& fa)
{
   std::vector<Entry> out;
   S d;
   bbs_read_file(bbs_host(fa.listpath), d);
   size_t i = 0;
   bool last = false;
   while(i < d.size())
   {
      size_t e = d.find('\n', i); if(e == S::npos) e = d.size();
      S l = d.substr(i, e - i);
      i = e + 1;
      if(!l.empty() && l.back() == '\r') l.pop_back();
      if(l.empty()) { last = false; continue; }
      unsigned char c0 = (unsigned char)l[0];
      if(!(c0 == '"' || (c0 > ' ' && !strchr("-+|!;*", c0))))
      {
         size_t nb = l.find_first_not_of(" \t");
         if(last && nb != S::npos && strchr("+|!", l[nb])) { S t = l.substr(nb + 1); if(!t.empty() && t[0] == ' ') t.erase(0, 1); out.back().more.push_back(pbx_desc_plain(t)); }
         else last = false;
         continue;
      }
      Entry x;
      size_t p;
      if(c0 == '"') { p = l.find('"', 1); x.name = l.substr(1, p == S::npos ? S::npos : p - 1); p = p == S::npos ? l.size() : p + 1; }
      else { p = l.find_first_of(" \t"); x.name = l.substr(0, p); if(p == S::npos) p = l.size(); }
      S t = bbs_trim(l.substr(p));
      if(!t.empty() && t[0] == '[') { size_t k = t.find(']'); if(k != S::npos && k < 8) t = bbs_trim(t.substr(k + 1)); }   /* the download counter */
      x.desc = pbx_desc_plain(t);
      out.push_back(x);
      last = true;
   }
   return out;
}

bool canGet(FileArea& fa) { return check_access(fa.level, fa.flags, fa.flagsNot) && (!fa.minAge || age() >= fa.minAge); }

/* the file on disk: only a plain name, only in the area's own folder */
S filePath(FileArea& fa, const S& name, long long& size, time_t& when)
{
   if(name.empty() || name.find_first_of("/\\:*?\"<>|") != S::npos || name == "." || name == "..") return "";
   S dir = fa.filepath;
   if(dir.empty()) return "";
   if(dir.back() != '\\') dir += '\\';
   S p = bbs_host(dir + name);
   struct stat st;
   if(stat(p.c_str(), &st) || (st.st_mode & S_IFMT) != S_IFREG) return "";
   size = st.st_size; when = st.st_mtime;
   return p;
}

/* where uploads go: the area of that number, else the upload folder of pbxcfg. */
bool uploadPlace(int area, S& dir, S& list, S& name)
{
   FileArea fa;
   if(area > 0)
   {
      if(!fa.read(area) || !fa.filepath[0]) return false;
      dir = fa.filepath; list = fa.listpath; name = bbs_trim(fa.name);
   }
   else { dir = cfg.uploadpath; name = ""; }
   if(dir.empty()) return false;
   if(dir.back() != '\\') dir += '\\';
   if(list.empty()) list = dir + "FILES.BBS";
   return true;
}

S uploadName(const S& utf8)
{
   S n = utf8_to_cp437_web(utf8);
   size_t c = n.find_last_of("/\\:");
   if(c != S::npos) n.erase(0, c + 1);
   n = pbx_safe_name(bbs_trim(n));
   while(!n.empty() && !isalnum((unsigned char)n[0]) && n[0] != '_') n[0] = '_';           /* + - ; start other lines in FILES.BBS */
   size_t dot = n.rfind('.');
   S ext = dot == S::npos || n.size() - dot > 12 ? S() : n.substr(dot), base = n.substr(0, n.size() - ext.size());
   if(base.size() + ext.size() > 60) base.resize(60 - ext.size());
   static const char *const dev[] = { "con", "prn", "aux", "nul", "com", "lpt", nullptr };     /* names Windows keeps for itself */
   S first = lower(base.substr(0, base.find('.')));
   for(int i = 0; dev[i]; i++) if(first == dev[i] || (i > 3 && first.size() == 4 && first.compare(0, 3, dev[i]) == 0 && isdigit((unsigned char)first[3]))) { base = "_" + base; break; }
   return base + ext;
}

/* 0 clean, 1 refused (what: the virus, or "" when the sysop's scanner said no), -1 can't be scanned.  This takes a while: not under a lock */
int scanUpload(const S& host, const S& dos, S& what)
{
   static std::mutex one;
   std::lock_guard<std::mutex> l(one);
   int v = pbx_virus_scan(dos.c_str(), what);
   if(v || !cfg.virScanCommand[0]) return v;
   S cmd = cfg.virScanCommand;
   while(!cmd.empty() && cmd[0] == '*' && cmd.size() > 2) cmd.erase(0, 2);                 /* *N *Q ...: for a node's screen */
   for(size_t p; (p = cmd.find("@<FILE>@")) != S::npos;) cmd.replace(p, 8, host);
   S sem = cfg.virScanSemaphore[0] ? bbs_host(cfg.virScanSemaphore) : S();
#ifdef _WIN32
   int rc = system(("\"" + cmd + "\" >nul 2>nul <nul").c_str());
#else
   int rc = system((cmd + " >/dev/null 2>&1 </dev/null").c_str());
#endif
   struct stat st;
   bool bad = cfg.virScanType ? !sem.empty() && !stat(sem.c_str(), &st) : rc != 0;
   if(cfg.virScanType && bad) remove(sem.c_str());
   return bad ? 1 : 0;
}

bool moveFile(const S& from, const S& to)
{
   if(!rename(from.c_str(), to.c_str())) return true;
   FILE *a = fopen(from.c_str(), "rb"), *b = a ? fopen(to.c_str(), "wb") : nullptr;         /* another drive */
   bool ok = b != nullptr;
   char buf[65536]; size_t n;
   while(ok && (n = fread(buf, 1, sizeof buf, a)) > 0) ok = fwrite(buf, 1, n, b) == n;
   if(a) fclose(a);
   if(b && fclose(b)) ok = false;
   if(ok) remove(from.c_str()); else if(b) remove(to.c_str());
   return ok;
}

/* may the caller get this file now?  nullptr = yes, else the name of the reason
   (web\pages\texts.ini) */
const char *downloadRefused(FileArea& fa, const S& name, long long size)
{
   if(user.uFlags & UFLAG_IGNORE) return nullptr;
   if(!cfg.downloadHours.enabled()) return "NotNow";
   char fn[256]; snprintf(fn, sizeof fn, "%s", name.c_str());
   if(fa.free || is_freefile(fn)) return nullptr;
   long kb = long((size + 1023) / 1024);
   if(user.kbToday + outsideKb() + kb > long(download_limit)) return "DailyLimit";
   if(upload_needed > 0) return "UploadFirst";
   return nullptr;
}

static S todayText() { char t[16]; time_t n = time(nullptr); strftime(t, sizeof t, "%Y%m%d", localtime(&n)); return t; }

/* what was downloaded outside the BBS today (it isn't in kbToday) */
long outsideKb()
{
   S w = pbx_userx_get("WebKB", "");
   return w.compare(0, 8, todayText()) == 0 && w.size() > 9 ? atol(w.c_str() + 9) : 0;
}

void bookDownload(FileArea& fa, int area, const S& name, long long size)
{
   char fn[256]; snprintf(fn, sizeof fn, "%s", name.c_str());
   long kb = long((size + 1023) / 1024);
   if(!(user.uFlags & UFLAG_IGNORE))
   {
      bool freeFile = fa.free || is_freefile(fn);
      User u;
      if(u.read(user_recnr) && same(u.name, user.name))
      {
         u.numDownloads++;
         if(!freeFile) u.kbDownloaded += uint32_t(kb);
         u.write(FALSE);
      }
      if(!freeFile) pbx_userx_set("WebKB", todayText() + " " + std::to_string(outsideKb() + kb));
   }
   File f;
   f.open(FileName(syspath, "DOWNLOAD.LOG"), fmode_write | fmode_append | fmode_copen | fmode_text);
   f.printf("%05d %s\n", area, (char *)(S(fa.filepath) + name).c_str());
   f.close();
}

/* a refused upload: where the sysop wants those */
void uploadRefused(const S& temp, const S& dir, const S& list, const S& name, const S& why)
{
   PbxHoldCfg hold = pbx_hold_cfg();
   PbxHeld h;
   h.name = name; h.dir = dir; h.list = list; h.user = user.name; h.failed = why.empty() ? "upload scanner" : why;
   if(hold.on && cfg.virScanFailedAction != VIRSCAN_ACTION_DELETE && pbx_hold_add(h, temp)) return;
   FileArea bad;
   if(cfg.virScanFailedAction == VIRSCAN_ACTION_MOVE && cfg.virScanFailedArea > 0 && bad.read(cfg.virScanFailedArea) && bad.filepath[0])
   {
      S bd = bad.filepath; if(bd.back() != '\\') bd += '\\';
      if(moveFile(temp, bbs_host(bd + name)))
         if(FILE *f = fopen(bbs_host(bad.listpath).c_str(), "ab")) { fprintf(f, "%-12s <FAILED> Uploaded by %s\r\n", name.c_str(), user.name); fclose(f); }
   }
}

/* the file and its description go in the area, or wait for approval.
   0 failed, 1 it is there, 2 it waits */
int uploadStore(const S& temp, const S& dir, const S& list, const S& name, std::vector<S> desc, const S& tags, long long size, const char *how)
{
   PbxHoldCfg hold = pbx_hold_cfg();
   if(cfg.addUploaderName) desc.push_back(S("[Uploader: ") + (user.alias[0] ? user.alias : user.name) + "]");
   if(!tags.empty()) desc.push_back(tags);
   bool held = hold.on && user.level < hold.level;
   if(held)
   {
      PbxHeld h;
      h.name = name; h.dir = dir; h.list = list; h.user = user.name; h.desc = desc;
      if(!pbx_hold_add(h, temp)) return 0;
   }
   else
   {
      if(!moveFile(temp, bbs_host(dir + name))) return 0;
      if(FILE *f = fopen(bbs_host(list).c_str(), "ab"))
      {
         fprintf(f, "%-12s %s\r\n", name.c_str(), desc.empty() ? "" : desc[0].c_str());
         for(size_t i = 1; i < desc.size(); i++) fprintf(f, "+%s\r\n", desc[i].c_str());
         fclose(f);
      }
   }
   User u;
   if(u.read(user_recnr) && same(u.name, user.name)) { u.numUploads++; u.kbUploaded += uint32_t(size / 1024); u.write(FALSE); }
   File ul;
   Date date(TODAY);
   Time t(NOW);
   ul.open(FileName(syspath, "UPLOAD.LOG"), fmode_text | fmode_append | fmode_write | fmode_copen);
   ul.printf("%02d-%s-%02d %02d:%02d:%02d Upload of %-13s by %s\n", date[0], pbx_log_month(date[1]), date[2] % 100, t[0], t[1], t[2], (char *)name.c_str(), user.name);
   ul.close();
   LOG(1, "Upload-%s %s", how, name.c_str());
   return held ? 2 : 1;
}

bool uploadDupe(const S& dir, const S& name)
{
   struct stat st;
   return !stat(bbs_host(dir + name).c_str(), &st) || lower(name) == "files.bbs" || (cfg.checkdupes && file_in_index(FileName(name.c_str())));
}
