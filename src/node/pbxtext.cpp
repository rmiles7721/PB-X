/*
 * pbxtext - PB-X: languages and menus <-> text files
 *
 *   pbxtext lang2txt NAME.PBL NAME.TXT     pbxtext txt2lang NAME.TXT NAME.PBL
 *   pbxtext menu2txt MAIN.PBM MAIN.MNU     pbxtext txt2menu MAIN.MNU MAIN.PBM
 *   pbxtext sync <pb dir>     every language (LANG\NAME\NAME.TXT) and every
 *                             menu folder they name: the newer file wins
 */
#include "pbx_dbglog.hpp"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <dirent.h>
#include "pbx_textfiles.hpp"
#include "pb_lib.hpp"
#include "pbx_platform.h"

int main(int argc, char **argv)
{
   pbx_log_args(argc, argv);                          /* PB-X: --log=<level> */
   if(argc < 3) { fprintf(stderr, "usage: see the top of pbxtext.cpp (lang2txt txt2lang menu2txt txt2menu sync)\n"); return 1; }
   std::string cmd = argv[1], err;
   bool ok = true;
   if(cmd == "lang2txt" && argc == 4) ok = pbx_lang_to_text(argv[2], argv[3], err);
   else if(cmd == "txt2lang" && argc == 4) ok = pbx_text_to_lang(argv[2], argv[3], err);
   else if(cmd == "menu2txt" && argc == 4) ok = pbx_menu_to_text(argv[2], argv[3], err);
   else if(cmd == "txt2menu" && argc == 4) ok = pbx_text_to_menu(argv[2], argv[3], err);
   else if(cmd == "sync")
   {
      std::string dir = argv[2];
      if(dir.back() != '/' && dir.back() != '\\') dir += '/';
      pbx_set_data_dir(dir.c_str());
      pbx_dbg_init(dir.c_str(), "PBXTEXT");
      pbx_logf(PBXL_NORMAL, "pbxtext start: sync %s", dir.c_str());
      int langs = 0, menus = 0;
      std::vector<std::string> errs;
      pbx_text_sync_all(dir.c_str(), langs, menus, errs);
      for(auto& e : errs) fprintf(stderr, "%s\n", e.c_str());
      printf("%d languages, %d menus checked%s\n", langs, menus, errs.empty() ? "" : " (with errors above)");
      return errs.empty() ? 0 : 2;
   }
   else { fprintf(stderr, "pbxtext: unknown command\n"); return 1; }
   if(!ok) { fprintf(stderr, "pbxtext: %s\n", err.c_str()); return 2; }
   return 0;
}
