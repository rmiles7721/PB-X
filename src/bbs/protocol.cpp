#include <ctype.h>
#include <string.h>
#include "proboard.hpp"
#include "pbx_fit.hpp"

bool
select_protocol(protocol& p , char protocol_key , bool seldef)
{
   String hotkeys;
   String s;

   if(protocol_key == '\0')
   {
      s << S_PROTOCOL_MENU_TITLE << "\n\n";

      int i;   // PB-X: was declared in for()
      for(i=1 ; p.read(i) ; i++)
      {
         if(p.flags&PROT_ENABLED && !(io.baud>0 && (p.flags&PROT_LOCAL)))
         {
            { std::string r = (char *)S_PROTOCOL_ROW; size_t at;      // the menu is sent in one go: fields put in now
              if((at = r.find("|&2")) != std::string::npos) r.replace(at, 3, p.name);
              if((at = r.find("|&1")) != std::string::npos) r.replace(at, 3, 1, p.key);
              s << (char *)r.c_str(); }

            hotkeys << p.key;
         }
         else
         {
            hotkeys << '-';
         }
      }

      s << S_PROTOCOL_BACK << (seldef ? S_NO_DEFAULT_PROTOCOL : S_PROTOCOL_MENU_GOBACK)
        << "\n\n"
        << S_PROTOCOL_MENU_PROMPT;

      hotkeys << '-';

      char k;
      { PbxFitFields fit; k=io.send(s,hotkeys); }      // PB-X: put together here, but a prompt all the same

      io.show_remote = TRUE;

      if(k==1) return FALSE;

      if(!k) k=io.wait(hotkeys);

      if(k=='-')
         return FALSE;

      for(i=0;i<hotkeys.len();i++)
         if(k==hotkeys[i])
         {
            p.read(i+1);
            break;
         }

      { PbxFitFields fit; io << "\6" << p.name; }
      io << '\n';

      rip_reset();

      return TRUE;
   }
   else
   {
      for(int i=1 ; p.read(i) ; i++)
         if(toupper(p.key) == toupper(protocol_key))
            return TRUE;

      return FALSE;
   }
}

void
change_default_protocol(char *)
{
   protocol p;

   if(user.defaultProtocol == '\0' || !select_protocol(p,user.defaultProtocol))
      strcpy(p.name,S_NO_DEFAULT_PROTOCOL);

   io << "\n\f\n" << S_CHANGE_PROTOCOL_TITLE(p.name) << "\n\n";

   if(select_protocol(p,0,TRUE))
      user.defaultProtocol = p.key;
   else
      user.defaultProtocol = 0;
}

bool
protocol::read(int n)
{
   File f;

   if(!f.open(FileName(syspath,"PROTOCOL.PRO"))) return -1;

   f.seek(long(n-1)*sizeof(protocol));

   if(f.read(this,sizeof(protocol))!=sizeof(protocol)) return FALSE;

   return TRUE;
}
