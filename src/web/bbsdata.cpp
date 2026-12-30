/*
 * bbsdata.cpp - see bbsdata.hpp.  Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_MsgBase
#include "pbx_dbglog.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "bbsdata.hpp"
#include "pbx_public.hpp"
#ifdef _WIN32
#  include <direct.h>
#  define chdir _chdir
#  define getcwd _getcwd
static const char SEP = '\\';
#else
#  include <unistd.h>
static const char SEP = '/';
#endif

std::string bbs_sys, bbs_dos, bbs_data;
extern bool pbx_fatal_throws;                  /* misc.cpp */

namespace {
class QuietConsole : public PbxConsole
{
public:
   void out(const std::string&) override {}
   void log(int, const char *) override {}
};
}

static bool start(std::string sysDir, std::string dosDir, const char *program, std::string& why)
{
   char b[1024];
   if(sysDir.empty() && getcwd(b, sizeof b)) sysDir = b;
   if(!sysDir.empty() && sysDir.back() != '/' && sysDir.back() != '\\') sysDir += SEP;
   if(chdir(sysDir.c_str()) != 0) { why = "can't change to " + sysDir; return false; }
   if(getcwd(b, sizeof b)) { sysDir = b; if(sysDir.back() != '/' && sysDir.back() != '\\') sysDir += SEP; }
#ifdef _WIN32
   if(dosDir.empty()) dosDir = sysDir;
#else
   if(dosDir.empty()) dosDir = "C:\\PB\\";
   { std::string d = dosDir; if(d.back() == '\\') d.pop_back(); pbx_map_dir(d.c_str(), sysDir.c_str()); }
#endif
   if(dosDir.back() != '\\') dosDir += '\\';
   pbx_set_data_dir(dosDir.c_str());
   pbx_dbg_init(dosDir.c_str(), program);
   bbs_sys = sysDir;
   bbs_dos = dosDir;
   bbs_data = pbx_data_dir() ? pbx_data_dir() : sysDir;
   if(bbs_data.back() != '/' && bbs_data.back() != '\\') bbs_data += SEP;
   static QuietConsole console;
   pbx_session_console = &console;
   strcpy(syspath, dosDir.c_str());
   pbx_fatal_throws = true;
   readconfig();
   pbx_session_start(dosDir.c_str());
   pbx_set_old_user_dir(cfg.msgpath);
   User::setDir(cfg.msgpath);
   return true;
}

bool bbs_start(std::string sysDir, std::string dosDir, const char *program, std::string& why)
{
   try { return start(sysDir, dosDir, program, why); }
   catch(std::exception& e) { why = e.what(); return false; }
}

std::string bbs_host(const std::string& p)
{
   char h[1024];
   pbx_host_path(p.c_str(), h, sizeof h);
#ifndef _WIN32
   pbx_resolve_case(h, sizeof h);
#endif
   return h;
}

std::string bbs_trim(const std::string& s)
{
   size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
   return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

bool bbs_read_file(const std::string& p, std::string& d)
{
   d.clear();
   FILE *f = fopen(p.c_str(), "rb");
   if(!f) return false;
   char b[8192];
   size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0) d.append(b, n);
   fclose(f);
   return true;
}

static std::string fixed(const char *s, size_t n) { return bbs_trim(std::string(s, strnlen(s, n))); }
static std::string two(const char *f, int a, int b, int c = 0) { char t[32]; snprintf(t, sizeof t, f, a, b, c); return t; }
static std::string dateStr(Date& d)
{
   if(!d[0] || !d[1]) return "";
   if(cfg.europe) return two("%02d-%02d-%04d", d[0], d[1], d.year());
   return two("%02d-%02d-%04d", d[1], d[0], d.year());
}

std::vector<BbsRow> bbs_last_callers(int max)
{
   std::vector<BbsRow> v;
   File f(FileName(syspath, "BINLOG.PB"));
   if(!f.opened()) return v;
   long n = f.len() / long(sizeof(BinLog));
   for(long i = n - 1; i >= 0 && int(v.size()) < max; i--)
   {
      BinLog b;
      f.seek(i * long(sizeof b));
      if(f.read(&b, sizeof b) != sizeof b) break;
      std::string name = fixed(b.name, sizeof b.name);
      if(name.empty() || (b.uflags & UFLAG_HIDDEN)) continue;
      std::string alias = fixed(b.alias, sizeof b.alias);
      if(alias.empty()) alias = pbx_public_name(name.c_str());
      v.push_back({ alias, fixed(b.city, sizeof b.city), two("%02d:%02d", b.timeIn[0], b.timeIn[1]), dateStr(b.date),
                    std::to_string(b.node), alias, two("%02d:%02d", b.timeOut[0], b.timeOut[1]), std::to_string(i + 1) });
   }
   return v;
}

int bbs_calls_today()
{
   File f(FileName(syspath, "BINLOG.PB"));
   if(!f.opened()) return 0;
   Date today(TODAY);
   int c = 0;
   for(long i = f.len() / long(sizeof(BinLog)) - 1; i >= 0; i--)
   {
      BinLog b;
      f.seek(i * long(sizeof b));
      if(f.read(&b, sizeof b) != sizeof b || !(b.date == today)) break;
      c++;
   }
   return c;
}

std::vector<BbsRow> bbs_online()
{
   std::vector<BbsRow> v;
   File f(FileName(syspath, "ONLINE.PRO"));
   if(!f.opened()) return v;
   user_online o;
   for(int node = 1; f.read(&o, sizeof o) == sizeof o; node++)
   {
      std::string name = fixed(o.name, sizeof o.name);
      if(name.empty() || o.status == UO_OFFLINE) continue;
      std::string doing;
      std::string p = bbs_host(bbs_dos + "USERDOES." + std::to_string(node));
      if(bbs_read_file(p, doing)) { doing = doing.substr(0, doing.find_first_of(std::string("\r\n\0", 3))); doing = bbs_trim(doing.substr(0, 60)); }
      const char *st = o.status == UO_SHELLING ? "in a door" : o.status == UO_BUSY ? "busy" : o.status == UO_CHATTING || o.status > 0 ? "chatting" : "";
      v.push_back({ std::to_string(node), pbx_public_name(name.c_str()), fixed(o.city, sizeof o.city), doing.empty() ? st : doing, st });
   }
   return v;
}

bool bbs_is_online(const char *name)
{
   File f(FileName(syspath, "ONLINE.PRO"));
   user_online o;
   if(f.opened()) while(f.read(&o, sizeof o) == sizeof o) if(o.status != UO_OFFLINE && !stricmp(fixed(o.name, sizeof o.name).c_str(), name)) return true;
   return false;
}

std::vector<BbsRow> bbs_top_doors(int max)
{
   std::vector<BbsRow> v;
   std::string d;
   if(!bbs_read_file(bbs_host(bbs_dos + "DATA\\DOORSTAT.CSV"), d) && !bbs_read_file(bbs_data + "DOORSTAT.CSV", d)) return v;
   struct Row { std::string name, last; long n; };
   std::vector<Row> r;
   size_t i = d.find('\n');
   while(i != std::string::npos && ++i < d.size())
   {
      size_t e = d.find('\n', i);
      std::string l = d.substr(i, e == std::string::npos ? std::string::npos : e - i), cur;
      std::vector<std::string> c;
      bool q = false;
      for(size_t k = 0; k <= l.size(); k++)
      {
         char ch = k < l.size() ? l[k] : ',';
         if(ch == '"') { if(q && k + 1 < l.size() && l[k + 1] == '"') { cur += '"'; k++; } else q = !q; }
         else if(ch == ',' && (!q || k == l.size())) { c.push_back(bbs_trim(cur)); cur.clear(); }
         else cur += ch;
      }
      if(c.size() >= 4 && atol(c[3].c_str()) > 0) r.push_back({ c[1].empty() ? c[0] : c[1], c.size() > 5 ? c[5].substr(0, 10) : "", atol(c[3].c_str()) });
      i = e;
   }
   std::stable_sort(r.begin(), r.end(), [](const Row& a, const Row& b) { return a.n > b.n; });
   for(size_t k = 0; k < r.size() && int(k) < max; k++) v.push_back({ std::to_string(k + 1), r[k].name, std::to_string(r[k].n), r[k].last });
   return v;
}

std::vector<BbsRow> bbs_top_users(const std::string& what, int max)
{
   struct Row { std::string name, city; long n; };
   std::vector<Row> r;
   long n = User::numUsers();
   User u;
   for(long i = 0; i < n; i++)
   {
      if(!u.read(i) || !u.name[0] || (u.uFlags & (UFLAG_DELETED | UFLAG_NOTOPS | UFLAG_HIDDEN | UFLAG_GUEST))) continue;
      if(!strcmpl(u.name, cfg.sysopname)) continue;
      long c = what == "posters" ? long(u.msgsPosted) : what == "uploaders" ? long(u.kbUploaded) : what == "downloaders" ? long(u.kbDownloaded) :
               what == "online" ? long(u.totalTimeUsed) : long(u.timesCalled);
      if(c > 0) r.push_back({ u.alias[0] ? fixed(u.alias, sizeof u.alias) : PBX_NO_HANDLE, fixed(u.city, sizeof u.city), c });
   }
   std::stable_sort(r.begin(), r.end(), [](const Row& a, const Row& b) { return a.n > b.n; });
   std::vector<BbsRow> v;
   for(size_t k = 0; k < r.size() && int(k) < max; k++) v.push_back({ std::to_string(k + 1), r[k].name, std::to_string(r[k].n), r[k].city });
   return v;
}
