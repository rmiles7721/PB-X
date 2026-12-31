#define Use_MsgBase

#include <string.h>
#include <stdlib.h>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_areaorder.hpp"
#include "pbx_fit.hpp"

void
combined_select(char *data)
{
   MsgArea ma;
   bool mailcheck = FALSE;

   if(String(data) == "/M") mailcheck = TRUE;

   std::vector<int> shown;                               // PB-X: the caller's numbers: 1, 2, 3 ... down the list
   for(int i : pbx_msgareas_shown()) if(i <= 1000) shown.push_back(i);

   for(;;)
   {
      io << "\f\n\7";

      if(mailcheck)
      {
         io << S_SELECT_AREAS_TO_SCAN_TITLE << "\n\n";
      }
      else
      {
         io << S_SELECT_COMBINED_AREAS_TITLE << "\n\n";
      }

      linecounter(4);
      io.enablestop();


      int count = 0;   // PB-X: was declared in for()
      const int per = pbx_narrow() ? 1 : 2;


      for(int i : shown)
      {
         String checked = ' ';

         if(!ma.read(i))
            continue;

         if(mailcheck)
         {
            if(user.mailCheckBoards.connected(i))
               checked = S_COMBINED_MARK;
         }
         else
         {
            if(user.combinedBoards.connected(i))
               checked = S_COMBINED_MARK;
         }

         pbx_say((char *)S_COMBINED_ITEM, { std::to_string(pbx_shown_number(shown, i)), (char *)checked, ma.name });

         if(stopped) break;

         if(!((++count)%per))
         {
            io << '\n';
            MoreNumber n;
            if(linecounter()) break;
         }
      }

      if(count%per) io << '\n';

      io << '\n' << S_SELECT_AREAS_TO_TOGGLE;

      char s[41];

      io.read(s,40);

      if(!s[0]) break;

      char *ptr = strtok(s," ,");

      while(ptr)
      {
         int area = pbx_shown_pick(shown, atoi(ptr));
         if(area)
         {
            if(mailcheck)
            {
               user.mailCheckBoards.toggle(area);
               LOG(3,"Area #%d toggled for mailcheck",area);
            }
            else
            {
               user.combinedBoards.toggle(area);
               LOG(3,"Combined area #%d toggled",area);
            }
         }

         ptr = strtok(NULL," ,");
      }
   }
}

void
combined_clear(char *data)
{
   int i;
   bool mailcheck = FALSE;

   if(String(data) == "/M") mailcheck = TRUE;

   io << '\n' << S_ENABLE_OR_DISABLE_ALL_AREAS;

   switch(wait_language_hotkeys(K_ENABLE_OR_DISABLE_ALL_AREAS))
   {
      case 1:
         {
            for(i=1;i<=1000;i++)
            {
               if(mailcheck)
                  user.mailCheckBoards.disconnect(i);
               else
                  user.combinedBoards.disconnect(i);
            }

            io << S_ALL_AREAS_DISABLED << "\n\n" << S_PRESS_ENTER_TO_CONTINUE;
         }
         break;
      case 0:
         {
            for(i=1;i<=1000;i++)
            {
               if(mailcheck)
                  user.mailCheckBoards.connect(i);
               else
                  user.combinedBoards.connect(i);
            }

            io << S_ALL_AREAS_ENABLED << "\n\n" << S_PRESS_ENTER_TO_CONTINUE;
         }
         break;
   }
}

