/*
 * pbx_scr.cpp - PB-X: the texts of the local (console) screen, and the month
 * and day names, from the language file.  PROBOARD.LOG and UPLOAD.LOG keep the
 * English months (log readers know those).
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <tswin.hpp>
#include <string.h>
#include <string>
#include <vector>
#include "proboard.hpp"
#include "pbx_newprompts.hpp"
#include "pbx_prompt.hpp"
#include "pbx_scr.hpp"

static std::string
noColour(std::string s)                          /* ^Z + colour, from a prompt's own colour */
{
   for(size_t p; (p = s.find('\x1a')) != std::string::npos; ) s.erase(p, 2);
   return s;
}

/* prompt n without colours; before a language is loaded: its built-in text */
std::string
pbx_scr(int n, std::initializer_list<std::string> v)
{
   const PbxNewPrompt *d = pbx_new_prompt(n);
   std::string s = pbx_fill(pb_lang && n < pb_num_lang ? pb_lang[n].s : d ? d->text : "", v);
   return noColour(s).substr(0, 78);
}

/* names n (separated by commas) into an array; a list with too few is not used */
static void
names(int prompt, const char **to, int n)
{
   static std::vector<char *> keep[5];
   std::string s = noColour(pbx_fill(pb_lang[prompt].s, {}));
   std::vector<std::string> v;
   for(size_t p = 0;;)
   {
      size_t e = s.find(',', p);
      std::string x = s.substr(p, e == std::string::npos ? e : e - p);
      while(!x.empty() && x[0] == ' ') x.erase(0, 1);
      while(!x.empty() && x.back() == ' ') x.pop_back();
      v.push_back(x.substr(0, 15));
      if(e == std::string::npos) break;
      p = e + 1;
   }
   if(int(v.size()) != n) return;
   std::vector<char *>& k = keep[(prompt - PBX_DATE_FIRST) % 5];
   std::vector<char *> old;
   old.swap(k);
   for(int i = 0; i < n; i++) { k.push_back(strdup(v[i].c_str())); to[i] = k[i]; }
   for(char *c : old) free(c);
}

void
pbx_date_names()
{
   if(!pb_lang || pb_num_lang < PBX_DATE_FIRST + 5) return;
   names(PBX_DATE_FIRST, QDate::months, 12);
   names(PBX_DATE_FIRST + 1, QDate::l_months, 12);
   names(PBX_DATE_FIRST + 2, QDate::weekdays, 7);
   names(PBX_DATE_FIRST + 3, QDate::s_weekdays, 7);
   names(PBX_DATE_FIRST + 4, QDate::l_weekdays, 7);
   for(int i = 0; i < 12; i++) months_short[i + 1] = (char *)QDate::months[i];
}
