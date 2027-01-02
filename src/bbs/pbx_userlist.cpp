/*
 * pbx_userlist.cpp - PB-X: the user list's look, from the theme's USERLIST.INI
 *
 * The file is in the theme's TXTFILES and is read every time the list is
 * shown.  [List] is for 80 columns and more, [List40] for fewer; without
 * [List40] the list is fitted (pbx_fit.cpp).  The fields are written as in
 * LASTCALL.INI: {name}, {name,30}.  docs/USERLIST.md has them all.
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <string.h>
#include <stdlib.h>
#include <algorithm>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_msgc.hpp"
#include "pbx_codes.hpp"
#include "pbx_browse.hpp"
#include "pbx_fit.hpp"
#include "pbx_userlist.hpp"

namespace {
const size_t MAX_FIELDS = 14;                        /* |&1 ... |&9 |&0 |&B ... |&E: what a prompt can have */

/* texts start at the left, numbers end at the right (as in LASTCALL.INI) */
bool is_text(const std::string& k) { return k == "name" || k == "city" || k == "state" || k == "country" || k == "id" || k == "date" || k == "first" || k == "badge" || k == "text" || k == "title"; }

/* a line of the file as a language prompt: {name,30} -> |$R30|&1.  used: the values, in that order */
std::string
as_prompt(const std::string& t, const PbxListFields& f, std::vector<std::string>& used, std::vector<std::string>& names, const char *logFile = NULL)
{
   std::string out;
   for(size_t i = 0; i < t.size(); i++)
   {
      size_t e = t[i] == '{' ? t.find('}', i) : std::string::npos;
      if(e == std::string::npos) { out += t[i]; continue; }
      std::string k = t.substr(i + 1, e - i - 1);
      int w = 0;
      size_t c = k.find(',');
      if(c != std::string::npos) { w = std::min(80, std::max(0, atoi(k.c_str() + c + 1))); k.resize(c); }
      for(char& ch : k) ch = char(tolower((unsigned char)ch));
      auto it = std::find_if(f.begin(), f.end(), [&](const std::pair<const char *, std::string>& p) { return k == p.first; });
      if(it == f.end() || used.size() == MAX_FIELDS)            /* stays in sight, so that the sysop sees it */
      {
         if(logFile) LOG(1, "%s: %s: %s", logFile, it == f.end() ? "no such field" : "too many fields in one line", t.substr(i, e - i + 1).c_str());
         out += t[i];
         continue;
      }
      used.push_back(it->second);
      names.push_back(k);
      if(w) out += (char *)form("|$%c%02d", is_text(k) ? 'R' : 'L', w);
      const size_t n = used.size();
      out += "|&";
      out += n < 10 ? char('0' + n) : n == 10 ? '0' : char('A' + n - 10);
      i = e;
   }
   return out;
}
}

/* Name, Name2, Name3 ... Name9 (or Name1 ...), up to the last one that is there; one between them left out is an empty line */
std::vector<std::string>
PbxUserList::lines(const char *name) const
{
   std::vector<std::string> v;
   for(int i = 1; i <= 9; i++)
   {
      std::string k = sec + "." + name, numbered = k + std::to_string(i);
      auto it = ini.data.find(numbered);
      if(it == ini.data.end() && i == 1) it = ini.data.find(k);
      if(it == ini.data.end()) continue;
      v.resize(size_t(i));
      v.back() = it->second;
   }
   return v;
}

bool
PbxUserList::load()
{
   bool skip = false;
   count = 0;
   if(!ini.load(file.c_str()) && !builtin) return false;
   for(const char *const *l = builtin; l && *l; l++)             /* a section the theme doesn't have: the whole built-in one */
   {
      const std::string s = *l;
      const size_t dot = s.find('.'), eq = s.find('=');
      const std::string section = s.substr(0, dot + 1);
      if(l == builtin || std::string(l[-1]).compare(0, dot + 1, section) != 0)
      {
         auto it = ini.data.lower_bound(section);
         skip = it != ini.data.end() && it->first.compare(0, section.size(), section) == 0;
      }
      if(!skip) ini.data[s.substr(0, eq)] = s.substr(eq + 1);
   }
   if(pbx_mc_cols() < 80)
   {
      sec = base + "40";
      rows = lines(rowName.c_str());
      if(!rows.empty()) return true;
      fitted = pbx_narrow();
   }
   else if(pbx_mc_cols() >= 132)
   {
      sec = base + "132";
      rows = lines(rowName.c_str());
      if(!rows.empty()) return true;
   }
   sec = base;
   rows = lines(rowName.c_str());
   if(rows.empty()) LOG(1, "%s has no %c%s in [%c%s]%s", file.c_str(), toupper(rowName[0]), rowName.c_str() + 1, toupper(base[0]), base.c_str() + 1, builtin ? "" : ": the language prompts are used");
   return !rows.empty();
}

bool
PbxUserList::uses(const char *field) const
{
   for(std::string r : rows)
   {
      for(char& c : r) c = char(tolower((unsigned char)c));
      if(r.find(std::string("{") + field + "}") != std::string::npos || r.find(std::string("{") + field + ",") != std::string::npos) return true;
   }
   return false;
}

/* a screen of the theme; false: none is wanted, or it isn't there */
bool
PbxUserList::screen(const char *k)
{
   std::string n = key(k);
   if(n.empty()) return false;
   if(showansasc((char *)n.c_str(), NULL) != ANS_NOFILE) return true;
   LOG(1, "%s: %s: no screen %s", file.c_str(), k, n.c_str());
   return false;
}

/* table: on a narrow screen the line loses the same columns as the first Row */
void
PbxUserList::show(const std::string& line, const PbxListFields& f, bool table, bool newline)
{
   std::vector<std::string> used, names;
   std::string p = as_prompt(line, f, used, names, count <= 1 ? file.c_str() : NULL);          /* logged once a list, not for every user */
   if(newline) p += "|CR";
   pbx_mc_info({});
   for(size_t i = 0; i < used.size(); i++) pbx_prompt_info[i + 1 == 10 ? 0 : i + 1] = used[i];
   io.fullcolor(7);
   PbxFitFields prompt;
   if(!fitted || !table) { pbx_show_fields(p); return; }

   std::vector<std::string> rowUsed, rowNames;
   static const PbxListFields all = { { "name", "" }, { "city", "" }, { "state", "" }, { "country", "" }, { "id", "" }, { "date", "" }, { "first", "" }, { "time", "" }, { "dd", "" },
      { "mm", "" }, { "yy", "" }, { "mon", "" }, { "calls", "" }, { "level", "" }, { "posts", "" }, { "uploads", "" }, { "downloads", "" }, { "count", "" }, { "badges", "" } };
   std::string r = as_prompt(rows[0], all, rowUsed, rowNames);
   int keep[2] = { 0, 0 };
   for(size_t i = 0; i < rowNames.size(); i++) if(rowNames[i] == "name") keep[0] = int(i) + 1; else if(rowNames[i] == "city") keep[1] = int(i) + 1;
   const PbxFitTable fit(r.c_str(), { keep[0], keep[1] });
   PbxFitTable::Row one(fit);
   pbx_show_fields(p);
}

void
PbxUserList::head()
{
   if(screen("header")) return;                      /* sendfile() has counted its lines */
   std::vector<std::string> h = lines("head");
   for(const std::string& l : h) show(l, {}, true, true);
   linecounter(int(h.size()));
}

bool
PbxUserList::row(const PbxListFields& f)
{
   count++;
   PbxListFields all = f;
   all.push_back({ "count", std::to_string(count) });
   for(size_t i = 0; i < rows.size(); i++)
   {
      show(rows[i], all, i == 0, true);
      if(stopped || linecounter()) return false;
   }
   return true;
}

void
PbxUserList::foot()
{
   const PbxListFields f = { { "count", std::to_string(count) } };
   if(!screen("footer"))                            /* the pause goes on in the last line */
   {
      std::vector<std::string> v = lines("foot");
      for(size_t i = 0; i < v.size(); i++) show(v[i], f, false, i + 1 < v.size());
   }
   if(screen("pausescreen")) { io.wait('\r'); return; }
   std::string p = key("pause");
   if(p.empty()) { io << S_PRESS_ENTER_TO_CONTINUE; return; }
   show(p, f, false, false);
   io.wait('\r');
}
