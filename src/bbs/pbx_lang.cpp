/*
 * pbx_lang.cpp - PB-X: language (theme) fallback (see pbx_lang.hpp)
 */
#include <string.h>
#include <stdio.h>
#include "proboard.hpp"
#include "pbx_lang.hpp"
#include "pbx_platform.h"

std::vector<std::string> pbx_menu_dirs;
std::vector<std::string> pbx_text_dirs;

static void
add(std::vector<std::string>& v, const char *dir)
{
   if(!dir || strlen(dir) < 3) return;
   std::string d = dir;
   if(d.back() != '\\' && d.back() != '/') d += '\\';
   for(const std::string& x : v) if(!stricmp(x.c_str(), d.c_str())) return;
   v.push_back(d);
}

void
pbx_build_lang_chain(const char *baseMenu, const char *baseText)
{
   pbx_menu_dirs.clear();
   pbx_text_dirs.clear();

   add(pbx_menu_dirs, pb_curlang.menuPath);
   add(pbx_text_dirs, pb_curlang.txtPath);

   char seen[8][9];
   int  nseen = 0;
   std::string parent = pbx_lang_parent(pb_curlang);
   while(!parent.empty() && nseen < 8)
   {
      bool loop = false;
      for(int i = 0; i < nseen; i++) if(!stricmp(seen[i], parent.c_str())) loop = true;
      if(loop) break;
      snprintf(seen[nseen++], 9, "%s", parent.c_str());

      LanguageFile lf;
      File f;
      if(!f.open(FileName(syspath, parent.c_str(), ".PBL"), fmode_read)
         || f.read(&lf, sizeof lf) != sizeof lf)
      {
         LOG(1, "Language %s falls back to %s, which can't be read", pb_curlang.name, parent.c_str());
         break;
      }
      add(pbx_menu_dirs, lf.menuPath);
      add(pbx_text_dirs, lf.txtPath);
      parent = pbx_lang_parent(lf);
   }

   add(pbx_menu_dirs, baseMenu);
   add(pbx_text_dirs, baseText);
}

static bool
exists(const std::string& dos)
{
   char host[1024];
   pbx_host_path(dos.c_str(), host, sizeof host);
#ifndef _WIN32
   pbx_resolve_case(host, sizeof host);
#endif
   FILE *f = fopen(host, "rb");
   if(!f) return false;
   fclose(f);
   return true;
}

bool
pbx_lang_fallback(std::string& path, const std::vector<std::string>& dirs)
{
   if(dirs.size() < 2) return false;
   const std::string& first = dirs[0];
   if(path.size() <= first.size() || strnicmp(path.c_str(), first.c_str(), first.size())) return false;
   std::string name = path.substr(first.size());
   if(strchr(name.c_str(), '\\') || strchr(name.c_str(), '/')) return false;
   for(size_t i = 1; i < dirs.size(); i++)
   {
      std::string cand = dirs[i] + name;
      if(exists(cand)) { path = cand; return true; }
   }
   return false;
}
