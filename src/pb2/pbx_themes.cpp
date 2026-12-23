/* pbx_themes.cpp - PB-X: one themes folder (see pbx_themes.hpp) */
#include "pbx_themes.hpp"
#include "pbx_settings.hpp"
#include "pbx_platform.h"
#include <cstring>
#include <cstdio>
#include <cctype>
#include <dirent.h>
#include <sys/stat.h>

static std::string bs(std::string s) { if(!s.empty() && s.back() != '\\' && s.back() != '/') s += '\\'; return s; }
static std::string up(std::string s) { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }
static bool full(const std::string& p) { return p.size() > 1 && (p[1] == ':' || p[0] == '\\' || p[0] == '/'); }

static std::string host(const std::string& dos)
{
   char h[1024];
   pbx_host_path(dos.c_str(), h, sizeof h);
#ifndef _WIN32
   pbx_resolve_case(h, sizeof h);
#endif
   return h;
}
static bool isDir(const std::string& dos)
{
   std::string h = host(dos);
   while(h.size() > 1 && (h.back() == '/' || h.back() == '\\')) h.pop_back();
   struct stat st;
   return stat(h.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
static bool isFile(const std::string& dos)
{
   FILE *f = fopen(host(dos).c_str(), "rb");
   if(!f) return false;
   fclose(f);
   return true;
}

std::string pbx_themes_dir(const char *sysDos)
{
   PbxSettings st;
   st.load(sysDos);
   std::string f = st.get("Themes", "Folder");
   while(!f.empty() && f.back() == ' ') f.pop_back();
   if(f.empty()) f = "LANG";
   return bs(full(f) ? f : bs(sysDos) + f);
}

std::string pbx_theme_dir(const char *sysDos, const char *name)
{
   return pbx_themes_dir(sysDos) + up(name) + "\\";
}

std::string pbx_lang_pbl(const char *sysDos, const char *name)
{
   std::string t = pbx_theme_dir(sysDos, name) + up(name) + ".PBL";
   if(isFile(t)) return t;
   return bs(sysDos) + up(name) + ".PBL";
}

std::vector<std::string> pbx_lang_names(const char *sysDos)
{
   std::vector<std::string> v;
   auto add = [&](std::string n) { n = up(n); for(auto& x : v) if(x == n) return; v.push_back(n); };
   auto scan = [&](const std::string& dir, bool sub)
   {
      DIR *d = opendir(host(dir).c_str());
      if(!d) return;
      while(struct dirent *e = readdir(d))
      {
         std::string nm = e->d_name;
         if(nm == "." || nm == "..") continue;
         if(sub)
         {
            if(isFile(bs(dir) + nm + "\\" + up(nm) + ".PBL")) add(nm);
         }
         else if(nm.size() > 4 && up(nm.substr(nm.size() - 4)) == ".PBL") add(nm.substr(0, nm.size() - 4));
      }
      closedir(d);
   };
   scan(bs(sysDos), false);
   scan(pbx_themes_dir(sysDos), true);
   return v;
}

std::string pbx_theme_path(const char *sysDos, const char *name, const char *stored, const char *defSub)
{
   std::string s = stored ? stored : "";
   while(!s.empty() && s.back() == ' ') s.pop_back();
   if(full(s)) return bs(s);
   std::string base = pbx_theme_dir(sysDos, name);
   if(s.empty())
   {
      std::string d = base + defSub + "\\";
      return isDir(d) ? d : "";
   }
   return bs(base + s);
}
