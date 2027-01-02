
/* ------------------------------------------------------------
 * Filename ............... EditSys.Cpp
 *
 * General Purpose ........ Edit System Options
 * ------------------------------------------------------------
 * First date ............. 21 dec 1993
 *
 * First in version ....... 2.00
 *
 * Written by ............. Alain Schellinck
 * ------------------------------------------------------------
 * Revisions:
 * ----------
 *
 *   Date   | By |                  Purpose                   |
 * ---------+----+--------------------------------------------+
 *          |    |                                            |
 *          |    |                                            |
 *          |    |                                            |
 */

/*-------------------------------------------------------------------------*/

#include <io.h>
#include <stdlib.h>
#include <string.h>
#include <tswin.hpp>

#include <string>
#include <vector>
#include "thprocfg.hpp"
#include "pbx_settings.hpp"
#include "pbx_chatkey.hpp"
#include "pbx_python.hpp"

bool
ask_create(String path)
{
   if(path.len() <= 3)
      return TRUE;

   path.delLast('\\');

   if(ts_DirExists(path))
      return TRUE;

   Window w(16,9,65,18,0xF,SHADOW|CENTERED_X);
   w.open();

   w.centerLine(2,"Directory does not exist:",0xF);
   w.centerLine(4,path,0xE);


   menu_item savemenu[]=
   {
      { 'C', 15,15, "              Create Directory"   },
      { 'N', 14,14, "          Do NOT Create Directory"  },
      {  0 , 0,0, NULL                                }
   };

   PopMenu menu(savemenu,0x70,0xF);
   menu.open(18,15,63,16,0x7,NOBORDER|CENTERED_X);

   int choice = menu.process();

   if(choice == 1)
   {
      if(ts_MakeFullDir(path))
         return TRUE;

      tsw_beep();
      tsw_beep();
      tsw_beep();
      tsw_beep();

      return FALSE;
   }
   else
   {
      return FALSE;
   }
}


/* PB-X: settings that live in PBX.INI on ProBoard's own screens.  Written
   when the screen closes and one of them changed (after Save / Cancel). */
struct Extra
{
   PbxSettings st;
   struct E { const char *sec, *key; byte *yes; int16_t *num; int def; char *text = NULL; std::string tdef; char **ch = NULL; byte *pick = NULL; };
   std::vector<E> list;
   Extra() { st.load(syspath); }
   void yes(const char *sec, const char *key, byte& v, bool def)
   {
      std::string s = st.get(sec, key);
      v = s.empty() ? def : strchr("YyTt1", s[0]) != NULL;
      list.push_back({ sec, key, &v, NULL, def });
   }
   void num(const char *sec, const char *key, int16_t& v, int def)
   {
      std::string s = st.get(sec, key);
      v = int16_t(s.empty() ? def : atoi(s.c_str()));
      list.push_back({ sec, key, NULL, &v, def });
   }
   void text(const char *sec, const char *key, char *v, size_t size, const char *def)
   {
      snprintf(v, size, "%s", st.get(sec, key, def).c_str());
      E e = { sec, key, NULL, NULL, 0 }; e.text = v; e.tdef = def;
      list.push_back(e);
   }
   void choice(const char *sec, const char *key, char **choices, byte& v, const char *def)
   {
      std::string s = st.get(sec, key, def);
      v = 0;
      for(int i = 0; choices[i]; i++) if(!strcmpl(choices[i], s.c_str())) v = byte(i);
      E e = { sec, key, NULL, NULL, 0 }; e.ch = choices; e.pick = &v; e.tdef = choices[v];
      list.push_back(e);
   }
   void save()
   {
      std::vector<std::pair<E, std::string>> ch;
      for(E& e : list)
      {
         if(e.text || e.ch)
         {
            std::string now = e.text ? e.text : e.ch[*e.pick], old = e.text ? st.get(e.sec, e.key, e.tdef.c_str()) : e.tdef;
            while(!now.empty() && now.back() == ' ') now.pop_back();
            if(now != old) ch.push_back({ e, now });
            continue;
         }
         std::string old = st.get(e.sec, e.key), now = e.yes ? (*e.yes ? "Yes" : "No") : std::to_string(int(*e.num));
         bool same = e.yes ? (old.empty() ? e.def : strchr("YyTt1", old[0]) != NULL) == (*e.yes != 0) : (old.empty() ? e.def : atoi(old.c_str())) == *e.num;
         if(!same) ch.push_back({ e, now });
      }
      if(ch.empty()) return;
      int a;
      while((a = ask_save()) < 0) ;
      g_commitAnswer = a;                  /* the same answer for CONFIG.PRO */
      if(a != 0) return;
      for(auto& c : ch) st.set(c.first.sec, c.first.key, c.second);
      st.save();
   }
};

/*--] Code [-------------------------------------] path editor [-----------*/

/*
 * Routine   : sysPathHelp()
 * Purpose   : display help lines
 * ------------------------------------------------------------------------
 * Parameters: field number
 * Return    : None
 *
 */

LCL void sysPathHelp(IntT field)
{
   ChrP helpText[]=
   {
      "Drive+Directory for ANS/ASC files",
      "Drive+Directory for RIP sequences",
      "Drive+Directory for RIP icons used in RIP screens",
      "Drive+Directory for menu-files (*.MNU)",
      "Drive+Directory for messagebase (a change needs a restart of pbxd)",
      "Drive+Directory where uploads should be placed",
      "Drive+Directory where private uploads (user-to-user) should be placed",
      "Drive+Directory where raw nodelist is located",
      "Drive+Directory from where .PEX files should be loaded",
      "Full path and filename of fullscreen-editor (eg. *SQUICKED.EXE)",
      "Set to \"Yes\" if you want to use the internal TheEdit/Lite as your editor",
      "Full path and filename + parameters for external chat utility",
      ""
   };
   if(field == 12)                        // PB-X: which one is used when this is empty
   {
      static std::string t;
      if(t.empty())
      {
         std::string how, p = pbx_find_python(syspath, &how);
         t = "PYTHON.EXE or its folder; empty = look for it" + (p.empty() ? std::string(" (none found)") : how == "set" ? std::string("") : " (found: " + p + ")");
         if(t.size() > 78) t.resize(78);
      }
      tsw_showfooter(t.c_str(), BAR_COLOR);
      return;
   }

   tsw_showfooter(helpText[field], BAR_COLOR);
}

/*
 * Routine   : editPaths()
 * Purpose   : edit the system paths
 * ------------------------------------------------------------------------
 * Parameters: None
 * Return    : None
 *
 */

LCL void editPaths()
{
   static char python[81];
   LCL Field frm[]=
   {
      /* TYPE           dataPtr                 choices     hookFunc    flags       len      width    x     y     */
      /* -------------------------------------------------------------------------------------------------------  */
      { FRM_STRING      ,cfg.txtpath            ,0          ,0          ,FRM_UPPER  ,60     ,30       ,16   ,2    },
      { FRM_STRING      ,cfg.RIPpath            ,0          ,0          ,FRM_UPPER  ,60     ,30       ,16   ,3    },
      { FRM_STRING      ,cfg.iconspath          ,0          ,0          ,FRM_UPPER  ,60     ,30       ,16   ,4    },
      { FRM_STRING      ,cfg.mnupath            ,0          ,0          ,FRM_UPPER  ,60     ,30       ,16   ,5    },
      { FRM_STRING      ,cfg.msgpath            ,0          ,0          ,FRM_UPPER  ,60     ,30       ,16   ,6    },
      { FRM_STRING      ,cfg.uploadpath         ,0          ,0          ,FRM_UPPER  ,60     ,30       ,16   ,7    },
      { FRM_STRING      ,cfg.pvtuploadpath      ,0          ,0          ,FRM_UPPER  ,60     ,30       ,16   ,8    },
      { FRM_STRING      ,cfg.nodelistdir        ,0          ,0          ,FRM_UPPER  ,60     ,30       ,16   ,9    },
      { FRM_STRING      ,cfg.pexpath            ,0          ,0          ,FRM_UPPER  ,60     ,30       ,16   ,10   },
      { FRM_STRING      ,cfg.editorname         ,0          ,0          ,FRM_UPPER  ,60     ,30       ,16   ,12   },
      { FRM_YESNO       ,&cfg.internalfsed      ,0          ,0          ,0          ,3      ,3        ,34   ,13   },
      { FRM_STRING      ,cfg.extChat            ,0          ,0          ,FRM_UPPER  ,60     ,30       ,16   ,15   },
      { FRM_STRING      ,python                 ,0          ,0          ,0          ,80     ,30       ,16   ,16   }
   };
   Extra ex;
   ex.text("Paths", "Python", python, sizeof python, "");

   FormWindow w( 5, 
                 3, 
                 54, 
                 20, 
                 0x3F,
                 BRACKETS | SHADOW,
                 CHISEL_BORDER,
                 0x3B,
                 NULL,
                 0x31 );

   w.open();

   w.title( "Paths", 0x3E );

   w << "\n    Textfiles:\n"
          "    RIP files:\n"
          "    RIP icons:\n"
          "        Menus:\n"
          "  Messagebase:\n"
          "      Uploads:\n"
          "  Pvt Uploads:\n"
          " Nodelist Dir:\n"
          "    PEX files:\n"
          "\n"
          "   Editor Cmd:\n"
          " Use internal fullscreen editor?\n\n"
          "  Extern.Chat:\n"
          "       Python:";

   w.define( frm, 
             13, 
             0x31,
             0x4E,
             NULL, 
             sysPathHelp );

   for(;;)
   {
      tsw_cursoron();
      w.process();
      tsw_cursoroff();

      append_backspace(cfg.txtpath      ); if(cfg.txtpath      [0] == '\\') cfg.txtpath      [0] = '\0';
      append_backspace(cfg.RIPpath      ); if(cfg.RIPpath      [0] == '\\') cfg.RIPpath      [0] = '\0';
      append_backspace(cfg.iconspath    ); if(cfg.iconspath    [0] == '\\') cfg.iconspath    [0] = '\0';
      append_backspace(cfg.mnupath      ); if(cfg.mnupath      [0] == '\\') cfg.mnupath      [0] = '\0';
      append_backspace(cfg.msgpath      ); if(cfg.msgpath      [0] == '\\') cfg.msgpath      [0] = '\0';
      append_backspace(cfg.uploadpath   ); if(cfg.uploadpath   [0] == '\\') cfg.uploadpath   [0] = '\0';
      append_backspace(cfg.pvtuploadpath); if(cfg.pvtuploadpath[0] == '\\') cfg.pvtuploadpath[0] = '\0';
      append_backspace(cfg.nodelistdir  ); if(cfg.nodelistdir  [0] == '\\') cfg.nodelistdir  [0] = '\0';
      append_backspace(cfg.pexpath      ); if(cfg.pexpath      [0] == '\\') cfg.pexpath      [0] = '\0';

      if(cfg.txtpath[1] != ':' || !ask_create(cfg.txtpath))
      {
         tsw_beep();

         if(cfg.msgpath[1] != ':')
            tsw_msgbox(0x4F,"\x4E ERROR ","\x4FPlease enter a path for text files (ANSI files)","\x4EPress any key to continue",NULL);

         w.setField(0);
         continue;
      }
      if(cfg.RIPpath[1] != ':' || !ask_create(cfg.RIPpath))
      {
         tsw_beep();

         if(cfg.RIPpath[1] != ':')
         {
            tsw_msgbox(0x4F,"\x4E WARNING ","\x4FYou have not entered a path for RIP files","\x4FYou will not be able to use RIP","\x4F","\x4EPress any key to continue",NULL);
         }
         else
         {
            w.setField(1);
            continue;
         }
      }
      if(cfg.iconspath[1] != ':' || !ask_create(cfg.iconspath))
      {
         tsw_beep();

         if(cfg.iconspath[1] != ':')
         {
            tsw_msgbox(0x4F,"\x4E WARNING ","\x4FYou have not entered a path for RIP icons","\x4FYou will not be able to use RIP","\x4F","\x4EPress any key to continue",NULL);
         }
         else
         {
            w.setField(2);
            continue;
         }
      }
      if(cfg.mnupath[1] != ':' || !ask_create(cfg.mnupath))
      {
         tsw_beep();

         if(cfg.mnupath[1] != ':')
            tsw_msgbox(0x4F,"\x4E ERROR ","\x4FPlease enter a path for your menu files","\x4EPress any key to continue",NULL);

         w.setField(3);
         continue;
      }
      if(cfg.msgpath[1] != ':' || !ask_create(cfg.msgpath))
      {
         tsw_beep();

         if(cfg.msgpath[1] != ':')
            tsw_msgbox(0x4F,"\x4E ERROR ","\x4FPlease enter a path for your message base","\x4EPress any key to continue",NULL);

         w.setField(4);
         continue;
      }
      if(cfg.uploadpath[1] != ':' || !ask_create(cfg.uploadpath))
      {
         tsw_beep();

         if(cfg.uploadpath[1] != ':')
            tsw_msgbox(0x4F,"\x4E ERROR ","\x4FPlease enter a path where uploads should be placed","\x4EPress any key to continue",NULL);

         w.setField(5);
         continue;
      }
      if(cfg.pvtuploadpath[1] != ':' || !ask_create(cfg.pvtuploadpath))
      {
         tsw_beep();

         if(cfg.pvtuploadpath[1] != ':')
            tsw_msgbox(0x4F,"\x4E ERROR ","\x4FPlease enter a path for personal files","\x4EPress any key to continue",NULL);

         w.setField(6);
         continue;
      }
      if(cfg.nodelistdir[1] != ':' || !ask_create(cfg.nodelistdir))
      {
         tsw_beep();

         if(cfg.nodelistdir[1] != ':')
            tsw_msgbox(0x4F,"\x4E ERROR ","\x4FPlease enter a path for your nodelist files","\x4EPress any key to continue",NULL);

         w.setField(7);
         continue;
      }
      if(cfg.pexpath[1] != ':' || !ask_create(cfg.pexpath))
      {
         tsw_beep();

         if(cfg.pexpath[1] != ':')
            tsw_msgbox(0x4F,"\x4E ERROR ","\x4FPlease enter a path for your PEX files","\x4EPress any key to continue",NULL);

         w.setField(8);
         continue;
      }

      ex.save();
      break;
   }

   strip_all(cfg.extChat);
}

/*--] Code [-------------------------------------] new user editor [-------*/

/*
 * Routine   : sysUserHelp()
 * Purpose   : display help lines
 * ------------------------------------------------------------------------
 * Parameters: field number
 * Return    : None
 *
 */

LCL void sysUserHelp(IntT i)
{
   ChrP txt[]=
   {
      "Level to be given to new users",
      "Flags to be given to new users",
      "Loglevel to be given to new users",
      "Allow users to select ANSI terminal emulation?",
      "Allow users to select AVATAR 0/0+ terminal emulation?",
      "Ask new users for their voice phone number?",
      "Ask new users for their data phone number?",
      "Ask new users for their fax phone number?",
      "Ask new users for their birth date or allow them not to enter it",
      "Ask new users for their state?",
      "Ask new users for their country?",
      "Ask new users for their mailing address?",
      "Ask new users for their sex?",
      "Ask new users for their preferred date format?",
      "Ask new users for their email address?  (they can leave it empty)"
   };

   tsw_showfooter(txt[i], BAR_COLOR);
}

/*
 * Routine   : editUserParam()
 * Purpose   : edit the new user default parameters
 * ------------------------------------------------------------------------
 * Parameters: None
 * Return    : None
 *
 */

LCL void editUserParam()
{
   LCL ChrP birthChoice[] =
   {
      "No" , "Yes" , "Allow blank" ,
      NULL
   };

   static byte askEmail;
   Extra ex;
   ex.yes("NewUsers", "AskEmail", askEmail, false);

   LCL Field frm[]=
   {
      /* TYPE           dataPtr                 choices     hookFunc    flags       len      width    x     y     */
      /* -------------------------------------------------------------------------------------------------------  */
      { FRM_UNSIGNED    ,&cfg.newuserlevel      ,0          ,0          ,0          ,5       ,5       ,22   ,2    },
      { FRM_FUNCTION    ,&cfg.newuserflags      ,0          ,flag_select,0          ,26      ,26      ,22   ,3    },
      { FRM_CHOICE      ,&cfg.newuserloglevel   ,loglevels  ,0          ,0          ,10      ,10      ,22   ,5    },
      { FRM_YESNO       ,&cfg.allowansi         ,0          ,0          ,0          ,3       ,3       ,22   ,7    },
      { FRM_YESNO       ,&cfg.allowavatar       ,0          ,0          ,0          ,3       ,3       ,22   ,8    },
      { FRM_YESNO       ,&cfg.askvoicephone     ,0          ,0          ,0          ,3       ,3       ,22   ,9    },
      { FRM_YESNO       ,&cfg.askdataphone      ,0          ,0          ,0          ,3       ,3       ,22   ,10   },
      { FRM_YESNO       ,&cfg.askfaxphone       ,0          ,0          ,0          ,3       ,3       ,22   ,11   },
      { FRM_CHOICE      ,&cfg.askBirthDay       ,birthChoice,0          ,0          ,11      ,11      ,22   ,12   },
      { FRM_YESNO       ,&cfg.askstate          ,0          ,0          ,0          ,3       ,3       ,22   ,13   },
      { FRM_YESNO       ,&cfg.askcountry        ,0          ,0          ,0          ,3       ,3       ,22   ,14   },
      { FRM_YESNO       ,&cfg.askaddress        ,0          ,0          ,0          ,3       ,3       ,22   ,15   },
      { FRM_YESNO       ,&cfg.asksex            ,0          ,0          ,0          ,3       ,3       ,22   ,16   },
      { FRM_YESNO       ,&cfg.askdateformat     ,0          ,0          ,0          ,3       ,3       ,22   ,17   },
      { FRM_YESNO       ,&askEmail              ,0          ,0          ,0          ,3       ,3       ,47   ,7    }
   };

   FormWindow w( 4, 
                 3, 
                 61, 
                 22, 
                 0x3F,
                 BRACKETS | SHADOW,
                 CHISEL_BORDER,
                 0x3B,
                 NULL,
                 0x31 );

   w.open();

   w.title( "New Users", 0x3E );

   w << "\n"
        "     New user level:\n"
        "     New user flags:\n"
        "\n"
        "  New user loglevel:\n"
        "\n"
        "         Allow ANSI:       Ask email address:\n"
        "       Allow AVATAR:\n"
        "    Ask voice phone:\n"
        "    Ask data  phone:\n"
        "    Ask fax   phone:\n"
        "     Ask birth date:\n"
        "          Ask state:\n"
        "        Ask country:\n"
        "        Ask address:\n"
        "            Ask sex:\n"
        "    Ask date format:";

   w.define( frm, 
             15,
             0x31,
             0x4E,
             NULL, 
             sysUserHelp );

   tsw_cursoron();
   w.process();
   tsw_cursoroff();
   ex.save();
}

/*--] Code [-------------------------------------] [-----------------------*/

/*
 * Routine   : sysSecHelp()
 * Purpose   : display the help lines
 * ------------------------------------------------------------------------
 * Parameters: field number
 * Return    : None
 *
 */

LCL void sysSecHelp(IntT i)
{
   ChrP txt[]=
   {
      "Allow quick sysop login by pressing [Enter] ?",
      "Write a message to user & sysop if someone failed after max. pwd-retries ?",
      "Allow users to login with their handle (alias)",
      "Log local calls in PROBOARD.LOG",
      "Hide sysop activity from Last Callers, User list, Users online ?",
      "Maximum number of times a password may be re-entered",
      "Minimum password length",
      "Message area # where security-related messages are to be stored",
      "Level needed to write \"crashmail\"",
      "Flags needed to write \"crashmail\"",
      "Level needed to be allowed \"file-attach\"",
      "Flags needed to be allowed \"file-attach\"",
      "Are users required to enter a system password",
      "Enter the system password to be entered (if enabled)",
      "Lock after this many wrong passwords, all calls together.  0 = never",
      "Tell everybody on when somebody logs off?",
      "Yes = ON: encrypted, can't be read back.  No = OFF: readable in the user file"
   };

   tsw_showfooter(txt[i], BAR_COLOR);
}

/*
 * Routine   : editSecurity()
 * Purpose   : edit system security parameters
 * ------------------------------------------------------------------------
 * Parameters: None
 * Return    : None
 *
 */

void encrypt_warn(bool was, bool now);                 /* editftn.cpp */

LCL void editSecurity()
{
   static int16_t lockAfter;
   static byte logoutAlert, encrypt;
   LCL Field frm[]=
   {
      /* TYPE           dataPtr                 choices     hookFunc    flags       len      width    x     y     */
      /* -------------------------------------------------------------------------------------------------------  */
      { FRM_YESNO       ,&cfg.allowquicklogin   ,0          ,0          ,0          ,3       ,3       ,26   ,2    },
      { FRM_YESNO       ,&cfg.pwdmessages       ,0          ,0          ,0          ,3       ,3       ,26   ,3    },
      { FRM_YESNO       ,&cfg.allowalias        ,0          ,0          ,0          ,3       ,3       ,26   ,4    },
      { FRM_YESNO       ,&cfg.loglocal          ,0          ,0          ,0          ,3       ,3       ,26   ,5    },
      { FRM_YESNO       ,&cfg.discrete          ,0          ,0          ,0          ,3       ,3       ,26   ,6    },
      { FRM_INT         ,&cfg.max_passinput     ,0          ,0          ,0          ,2       ,3       ,26   ,8    },
      { FRM_INT         ,&cfg.min_passlength    ,0          ,0          ,0          ,2       ,3       ,26   ,9    },
      { FRM_INT         ,&cfg.securityboard     ,0          ,0          ,0          ,5       ,6       ,26   ,11   },
      { FRM_UNSIGNED    ,&cfg.crashlevel        ,0          ,0          ,0          ,5       ,6       ,26   ,13   },
      { FRM_FUNCTION    ,&cfg.crashflags        ,0          ,flag_select,0          ,26      ,26      ,26   ,14   },
      { FRM_UNSIGNED    ,&cfg.attachlevel       ,0          ,0          ,0          ,5       ,6       ,26   ,16   },
      { FRM_FUNCTION    ,&cfg.attachflags       ,0          ,flag_select,0          ,26      ,26      ,26   ,17   },
      { FRM_YESNO       ,&cfg.usesystempwd      ,0          ,0          ,0          ,3       ,3       ,53   ,2    },
      { FRM_STRING      ,cfg.systempwd          ,0          ,0          ,0          ,15      ,16      ,53   ,3    },
      { FRM_INT         ,&lockAfter             ,0          ,0          ,0          ,3       ,4       ,55   ,8    },
      { FRM_YESNO       ,&logoutAlert           ,0          ,0          ,0          ,3       ,3       ,55   ,9    },
      { FRM_YESNO       ,&encrypt               ,0          ,0          ,0          ,3       ,3       ,55   ,10   }
   };

   Extra ex;
   ex.num("Login", "LockAfter", lockAfter, 5);
   ex.yes("Login", "LogoutAlert", logoutAlert, true);
   ex.yes("Login", "EncryptPasswords", encrypt, true);
   if(cfg.crashlevel     == 0) cfg.crashlevel     = WrdT(64000L);
   if(cfg.attachlevel    == 0) cfg.attachlevel    = WrdT(64000L);
   if(cfg.max_passinput  == 0) cfg.max_passinput  = 3;
   if(cfg.min_passlength == 0) cfg.min_passlength = 4;
   if(cfg.securityboard  == 0) cfg.securityboard  = 1;

   FormWindow w( 4,
                 3,
                 76,
                 22, 
                 0x3F,
                 BRACKETS | SHADOW,
                 CHISEL_BORDER,
                 0x3B,
                 NULL,
                 0x31 );

   w.open();

   w.title( "Security", 0x3E );

   w << "\n"
        "      Allow quick login:            Use system pwd:\n"
        " Write pwd-failure msgs:           System password:\n"
        " Allow login with alias:\n"
        "        Log local calls:\n"
        "    Hide sysop activity:\n"
        "\n"
        "  Password tries a call:           Lock account after:\n"
        "  Min. password  length:         Tell about log-offs:\n"
        "                                   Encrypt passwords:\n"
        "  Security message area:\n"
        "\n"
        "    Level for crashmail:\n"
        "    Flags for crashmail:\n"
        "\n"
        "  Level for file-attach:\n"
        "  Flags for file-attach:";

   w.define( frm, 
             17, 
             0x31, 
             0x4E, 
             NULL,
             sysSecHelp );

   tsw_cursoron();
   byte was = encrypt;
   w.process();
   tsw_cursoroff();
   encrypt_warn(was != 0, encrypt != 0);
   ex.save();
}

/*--] Code [-------------------------------------] [-----------------------*/

/*
 * Routine   : sysYellHelp()
 * Purpose   : display help lines
 * ------------------------------------------------------------------------
 * Parameters: field number
 * Return    : None
 *
 */

LCL void sysYellHelp(IntT i)
{
   ChrP txt[]=
   {
      "Maximum number of times the sysop may be paged per call",
      "Duration of the 'page-bell' when paging the sysop (in seconds)",
      "Paging Hours (Press [Enter] to edit)",
      "Message area # where messages should be posted when the sysop is unavailable",
      "A caller gets a message from another node: what C does there",
      "A chat program to start, as in menu function 7.  Empty: one line to the group",
      "Callers below this level don't get C"
   };

   tsw_showfooter(txt[i], BAR_COLOR);
}

/*
 * Routine   : editYell()
 * Purpose   : edit the yell parameters
 * ------------------------------------------------------------------------
 * Parameters: None
 * Return    : None
 *
 */

LCL void editYell()
{
   /* C under a node message (docs/NODEMSG.md); Telegram is there only with the add-on TGRELAY */
   static char *without[] = { (char *)"Nothing", (char *)"Page", NULL }, *with[] = { (char *)"Nothing", (char *)"Page", (char *)"Telegram", NULL };
   static byte chatKey;
   static char tgDoor[201];
   static int16_t tgLevel;
   Extra ex;
   const bool tg = pbx_telegram_addon(ex.st);
   ex.choice("NodeMsg", "ChatKey", tg ? with : without, chatKey, "Nothing");
   if(tg)
   {
      ex.text("NodeMsg", "TelegramDoor", tgDoor, sizeof tgDoor, "");
      ex.num("NodeMsg", "TelegramLevel", tgLevel, 25);
   }

   Field frm[]=
   {
      /* TYPE           dataPtr                 choices     hookFunc          flags       len      width    x     y     */
      /* -------------------------------------------------------------------------------------------------------------  */
      { FRM_INT         ,&cfg.max_sysop_pages   ,0          ,0                ,0          ,2       ,3       ,26   ,2    },
      { FRM_INT         ,&cfg.pagebell_length   ,0          ,0                ,0          ,4       ,5       ,26   ,3    },
      { FRM_FUNCTION    ,&cfg.pagingHours       ,0          ,edit_timeframe   ,0          ,20      ,20      ,26   ,4    },
      { FRM_INT         ,&cfg.pageArea          ,0          ,0                ,0          ,5       ,6       ,26   ,5    },
      { FRM_CHOICE      ,&chatKey               ,tg ? with : without ,0     ,0          ,8       ,8       ,26   ,7    },
      { FRM_STRING      ,tgDoor                 ,0          ,0                ,0          ,200     ,40      ,26   ,8    },
      { FRM_INT         ,&tgLevel               ,0          ,0                ,0          ,5       ,6       ,26   ,9    }
   };

   FormWindow w( 5, 
                 9, 
                 75, 
                 tg ? 20 : 18, 
                 0x3F,
                 SHADOW | BRACKETS,
                 CHISEL_BORDER,
                 0x3B,
                 NULL,
                 0x31 );

   w.open();

   w.title( "Yelling", 0x3E );

   w << "\n"
        "       Max. sysop pages:\n"
        "  Pagebell length (sec):\n"
        "           Paging Hours:\n"
        "         Message area #:\n"
        "\n"
        " C under a node message:";
   if(tg)
      w << "\n"
           "       Telegram program:\n"
           "    Telegram from level:";

   w.define( frm, 
             tg ? 7 : 5, 
             0x31, 
             0x4E, 
             NULL, 
             sysYellHelp );

   tsw_cursoron();
   w.process();
   tsw_cursoroff();
   ex.save();
}

/*--] Code [-------------------------------------] transfer editor [-------*/

/*
 * Routine   : sysTransferHelp()
 * Purpose   : display help lines
 * ------------------------------------------------------------------------
 * Parameters: field number
 * Return    : None
 *
 */

LCL void sysTransferHelp(IntT i)
{
   ChrP txt[]=
   {
      "Minimum diskspace required on upload drive for uploads to be allowed",
      "Download Hours (Press [Enter] to edit)",
      "Check for duplicate uploads?",
      "Kill duplicate uploads?",
      "Ignore file extension when checking for duplicate uploads?",
      "Command to execute for upload scanner (@<FILE>@ = file to scan)",
      "Errorlevel: the scanner sets one.   Semaphore: it makes a file",
      "Name of semaphore file created by upload scanner",
      "Action to perform for failed files",
      "Area to move failed files to (if action is set to \"Move\")",
      "Add the name of the user who uploaded a file to FILES.BBS/FILES.PVT?",
      "Use the description inside the archive (FILE_ID.DIZ, NFO, README...)?",
      "The longest description taken from an archive",
      "Virus scan of every upload (another scanner: the command above)",
      "Where ClamAV's clamd listens - address:port",
      "ClamAV not running: Keep the upload unscanned, or Reject it",
      "RAR, ARJ: command that prints it, e.g. 7z e -so %s file_id.diz",
      "New uploads wait until somebody approves them (menu function 101)?",
      "Who may approve uploads.  Their own uploads don't wait",
      "Who also sees, there, the files that failed a virus scan"
   };

   tsw_showfooter(txt[i], BAR_COLOR);
}

/*
 * Routine   :
 * Purpose   :
 * ------------------------------------------------------------------------
 * Parameters: None
 * Return    : None
 *
 */

LCL void editTransfer()
{
   char *virScanTypes[]   = { "Errorlevel" , "Semaphore" , NULL };
   char *virScanActions[] = { "None" , "Move" , "Delete" , NULL };
   static char *scanners[] = { "ClamAV" , "None" , NULL };
   static char *noScanner[] = { "Keep" , "Reject" , NULL };
   static byte scanner, without, descr, approval;
   static int16_t descrLines, approveLevel, failedLevel;
   static char clam[61], unpack[81];

   LCL Field frm[]=
   {
      /* TYPE           dataPtr                 choices     hookFunc    flags       len      width    x     y     */
      /* -------------------------------------------------------------------------------------------------------  */
      { FRM_INT         ,&cfg.uploadspace       ,0          ,0          ,0          ,4       ,5       ,26   ,2    },
      { FRM_FUNCTION    ,&cfg.downloadHours     ,0          ,edit_timeframe,0       ,20      ,20      ,26   ,4    },
      { FRM_YESNO       ,&cfg.checkdupes        ,0          ,0          ,0          ,3       ,3       ,26   ,6    },
      { FRM_YESNO       ,&cfg.killdupes         ,0          ,0          ,0          ,3       ,3       ,26   ,7    },
      { FRM_YESNO       ,&cfg.ignore_ext        ,0          ,0          ,0          ,3       ,3       ,26   ,8    },
      { FRM_STRING      , cfg.virScanCommand    ,0          ,0          ,FRM_UPPER  ,60      ,30      ,26   ,10   },
      { FRM_CHOICE      ,&cfg.virScanType       ,virScanTypes,0         ,0          ,10      ,10      ,26   ,11   },
      { FRM_STRING      , cfg.virScanSemaphore  ,0          ,0          ,FRM_UPPER  ,13      ,14      ,26   ,12   },
      { FRM_CHOICE      ,&cfg.virScanFailedAction,virScanActions,0      ,0          ,6       ,6       ,26   ,13   },
      { FRM_INT         ,&cfg.virScanFailedArea ,0          ,0          ,0          ,5       ,6       ,26   ,14   },
      { FRM_YESNO       ,&cfg.addUploaderName   ,0          ,0          ,0          ,3       ,3       ,36   ,16    },
      { FRM_YESNO       ,&descr                 ,0          ,0          ,0          ,3       ,3       ,56   ,6     },
      { FRM_INT         ,&descrLines            ,0          ,0          ,0          ,2       ,3       ,56   ,7     },
      { FRM_CHOICE      ,&scanner               ,scanners   ,0          ,0          ,7       ,7       ,26   ,17    },
      { FRM_STRING      ,clam                   ,0          ,0          ,0          ,60      ,30      ,26   ,18    },
      { FRM_CHOICE      ,&without               ,noScanner  ,0          ,0          ,7       ,7       ,26   ,19    },
      { FRM_STRING      ,unpack                 ,0          ,0          ,0          ,80      ,30      ,26   ,20    },
      { FRM_YESNO       ,&approval              ,0          ,0          ,0          ,3       ,3       ,56   ,11    },
      { FRM_INT         ,&approveLevel          ,0          ,0          ,0          ,5       ,5       ,56   ,12    },
      { FRM_INT         ,&failedLevel           ,0          ,0          ,0          ,5       ,5       ,56   ,13    }
   };
   Extra ex;
   ex.yes("Uploads", "Description", descr, true);
   ex.num("Uploads", "DescriptionLines", descrLines, 12);
   ex.choice("Uploads", "VirusScan", scanners, scanner, "ClamAV");
   ex.text("Uploads", "ClamAV", clam, sizeof clam, "127.0.0.1:3310");
   ex.choice("Uploads", "WithoutScanner", noScanner, without, "Keep");
   ex.text("Uploads", "Unpack", unpack, sizeof unpack, "");
   ex.yes("Uploads", "Approval", approval, false);
   ex.num("Uploads", "ApproveLevel", approveLevel, 100);
   ex.num("Uploads", "FailedLevel", failedLevel, 255);

   FormWindow w( 9, 
                 2, 
                 70, 
                 23, 
                 0x3F,
                 SHADOW | BRACKETS,
                 CHISEL_BORDER,
                 0x3B,
                 NULL,
                 0x31 );

   w.open();

   w.title( "File Transfer", 0x3E );

   w << "\n"
        "   Minimum Upload space:       Kb\n"
        "\n"
        "         Download hours:\n"
        "\n"
        "     Check dupe uploads:           Read FILE_ID.DIZ:\n"
        "      Kill dupe uploads:          Lines used of it:\n"
        " Ignore file extensions:\n\n"
        " Upload scanner command:\n"
        "      ÃÄÄÄÄÄÄÄÄÄÄ> type:              Approve uploads:\n"
        "      ÃÄÄÄÄÄ> semaphore:              from this level:\n"
        "      ÃÄÄÄÄÄÄÄÄ> action:              see failed from:\n"
        "      ÀÄ> bad file area:\n\n"
        " Add uploader's name to FILES.BBS:\n"
        "      Scan uploads with:\n"
        "         ClamAV address:\n"
        "   If it doesn't answer:\n"
        " Unpack other archives:";

   w.define( frm, 
             20, 
             0x31, 
             0x4E, 
             NULL, 
             sysTransferHelp );

   tsw_cursoron();
   w.process();
   tsw_cursoroff();
   if(approveLevel < 1) approveLevel = 100;              /* PB-X: blank or 0 would let everybody approve */
   if(failedLevel < 1) failedLevel = 255;
   ex.save();
}

/*--] Code [-------------------------------------] General editor [--------*/

/*
 * Routine   : sysGeneralHelp()
 * Purpose   : display help lines
 * ------------------------------------------------------------------------
 * Parameters: field number
 * Return    : None
 *
 */

LCL void sysGeneralHelp(IntT i)
{
   ChrP txt[]=
   {
      "Check for mail at logon?",      // mailcheck
      "Allow new users to enter only one word as their name?",                              // allowoneword
      "Europe = \"DD/MM/YY\"  American = \"MM/DD/YY\"  (For use in pbxcfg only)",           // europe
      "Set the Kill/Sent flag for netmail?",                              // killsent
      "Ask confirmation when validating a user?",                              // valConfirm
      "Number of days to log in the binary log file. 0 = forever",   // binlogdays
      "Log local logons to the binary log file (BINLOG.PB) ?",                              // \qnloglocal
      "Default language file to be loaded at startup and when language not found",
      "Maximum number of seconds a user can be inactive",                              // inactivity_time
      "String to use for quoting ('@' is replaced by the user's initials)",                              // quotestring
      "Character to display when typing/showing a user's password",                              // pwdchar
      "Fuzzy search rate for the user editor (0-100 %)"
   };

   tsw_showfooter(txt[i], BAR_COLOR);
}
/*
 * Routine   :
 * Purpose   :
 * ------------------------------------------------------------------------
 * Parameters: None
 * Return    : None
 *
 */

LCL void editGeneral()
{

   LCL ChrP dateFormats[] =
   {
      "American" , "European" ,
      NULL
   };

   if(cfg.europe)
      cfg.europe=1;

   if(!cfg.quotestring[0])
      strcpy(cfg.quotestring,"@>");

   if(!cfg.pwdchar)
      cfg.pwdchar = '±';

   LCL Field frm[]=
   {
      /* TYPE           dataPtr                 choices     hookFunc    flags       len      width    x     y     */
      /* -------------------------------------------------------------------------------------------------------  */
      { FRM_CHOICE      ,&cfg.mailcheck         ,yesnoask   ,0          ,0          ,3       ,3       ,25   ,2    },
      { FRM_YESNO       ,&cfg.allowoneword      ,0          ,0          ,0          ,3       ,3       ,25   ,3    },
      { FRM_CHOICE      ,&cfg.europe            ,dateFormats,0          ,0          ,8       ,8       ,25   ,4    },
      { FRM_YESNO       ,&cfg.killsent          ,0          ,0          ,0          ,3       ,3       ,25   ,5   },
      { FRM_YESNO       ,&cfg.valConfirm        ,0          ,0          ,0          ,3       ,3       ,25   ,6   },
      { FRM_UNSIGNED    ,&cfg.binlogdays        ,0          ,0          ,0          ,3       ,4       ,25   ,8   },
      { FRM_YESNO       ,&cfg.binloglocal       ,0          ,0          ,0          ,3       ,3       ,25   ,9   },
      { FRM_STRING      ,&cfg.defaultLanguage   ,0          ,0          ,0          ,8       ,9       ,25   ,11   },
      { FRM_UNSIGNED    ,&cfg.inactivity_time   ,0          ,0          ,0          ,4       ,5       ,55   ,2    },
      { FRM_STRING      ,cfg.quotestring        ,0          ,0          ,0          ,5       ,6       ,55   ,4   },
      { FRM_CHAR        ,&cfg.pwdchar           ,0          ,0          ,0          ,1       ,1       ,55   ,6   },
      { FRM_UNSIGNED    ,&cfg.fuzzyRate         ,0          ,0          ,0          ,3       ,4       ,55   ,8   }
   };

   FormWindow w( 10, 
                 4, 
                 76, 
                 16, 
                 0x3F,
                 SHADOW | BRACKETS,
                 CHISEL_BORDER,
                 0x3B,
                 NULL,
                 0x31 );

   w.open();

   w.title( "System Options", 0x3E );

   w << "\n"
        "   Check mail at login:             Inactivity limit:\n"
        "  Allow one word names:\n"
        "           Date format:                 Quote string:\n"
        " Kill/Sent for netmail:\n"
        "      Confirm validate:             Password display:\n"
        "\n"
        "     Activity log size:             FuzzySearch rate:   %\n"
        "    Log local activity:\n"
        "\n"
        " Default language file:";


   w.attrib(0x3E);

   w.define( frm, 
             12, 
             0x31,
             0x4E,
             NULL, 
             sysGeneralHelp );

   tsw_cursoron();
   w.process();
   tsw_cursoroff();

   cfg.allowansi      = (cfg.allowansi     ) ?1:0;
   cfg.allowoneword   = (cfg.allowoneword  ) ?1:0;
   cfg.allowmsgupload = (cfg.allowmsgupload) ?1:0;
   cfg.europe         = (cfg.europe        ) ?1:0;
   cfg.loglocal       = (cfg.loglocal      ) ?1:0;
   cfg.doswap         = (cfg.doswap        ) ?1:0;
   cfg.fastmode       = (cfg.fastmode      ) ?1:0;
   cfg.killsent       = (cfg.killsent      ) ?1:0;
   cfg.discrete       = (cfg.discrete      ) ?1:0;
   cfg.allowalias     = (cfg.allowalias    ) ?1:0;
   cfg.allowavatar    = (cfg.allowavatar   ) ?1:0;
   cfg.binloglocal    = (cfg.binloglocal   ) ?1:0;
}


/*--] Code [-------------------------------------] display editor [--------*/

/*
 * Routine   : sysDisplayHelp()
 * Purpose   : display help lines
 * ------------------------------------------------------------------------
 * Parameters: field number
 * Return    : None
 *
 */

LCL void sysDisplayHelp(IntT i)
{
   ChrP txt[]=
   {
      "Callers may use ANSI graphics?  (also in New Users)",
      "Callers may use AVATAR?  (also in New Users)",
      "Use RIP graphics with terminals that have them?",
      "Commodore callers, 40 columns: a port of their own",
      "The port for 40 columns",
      "Commodore callers, 80 columns: a port of their own",
      "The port for 80 columns.  Changes count at once"
   };

   tsw_showfooter(txt[i], BAR_COLOR);
}

/*
 * Routine   : editDisplay()
 * Purpose   : what callers' terminals may use (PB-X 12-24: 43/50 lines and
 *             the prompt background are gone; the last is a theme's prompt)
 */

LCL void editDisplay()
{
   static byte rip, p40, p80;
   static int16_t n40, n80;
   Extra ex;
   ex.yes("PETSCII", "Enabled40", p40, false);
   ex.num("PETSCII", "Port40", n40, 6400);
   ex.yes("PETSCII", "Enabled80", p80, false);
   ex.num("PETSCII", "Port80", n80, 6401);
   rip = !cfg.disableRIP;

   Field frm[]=
   {
      { FRM_YESNO, &cfg.allowansi  , 0, 0, 0, 3, 3, 26, 2 },
      { FRM_YESNO, &cfg.allowavatar, 0, 0, 0, 3, 3, 26, 3 },
      { FRM_YESNO, &rip            , 0, 0, 0, 3, 3, 26, 4 },
      { FRM_YESNO, &p40            , 0, 0, 0, 3, 3, 26, 6 },
      { FRM_INT  , &n40            , 0, 0, 0, 5, 6, 40, 6 },
      { FRM_YESNO, &p80            , 0, 0, 0, 3, 3, 26, 7 },
      { FRM_INT  , &n80            , 0, 0, 0, 5, 6, 40, 7 }
   };

   FormWindow w( 16, 11, 66, 20, 0x3F, SHADOW | BRACKETS, CHISEL_BORDER, 0x3B, NULL, 0x31 );
   w.open();
   w.title( "Display Options", 0x3E );
   w << "\n"
        "           ANSI allowed:\n"
        "         AVATAR allowed:\n"
        "           RIP graphics:\n"
        "\n"
        "     PETSCII 40 columns:       Port:\n"
        "     PETSCII 80 columns:       Port:";
   w.define( frm, 7, 0x31, 0x4E, NULL, sysDisplayHelp );
   tsw_cursoron();
   w.process();
   tsw_cursoroff();
   cfg.disableRIP = !rip;
   ex.save();
}

/*--] Code [-------------------------------------] Site info editor [------*/

/*
 * Routine   : sysSiteHelp()
 * Purpose   : display help lines
 * ------------------------------------------------------------------------
 * Parameters: field number
 * Return    : None
 *
 */

LCL void sysSiteHelp(IntT i)
{
   ChrP txt[]=
   {
      "Name of your BBS",
      "Location of your BBS (City)",
      "Name of the sysop",
      "Origin line for echomail areas that have none of their own",
      "Nodes: 1 to 255.  pbxd answers this many callers"
   };

   tsw_showfooter(txt[i], BAR_COLOR);
}

/*
 * Routine   : editSite()
 * Purpose   : edit site info
 * ------------------------------------------------------------------------
 * Parameters: None
 * Return    : None
 *
 */

LCL void editSite()
{
   LCL Field frm[]=
   {
      /* TYPE           dataPtr                 choices     hookFunc    flags       len      width    x     y     */
      /* -------------------------------------------------------------------------------------------------------  */
      { FRM_STRING      ,cfg.bbsname            ,0          ,0          ,0          ,35      ,36      ,24   ,2    },
      { FRM_STRING      ,cfg.location           ,0          ,0          ,0          ,35      ,36      ,24   ,3    },
      { FRM_STRING      ,cfg.sysopname          ,0          ,0          ,0          ,35      ,36      ,24   ,5    },
      { FRM_STRING      ,cfg.originline         ,0          ,0          ,0          ,60      ,47      ,24   ,7    },
      { FRM_INT         ,&cfg.numnodes          ,0          ,0          ,0          ,3       ,4       ,24   ,9    },
   };

   FormWindow w( 3,
                 10,
                 77,
                 22, 
                 0x3F,
                 SHADOW | BRACKETS,
                 CHISEL_BORDER,
                 0x3B,
                 NULL,
                 0x31 );

   w.open();

   w.title( "Site Info", 0x3E );

   w << "\n"
        "          System Name:\n"
        "             Location:\n"
        "\n"
        "           Sysop Name:\n"
        "\n"
        "  Default Origin Line:\n"
        "\n"
        "      Number of nodes:";

   w.define( frm, 
             5, 
             0x31,
             0x4E,
             NULL, 
             sysSiteHelp );

   tsw_cursoron();
   w.process();
   tsw_cursoroff();

   // PB-X: one number for CONFIG.PRO and PBX.INI [Nodes] Count
   if(cfg.numnodes < 1)   cfg.numnodes = 1;
   if(cfg.numnodes > 255) cfg.numnodes = 255;

}

/*--] Code [-------------------------------------] QWK editor [------------*/

/*
 * Routine   : sysQwkHelp
 * Purpose   : display help lines
 * ------------------------------------------------------------------------
 * Parameters: field number
 * Return    : None
 *
 */

LCL void sysQwkHelp(IntT i)
{
   ChrP txt[]=
   {
      "Name of the packets callers download, up to 8 letters",
   };

   tsw_showfooter(txt[i], BAR_COLOR);
}

/*
 * Routine   : editQwk()
 * Purpose   : edit the qwk parameters
 * ------------------------------------------------------------------------
 * Parameters: None
 * Return    : None
 *
 */

LCL void editQwk()
{
   LCL Field frm[]=
   {
      /* TYPE           dataPtr                 choices     hookFunc    flags       len      width    x     y     */
      /* -------------------------------------------------------------------------------------------------------  */
      { FRM_STRING      ,cfg.QWKid              ,0          ,0          ,FRM_UPPER  ,8       ,9       ,18   ,2    }              ,
   };

   FormWindow w( 5, 
                 8, 
                 58, 
                 16, 
                 0x3F,
                 SHADOW | BRACKETS,
                 CHISEL_BORDER,
                 0x3B,
                 NULL,
                 0x31 );

   w.open();

   w.title( "QWK mail for callers", 0x3E );

   w << "\n QWK File Name :\n\n For callers who download their mail to read it\n offline.  Networks between boards: PB-X Settings,\n Networks, QWK.";

   w.define( frm, 
             1, 
             0x31,
             0x4E, 
             NULL, 
             sysQwkHelp );

   tsw_cursoron();
   w.process();
   tsw_cursoroff();
}


/*--] Code [-------------------------------------] main menu [-------------*/

/*
 * Routine   : editSystemParam()
 * Purpose   : edit system parameters
 * ------------------------------------------------------------------------
 * Parameters: None
 * Return    : None
 *
 */

void editSysParam()
{
   menu_item menuitems[]=
   {
      { 'P', 2 ,2, " Paths"           },
      { 'N', 2 ,2, " New Users"       },
      { 'S', 2 ,2, " Security"        },
      { 'Y', 2 ,2, " Yelling"         },
      { 'O', 9 ,9, " System Options"  },
      { 'F', 2 ,2, " File Transfer"   },
      { 'D', 2 ,2, " Display Options" },
      { 'I', 7 ,7, " Site Info"       },
      { 'Q', 2 ,2, " QWK for Callers" },
      { 'L', 7 ,7, " File List Format"},
      { 0  , 0 ,0, NULL               }
   };


   PopMenu menu( menuitems, 
                 0x1E,        // setFBColor( nBlack,  nWhite ), 
                 0x3E );      // setFBColor( hYellow, nMagenta ) );

   menu.open( 45, 
              5, 
              66, 
              16, 
              0x30,
              SHADOW | BRACKETS,
              CHISEL_BORDER,
              0x3F,
              NULL,
              0x38 );

   
   menu.title( "Options", 0x30 );

   for(;;)
   {
      tsw_showfooter( "Choose a System Option", BAR_COLOR);
      int choice = menu.process();

      if(choice<1)
         break;

      switch(choice)
      {
         case 1: editPaths    (); break;
         case 2: editUserParam(); break;
         case 3: editSecurity (); break;
         case 4: editYell     (); break;
         case 5: editGeneral  (); break;
         case 6: editTransfer (); break;
         case 7: editDisplay  (); break;
         case 8: editSite     (); break;
         case 9: editQwk      (); break;
         case 10:EditListColors();break;
      }
      commit_settings();
      if(choice == 8)                      // Site Info: pbxd's number of callers is the same number
      {
         PbxSettings st;
         st.load(syspath);
         if(st.numNodes != cfg.numnodes) { st.numNodes = cfg.numnodes; st.save(); }
      }
   }

}

/*---------------------------] END OF THE CODE [---------------------------*/
