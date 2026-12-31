/*
 * pbx_prompt.cpp - PB-X: language prompts with fields
 *
 *   pbx_say(prompt, { ... })    shows it; |&1 ... |&9 |&0 = the values, cut to
 *                               their |$R## |$L## |$C## width
 *   pbx_fill(prompt, { ... })   the same as plain text, for text that goes in a
 *                               message or a file: |&n, |$R## |$L## and |CR
 *                               are done, colour codes are left out
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <string>
#include <initializer_list>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_msgc.hpp"
#include "pbx_browse.hpp"
#include "pbx_fit.hpp"

void
pbx_say(const char *prompt, std::initializer_list<std::string> v)
{
   pbx_mc_info(v);
   PbxFitFields fit;
   pbx_show_fields(prompt);
}

std::string
pbx_fill(const char *prompt, std::initializer_list<std::string> v)
{
   std::string out;
   int pad = 0;                                   /* > 0 right, < 0 left */
   for(const char *s = prompt; *s; s++)
   {
      if(*s != '|') { out += *s; continue; }
      if(s[1] == '&' && isdigit((unsigned char)s[2]))
      {
         size_t n = s[2] == '0' ? 10 : size_t(s[2] - '0');
         std::string val = n <= v.size() ? *(v.begin() + (n - 1)) : "";
         size_t w = size_t(pad < 0 ? -pad : pad);
         if(w)
         {
            if(val.size() > w) val.resize(w);
            if(val.size() < w) val.insert(pad < 0 ? 0 : val.size(), w - val.size(), ' ');
         }
         out += val;
         pad = 0;
         s += 2;
      }
      else if(s[1] == '$' && (s[2] == 'R' || s[2] == 'L') && isdigit((unsigned char)s[3]) && isdigit((unsigned char)s[4]))
      {
         pad = (s[3] - '0') * 10 + s[4] - '0';
         if(s[2] == 'L') pad = -pad;
         s += 4;
      }
      else if(s[1] == '$' && s[2] == 'D' && isdigit((unsigned char)s[3]) && isdigit((unsigned char)s[4]) && s[5])
      {
         out.append(size_t((s[3] - '0') * 10 + s[4] - '0'), s[5]);
         s += 5;
      }
      else if(s[1] == 'C' && s[2] == 'R') { out += "\r\n"; s += 2; }
      else if(isdigit((unsigned char)s[1]) && isdigit((unsigned char)s[2])) s += 2;
      else out += *s;
   }
   return out;
}
