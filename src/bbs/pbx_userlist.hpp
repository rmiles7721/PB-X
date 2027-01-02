/* pbx_userlist.hpp - PB-X: the user list's look, from the theme's USERLIST.INI (pbx_userlist.cpp) */
#pragma once
#include <string>
#include <vector>
#include <utility>
#include "pbx_msgc_ini.hpp"

typedef std::vector<std::pair<const char *, std::string>> PbxListFields;      /* field name, value */

/* also used for the lists of badges (pbx_badgelists.cpp): another file, section and key, with lines of its own
   ("section.key=text") for what the themes don't have */
struct PbxUserList
{
   PbxUserList(const char *iniFile = "USERLIST.INI", const char *section = "list", const char *rowKey = "row", const char *const *own = NULL)
      : file(iniFile), base(section), rowName(rowKey), builtin(own) {}
   bool load();                                     /* false: no theme has the file, or it has no Row */
   bool uses(const char *field) const;              /* is {field} in a Row? */
   std::string key(const char *k) const { return ini.get(sec.c_str(), k); }
   std::string key(const char *section, const char *k) const { return ini.get(section, k); }
   std::vector<std::string> lines(const char *name) const;
   void show(const std::string& line, const PbxListFields& f, bool table, bool newline);
   void head();
   bool row(const PbxListFields& f);                /* false: the caller stopped the list */
   void foot();                                     /* ... and the pause */
   int  count = 0;                                  /* users shown */
 private:
   PbxIni ini;
   std::string file, base, rowName, sec;
   const char *const *builtin;
   bool fitted = false;                             /* a narrow screen, and the file has nothing for it */
   std::vector<std::string> rows;
   bool screen(const char *k);
};
