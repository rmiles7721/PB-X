/*
 * pbxmain.cpp - ProBoard 2.22's main program (proboard.cpp main() and
 *               init()), as a function the PB-X node program calls
 *
 * Changes are marked PB-X.  The globals proboard.cpp defined are in
 * session.cpp.  exit_proboard() throws PbxExit instead of exiting, so
 * pbx_node_main() catches it, runs cleanup() (2.22 registered it with
 * atexit()) and returns the errorlevel.
 */
#define Use_MsgBase
#define Use_LinkedList
#define Use_Handlers

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <new>
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_rlogin.hpp"
#include "pbx_platform.h"
#include "session.hpp"

#ifdef _WIN32
#  include <direct.h>
#else
#  include <unistd.h>
#endif

static int  port = PORT_VALUE;
static bool cleanup_armed = FALSE;

bool do_modem(modem_response *);
extern "C" void cleanup();
void nomemory();

static void
init()
{
     //----------------------------  
     // JDR: REGISTRATION REFERENCE
     //----------------------------  
     
     if ( registered  ||
          max_node_count != 2 )
     {
          //-------------------------------------
          // Someone tampered with the .EXE file,
          // trying to hardcode these values
          //-------------------------------------

          //exit_proboard();
     }


     //CHECK_REG();


/*#ifdef KEY_NEEDED

     if ( ! registered )
     {
          LOG( "This version does not work in unregistered mode" );
      
          exit_proboard();
     }

#endif */


     //-------------------------------------  
     // Check the node count of this license
     //-------------------------------------  

     /*if ( registered )
     {
          if ( max_node_count != 0 )
          {
               //-----------------------------------------------------------  
               // We have a distinct node count.  Are we within our license?
               //-----------------------------------------------------------  

               if ( node_number > max_node_count )
               {
                    //-----------------  
                    // License exceeded
                    //-----------------  

                    fatalerror( form( "Node license exceeded.  Tried to load node %d (%d allowed)",
                                      (int) node_number,
                                      (int) max_node_count ) );

                    exit_proboard();
               }

          }
     }
     else
     {
          //--------------------------------------------------  
          // Unregistered version -- only allow two nodes max!
          //--------------------------------------------------  

          if ( node_number > MAX_UNREG_NODES )
          {
               fatalerror( form( "Unregistered versions cannot start more than %d nodes", MAX_UNREG_NODES ) );

               exit_proboard();
          }
     }*/


     if ( tsw_OS == OS_DESQVIEW ) 
     {
          desqview = TRUE;
     }


     timelog tl;


     tl.read();

     totalcalls = tl.totalcalls;


     File f;


     if ( f.open( FN_BINLOG_PB ) )
     {
          if ( f.len()  >=  sizeof( BinLog ) )
          {
               f.seek( f.len() - sizeof( BinLog ) );

               f.read( & lastcaller,  sizeof( lastcaller ) );
          }


          f.close();
     }


     event e;

     memset( & nextevent,
             0,
             sizeof( nextevent ) );


     if ( f.open( FileName( syspath, "EVENTS.PRO" ) ) )
     {
          for(;;)
          {
               if ( f.read( & e,  sizeof( e ) )  !=  sizeof( e ) )
               {
                    break;
               }

               if ( e.minutesleft()  <=  nextevent.minutesleft() )
               {
                    nextevent = e;
               }
          }
     }


     num_users  =  int( User::numUsers() );

  // user.gentops();
}


static void
node_main(int argc,char *argv[])
{
   File     f;
   long     baud=0;
   int      i;
   FileName fn;

   bool standalone = FALSE;


/*#ifdef SOFTWARE_EXPIRE

     if ( BetaTooOld() )
     {
          printf( "\nThis software expired on %02d/%02d/%04d.  Contact TeleGrafix Communications at:\n\n",
                  EXPIRE_MONTH,
                  EXPIRE_DAY,
                  EXPIRE_YEAR );

          printf( "   http://www.telegrafix.com/products/proboard\n\n" );
          
          printf( "to obtain the latest version.\7\n" );
          printf( "\n" );

          sleep( 5 );

          exit( 1 );
     }

#endif */


   org_videomode = getvideomode();
   org_numlines  = tsw_vsize;

   for(i=1;i<argc;i++)
      if(argv[i][0]=='-' || argv[i][0]=='/')
         switch(toupper(argv[i][1]))
         {
            case 'B':
               baud = atol(&argv[i][2]);
               break;

            case 'P':
               port = atoi(&argv[i][2])-1;
               break;

            case 'N': node_number = atoi(&argv[i][2]);
               break;

            case 'Q':
               quiet       = TRUE;
               tsw_shutup  = TRUE;
               break;

            case 'E':
               set43();
               break;

            case 'V':
               {
                  int mode = atoi(&argv[i][2]);
                  if(mode>=3 && mode<=255)
                     setvideomode(mode);
               }
               break;

            case 'X':
               use_ems = FALSE;
               break;

            case 'I':
               ignore_carrier = TRUE;
               break;

            case 'S':
               standalone = TRUE;
               break;

            case 'A':
               reliable = TRUE;
               break;

            case 'L':
               min_level = unsigned(atol(&argv[i][2]));
               break;

            case 'T':
               event_due = atoi(&argv[i][2]);
               break;

            default :
               // PB-X: options PB-X's own front end handles (pbx.cpp) are
               //       passed along too; ignore what isn't ProBoard's
               break;
         }


#if __OVERLAY__
   if(use_ems)
      _OvrInitEms(0, 0, 0);

   if(use_xms)
      _OvrInitExt(0 ,0   );
#endif

   syspath[0]='\0';

   if(getenv("PROBOARD"))
   {
      strcpy(syspath,getenv("PROBOARD"));
      append_backspace(syspath);
   }

   if(!syspath[0])
   {
      fn(argv[0]);
      fn.stripName();

      strcpy(syspath,fn);
      if(!syspath[0] && !getcwd(syspath, 79)) strcpy(syspath, ".");   // PB-X: bare "pbx"
      append_backspace(syspath);
   }

   strupr(syspath);
   pbx_set_data_dir(syspath);          // PB-X: <system>\DATA\ when it exists

   getcwd(mypath,59);
   append_backspace(mypath);

   check_exe(argv[0]);

   readconfig();

   if(pbx_debug_on())
   {
      std::string a;
      for(int k = 1; k < argc; k++) { a += ' '; a += argv[k]; }
      pbx_debug("node %d start: system %s, working folder %s, caller %s, args:%s", node_number, syspath, mypath,
                pbx_session_console ? pbx_session_console->peerAddress().c_str() : "?", a.c_str());
      if(pbx_session_console)       /* the connection (rlogin user fields can hold a password: not logged) */
         pbx_debug("connection: %s, socket %ld, screen %dx%d%s", pbx_session_console->protocol(),
                   long(pbx_session_console->socketHandle()), pbx_session_console->termCols(), pbx_session_console->termRows(),
                   pbx_session_console->rloginServerUser().empty() && pbx_session_console->rloginClientUser().empty() ? ""
                   : pbx_session_console->rloginTrusted() ? ", rlogin names given, trusted host" : ", rlogin names given");
   }

   if(!ReadLanguage(cfg.defaultLanguage))
   {
      fatalerror("Error reading default language files");
   }

   readconfig();

   FN_BINLOG_PB   (syspath,    "BINLOG.PB");
   FN_TIMELOG_PRO (syspath,    "TIMELOG.PRO" );
   FN_ONLINE_PRO  (syspath,    "ONLINE.PRO"  );
   FN_MSGAREAS_PRO(syspath,    "MESSAGES.PB" );
   FN_PVTFILES_PB (syspath,    "PVTFILES.PB ");

   std::set_new_handler(nomemory);        // PB-X: was _new_handler

   if(cfg.egamode) set43();

   // PB-X: the screen size came from the BIOS data area; PB-X's local
   //       screen is tsw_hsize x tsw_vsize (80 x 25)

   init();

   run_sdkfile("/I INIT");
   run_sdkfile("/I INIT_1");
   run_sdkfile("/I INIT_2");
   run_sdkfile("/I INIT_3");
   run_sdkfile("/I INIT_4");
   run_sdkfile("/I INIT_5");
   run_sdkfile("/I INIT_6");
   run_sdkfile("/I INIT_7");
   run_sdkfile("/I INIT_8");
   run_sdkfile("/I INIT_9");

   msgbase.add( squishMsgBase = new SquishMsgBase );
   msgbase.add( hudsonMsgBase = new HudsonMsgBase );
   msgbase.add( jamMsgBase    = new JamMsgBase    );

   pbx_session_active = TRUE;             // PB-X: a PEX now uses this session

   if(standalone)
   {
      modem_response response;
      CLEAR_OBJECT(response);

      response.baud = baud;
      response.port = port;

      if(do_modem(&response))
      {
         baud = response.baud;
         port = response.port;
      }
      else
      {
         fatalerror("Modem initialization failed");
      }

      if(!baud) port = -1;
   }
   else
   {
      if(port<0 && baud)
         port = 0;
   }

   SCREEN.clear();
   SCREEN.attrib(15);

   SCREEN.change(1,1,tsw_hsize,tsw_vsize-1);

   update_user_window();

   if(baud || cfg.loglocal) LOG("-----------------------------------------------------");

   if(port<0)
      io.init(0,0);
   else
      io.init(port,baud);

   if(baud)
      LOG("Incoming call at %ld bps",baud);
   else
      LOG("Local login");

   cleanup_armed = TRUE;                  // PB-X: was atexit(cleanup)

   timer.start(20);

   update_display();

   if(nextevent.minutesleft()<=5 || (event_due<=5 && event_due>=0))
   {
      if(showansascrip("EVENTDUE") == ANS_NOFILE)
         io << '\n' << S_EVENT_HAS_TO_RUN << "\n\xFF";

      LOG("Event has to run");

      sleep(2);
      exit_proboard();
   }

   show_intro();

   if(login()) exit_proboard();

   pbx_ask_invisible();                      // PB-X: PBX.INI [Login] InvisibleLevel
   if(!pbx_invisible) pbx_addon_event("logon", user.name);      // PB-X: add-ons (e.g. Telegram post)

   LOG(1,"Calling from %s - Level %u",user.city,user.level);

   {
      user_online uo;
      uo.write();
   }

   for(i=0;i<strlen(user.name) && user.name[i]!=' ';i++)
      user_firstname[i] = user.name[i];

   user_firstname[i]=0;

   limit[0].level        = user.level;
   limit[0].timelimit    = 20;
   limit[0].daily_klimit = 0;

   fn(syspath,"LIMITS.PRO");

   if(!f.open(fn))
      file_error("LIMITS.PRO");
   else
   {
      num_limits = f.read(limit,50*sizeof(limits))/sizeof(limits);

      if(!num_limits)
         num_limits++;

      f.close();
   }

   adjust_limits();

   if(nextevent.minutesleft() < event_due)
      event_due = nextevent.minutesleft();

   if(event_due<=5 && event_due>=0)
   {
      LOG("Event has to run");
      io << '\n' << S_EVENT_HAS_TO_RUN << "\n\xFF";
      sleep(2);
      exit_proboard();
   }

   if(event_due>=0 && timer.left()>event_due-5)
   {
      LOG("Time limit adjusted from %d to %d minutes" , timer.left() , event_due-5);
      time_removed = timer.left() - event_due + 5;
      timer.changeleft(event_due-5);

      io << "\n\n" << S_UPCOMING_EVENT << "\n\n";
      io << S_PRESS_ENTER_TO_CONTINUE << '\n';
   }

   if(pbx_debug_on())
      pbx_debug("login: user \"%s\" record %d (user.record %ld) level %u, sysop name \"%s\", msg area %d group %d, language \"%s\"",
                user.name, int(user_recnr), long(user.record), unsigned(user.level), cfg.sysopname, int(user.msgArea), int(user.msgGroup), user.language);
   // PB-X: an rlogin caller goes straight to the door, program or menu its
   //       terminal field names (xtrn=<MENU>_<KEY> or xtrn=<MENU>) with no
   //       logon screens; no code or an unknown one ends the call
   //       (docs/RLOGIN-DOORS.md)
   if(pbx_rlogin_session())
   {
      if(pbx_rlogin_run_door()) exit_proboard();
      menu_processor();
      return;
   }

   showansascrip("WELCOME");
   for(i=1;i<10;i++)
   {
      run_sdkfile(form("/I WELCOME%d",i));
      showansascrip(form("WELCOME%d",i));
   }

   run_sdkfile(form("/I SEC%u",user.level));
   showansascrip(form("SEC%u",user.level));

   switch(cfg.mailcheck)
   {
      case 2:
      {
         /*
         if(rip_mode)
         {
            rip_query("$COFF$");
            rip_query("$PHASER$");

            show_rip("_CHKMAIL");
         }
         else
         */
         {
            io << "\n" << S_CHECK_MAIL_PROMPT;
         }

         //if(rip_mode) io.show_remote = FALSE;
         bool resp = io.ask();
         //if(rip_mode) io.show_remote = TRUE;

         rip_query("$CON$");

         if(!resp) break;

         /*if(rip_mode) rip_reset();
                 else */io << '\n';
      }

      case 1:
         mailcheck();
         break;
   }

   rip_query("$CON$");

   io << '\n';

   showansascrip("NEWS");

   if(user.birthDate[0]==login_date[0] && user.birthDate[1]==login_date[1])
   {
      run_sdkfile("/I BIRTHDAY");
      showansascrip("BIRTHDAY");
   }

   menu_processor();
}


/* PB-X: run one node session; returns ProBoard's errorlevel */
int
pbx_node_main(int argc, char *argv[])
{
   int level = 0;

   try
   {
      node_main(argc, argv);
      exit_proboard();                   // menu_processor() returned
   }
   catch(const PbxExit& e)
   {
      level = e.level;
   }
   catch(const PbxFatal& e)
   {
      level = ERRLVL_FATALERR;
      if(pbx_debug_on()) pbx_debug("fatal error: %s", e.what());
   }

   if(cleanup_armed)
   {
      try { cleanup(); } catch(...) {}
   }
   if(pbx_debug_on())
      pbx_debug("node %d end: errorlevel %d, user \"%s\" record %d", node_number, level, user.name, int(user_recnr));

   try { pbx_addon_shutdown(); } catch(...) {}      // PB-X: add-ons finish their work

   return level;
}
