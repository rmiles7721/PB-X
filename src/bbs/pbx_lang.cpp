/*
 * pbx_lang.cpp - PB-X: language (theme) fallback (see pbx_lang.hpp)
 */
#include "pbx_themes.hpp"
#include <string.h>
#include <stdio.h>
#include "proboard.hpp"
#include "pbx_lang.hpp"
#include "pbx_platform.h"
#include "pbx_textfiles.hpp"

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
      if(!f.open(pbx_lang_pbl(syspath, parent.c_str()).c_str(), fmode_read)
         || f.read(&lf, sizeof lf) != sizeof lf)
      {
         LOG(1, "Language %s falls back to %s, which can't be read", pb_curlang.name, parent.c_str());
         break;
      }
      add(pbx_menu_dirs, pbx_theme_path(syspath, parent.c_str(), lf.menuPath, "MENUS").c_str());   // PB-X: themes folder
      add(pbx_text_dirs, pbx_theme_path(syspath, parent.c_str(), lf.txtPath, "TXTFILES").c_str());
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
pbx_lang_fallback(std::string& path, const std::vector<std::string>& dirs, const std::string& before)
{
   if(dirs.size() < 2) return false;
   const std::string& first = dirs[0];
   if(path.size() <= first.size() || strnicmp(path.c_str(), first.c_str(), first.size())) return false;
   std::string name = path.substr(first.size());
   if(strchr(name.c_str(), '\\') || strchr(name.c_str(), '/')) return false;
   for(size_t i = 1; i < dirs.size(); i++)
      for(const std::string& p : { before, path })
      {
         if(p.size() <= first.size()) continue;
         std::string cand = dirs[i] + p.substr(first.size());
         if(exists(cand)) { path = cand; return true; }
      }
   return false;
}

/* PB-X: a menu's text file (NAME.MNU) next to NAME.PBM is the one to edit;
   bring the two in step, then use the first folder in the chain that has
   the menu (either file). */
static std::string
hostof(const std::string& dos)
{
   char host[1024];
   pbx_host_path(dos.c_str(), host, sizeof host);
#ifndef _WIN32
   pbx_resolve_case(host, sizeof host);
#endif
   return host;
}

std::string
pbx_menu_file(const char *firstDir, const char *name)
{
   std::vector<std::string> dirs;
   if(pbx_menu_dirs.empty() || stricmp(pbx_menu_dirs[0].c_str(), firstDir)) dirs.push_back(firstDir);
   else dirs = pbx_menu_dirs;
   for(const std::string& d : dirs)
   {
      std::string pbm = d + name + ".PBM", mnu = d + name + ".MNU";
      bool hp = exists(pbm), hm = exists(mnu);
      if(!hp && !hm) continue;
      std::string err;
      std::string hpbm = hostof(pbm), hmnu = hm ? hostof(mnu) : pbx_menu_text_path(hpbm.c_str());
      if(!pbx_menu_sync(hpbm.c_str(), hmnu.c_str(), err))
         LOG(1, "%s.MNU: %.70s", name, err.c_str());
      if(pbx_debug_on()) pbx_debug("menu %s: using %s%s", name, pbm.c_str(), hm ? " (.MNU text file there)" : "");
      return pbm;
   }
   if(pbx_debug_on()) pbx_debug("menu %s: not found in %d folder(s), first %s", name, int(dirs.size()), firstDir);
   return std::string(firstDir) + name + ".PBM";
}
