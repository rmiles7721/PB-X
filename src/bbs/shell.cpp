/*
 * shell.cpp - ProBoard 2.22's SHELL.CPP: running doors and other external
 *             programs (menu function 7 and everything that calls shell())
 *
 * PB-X: the DOS parts (swapshell, EMS test, environment segment, video
 * mode after the door) are replaced by pbx_run_program() (extprog.cpp),
 * which runs a native program and connects it to the caller.  Options
 * PB-X adds on the command line (2.22 had J, K and U free):
 *
 *   *J   DOOR32 door: it gets the caller's socket (DOOR32.SYS,
 *        DOORDROP.INI); without *J the door's standard input/output
 *        are the caller's terminal
 *   *U   the node's drop file directory, <syspath>NODE<n>\, where PB-X
 *        writes DOOR32.SYS, DOOR.SYS, DORINFO1.DEF, CHAIN.TXT,
 *        CALLINFO.BBS, PCBOARD.SYS/USERS.SYS, SFDOORS.DAT, DOORFILE.SR,
 *        TRIBBS.SYS and DOORDROP.INI (dropfile.cpp)
 *
 * DORINFOx.DEF, DOOR.SYS (*D) and EXITINFO.BBS are still written to
 * ProBoard's directory as 2.22 did.  *X *Y *W *1 *2 *H only meant
 * something under DOS and are accepted and ignored; *Z ran the command
 * through COMMAND.COM - every command now runs through the system's
 * shell (cmd.exe /C, /bin/sh -c).
 */
#define Use_MsgBase

#include "pbx_platform.h"
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_codes.hpp"
#include "session.hpp"
#include "extprog.hpp"
#include "dropfile.hpp"

static void write_dorinfo(int node,bool write_handle,bool write_avatar);
static void write_exitinfo1();
static void read_exitinfo1();
static void write_exitinfo2();
static void read_exitinfo2();
static void write_doorsys();

unsigned shell_windowed   = 0;
unsigned shell_updateline = 0;

static bool use_underscore;

void
shell(char *data)
{
 bool log            = TRUE;
 bool message        = TRUE;
 bool old_exitinfo   = FALSE;
 bool do_door_sys    = FALSE;
 bool suspend        = FALSE;
 bool sysop          = FALSE;
 bool no_io          = FALSE;
 bool doscmd         = FALSE;
 bool write_handle   = FALSE;
 bool write_avatar   = TRUE;
 bool door32         = FALSE;      // PB-X: *J

 use_underscore      = TRUE;

 int  dorinfo_node = node_number;

 String commandline;

 shell_windowed   = 0;
 shell_updateline = 0;

 bool flag = FALSE;

 for(;*data;data++)
    {
     if(*data=='*' && !flag)
       {
        flag = TRUE;
        continue;
       }

     if(flag)
       {                                       // PB-X uses J K U $ & +
       switch(toupper(*data))
         {
         case '*': commandline << '*';                            break;
         case '#': commandline << node_number;                    break;
         case 'A': write_handle = TRUE;                           break;
         case 'B': commandline << io.baud;                        break;
         case 'C': {                                           // PB-X: no COMSPEC on Linux
#ifdef _WIN32
                    commandline << (getenv("COMSPEC") ? getenv("COMSPEC") : "cmd.exe");
#else
                    commandline << (getenv("SHELL") ? getenv("SHELL") : "/bin/sh");
#endif
                   }                                              break;
         case 'D': do_door_sys = TRUE;                            break;
         case 'E': old_exitinfo = TRUE;                           break;
         case 'F': commandline << pbx_shell_word(user_firstname);                 break;
         case 'G': commandline << ((ansi_mode)?1:0);              break;
         case 'I': commandline << cfg.inactivity_time;            break;
         case 'J': door32 = TRUE;                                 break;   // PB-X
         case 'K': {                                           // PB-X: socket handle
                     intptr_t h = pbx_door_socket();          // the caller's, or an IPv4 bridge
                     if(h != -1)                               // a caller on a socket:
                     {
                        commandline << (long)h;
                        door32 = TRUE;                         // keep it inheritable, not bridged
                     }                                         // local: nothing (stdio)
                   }                                            break;
         case '+': {                                           // PB-X: SEXYZ's connection type
                     const char *how = pbx_session_console ? pbx_session_console->protocol() : "";
                     commandline << (!strcmp(how, "rlogin") || !strcmp(how, "ssh") ? "-raw" : "-telnet");
                   }                                            break;
         case 'L': {
                    String s(user.name);
                    int i;   // PB-X: was declared in for()
                    for(i=0;i<s.len();i++) if(s[i]==' ') break;
                    commandline << pbx_shell_word(&s[i+1]);
                   }                                              break;
         case 'M': {                                           // PB-X: host path
                     char b[1024]; pbx_host_path(mypath, b, sizeof b);
                     commandline << b;
                   }                                            break;
         case 'N': log = FALSE;                                   break;
         case 'O': {
                    FileArea fa;
                    if(!fa.read(user.fileArea))
                      {
                       user.fileArea = 1;
                       fa.read(1);
                      }
                    commandline << fa.filepath;
                   } break;
         case 'P': commandline << (io.port+1);                    break;
         case 'Q': message = FALSE;                               break;
         case 'R': commandline << user_recnr;                     break;
         case 'S': {                                           // PB-X: host path
                     char b[1024]; pbx_host_path(syspath, b, sizeof b);
                     commandline << b;
                   }                                            break;
         case 'T': commandline << timer.left();                   break;
         case 'U': commandline << (char *)pbx_node_dir_native().c_str(); break;   // PB-X
         case 'V': write_avatar = FALSE;                          break;
         case 'W': shell_windowed=1;                              break;
         case 'H': case 'X': case 'Y':                            break;   // DOS only
         case 'Z': doscmd = TRUE;                                 break;
         case '0': dorinfo_node = 1;                              break;
         case '1': shell_updateline=1;                            break;
         case '2': shell_updateline=tsw_vsize;                    break;
         case '!': suspend = TRUE;                                break;
         case '\\': sysop = TRUE;                                 break;
         case '=': no_io = TRUE;                                  break;
         case '_': use_underscore = FALSE;                        break;
         case '$': {                                           // PB-X: handle, '_' for ' ' (Mystic %U)
                     String h = user.alias[0] ? user.alias : user.name;
                     for(int i = 0; i < h.len(); i++) if(h[i] == ' ') h[i] = '_';
                     commandline << pbx_shell_word(h);
                   }                                              break;
         case '&': if(pbx_session_console)                     // PB-X: caller's IP address (Mystic %4)
                     commandline << pbx_session_console->peerAddress().c_str();
                   else
                     commandline << "127.0.0.1";
                   break;
         }

        flag = FALSE;
       }
      else
       {
        if(*data!=' ' || commandline.len()) commandline << *data;
       }
    }

 // PB-X: *Z (run through COMMAND.COM) - every command runs through the
 //       system's shell now
 (void)doscmd;

 if(log) LOG(1,"DOS SHELL: %s",(char *)commandline);

 if(sysop) io << '\n' << S_SYSOP_SHELLING << char(255);

 if(message) io << "\n\f" << S_LOADING << "\n\xFF";

 user_online uo;
 uo.setstatus(UO_SHELLING);

 pbx_debug_where = "before a DOS shell/door";
 if(password_ok && user_recnr >= 0 && user.write(FALSE))    // PB-X: not before the password (login.cpp)
   user.pbxDirty = 0;                                       // saved: what another program changes meanwhile stays

 write_taglist();

 FileArea::close();

 msgbase.close();

 display_mode = 1;

 const int scr_w = tsw_hsize, scr_h = tsw_vsize;         // PB-X: they follow the caller's window
 word *screenbuf=new word[scr_w*scr_h];
 tsw_gettext(screenbuf,1,1,scr_w,scr_h);

 // PB-X: no FOSSIL to release; send what is waiting before the door runs
 io.flush();

 write_dorinfo(dorinfo_node,write_handle,write_avatar);

 if(old_exitinfo)
   write_exitinfo1();
 else
   write_exitinfo2();

 if(do_door_sys) write_doorsys();

 // PB-X: and every other drop file, in the node's directory
 int run_mode = no_io ? PBX_RUN_LOCAL : door32 ? PBX_RUN_SOCKET : PBX_RUN_STDIO;
 std::string node_dir = pbx_node_dir();
 pbx_write_dropfiles(node_dir, run_mode);

 if(suspend) timer.suspend();

 // PB-X: doors and programs still start in the system directory (as before
 //       nodes got their own working directories), so commands like
 //       *SPBXCFG.EXE keep working
 returnvalue = pbx_run_program(commandline, run_mode, pbx_host_sysdir.empty() ? NULL : pbx_host_sysdir.c_str());

 if(returnvalue < 0)
   {
    LOG("PB-X: could not start \"%s\"", (char *)commandline);
    returnvalue = 0;
   }

 pbx_tapplus_event(PBX_TAP_DOOR);          // PB-X: TAP+ stopall after a door

 if(suspend) timer.restart();

 timer.clearinactivity();

 if(old_exitinfo)
   read_exitinfo1();
 else
   read_exitinfo2();

 // PB-X: (DOS: restore the video mode the program may have changed)

 SCREEN.moveCursor(0,0);

 read_taglist();

 msgbase.open();

 uo.setstatus(UO_BROWSING);

 tsw_puttext(screenbuf,1,1,scr_w,scr_h);

 timer.clearinactivity();

 if(rip_mode) io << "\r\r[2!";

 if(sysop) io << S_SYSOP_RETURNED_FROM_DOS << char(255);

 unlink(form("%sDORINFO%d.DEF",mypath,dorinfo_node));
 unlink(form("%sDOOR.SYS",mypath));
 unlink(form("%sEXITINFO.BBS",mypath));
 pbx_remove_dropfiles(node_dir);

 delete [] screenbuf;

 updatemenu = TRUE;
}

static void
write_dorinfo(int node,bool write_handle,bool write_avt)
{
 int i;

 File f(form("%sDORINFO%d.DEF",mypath,node),fmode_create | fmode_text);

 String sysopname (cfg.sysopname);
 String username  (user.name);
 String usercity  (user.city);
 String boardname (cfg.bbsname);

 if(write_handle) if(user.alias[0]) username = user.alias;

 sysopname.upperCase();
 username.upperCase();
 usercity.upperCase();
 boardname.upperCase();

 f << boardname << '\n';

 for(i=0;i<sysopname.len();i++)
   if(sysopname[i]==' ')
     {
      sysopname[i++] = '\0';
      break;
     }

 f << sysopname << '\n';

 if(sysopname[i])
   for(int j=0;j<strlen(&sysopname[i]);j++)
     f << char((sysopname[i+j]==' ' && use_underscore)? '_' : sysopname[i+j]);

 f << form("\nCOM%d\n%ld BAUD,N,8,1\n0\n",(io.baud)?(io.port+1):0,io.baud);

 for(i=0;i<username.len();i++)
   if(username[i]==' ')
     {
      username[i++] = '\0';
      break;
     }

 f << username << '\n';

 if(username[i])
   for(int j=0;j<strlen(&username[i]);j++)
     f << char((username[i+j]==' ' && use_underscore)? '_' : username[i+j]);

 f << form("\n%s\n",(char *)usercity);

 int graphics = (ansi_mode)?1:0;
 if(write_avt && (avatar || avtplus)) graphics += 2;

 f << form("%d\n%u\n%d\n",graphics,user.level,timer.left());
}

static void
write_doorsys()
{
 File f(form("%sDOOR.SYS",mypath),fmode_create | fmode_text);

 f << form("COM%d:\n",(io.baud)?(io.port+1):0);
 f << form("%ld\n8\n",io.baud);
 f << form("%d\n",node_number);
 f << form("%ld\nY\nN\nN\nN\n",io.baud);
 f << user.name << '\n';
 f << user.city << '\n';
 f << user.voicePhone << '\n';
 f << user.dataPhone << '\n';
 f << '\n';
 f << form("%u\n",user.level);
 f << form("%lu\n",user.timesCalled);
 f << user.lastDate.format("MM-DD-YY") << '\n';        // Y2K BUG!
 f << form("%ld\n",60L*timer.left());        
 f << form("%d\n",timer.left());
 if(ansi_mode)
   f << "GR\n";
 else
   f << "NG\n";
 f << form("%d\nN\n\n\n",user.screenLength);
 f << user.expDate.format("MM-DD-YY") << '\n';         // Y2K BUG!
 f << form("%d\n",user_recnr);
 f << (user.defaultProtocol ? form("%c\n",user.defaultProtocol) : "\n");
 f << form("%ld\n",user.numUploads);
 f << form("%ld\n",user.numDownloads);
 f << form("%ld\n",user.kbToday);
 f << form("%d\n",download_limit);
 f << user.birthDate.format("MM-DD-YY") << '\n';       // Y2K BUG!
 f << syspath << (pbx_data_dir() ? "DATA\\" : "") << '\n';     // PB-X: where the user file is (was the message folder)
 f << cfg.msgpath << '\n';
 f << cfg.sysopname << '\n';
 f << user.alias << '\n';
 f << nextevent.start.format("HH:MM") << '\n';         
 f << "N\nN\nY\n7\n0\n";
 f << user.lastDate.format("MM-DD-YY") << '\n';        // Y2K BUG!
 f << login_time.format("HH:MM") << '\n';
 f << user.lastTime.format("HH:MM") << '\n';
 f << "32768\n";
 f << "0\n";
 f << form("%ld\n",user.kbUploaded);
 f << form("%ld\n",user.kbDownloaded);
 f << user.comment << "\n0\n";
 f << form("%lu\n",user.msgsPosted);
}

static long
swapbits(long x)
{
 long y = 0;

 for(int i=0;i<32;i++) if(TESTBIT(x,long(i))) SETBIT(y,long(31-i));

 return y;
}

// PB-X: the records as the 16-bit original laid them out (int = 16 bits,
//       byte-packed), so EXITINFO.BBS has its RemoteAccess size
#pragma pack(push, 1)

struct exitinfo2
  {
   uint16_t BaudRate;

   int32_t     CallCount;             // Sysinfo record
   char     LastCaller[36];
   byte     Extra1[128];

   char     StartDate[9];          // Timelog record
   int16_t      BusyPerHour[24];
   int16_t      BusyPerDay[7];

   RA2_UsersBBS users_bbs;      //*// User record

   byte     EventStatus;           // Event record
   char     EventRunTime[6];
   byte     EventErrorLevel;
   byte     EventDays;
   byte     EventForced;
   char     EventLastTimeRun[9];

   uint8_t     NetMailEntered;
   uint8_t     EchoMailEntered;
   char     LoginTime[6];
   char     LoginDate[9];
   int16_t      TmLimit;
   int32_t     LoginSec;
   int16_t      UserRecNum;
   int16_t      ReadThru;
   int16_t      PageTimes;
   int16_t      DownLimit;
   char     TimeOfCreation[6];
   /*
   char     LogonPassword[16];  //*
   */
   uint32_t    LogonPasswordCRC;   //*
   byte     WantChat;
   int16_t      DeductedTime;
   char     MenuStack[50][9];
   byte     MenuPointer;

   RA2_UsersXiBBS usersxi_bbs;  //*// UsersXI record

   uint8_t     ErrorFreeConnect;
   uint8_t     SysopNext;

   byte     Extra4[209];

   char     PageReason[81];
   byte     StatusLine;
   char     LastCostMenu[9];
   uint16_t     MenuCostPerMin;
   uint8_t     DoesAVT;
   uint8_t     RIPmode;

   byte     extra5[86];
  };

struct exitinfo1
  {
   uint16_t BaudRate;
   int32_t     CallCount;
   char     LastCaller[36];
   byte     Extra1[128];
   char     StartDate[9];
   int16_t      BusyPerHour[24];
   int16_t      BusyPerDay[7];

   RA1_UsersBBS users_bbs;

   byte     EventStatus;
   char     EventRunTime[6];
   byte     EventErrorLevel;
   byte     EventDays;
   byte     EventForced;
   char     EventLastTimeRun[9];
   byte     NetMailEntered;
   byte     EchoMailEntered;
   char     LoginTime[6];
   char     LoginDate[9];
   int16_t      TmLimit;
   int32_t     LoginSec;
   int32_t     dummy;
   int16_t      UserRecNum;
   int16_t      ReadThru;
   int16_t      PageTimes;
   int16_t      DownLimit;
   char     TimeOfCreation[6];
   char     LogonPassword[16];
   byte     WantChat;
   int16_t      DeductedTime;
   char     MenuStack[50][9];
   byte     MenuPointer;

   RA1_UsersXiBBS usersxi_bbs;

   byte     ErrorFreeConnect;
   byte     SysopNext;
   byte     Extra4[309];
};

#pragma pack(pop)

// PB-X: RemoteAccess 1.x attribute bits (the macros were lost; values as
//       RA documents them and as pb_lib.cpp maps them for USERS.BBS)
const uint8_t RA1_UFLAG_DELETED  = 0x01;
const uint8_t RA1_UFLAG_CLRSCR   = 0x02;
const uint8_t RA1_UFLAG_MORE     = 0x04;
const uint8_t RA1_UFLAG_ANSI     = 0x08;
const uint8_t RA1_UFLAG_NOKILL   = 0x10;
const uint8_t RA1_UFLAG_IGNORE   = 0x20;
const uint8_t RA1_UFLAG_FSE      = 0x40;
const uint8_t RA1_UFLAG2_HOTKEYS = 0x01;
const uint8_t RA1_UFLAG2_AVATAR  = 0x02;
const uint8_t RA1_UFLAG2_HIDDEN  = 0x08;

static int time_adj;



static 
void write_exitinfo2()
{
     struct exitinfo2 *ei  =  new exitinfo2;


     memset( ei,
             0,
             sizeof( exitinfo2 ) );


     RA2_UsersPbBBS upb;

     memset( (void *) &upb, 0, sizeof upb );          // PB-X: toRa() compares with what is in it


     time_adj       = timer.used();
     user.timeUsed += time_adj;


     user.toRa( ei->users_bbs,
                ei->usersxi_bbs,
                upb );

     ei->BaudRate  = io.baud;
     ei->CallCount = totalcalls;


     strcpy( ei->LastCaller, lastcaller.name );
     c2pas(  ei->LastCaller );

     strcpy( ei->StartDate, "01-01-80" );
     c2pas(  ei->StartDate );


     ei->TmLimit     =  timer.left();
     ei->DownLimit   =  int( download_limit - user.kbToday );
     ei->UserRecNum  =  user_recnr;
     ei->LoginSec    =  3600L * login_time[ 0 ]  +  
                        60L   * login_time[ 1 ]  +  
                                login_time[ 2 ];      // PB-X: was [0] (the hour) again


     Date now(NOW);


     sprintf( ei->TimeOfCreation,
              "%02d:%02d",
              now[ 0 ],
              now[ 1 ] );

     c2pas( ei->TimeOfCreation );


     sprintf( ei->LoginTime,
              "%02d:%02d",
              login_time[ 0 ],
              login_time[ 1 ] );

     c2pas( ei->LoginTime );


     sprintf( ei->LoginDate,
              "%02d-%02d-%02d",
              login_date[ 0 ],
              login_date[ 1 ],
              login_date[ 2 ]  %  100 );               // Y2K FIXED!

     c2pas( ei->LoginDate );


     ei->PageTimes = num_yells;


     sprintf( ei->EventRunTime,
              "%02d:%02d",
              nextevent.start[ 0 ],
              nextevent.start[ 1 ] );

     c2pas( ei->EventRunTime );


     if ( nextevent.enabled ) 
     {
          ei->EventStatus = 1;
     }
     else 
     {
          ei->EventStatus = 2;
     }


     ei->EventErrorLevel = nextevent.errorlevel;


     if ( nextevent.enabled ) 
     {
          ei->EventDays = nextevent.days;
     }
     else 
     {
          ei->EventDays = 0;
     }


     strcpy( ei->EventLastTimeRun, "01-01-80" );
     c2pas(  ei->EventLastTimeRun );


     ei->NetMailEntered   =  ( net_entered  )  ? TRUE : FALSE;
     ei->EchoMailEntered  =  ( echo_entered )  ? TRUE : FALSE;

     ei->RIPmode  =  ! ! rip_mode;
     ei->DoesAVT  =  ! ! avatar;


     File f( form( "%sEXITINFO.BBS", mypath ),
                   fmode_create );

     f.write( ei,  sizeof( exitinfo2 ) );


     delete ei;
}

static void
write_exitinfo1()
{
 struct exitinfo1 *ei = new exitinfo1;

 memset(ei,0,sizeof(exitinfo1));

 ei->BaudRate  = io.baud;
 ei->CallCount = totalcalls;

 strcpy(ei->LastCaller,lastcaller.name);
 c2pas(ei->LastCaller);
 strcpy(ei->StartDate,"01-01-80");
 c2pas(ei->StartDate);

 ei->TmLimit    = timer.left();
 ei->LoginSec   = 3600L*login_time[0]+60L*login_time[1]+login_time[2];   // PB-X: was [0]
 ei->DownLimit  = int(download_limit-user.kbToday);
 ei->UserRecNum = user_recnr;

 Date now(NOW);
 sprintf(ei->TimeOfCreation,"%02d:%02d",now[0],now[1]);
 c2pas(ei->TimeOfCreation);
 sprintf(ei->LoginTime,"%02d:%02d",login_time[0],login_time[1]);
 c2pas(ei->LoginTime);
 sprintf(ei->LoginDate,"%02d-%02d-%02d",login_date[0],login_date[1],login_date[2] % 100);
 c2pas(ei->LoginDate);

 ei->PageTimes=num_yells;

 sprintf(ei->EventRunTime,"%02d:%02d",nextevent.start[0],nextevent.start[1]);
 c2pas(ei->EventRunTime);

 if(nextevent.enabled) ei->EventStatus = 1;
                  else ei->EventStatus = 2;

 ei->EventErrorLevel = nextevent.errorlevel;

 if(nextevent.enabled) ei->EventDays = nextevent.days;
                  else ei->EventDays = 0;

 strcpy(ei->EventLastTimeRun,"01-01-80");
 c2pas(ei->EventLastTimeRun);

 ei->NetMailEntered  = (net_entered)  ? TRUE : FALSE;
 ei->EchoMailEntered = (echo_entered) ? TRUE : FALSE;

 strcpy(ei->users_bbs.Name,user.name);
 strcpy(ei->users_bbs.Location,user.city);
 strcpy(ei->users_bbs.Password,user.passWord);
 strncpy(ei->users_bbs.DataPhone,user.dataPhone,12);
         ei->users_bbs.DataPhone[12]='\0';
 strncpy(ei->users_bbs.VoicePhone,user.voicePhone,12);
         ei->users_bbs.VoicePhone[12]='\0';
 strcpy(ei->usersxi_bbs.Handle,user.alias);
 strcpy(ei->usersxi_bbs.Comment,user.comment);
 strcpy(ei->usersxi_bbs.ForwardFor,user.forwardTo);

 sprintf(ei->usersxi_bbs.BirthDate,"%02d-%02d-%02d",user.birthDate[1],user.birthDate[0],user.birthDate[2] % 100);
 sprintf(ei->usersxi_bbs.FirstDate,"%02d-%02d-%02d",user.firstDate[1],user.firstDate[0],user.firstDate[2] % 100);
 sprintf(ei->usersxi_bbs.SubDate  ,"%02d-%02d-%02d",user.expDate[1],user.expDate[0],user.expDate[2] % 100);
 sprintf(ei->users_bbs  .LastDate ,"%02d-%02d-%02d",user.lastDate[1],user.lastDate[0],user.lastDate[2] % 100);
 sprintf(ei->users_bbs  .LastTime ,"%02d:%02d"     ,user.lastTime[0],user.lastTime[1]);

 ei->users_bbs.Security     = user.level        ;
 ei->users_bbs.NoCalls      = user.timesCalled  ;
 ei->users_bbs.Elapsed      = user.timeUsed     ;
 ei->users_bbs.Downloads    = user.numDownloads ;
 ei->users_bbs.DownloadsK   = user.kbDownloaded  ;
 ei->users_bbs.Uploads      = user.numUploads   ;
 ei->users_bbs.UploadsK     = user.kbUploaded    ;
 ei->users_bbs.MsgsPosted   = user.msgsPosted   ;
 ei->users_bbs.TodayK       = user.kbToday       ;
 ei->users_bbs.ScreenLength = user.screenLength  ;
 ei->users_bbs.Credit       = user.credit       ;
 ei->users_bbs.Pending      = user.pending      ;
 ei->users_bbs.LastRead     = user.highMsgRead ;

 for(int z=0;z<25;z++) ei->usersxi_bbs.CombinedInfo[z] = ((byte *)(&user.combinedBoards))[z];

 ei->users_bbs.Flags       = swapbits(*((long *)&user.aFlags));

 if(user.uFlags & UFLAG_DELETED) ei->users_bbs.Attribute |= RA1_UFLAG_DELETED;
 if(user.uFlags & UFLAG_CLEAR)   ei->users_bbs.Attribute |= RA1_UFLAG_CLRSCR;
 if(user.uFlags & UFLAG_PAUSE)   ei->users_bbs.Attribute |= RA1_UFLAG_MORE;
 if(user.uFlags & UFLAG_ANSI)    ei->users_bbs.Attribute |= RA1_UFLAG_ANSI;
 if(user.uFlags & UFLAG_NOKILL)  ei->users_bbs.Attribute |= RA1_UFLAG_NOKILL;
 if(user.uFlags & UFLAG_IGNORE)  ei->users_bbs.Attribute |= RA1_UFLAG_IGNORE;
 if(user.uFlags & UFLAG_FSED)    ei->users_bbs.Attribute |= RA1_UFLAG_FSE;

 if(user.uFlags & UFLAG_HIDDEN)  ei->users_bbs.Attribute2 |= RA1_UFLAG2_HIDDEN;
 if(user.uFlags & UFLAG_AVATAR)  ei->users_bbs.Attribute2 |= RA1_UFLAG2_AVATAR;

 if(user.uFlags & UFLAG_HOTKEYS) ei->users_bbs.Attribute2 |= RA1_UFLAG2_HOTKEYS;

 ei->usersxi_bbs.MsgArea  = user.msgArea & 0xFF;
 ei->usersxi_bbs.FileArea = user.fileArea & 0xFF;

 c2pas(ei->users_bbs.Name);
 c2pas(ei->users_bbs.Location);
 c2pas(ei->users_bbs.Password);
 c2pas(ei->users_bbs.DataPhone);
 c2pas(ei->users_bbs.VoicePhone);
 c2pas(ei->users_bbs.LastTime);
 c2pas(ei->users_bbs.LastDate);
 c2pas(ei->usersxi_bbs.Handle);
 c2pas(ei->usersxi_bbs.Comment);
 c2pas(ei->usersxi_bbs.BirthDate);
 c2pas(ei->usersxi_bbs.SubDate);
 c2pas(ei->usersxi_bbs.FirstDate);
 c2pas(ei->usersxi_bbs.ForwardFor);

 File f(form("%sEXITINFO.BBS",mypath),fmode_create);
 f.write(ei,sizeof(exitinfo1));
 delete ei;
}



static void
read_exitinfo2()
{
 struct exitinfo2 *ei = new exitinfo2;

 RA2_UsersPbBBS upb;

 /* PB-X: EXITINFO.BBS has only the RemoteAccess part of the user.  The rest goes
    through upb, and toRa() puts PB-X's own fields (email address, its mark,
    password) in it only when they are marked as changed: without that the
    caller had none of them after a door */
 memset(ei,0,sizeof(exitinfo2));
 memset((void *)&upb,0,sizeof upb);
 const uint8_t dirty = user.pbxDirty;
 user.pbxDirty = 0xFF;
 user.toRa(ei->users_bbs,ei->usersxi_bbs,upb);
 user.pbxDirty = dirty;

 memset(ei,0,sizeof(exitinfo2));

 File f(form("%sEXITINFO.BBS",mypath));
 if(f.read(ei,sizeof(exitinfo2)) != sizeof(exitinfo2))
   {
    user.timeUsed -= time_adj;              // PB-X: write_exitinfo2() added it
    delete ei;
    return;
   }
 f.close();

 num_yells = ei->PageTimes;

 unsigned oldlevel = user.level;

 user.fromRa(ei->users_bbs,ei->usersxi_bbs,upb);
 user.pbxDirty = dirty;                     // PB-X: what wasn't saved yet still isn't

 user.timeUsed -= time_adj;

 timer.changeleft(int(time_limit-timer.used()-user.timeUsed-time_removed));

 net_entered  = ei->NetMailEntered;
 echo_entered = ei->EchoMailEntered;     // PB-X: was net_entered (overwrote it)

 if(user.level != oldlevel) adjust_limits();

 delete ei;
}

static void
read_exitinfo1()
{
 struct exitinfo1 *ei = new exitinfo1;

 memset(ei,0,sizeof(exitinfo1));

 File f(form("%sEXITINFO.BBS",mypath));
 if(f.read(ei,sizeof(exitinfo1)) != sizeof(exitinfo1))
   {
    delete ei;
    return;
   }
 f.close();

 num_yells = ei->PageTimes;

 unsigned oldlevel = user.level;

 user.level = ei->users_bbs.Security;

 net_entered  = ei->NetMailEntered;
 echo_entered = ei->EchoMailEntered;     // PB-X: was net_entered (overwrote it)

 if(user.level != oldlevel) adjust_limits();

 delete ei;
}
