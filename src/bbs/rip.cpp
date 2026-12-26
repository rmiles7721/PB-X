#include <string.h>
#include <tswin.hpp>
#include "proboard.hpp"

const int MAX_ICONS = 200;

static Window rip_window;

static void
open_sending_rip()
{
   tsw_cursoroff();
   rip_window.open(tsw_hsize/2-15 , tsw_vsize/2 - 1 , tsw_hsize/2+15 , tsw_vsize/2 + 1 , 0x1F , 0);
   tsw_centerline(tsw_vsize/2,"SENDING RIP SEQUENCE",0x9E);
}

static void
close_sending_rip()
{
   rip_window.close();
   tsw_cursoron();
}

String
meganum( word num )
{
   int n[2];
   char s[3] = "00";

   n[0] = num / 36;
   n[1] = num % 36;

   for(int i = 0 ; i < 2 ; i++)
   {
      if(n[i] < 10)
         s[i] = '0' + n[i];
      else
         s[i] = 'A' + n[i] - 10;
   }

   return String(s);
}

void
rip_text_window( int x0, int y0 , int x1 , int y1 , int font )
{
   if(rip_mode)
   {
      io.show_local = FALSE;

      String s;

      s  << "\r!|w" << meganum(x0)
                    << meganum(y0)
                    << meganum(x1)
                    << meganum(y1)
                    << '1'
                    << char(font + '0')
                    << '\n';

      io << s << char(0xFF);

      io.show_local = TRUE;
   }
}

void
rip_reset()
{
   if(rip_mode) rip_send("\r!|1K|*\n");
}

bool
show_rip( char *ripfile , bool reset )
{
   if(!rip_mode) return FALSE;

   FileName fn(cfg.RIPpath,ripfile);
   fn.changeExt("RIP");

   if(reset) rip_reset();

   open_sending_rip();

   io.show_local = FALSE;
   io << '\r';
   char k = io.sendfile(fn , NULL);
   io.show_local = TRUE;

   close_sending_rip();

   return (k != ANS_NOFILE);
}

void
rip_send( char *s )
{
   if(!rip_mode) return;

   open_sending_rip();
   io.show_local = FALSE;
   io << s << char(0xFF);
   io.show_local = TRUE;
   close_sending_rip();
}

bool
rip_icon_exists( char *fn )
{
   String cmd = "\r!|1F010000";
   cmd << fn << "\n";
   rip_send(cmd);

   String response;
   dword ticks = clockticks();

   while(clockdiff(ticks)<30)
   {
      char k = io.readkey();

      if(k)
      {
         if(k == '\r')
         {
            if(response == "0")
            {
               return FALSE;
            }
            if(response == "1")
            {
               return TRUE;
            }
         }

         if(k == '\n') continue;

         response << k;
      }
   }

   return FALSE;
}


void
rip_send_icons()
{
   if(rip_mode)
   {
      FileName fn(cfg.iconspath,"*.IC?");

      String *icons = new String[MAX_ICONS];

      DirScan dir(fn);

      int i;   // PB-X: was declared in for()
      for(i = 0 ; int(dir) && i<MAX_ICONS ; )
      {
         if(!rip_icon_exists(dir))
         {
            icons[i++] = (char *)dir;
         }

         dir++;
      }

      fn(cfg.iconspath,"*.HI?");

      dir.first(fn);

      for(; int(dir) && i<MAX_ICONS; )
      {
         if(!rip_icon_exists(dir))
         {
            icons[i++] = (char *)dir;
         }

         dir++;
      }

      if(i)
      {
         fn(mypath,"RIPICONS.$$$");

         File f(fn,fmode_text | fmode_create);

         for( i-- ; i>=0 ; i--)
         {
            f << cfg.iconspath << (char *)icons[i] << '\n';
         }
         f.close();

         rip_send("\r!|907020000<>\n");

         download(form("/F=@%s /K=Z /I /Q /N /T",(char *)fn));
      }
   }
}

void
rip_query( char *cmd )
{
   rip_send(form("\r!|10000%s\n" , cmd));
}

void
rip_textmode()
{
   if(user.screenLength == 38) user.screenLength = 23;

   if(rip_mode)
   {
      if(user.ripFont)
      {
         rip_screenlines = 22;
         rip_text_window(0,0,79,21,2);
      }
      else
      {
         rip_screenlines = 38;
         rip_text_window(0,0,79,37,0);
      }

      rip_send("\r!|Y00000100\n"
               "!|1B0000020074030F000F080F00000F07000000|1U018OHR9A0000<><>\n"
               "!|1B0000020PHC030F000F080700000F07000000|1U028PHR9A0000<><>\n"
               "!|#|#|#\n");

      rip_show_enter();
   }
}

void
rip_show_enter()
{
   rip_send("\r!|1B0000020QOY030F000B080300000E07000000|1UF58THN960000<>Enter<>^m\n!|#|#|#\n");
}

