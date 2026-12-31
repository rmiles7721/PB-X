#include "pbx_platform.h"
#include "pbx_dbglog.hpp"
#include "pbx_settings.hpp"
#ifdef _WIN32
#include <windows.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// PB-X: <alloc.h> (farcoreleft) is not needed
#include <ctype.h>
#include <string>
#ifdef _WIN32
#include <direct.h>
#define getcwd _getcwd
#else
#include <unistd.h>
#endif
#include <tswin.hpp>
#include "procfg.hpp"
#include "area.hpp"
#include <string>
#include <vector>
#include "pbx_textfiles.hpp"
#include "pbx_themes.hpp"
bool pbx_cfg_remote = false;                       // PB-X: shown in a caller's terminal
extern void (*tsw_key_log)(const char *where, unsigned key, unsigned shift);   // tswin.cpp

// de VERSION define staat nu in PROCFG.HPP

protocol *p;
Config far cfg;
limits *limit;
aka *akas;
event *events;

int num_proto=0;
int num_limits=0;
int num_aka=0;
int num_events=0;

char *yesnoask[] =
{
   "No ","Yes","Ask",
   NULL
};

char *loglevels[]=
{
   "Friend" , "Normal" , "Suspicious" , "Dangerous",
   NULL
};

char *months_short[]=
{
   "   ",
   "Jan","Feb","Mar","Apr","May","Jun",
   "Jul","Aug","Sep","Oct","Nov","Dec"
};

char *days_short[]=
{
   "Mon","Tue","Wed","Thu","Fri","Sat","Sun"
};

char syspath[80];

int
ask_save()
{
   Window w( 16,
             9,
             65,
             16,
             0x70,
             SHADOW | CENTERED_X,
             CHISEL_BORDER,
             0x7F,
             NULL,
             0x78 );
   w.open();

   w.centerLine( 2,
                 "Changes Have Been Made",
                 0xF4 );

   menu_item savemenu[]=
   {
      { 'S', 18,18, "                Save Changes"   },
      { 'C', 17,17, "               Cancel Changes"  },
      {  0 , 0,0, NULL                               }
   };

   PopMenu menu( savemenu,
                 0x70,
                 0xF );

   menu.open( 19,
              13,
              63,
              14,
              0x7,
              NOBORDER | CENTERED_X );

   int choice = menu.process();


   // PB-X: was "return 2-choice", which gave 1 for "Save Changes" and 0
   //       for "Cancel Changes" - but main() writes the files when it
   //       gets 0.  Now Save = 0 (write), Cancel = 1 (leave the files).
   if(choice<1)
      return -1;
   else
      return choice-1;
}

int
ask_confirm(char *title)
{
   Window w( 16,
             9,
             65,
             15,
             0x70,
             SHADOW | CENTERED_X | CENTERED_Y,
             CHISEL_BORDER,
             0x7F,
             NULL,
             0x78 );

   w.open();

   w.centerLine( 2, title, 0x71 );

   w.centerLine( 4, "Y/N", 0x74 );

   if(KB.ask())
      return 1;
   else
      return 0;
}


struct FlagDesc
{
   char desc[32][40];
};

void
show_flags()
{
   FlagDesc *flagdesc = new FlagDesc;

   CLEAR_OBJECT(*flagdesc);

   File f(FileName(syspath,"FLAGDESC.PB"),fmode_read|fmode_copen);
   f.read(flagdesc,sizeof(*flagdesc));
   f.close();

   FormWindow w( 1,
                 3,
                 80,
                 22,
                 0x70,
                 EXPLODE,
                 CHISEL_BORDER,
                 0x7F,
                 NULL,
                 0x78 );
   w.open();

   w.attrib(0x71);
   w << " A -                                   Q -\n"
        " B -                                   R -\n"
        " C -                                   S -\n"
        " D -                                   T -\n"
        " E -                                   U -\n"
        " F -                                   V -\n"
        " G -                                   W -\n"
        " H -                                   X -\n"
        " I -                                   Y -\n"
        " J -                                   Z -\n"
        " K -                                   1 -\n"
        " L -                                   2 -\n"
        " M -                                   3 -\n"
        " N -                                   4 -\n"
        " O -                                   5 -\n"
        " P -                                   6 -";

   Field frm[] =
   {
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,1  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,2  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,3  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,4  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,5  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,6  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,7  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,8  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,9  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,10 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,11 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,12 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,13 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,14 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,15 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 , 6,16 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,1  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,2  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,3  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,4  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,5  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,6  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,7  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,8  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,9  },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,10 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,11 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,12 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,13 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,14 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,15 },
      { FRM_STRING  , 0 , 0,0 , 0 , 31 , 32 ,44,16 }
   };

   w.attrib(0x7E);

   for(int i = 0 ; i < 32 ; i++)
   {
      w.setPos( i / 16 * 38 + 6 , i % 16 + 1 );
      w << flagdesc->desc[i];

      frm[i].value = flagdesc->desc[i];
   }

   w.direct(4,18,0x74," [Alt-E] Edit ");

   for(;;)
   {
      KEY k = KB.get();

      if(k == KEY_ESC)
         break;

      if(k == KEY_ALTE)
      {
         w.define(frm,32,0x1E,0x4E);
         tsw_cursoron();
         w.process();
         tsw_cursoroff();

         f.open(FileName(syspath,"FLAGDESC.PB"),fmode_create);
         f.write(flagdesc,sizeof(*flagdesc));
         f.close();
      }
   }

   delete flagdesc;
}

KEY
flag_select(int mode,Window& w,int x,int y,char attr,void *data)
{
   AccessFlags *af=(AccessFlags *)data;
   char str[33];

   tsw_cursoroff();

   if(mode)
   {
      Window ww( x + w.minX + 3,
                 y + w.minY - 4,
                 x + w.minX + 42,
                 y + w.minY + 2,
                 0x70,
                 SHADOW,
                 CHISEL_BORDER,
                 0x7F,
                 NULL,
                 0x78 );

      ww.open();

      ww.centerLine( 1, "Press A..Z , 1..6 to toggle", 0x71 );
      ww.direct(9,5,0x70," [F1] - Flag Help ");

      for(;;)
      {
         af->flagstostr(str);

         ww.direct( 2,  3, 0x4E, " " );
         ww.direct( 3,  3, 0x4E, str );
         ww.direct( 35, 3, 0x4E, " " );

         KEY k=KB.get();

         if(k == KEY_F1)
            show_flags();

         if(k==27 || k==13)
            return 0;

         if(isalpha(k))
         {
            k=toupper(k)-'A'+1;
            if(af->getflag(k))
               af->clearflag(k);
            else
               af->setflag(k);
         }
         else
         {
            if(k>='1' && k<='6')
            {
               k -= '1'-27;
               if(af->getflag(k))
                  af->clearflag(k);
               else
                  af->setflag(k);
            }
         }
      }
   }

   af->flagstostr(str);
   w.direct(x,y,attr,form("%s ",str));
   tsw_cursoron();

   return 0;
}

void
aka_select_func(int i,int x,int y)
{
   tsw_maputs( x + 1,
               y,
               0x5F,
               form( "%d:%d/%d.%d",
                     akas[ i ].zone,
                     akas[ i ].net,
                     akas[ i ].node,
                     akas[ i ].point ) );
}

KEY
aka_select(int mode,Window& w,int x,int y,char attr,void *data)
{
   // PB-X: the field is the message area's 2-byte AKA number (16-bit int
   //       in 2.22); reading/writing an int also hit "Kill rcvd after"
   int a=*((uint16_t *)data);

   tsw_cursoroff();

   tsw_showfooter("Select an AKA address", BAR_COLOR);

   if(!mode)
   {
      char s[30];
      if(a < num_aka)
         sprintf(s,"%d:%d/%d.%d",akas[a].zone,akas[a].net,akas[a].node,akas[a].point);
      else
         strcpy(s,"(none: not sent)");

      w.direct(x,y,attr,form("%-20.20s",s));
   }
   else
   {
      SelectWindow sw(num_aka,0x70,aka_select_func);

      sw.open( w.minX + x - 2,
               w.minY + y - 8,
               w.minX + x + 22,
               w.minY + y + 2,
               0x70,
               SHADOW | BRACKETS,
               CHISEL_BORDER,
               0x7F,
               NULL,
               0x78 );

      sw.title( "Select AKA", 0x70 );

      int i=sw.process();

      if(i<0)
         return 0;

      *((uint16_t *)data)=uint16_t(i);
   }

   tsw_cursoron();

   return 0;
}

KEY
edit_timeframe(int mode,Window& w,int x,int y,char attr,void *data)
{
   TimeFrame *tf = (TimeFrame *) data;

   if(!mode)
   {
      TimeFrame ref;
      bool empty,full;

      empty = !memcmp(&ref,tf,sizeof(ref));
      ref.setAll();
      full  = !memcmp(&ref,tf,sizeof(ref));

      if(full )
         w.direct(x,y,attr,   "Fully enabled        ");
      else
         if(empty)
            w.direct(x,y,attr,"Fully disabled       ");
         else
            w.direct(x,y,attr,"Press Enter to edit  ");

      return 0;
   }

   tsw_clearrect(1,tsw_vsize,tsw_hsize,tsw_vsize,BAR_COLOR);
   tsw_centerline(tsw_vsize,"Use [Space] to toggle segment on/off.  Alt-E/D: Enable/Disable All", BAR_COLOR);

   tsw_cursoroff();

   int ystart = y + w.minY - 4;

   if(ystart < 3) ystart = 3;
   if(ystart > 16) ystart = 16;

   int y_base  =  ystart - 4;


   while ( y_base < 0 )
   {
     y_base++;
   }


   Window ww( 1,
              y_base,
              80,
              y_base + 12,
              0x70,
              BRACKETS,
              CHISEL_BORDER,
              0x7F,
              NULL,
              0x78);

   ww.open();

   ww.title( "Time Frames", 0x70 );

   ww.attrib(0xF);
   
   ww.RecessBox( 3,
                 1,
                 75,
                 11,
                 RECESS_BORDER,
                 0x18,
                 0x1F,
                 0x18,
                 0x7F );

   ww.attrib(0x1F);
   ww.direct(4, 2,  "00 01 02 03 04 05 06 07 08 09 10 11 12 13 14 15 16 17 18 19 20 21 22 23");


   ww.attrib(0x17);

   for ( int i = 6;  i < 75;  i += 3 )
   {
     ww.direct( i, 2, "³" );  
   }
   
   ww.direct(4, 3,  "ÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍØÍÍ");
   ww.direct(4, 4,  "  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³");
   ww.direct(4, 5,  "  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³");
   ww.direct(4, 6,  "  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³");
   ww.direct(4, 7,  "  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³");
   ww.direct(4, 8,  "  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³");
   ww.direct(4, 9,  "  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³");
   ww.direct(4, 10, "  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³  ³");

   ww.attrib(0x70);
   
   ww.direct( 1, 4,  "Mo" );
   ww.direct( 1, 5,  "Tu" );
   ww.direct( 1, 6,  "We" );
   ww.direct( 1, 7,  "Th" );
   ww.direct( 1, 8,  "Fr" );
   ww.direct( 1, 9,  "Sa" );
   ww.direct( 1, 10, "Su" );

   ww.attrib(0xB);

   int cur_dow , prev_dow;
   int cur_tm  , prev_tm ;

   for(cur_dow = 0;cur_dow<7;cur_dow++)
      for(cur_tm = 0;cur_tm<48;cur_tm++)
      {
         ww.direct(4+cur_tm +cur_tm/2  , cur_dow+4  , 0x1E , tf->enabled(cur_dow,cur_tm)   ? 'þ' : 'ú');
      }

   cur_dow = prev_dow = 0;
   cur_tm  = prev_tm  = 0;

   for(;;)
   {
      ww.direct(4+prev_tm+prev_tm/2 , prev_dow+4 , 0x1E , tf->enabled(prev_dow,prev_tm) ? 'þ' : 'ú');
      ww.direct(4+cur_tm +cur_tm/2  , cur_dow+4  , 0x7E , tf->enabled(cur_dow,cur_tm)   ? 'þ' : 'ú');

      prev_tm = cur_tm;
      prev_dow = cur_dow;

      KEY k = KB.get();

      if(k == KEY_ESC)
         break;

      switch(k)
      {
         case KEY_UP:
         {
            if(cur_dow < 1) cur_dow = 7;
               cur_dow--;
         }
         break;

         case KEY_DN:
         {
            if(cur_dow > 5) cur_dow = -1;
               cur_dow++;
         }
         break;

         case KEY_LT:
         {
            if(cur_tm < 1) cur_tm = 48;
               cur_tm--;
         }
         break;

         case ' '   :
         {
            if(tf->enabled(cur_dow,cur_tm))
               tf->disable(cur_dow,cur_tm);
            else
               tf->enable(cur_dow,cur_tm);
         }                             // NO BREAK!!!

         case KEY_RT:
         {
            if(cur_tm > 46) cur_tm = -1;
               cur_tm++;
         }
         break;

         case KEY_ALTE:
         {
            tf->setAll();

            for(int d = 0;d<7;d++)
               for(int t = 0;t<48;t++)
               {
                  ww.direct(4+t +t/2  , d+4  , 0x1E , tf->enabled(d,t)   ? 'þ' : 'ú');
               }
         }
         break;

         case KEY_ALTD:
         {
            tf->clear();

            for(int d = 0;d<7;d++)
               for(int t = 0;t<48;t++)
               {
                  ww.direct(4+t +t/2  , d+4  , 0x1E , tf->enabled(d,t)   ? 'þ' : 'ú');
               }
         }
         break;

         case KEY_HOME: cur_tm  =  0;  break;
         case KEY_END : cur_tm  = 47;  break;
         case KEY_PGUP: cur_dow =  0;  break;
         case KEY_PGDN: cur_dow =  6;  break;
      }
   }

   tsw_cursoroff();

   return 0;
}

KEY
edit_color(int mode,Window& ww,int x,int y,char attr,void *data)
{
   byte col         = *((byte *)data);
   byte fg          = col & 0xF;
   byte bg          = (col & 0x70) >> 4;
   bool blink       = !!(col & 0x80);

   if(!mode)
   {
      ww.direct(x,y,attr,"Press [Enter] to edit");
      ww.direct(x+24,y,col,"[Example Text Line]");

      return 0;
   }

   int starty = ww.minY+y-7;

   if(starty<2)
      starty = 2;

   Window w( ww.minX + x,
             starty - 1,
             ww.minX + x + 26,
             starty  + 12, 
             0x70,
             BRACKETS | SHADOW,
             CHISEL_BORDER,
             0x7F,
             NULL,
             0x78 );

   w.open();

   w.title( "Edit Color", 0x70);

   w.RecessBox( 2,
                1,
                22,
                12,
                RECESS_BORDER,
                0x08,
                0x0F,
                0x08,
                0x7F );


   for ( int i = 2;  i < 12;  i++ )
   {
     w.attrib( 0x00 );

     w.direct( 3, i, "                   " );
   }

   int curx = fg , cury = bg;

   for(;;)
   {
      for(byte i=0;i<0x80;i++)
      {
         w.direct(i%16+4 , i/16+3 , i ,'X');
      }

      if(blink) w.direct(curx+4,cury+3,(cury << 4) | curx | 0x80 , 'B');

      w.direct(curx+3 , cury+3 , 0xf , '³'  );
      w.direct(curx+3 , cury+2 , 0xf , "ÚÄ¿");
      w.direct(curx+5 , cury+3 , 0xf ,   '³'  );
      w.direct(curx+3 , cury+4 , 0xf , "ÀÄÙ");

      KEY k = KB.get();

      if(k == KEY_ESC) return 0;

      if(k == KEY_RET) break;

      if(k == KEY_ALTB) blink = !blink;

      w.direct(curx+3 , cury+3 , 0xf , ' '  );
      w.direct(curx+3 , cury+2 , 0xf , "   ");
      w.direct(curx+5 , cury+3 , 0xf ,   ' ');
      w.direct(curx+3 , cury+4 , 0xf , "   ");

      switch(k)
      {
         case KEY_UP:
         {
            if(cury)
               cury--;
         }
         break;

         case KEY_DN:
         {
            if(cury < 7)
               cury++;
         }
         break;

         case KEY_LT:
         {
            if(curx)
               curx--;
         }
         break;

         case KEY_RT:
         {
            if(curx < 15)
               curx++;
         }
         break;
      }
   }

   fg = curx;
   bg = cury;

   *((byte *)data) = byte((bg << 4) | fg | (blink ? 0x80:0x00));

   return 0;
}


/* PB-X: languages and menus have text copies (LANG\NAME\NAME.TXT,
   MENUS\NAME.MNU).  Only the ones about to be edited are brought in step
   (text edited since), and an edit made here goes to its text file when it is
   saved.  Checking every theme at start and end took 30 seconds. */
static void
text_errors(const std::vector<std::string>& errs)
{
   char host[1024];
   pbx_host_path(syspath, host, sizeof host);
   FILE *f = errs.empty() ? NULL : fopen((std::string(host) + "PBXTEXT.ERR").c_str(), "wt");
   if(f) { for(auto& e : errs) fprintf(f, "%s\n", e.c_str()); fclose(f); }
}

/* saved: the .PBL was just written here; otherwise the newer of the two wins */
void
cfg_text_language(const char *name, bool saved)
{
   char pbl[1024], sys[1024];
   pbx_host_path(pbx_lang_pbl(syspath, name).c_str(), pbl, sizeof pbl);
   pbx_host_path(syspath, sys, sizeof sys);
   std::string txt = pbx_lang_text_path(sys, name), err;
   if(!(saved ? pbx_lang_saved : pbx_lang_sync)(pbl, txt.c_str(), err)) text_errors({ txt + ": " + err });
}

void
cfg_text_menus(const char *menuPath)
{
   char host[1024];
   pbx_host_path(menuPath, host, sizeof host);
   std::vector<std::string> errs;
   pbx_text_sync_menus(host, errs);
   text_errors(errs);
}

void
cfg_text_menu_saved(const char *pbm)
{
   char host[1024];
   pbx_host_path(pbm, host, sizeof host);
   std::string txt = pbx_menu_text_path(host), err;
   if(!pbx_menu_saved(host, txt.c_str(), err)) text_errors({ txt + ": " + err });
}

/* the text copy goes too, or the menu would be made from it again */
void
cfg_text_menu_deleted(const char *pbm)
{
   char host[1024];
   pbx_host_path(pbm, host, sizeof host);
   remove(pbx_menu_text_path(host).c_str());
}

/* PB-X 12-24: CONFIG.PRO, PROTOCOL, LIMITS, AKA and EVENTS.PRO as they are on
   disk.  commit_settings() runs when a screen is left: something changed ->
   Save writes it at once, Cancel puts the old values back.  Before, all of it
   was written only when pbxcfg ended, and lost if it crashed. */
int  g_commitAnswer = -1;                 /* a screen that already asked: 0 = save, 1 = cancel */
static std::string g_disk[5];

static std::string
now_bytes(int i)
{
   switch(i)
   {
      case 0: return std::string((char *)&cfg, sizeof cfg);
      case 1: return std::string((char *)p, sizeof(*p) * num_proto);
      case 2: return std::string((char *)limit, sizeof(*limit) * num_limits);
      case 3: return std::string((char *)akas, sizeof(aka) * num_aka);
   }
   return std::string((char *)events, sizeof(event) * num_events);
}

static void
commit_begin()
{
   for(int i = 0; i < 5; i++) g_disk[i] = now_bytes(i);
}

/* PB-X: AKA.PRO as it is on disk (another pbxcfg may have changed it) */
void
akas_load()
{
   File f;
   num_aka = 0;
   if(f.open(FileName(syspath, "AKA.PRO")))
      while(num_aka < MAX_AKA && f.read(&akas[num_aka], sizeof(aka)) == sizeof(aka)) num_aka++;
   f.close();
   g_disk[3] = now_bytes(3);
}

bool
akas_changed()
{
   return now_bytes(3) != g_disk[3];
}

/* PB-X: write AKA.PRO.  A message area has the NUMBER of its address, so the areas
   go along: was[i] = the number address i had on disk, -1 = new.  An area whose
   address is gone has none (PBX_NO_AKA).  In between, areas that change have none
   either, so nobody posts with another network's address.  "" = done. */
std::string
akas_save(const int *was)
{
   const int oldn = int(g_disk[3].size() / sizeof(aka));
   const aka *old = (const aka *)g_disk[3].data();
   std::vector<int> to(size_t(oldn), int(PBX_NO_AKA));
   for(int i = 0; i < oldn; i++)
   {
      for(int k = 0; k < num_aka; k++) if(was[k] == i) to[size_t(i)] = k;
      if(to[size_t(i)] == PBX_NO_AKA && old[i].zone)     /* the same address is there twice, or came back */
         for(int k = num_aka - 1; k >= 0; k--) if(!memcmp(&old[i], &akas[k], sizeof(aka))) to[size_t(i)] = k;
   }

   MsgArea ma;
   std::vector<std::pair<int, int>> todo;                /* area, new number */
   std::vector<int> before;
   std::string all;
   const int n = ma.numAreas();
   for(int i = 1; i <= n; i++)
   {
      if(!ma.read(i)) return "Can't read MESSAGES.PB";
      all.append((const char *)static_cast<_MsgArea *>(&ma), sizeof(_MsgArea));
      if(ma.aka == PBX_NO_AKA) continue;
      int k = ma.aka < oldn ? to[ma.aka] : int(PBX_NO_AKA);   /* a number past the end mustn't become a new address */
      /* only echo areas go by it; the others start from the main address again */
      if(k == PBX_NO_AKA && ma.msgKind != MSG_ECHO && ma.msgKind != MSG_PVTECHO) k = 0;
      if(k != ma.aka) { todo.push_back({ i, k }); before.push_back(ma.aka); }
   }
   auto put = [&](size_t t, int k) { return ma.read(todo[t].first) && (ma.aka = uint16_t(k), ma.write(todo[t].first)); };
   auto file = [&](const char *name, const char *ext, const std::string& d)
   {
      File f;
      bool ok = f.open(FileName(syspath, name, ext), fmode_create) && f.write((void *)d.data(), unsigned(d.size())) == int(d.size());
      f.close();
      return ok;
   };

   if(!todo.empty() && !file("MESSAGES", ".BAK", all)) return "Can't write MESSAGES.BAK";
   bool ok = true;
   for(size_t t = 0; ok && t < todo.size(); t++) ok = put(t, PBX_NO_AKA);
   if(ok) ok = file("AKA", ".BAK", g_disk[3]) && file("AKA", ".PRO", now_bytes(3));
   if(!ok)
   {
      bool back = file("AKA", ".PRO", g_disk[3]);
      if(back) for(size_t t = 0; t < todo.size(); t++) back = put(t, before[t]) && back;
      return back ? "Can't write AKA.PRO or MESSAGES.PB: nothing is changed" : "Can't write AKA.PRO or MESSAGES.PB. Put AKA.BAK and MESSAGES.BAK back";
   }
   g_disk[3] = now_bytes(3);
   for(size_t t = 0; t < todo.size(); t++) ok = put(t, todo[t].second) && ok;
   pbx_logf(PBXL_NORMAL, "settings saved: AKA.PRO, %d message area(s) changed with it", int(todo.size()));
   return ok ? "" : "Can't write MESSAGES.PB: some areas have no address now. Their old settings are in MESSAGES.BAK";
}

/* PB-X: the main menu; also used by the search (search.cpp) */
static menu_item mainmenu[]=
   {
      { KEY_F1    ,  3, 4, "  F1 - Options"                    },
      { KEY_F2    ,  3, 4, "  F2 - Protocol Configuration"     },
      { KEY_F3    ,  3, 4, "  F3 - Message Areas"              },
      { KEY_F4    ,  3, 4, "  F4 - Message Area Groups"        },
      { KEY_F5    ,  3, 4, "  F5 - File Areas"                 },
      { KEY_F6    ,  3, 4, "  F6 - File Area Groups"           },
      { KEY_F7    ,  3, 4, "  F7 - Time/Download Limits"       },
      { KEY_F8    ,  3, 4, "  F8 - User Editor"                },
      { KEY_F9    ,  3, 4, "  F9 - Theme Options"              },
      { KEY_F10   ,  2, 4, " F10 - Sysop Macros"               },
      { KEY_SF1   ,  2, 4, " F1 - Events"                     },
      { KEY_SF2   ,  2, 4, " F2 - Personal Files"             },
      { KEY_SF3   ,  2, 4, " F3 - Validate Template Editor"   },
      { KEY_SF4   ,  2, 4, " F4 - PB-X Settings"              },
      { KEY_SF5   ,  2, 4, " F5 - Internet & FidoNet"         },
      { KEY_SF6   ,  2, 4, " F6 - Add-ons (DLLs)"             },
      { KEY_SF7   ,  2, 4, " F7 - About PB-X"                 },
      { KEY_SF8   ,  2, 4, " F8 - Search for a setting"     },
      { 0         ,  0, 0, NULL                                  }
   };
static int    g_argc;
static char **g_argv;
void search_settings();

const char *
main_label(int choice)
{
   if(choice < 1 || choice > 17) return NULL;
   const char *s = strstr(mainmenu[choice - 1].s, "- ");
   return s ? s + 2 : mainmenu[choice - 1].s;
}

void
main_choice(int choice)
{
   switch(choice)
   {
      case 1:  editSysParam   (                          ); break;
      case 2:  edit_protocol  (                          ); break;
      case 3:  edit_areas     ( 0                        ); break;
      case 4:  edit_mgroups   (                          ); break;
      case 5:  edit_areas     ( 1                        ); break;
      case 6:  edit_fgroups   (                          ); break;
      case 7:  edit_limits    (                          ); break;
      case 8:  editUser       ( syspath, g_argc-2,&g_argv[2] ); break;
      case 9:  if(g_argc > 2 && !strnicmp(g_argv[1], "ME", 2)) menu_editor(g_argc-2,&g_argv[2]);
               else edit_themes(); break;                             // PB-X: menus, prompts, picker
      case 10: edit_macros    (                          ); break;
      case 11: edit_events    (                          ); break;
      case 12: editPvtFile    (                          ); break;
      case 13: editTemplate   ( syspath                  ); break;
      case 14: edit_pbx_menu  (                          ); break;   // PB-X
      case 15: edit_internet_settings(                   ); break;   // PB-X: News, Email, FidoNet
      case 16: edit_addons    (                          ); break;   // PB-X
      case 17: showAbout      (                          ); break;
   }
}



void
commit_settings()
{
   static const char *names[] = { "CONFIG", "PROTOCOL", "LIMITS", "AKA", "EVENTS" };
   bool changed = false;
   for(int i = 0; i < 5; i++) if(now_bytes(i) != g_disk[i]) changed = true;
   int a = g_commitAnswer;
   g_commitAnswer = -1;
   if(!changed) return;
   while(a < 0) a = ask_save();
   if(a == 0)
   {
      for(int i = 0; i < 5; i++)
      {
         std::string d = now_bytes(i);
         if(d == g_disk[i]) continue;
         FileName fn(syspath, names[i], ".PRO"), bak(syspath, names[i], ".BAK");
         unlink(bak);
         rename(fn, bak);
         File f;
         bool ok = f.open(fn, fmode_create) && f.write((void *)d.data(), unsigned(d.size())) == int(d.size());
         f.close();
         if(!ok) { tsw_msgbox(0x4F, "\x4E ERROR ", "\x4F" "Can't write this file:", (char *)form("\x4F%s.PRO", names[i]), "\x4EPress any key to continue", NULL); continue; }
         g_disk[i] = d;
         pbx_logf(PBXL_NORMAL, "settings saved: %s.PRO", names[i]);
      }
      PbxSettings st;                      /* one number of nodes: pbxd's is PBX.INI [Nodes] Count */
      st.load(syspath);
      if(cfg.numnodes >= 1 && st.numNodes != cfg.numnodes) { st.numNodes = cfg.numnodes; st.save(); }
      return;
   }
   memcpy(&cfg, g_disk[0].data(), sizeof cfg);
   num_proto = int(g_disk[1].size() / sizeof(*p));      memcpy(p, g_disk[1].data(), g_disk[1].size());
   num_limits = int(g_disk[2].size() / sizeof(*limit)); memcpy(limit, g_disk[2].data(), g_disk[2].size());
   num_aka = int(g_disk[3].size() / sizeof(aka));       memcpy(akas, g_disk[3].data(), g_disk[3].size());
   num_events = int(g_disk[4].size() / sizeof(event));  memcpy(events, g_disk[4].data(), g_disk[4].size());
}

int
main(int argc,char *argv[])
{
   g_argc = argc;
   g_argv = argv;
   pbx_log_args(argc, argv);                          /* PB-X: --log=<level> */
   // PB-X: the DOS free-memory check (farcoreleft() < 200000) is gone

   // PB-X: DOS drive letters in ProBoard's files can be pointed at a
   //       directory: PBX_DRIVE_C=/home/bbs maps C:\ there (Linux, or a
   //       copy of a BBS kept somewhere else)
   for(char d = 'A'; d <= 'Z'; d++)
   {
      char var[] = "PBX_DRIVE_X";
      var[10] = d;
      if(getenv(var)) pbx_map_drive(d, getenv(var));
   }

   // PB-X: a copy of the BBS in a folder not called PB (C:\PBX, C:\PBX64)
   //       still has C:\PB\ in its files: send C:\PB there (as pbx does).
   //       PBX_DOS=C:\OTHER\ names a different DOS path.
   {
      char cwd[1024];
      if(getcwd(cwd, sizeof cwd))
      {
         std::string here = cwd, dos = getenv("PBX_DOS") ? getenv("PBX_DOS") : "C:\\PB";
         while(!dos.empty() && (dos.back() == '\\' || dos.back() == '/')) dos.pop_back();
         std::string tail = dos.size() > 2 ? dos.substr(2) : "", h = here;
         for(char& c : h)    { if(c == '/') c = '\\'; c = char(toupper((unsigned char)c)); }
         for(char& c : tail) { if(c == '/') c = '\\'; c = char(toupper((unsigned char)c)); }
         if(!tail.empty() && (h.size() < tail.size() || h.compare(h.size() - tail.size(), tail.size(), tail) != 0))
            pbx_map_dir(dos.c_str(), here.c_str());
      }
   }

   // PB-X: TSWIN draws into memory.  Windows: in pbxcfg's own resizable
   //       window (the text grows with it); -console = in a console window
   //       as before.  Linux: in the terminal.
   //       Started from a menu of the BBS (pipes): in the caller's terminal.
   bool remote = pbx_cfg_remote = tsw_remote_open();
#ifdef _WIN32
   bool useConsole = false;
   for(int i = 1; i < argc; i++) if(!stricmp(argv[i], "-console") || !stricmp(argv[i], "/console")) useConsole = true;
   if(useConsole && !remote)
   {
      if(!AttachConsole(ATTACH_PARENT_PROCESS)) AllocConsole();
      freopen("CONOUT$", "w", stdout);
      freopen("CONOUT$", "w", stderr);
   }
   if(!remote && !useConsole && !tsw_window_open("pbxcfg - PB-X configuration"))
   {
      MessageBoxA(NULL, "pbxcfg could not open its window.  Try:  pbxcfg -console", "pbxcfg", MB_OK | MB_ICONERROR);
      return 1;
   }
   if(!remote && useConsole && !tsw_console_open())
   {
      MessageBoxA(NULL, "pbxcfg needs a console window", "pbxcfg", MB_OK | MB_ICONERROR);
      return 1;
   }
#else
   if(!remote && !tsw_console_open())
   {
      fprintf(stderr, "pbxcfg needs a console window or terminal\n");
      return 1;
   }
#endif
   atexit(remote ? tsw_remote_close : tsw_console_close);

   /* the names a command line can open a screen with ("pbxcfg UE") */
   char *modes[] =
   {
      "OP", "PR", "MA", "MG", "FA", "FG", "LI", "UE", "ME", "TH", "SM", "EV", "PF", "VTE", "PB", "IN", "AD", NULL
   };

   KEY  keys  [] =
   {
      KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F9, KEY_F10,
      KEY_SF1, KEY_SF2, KEY_SF3, KEY_SF4, KEY_SF5, KEY_SF6
   };



   ScreenRestore restore(1);

   unsigned events_pro_crc;
   unsigned aka_pro_crc;
   unsigned limits_pro_crc;
   unsigned protocol_pro_crc;
   unsigned proboard_cfg_crc;

   p        = new protocol[MAX_PROTOCOL];
   limit    = new limits  [MAX_LIMITS  ];
   akas     = new aka     [MAX_AKA     ]();
   events   = new event   [MAX_EVENT   ];

   memset(akas,0,sizeof(aka));

   syspath[0]=0;
   if(getenv("PROBOARD")!=NULL)
   {
      strcpy(syspath,getenv("PROBOARD"));
      append_backspace(syspath);
   }

   FileName fn(argv[0]);
   if(!syspath[0])
   {
      fn.stripName();
      strcpy(syspath,fn);
      if(!syspath[0] && !getcwd(syspath, sizeof syspath))   // PB-X: started as "pbxcfg"
         strcpy(syspath, ".");
      append_backspace(syspath);
   }

   pbx_set_data_dir(syspath);          // PB-X: <system>\DATA\ when it exists
   { PbxSettings st; st.load(syspath); }  // PB-X: sets whether passwords are encrypted
   pbx_dbg_init(syspath, "PBXCFG");
   pbx_logf(PBXL_NORMAL, "pbxcfg start (%s %s)", __DATE__, __TIME__);
   tsw_key_log = [](const char *where, unsigned key, unsigned shift) {
      pbx_logf(PBXL_NORMAL, "function key %04X %s%s%s%s", key, where, shift & 1 ? " shift" : "", shift & 2 ? " ctrl" : "", shift & 4 ? " alt" : ""); };
   atexit([]{ pbx_logf(PBXL_NORMAL, "pbxcfg end"); });

   tsw_cursoroff();
   tsw_fillscreen( '±', 0x19 );
   
   Window t( 1,
             1,
             tsw_hsize,
             3,
             0x70,
             0,
             CHISEL_BORDER,
             0x7F,
             NULL,
             0x78 );

   t.open();



   t.attrib( 0x71 );
   t.centerLine( 1, "PB-X Configuration Utility" );


   PopMenu menu( mainmenu,
                 0x1E,
                 0x7E );

   menu.ShadowColor( 0x10 );

   menu.open( 23,
              3,                  // PB-X: was 5 (two more items)
              58,
              22,
              0x70,
              SHADOW | EXPLODE | NOSAVE,
              CHISEL_BORDER,
              0x7F,
              NULL,
              0x78 ); // main menu

   memset(&cfg,0,sizeof(cfg));

   File f;

   memset (&cfg,0,sizeof(cfg));

   strcpy (cfg.shellmsg     ,"Please Wait..."           );
   strcpy (cfg.sysopname    ,"Philippe Leybaert"        );
   strcpy (cfg.editorname   ,"*SGEDIT.EXE"              );
   strcpy(cfg.originline    ,"Your BBS description"     );
   strcpy(cfg.quotestring   ,"@> "                      );

   sprintf(cfg.txtpath      ,"%sTXTFILES"       ,syspath);
   sprintf(cfg.mnupath      ,"%sMENUS"          ,syspath);
   sprintf(cfg.msgpath      ,"%sMSGBASE"        ,syspath);
   sprintf(cfg.uploadpath   ,"%sFILES\\UPLOADS" ,syspath);
   sprintf(cfg.pexpath      ,"%sPEX"            ,syspath);
   sprintf(cfg.nodelistdir  ,"%sNODELIST"       ,syspath);
   sprintf(cfg.pvtuploadpath,"%sPVTFILES"       ,syspath);

   cfg.newuserlevel    = 10   ;
   cfg.newuserloglevel = 2    ;
   cfg.max_passinput   = 3    ;
   cfg.min_passlength  = 3    ;
   cfg.inactivity_time = 240  ;
   cfg.max_sysop_pages = 2    ;
   cfg.pagebell_length = 20   ;
   cfg.mailcheck       = 1    ;
   cfg.europe          = 1    ;
   cfg.numnodes        = 1    ;
   cfg.allowansi       = 1    ;
   cfg.discrete        = 0    ;
   cfg.askvoicephone   = 1    ;
   cfg.askdataphone    = 1    ;
   cfg.askfaxphone     = 0    ;
   cfg.asksex          = 1    ;
   cfg.askdateformat   = 1    ;
   cfg.askaddress      = 1    ;
   cfg.allowoneword    = 0    ;
   cfg.crashlevel      = 100  ;
   cfg.attachlevel     = 100  ;
   cfg.allowmsgupload  = 1    ;
   cfg.allowstacking   = 1    ;
   cfg.page_start[0]   = 18   ;
   cfg.page_end[0]     = 23   ;
   cfg.handshaking     = 2    ;
   cfg.loglocal        = 1    ;
   cfg.doswap          = 1    ;
   cfg.dl_start[0]     = 2    ;
   cfg.dl_end[0]       = 17   ;
   cfg.uploadspace     = 300  ;
   cfg.fastmode        = 0    ;
   cfg.killsent        = 0    ;
   cfg.allowquicklogin = 1    ;
   cfg.hidePassword    = TRUE ;
   cfg.valConfirm      = FALSE;
   cfg.fuzzyRate       = 70   ;

   proboard_cfg_crc    = 0xFFFF;

   fn(syspath,"CONFIG.PRO");
   if(f.open(fn,fmode_read))
   {
      f.read(&cfg,sizeof(cfg));
      f.close();

      proboard_cfg_crc=crc(&cfg,sizeof(cfg));
   }
   pbx_set_old_user_dir(cfg.msgpath);   // PB-X: the user files are in DATA

   if(cfg.fuzzyRate < 10)
      cfg.fuzzyRate = 75;
   if(cfg.fuzzyRate > 100)
      cfg.fuzzyRate = 100;

   protocol_pro_crc=0xFFFF;
   fn(syspath,"PROTOCOL.PRO");
   if(f.open(fn))
   {
      for(num_proto=0;;num_proto++)
         if(f.read(&p[num_proto],sizeof(*p))!=sizeof(*p))
            break;

      f.close();
      protocol_pro_crc=crc(p,sizeof(*p)*num_proto);
   }

   limits_pro_crc=0xFFFF;
   fn(syspath,"LIMITS.PRO");
   if(f.open(fn))
   {
      for(num_limits=0;;num_limits++)
         if(f.read(&limit[num_limits],sizeof(*limit))!=sizeof(*limit))
            break;

      f.close();
      limits_pro_crc=crc(limit,sizeof(*limit)*num_limits);
   }

   aka_pro_crc=0xFFFF;
   fn(syspath,"AKA.PRO");
   if(f.open(fn))
   {
      for(num_aka=0;num_aka<MAX_AKA;num_aka++)
         if(f.read(&akas[num_aka],sizeof(aka))!=sizeof(aka))
            break;

      f.close();
      aka_pro_crc=crc(akas,sizeof(aka)*num_aka);
   }

   events_pro_crc=0xFFFF;
   fn(syspath,"EVENTS.PRO");
   if(f.open(fn))
   {
      for(num_events=0;;num_events++)
         if(f.read(&events[num_events],sizeof(event))!=sizeof(event))
            break;

      f.close();
      events_pro_crc=crc(events,sizeof(event)*num_events);
   }

   commit_begin();

   bool single = false;
   if(argc > 1)
   {
      for(int i = 0; modes[i] ; i++)
      {
         if(!strnicmp(argv[1],modes[i],strlen(modes[i])))
         {
            KB.push(keys[i]);
            single = remote;                 // PB-X: from a menu of the BBS: that screen, then back
            break;
         }
      }
   }

   for(;;)
   {
      tsw_showfooter("2026-2027  Open Source, GPLv3 Licensed", BAR_COLOR);

      int choice=menu.process();
      pbx_logf(PBXL_NORMAL, "main menu: item %d", choice);
      if(choice<1)
         break;

      if(choice == 18) search_settings(); else main_choice(choice);

      commit_settings();                 // PB-X 12-24: saved when a screen is left, not at the very end

      if(argc > 2 || single)
         break;
   }

   tsw_cursoron();
   return 0;
}

