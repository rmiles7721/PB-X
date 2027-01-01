/*
 * pbx_lang.hpp - PB-X: language (theme) fallback
 *
 * A language names the one it falls back to (pbxcfg "Falls back to",
 * pbx_lang_parent()).  A menu or screen that isn't in the caller's
 * language comes from its parent, that one's parent ..., and finally the
 * system's own MENUS / TXTFILES (CONFIG.PRO) - Mystic's theme fallback.
 */
#pragma once
#include <string>
#include <vector>

extern std::vector<std::string> pbx_menu_dirs;    // search order, each ends in '\'
extern std::vector<std::string> pbx_text_dirs;

/* rebuild both lists for the current language; baseMenu/baseText are the
   paths from CONFIG.PRO */
void pbx_build_lang_chain(const char *baseMenu, const char *baseText);

/* a file in one of the menu / text directories: if 'path' starts with the
   first directory of the list and doesn't exist, the first later
   directory that has the same file name.  Returns false if none has it
   (path unchanged). */
/* before: another name in the same folder as path, which goes first in each
   folder (NAME.C40S.ANS before NAME.C40.ANS) */
bool pbx_lang_fallback(std::string& path, const std::vector<std::string>& dirs, const std::string& before = "");

/* the menu NAME from the language chain; NAME.MNU (text) and NAME.PBM are
   brought in step first (the newer one wins).  firstDir = cfg.mnupath. */
std::string pbx_menu_file(const char *firstDir, const char *name);
