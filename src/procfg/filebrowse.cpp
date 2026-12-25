/*
 * filebrowse.cpp - PB-X: pick a file from the disk (pbxcfg)
 *
 * std::string browse_file(title, start)   start: a DOS folder; returns the DOS
 * path of the file, "" when nothing was picked.  Enter opens a folder or picks
 * a file, Backspace goes up, a letter jumps to the next name that starts with
 * it.  Above C:\ is the list of drives.
 */
#include <algorithm>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>
#include <tswin.hpp>
#include "procfg.hpp"
#include "pbx_platform.h"
#ifdef _WIN32
extern "C" __declspec(dllimport) unsigned long __stdcall GetLogicalDrives(void);
#endif

namespace fs = std::filesystem;
typedef std::string S;

namespace {
struct Ent { S name; bool dir; unsigned long long size; time_t when; };
std::vector<Ent> g_ent;

S host(const S& dos) { char h[1024]; pbx_host_path((char *)dos.c_str(), h, sizeof h); return h; }

bool lessName(const Ent& a, const Ent& b)
{
   if(a.dir != b.dir) return a.dir;
   return std::lexicographical_compare(a.name.begin(), a.name.end(), b.name.begin(), b.name.end(),
                                       [](unsigned char x, unsigned char y) { return toupper(x) < toupper(y); });
}

/* dir "" = the drives */
bool readDir(const S& dir)
{
   std::vector<Ent> v;
   if(dir.empty())
   {
#ifdef _WIN32
      unsigned long m = GetLogicalDrives();
      for(int i = 0; i < 26; i++) if(m & (1ul << i)) v.push_back({ S(1, char('A' + i)) + ":\\", true, 0, 0 });
#else
      v.push_back({ "C:\\", true, 0, 0 });
#endif
   }
   else
   {
      std::error_code ec;
      fs::directory_iterator it(host(dir), fs::directory_options::skip_permission_denied, ec), end;
      if(ec) return false;
      for(; it != end && v.size() < 20000; it.increment(ec))
      {
         if(ec) break;
         std::error_code e2;
         Ent e;
         try { e.name = it->path().filename().string(); } catch(...) { continue; }
         e.dir = it->is_directory(e2);
         e.size = e.dir ? 0 : (unsigned long long)it->file_size(e2);
         if(e2) e.size = 0;
         auto t = it->last_write_time(e2);
         e.when = e2 ? 0 : time(NULL) + std::chrono::duration_cast<std::chrono::seconds>(t - fs::file_time_type::clock::now()).count();
         v.push_back(e);
      }
      std::sort(v.begin(), v.end(), lessName);
      v.insert(v.begin(), { "..", true, 0, 0 });
   }
   g_ent.swap(v);
   return true;
}

void show(int i, int x, int y)
{
   const Ent& e = g_ent[size_t(i)];
   char b[100], sz[16] = "", d[24] = "";
   if(e.dir) strcpy(sz, "<folder>");
   else if(e.size < 1000000) snprintf(sz, sizeof sz, "%llu", e.size);
   else snprintf(sz, sizeof sz, "%.1f MB", double(e.size) / 1048576);
   if(e.when) strftime(d, sizeof d, "%d %b %Y %H:%M", localtime(&e.when));
   S n = e.name;
   if(n.size() > 40) n = n.substr(0, 37) + "...";
   snprintf(b, sizeof b, "%-40s %10s  %-17s", n.c_str(), sz, d);
   tsw_maputs(x + 1, y, e.dir ? 0x1E : 0x1F, b);
}
}

std::string
browse_file(const char *title, const std::string& start)
{
   S dir = start;
   if(!dir.empty() && dir.back() != '\\') dir += '\\';
   if(!readDir(dir)) { dir = ""; readDir(dir); }
   KEY hot[96];
   int nh = 0;
   hot[nh++] = 8;
   for(int c = 33; c < 97; c++) hot[nh++] = KEY(c);      /* letters jump */
   hot[nh] = 0;
   KEY hot2[128];
   memcpy(hot2, hot, sizeof hot);
   int n2 = nh;
   for(int c = 'a'; c <= 'z'; c++) hot2[n2++] = KEY(c);
   hot2[n2] = 0;

   SelectWindow sw(int(g_ent.size()), 0x70, show, 0, NULL, hot2);
   sw.open(4, 4, 77, 22, 0x1F, SHADOW | BRACKETS, CHISEL_BORDER, 0x19, NULL, 0x10);
   for(;;)
   {
      S t = S(title) + ": " + (dir.empty() ? "drives" : dir);
      if(t.size() > 66) t = "..." + t.substr(t.size() - 63);
      sw.title((char *)t.c_str(), 0x1E);
      tsw_showfooter("\x1<Enter>\x1 Open / pick   \x1<Backspace>\x1 Folder above   \x1<letter>\x1 Jump   \x1<Esc>\x1 Back", BAR_NORM, BAR_HIGH);
      sw.redefine(int(g_ent.size()));
      int c = sw.process();
      if(c == SL_ESC) return "";
      S to = dir, from;
      bool up = false;
      if(c == SL_HOTKEY)
      {
         if(sw.hotkey == 8) up = true;
         else
         {
            int n = int(g_ent.size());
            for(int k = 1; k <= n; k++)
            {
               int i = (sw.current + k) % n;
               if(toupper((unsigned char)g_ent[size_t(i)].name[0]) == toupper(int(sw.hotkey))) { sw.current = i; break; }
            }
            continue;
         }
      }
      else if(c >= 0 && c < int(g_ent.size()))
      {
         const Ent e = g_ent[size_t(c)];
         if(!e.dir) return dir + e.name;
         if(e.name == "..") up = true;
         else to = dir + e.name + (e.name.back() == '\\' ? "" : "\\");
      }
      if(up)
      {
         if(dir.empty()) continue;
         S x = dir.substr(0, dir.size() - 1);
         size_t p = x.rfind('\\');
         from = p == S::npos ? x + "\\" : x.substr(p + 1);
         to = p == S::npos ? "" : x.substr(0, p + 1);
      }
      if(!readDir(to)) { tsw_beep(); readDir(dir); continue; }
      dir = to;
      sw.current = 0;
      for(size_t i = 0; i < g_ent.size(); i++) if(!from.empty() && !strcasecmp(g_ent[i].name.c_str(), from.c_str())) sw.current = int(i);
   }
}
