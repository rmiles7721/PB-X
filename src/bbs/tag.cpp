#define Use_TagList
#define Use_LinkedList

#include <stdlib.h>
#include <string.h>
#include <string>
#include <algorithm>
#include "proboard.hpp"
#include "pbx_fit.hpp"
#include "pbx_prompt.hpp"
#include "pbx_msgc.hpp"

/* PB-X: the row of a tagged file with room for long names.  The themes' text gives the name 12 columns (|$R12|&2): it gets
   what the longest one needs, as far as the line has it, and the area gets the rest.  What is still too long loses its middle */
static void
tagged_row(int number, const std::string& file, const std::string& area, int longest)
{
   std::string row = S_TAGGED_ROW;
   const int line = (pbx_narrow() ? pbx_mc_cols() : 80) - 1 - pbx_fit_visible(row.c_str()) + 1 - 2;      // + 1: its line end, - 2: the number
   const int name = std::max(12, std::min(longest, line - 6));
   std::string f = file;
   const size_t at = row.find("|&2");
   if(at != std::string::npos && at >= 5 && row[at - 5] == '|' && row[at - 4] == '$')
   {
      char w[3];
      snprintf(w, sizeof w, "%02d", std::min(name, 99));
      row.replace(at - 2, 2, w);
   }
   if(int(f.size()) > name) f = f.substr(0, size_t(name - 8)) + ".." + f.substr(f.size() - 6);
   PbxFitTable fit;                                  // one line on a narrow screen
   PbxFitTable::Row one(fit);
   pbx_say(row.c_str(), { std::to_string(number), f, area.substr(0, size_t(std::max(4, line - name))) });
}

void
edit_taglist(char *)
{
   int i;

   if(taglist.count() == 0)
   {
      io << S_NO_FILES_TAGGED << S_PRESS_ENTER_TO_CONTINUE;

      return;
   }

   for(;;)
   {
      io << "\n\f" << S_EDIT_TAGGED_TITLE << "\n\n";

      int longest = 0;
      for(taglist.rewind() ; !taglist.eol() ; taglist++) longest = std::max(longest, int(strlen(taglist.get().name)));

      for(i = 1 , taglist.rewind() ; !taglist.eol() ; taglist++,i++)
      {
         FileArea fa;

         fa.read(taglist.get().area);

         tagged_row(i, taglist.get().name, fa.name, longest);
      }

      io << '\n' << S_EDIT_TAGGED_PROMPT;

      char rep = wait_language_hotkeys(K_EDIT_TAGGED_PROMPT);

      if(rep == 2) break;

      if(rep == 0)
      {
         while(taglist.count())
         {
            taglist.rewind();
            taglist.remove();
         }

         io <<        K_EDIT_TAGGED_PROMPT[0] << "\n\n" << S_ALL_FILE_TAGS_CLEARED
            << ' ' << S_PRESS_ENTER_TO_CONTINUE;
      }

      if(rep == 1)
      {
         char s[4];

         io << K_EDIT_TAGGED_PROMPT[1] << "\n\n" << S_ENTER_FILE_TO_UNTAG;

         io.read(s,3,READMODE_DIGITS);

         int n = atoi(s);

         if(n > 0 && n <= taglist.count())
         {
            for(taglist.rewind() , i=1 ; i<n ; i++) taglist++;

            taglist.remove();
         }
      }
   }
}

void
remove_tag(char *name , int area)
{
   for(taglist.rewind() ; !taglist.eol() ; taglist++)
   {
      if(!stricmp(taglist.get().name,name) && taglist.get().area == area)
      {
         taglist.remove();
         break;
      }
   }
}

bool
is_tagged(char *name , int area)
{
   for(taglist.rewind() ; !taglist.eol() ; taglist++)
   {
      if(!stricmp(taglist.get().name,name) && taglist.get().area == area)
         return TRUE;
   }

   return FALSE;
}
