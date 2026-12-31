/* pbx_userlist.hpp - PB-X: the user list's look, from the theme's USERLIST.INI (pbx_userlist.cpp) */
#pragma once
#include <string>
#include <vector>
#include <utility>
#include "pbx_msgc_ini.hpp"

typedef std::vector<std::pair<const char *, std::string>> PbxListFields;      /* field name, value */

struct PbxUserList
{
   bool load();                                     /* false: no theme has the file, or it has no Row */
   void head();
   bool row(const PbxListFields& f);                /* false: the caller stopped the list */
   void foot();                                     /* ... and the pause */
   int  count = 0;                                  /* users shown */
 private:
   PbxIni ini;
   const char *sec = "list";
   bool fitted = false;                             /* a narrow screen, and the file has nothing for it */
   std::vector<std::string> rows;
   std::string key(const char *k) const { return ini.get(sec, k); }
   bool screen(const char *k);
   std::vector<std::string> lines(const char *name) const;
   void show(const std::string& line, const PbxListFields& f, bool table, bool newline);
};
