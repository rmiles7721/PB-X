/*
 * pbx_themes.hpp - PB-X: one themes folder (sysop 2026-12-23)
 *
 * Every theme (ProBoard "language") lives in its own folder under one
 * themes folder, Mystic style:
 *     <Themes>\<NAME>\<NAME>.PBL  (and <NAME>.TXT, its text copy)
 *     <Themes>\<NAME>\MENUS\      <Themes>\<NAME>\TXTFILES\
 * PBX.INI [Themes] Folder = the themes folder (default LANG under the
 * system folder; a relative name is under the system folder).  It is the
 * only place a path is set: a theme's menu / text / questionnaire path may
 * be empty (MENUS, TXTFILES, QUEST in its folder) or a folder name inside its
 * folder (e.g. TEXT); a full path (C:\...) still works as before.
 * A NAME.PBL in the system folder is still found when its theme folder has none.
 */
#pragma once
#include <string>
#include <vector>

/* the themes folder (DOS path, ends in '\') for system folder sysDos */
std::string pbx_themes_dir(const char *sysDos);
/* the theme's own folder: <Themes>\<NAME>\ */
std::string pbx_theme_dir(const char *sysDos, const char *name);
/* where NAME.PBL is: in its theme folder if it is there, else the system folder */
std::string pbx_lang_pbl(const char *sysDos, const char *name);
/* every theme name: *.PBL in the system folder and <Themes>\*\*.PBL */
std::vector<std::string> pbx_lang_names(const char *sysDos);
/* a theme path as stored in its .PBL -> the folder to use (DOS, ends in '\'):
   full path as is; empty -> <theme folder>\<defSub>\ (if that exists, else "");
   a name -> <theme folder>\<name>\ */
std::string pbx_theme_path(const char *sysDos, const char *name, const char *stored, const char *defSub);
