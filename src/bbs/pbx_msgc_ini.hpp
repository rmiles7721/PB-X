/* pbx_msgc_ini.hpp - PB-X: Mystic's .INI screen settings (MSG_INDEX.INI, MSG_EDITOR.INI)
   read from the theme's TXTFILES (language fallback chain) */
#pragma once
#include <string>
#include <map>

struct PbxIni
{
   std::map<std::string, std::string> data;      /* "section.key" (lower case) */
   std::string file;                               /* the one that was read */
   bool load(const char *name);                    /* false: no theme has it */
   std::string get(const char *sec, const char *key, const char *def = "") const;
   bool flag(const char *sec, const char *key, bool def) const;
   int  num(const char *sec, const char *key, int def) const;
   bool coord(const char *key, int& x, int& y, int& attr) const;   /* [Coords] key = x,y,attr (A = -1) */
};
