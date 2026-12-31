/*
 * pbx_textfiles.hpp - PB-X: languages (.PBL) and menus (.PBM) as text files
 *
 * The text file is the one to edit.  PB-X keeps the binary file (which
 * ProBoard 2.x, PROCFG and old PEX files know) in step with it: whichever
 * of the two was changed last is written into the other one.
 *
 *   Language NAME.PBL  <->  LANG\NAME\NAME.TXT      one line per prompt
 *   Menu     MAIN.PBM  <->  MAIN.MNU (same folder)  one line per item
 *
 * Text rules: fields in "quotes"; a control character, a quote, or a
 * backslash in front of x## is written \x## (two hex digits).  Everything
 * else (ProBoard's own \0C colour codes, CP437 characters) is as is.
 * Lines starting with ';' are comments.
 */
#pragma once
#include <string>
#include <vector>

/* binary -> text / text -> binary.  Host paths.  err gets the reason. */
bool pbx_lang_to_text(const char *pbl, const char *txt, std::string& err);
bool pbx_text_to_lang(const char *txt, const char *pbl, std::string& err);
bool pbx_menu_to_text(const char *pbm, const char *txt, std::string& err);
bool pbx_text_to_menu(const char *txt, const char *pbm, std::string& err);

/* Bring the pair in step: the newer one wins (a missing text file is made
   from the binary one) and gives its time to the other, so equal times mean
   nothing to do.  Returns false and sets err if the text file has
   a mistake (the binary file is then left as it was). */
bool pbx_lang_sync(const char *pbl, const char *txt, std::string& err);
bool pbx_menu_sync(const char *pbm, const char *txt, std::string& err);

/* The binary file was just saved by an editor: write its text file now,
   whatever the times of the two say. */
bool pbx_lang_saved(const char *pbl, const char *txt, std::string& err);
bool pbx_menu_saved(const char *pbm, const char *txt, std::string& err);

/* LANG\NAME\NAME.TXT for <sys>NAME.PBL (host paths; makes the folder) */
std::string pbx_lang_text_path(const char *sysHostDir, const char *langName);
/* MAIN.PBM -> MAIN.MNU */
std::string pbx_menu_text_path(const char *pbm);

/* every menu in one folder (host path); returns how many */
int pbx_text_sync_menus(const char *hostDir, std::vector<std::string>& errs);

/* every language in the system folder (and the menu folders they name):
   bring each pair in step (pbxtext sync).  Problems go in errs. */
void pbx_text_sync_all(const char *sysHostDir, int& langs, int& menus, std::vector<std::string>& errs);
