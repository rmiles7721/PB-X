/*
 * session.cpp - PB-X: globals and helper functions the ported ProBoard
 *               2.22 sources expect
 *
 * The globals are copied from 2.22's proboard.cpp (same names, types and
 * defaults).  The helpers (LOG, check_access, fatalerror ...) were in
 * source files that are not in the 2.22 archive, so they are written
 * fresh here.  Screen and keyboard go through pbx_session_console, so
 * whatever runs the code (the PEX host now, the full BBS later) decides
 * where output goes.
 */
#define Use_MsgBase

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#include "proboard.hpp"
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif
#include "session.hpp"
#include "pbx_platform.h"

/* ---- globals (from 2.22 proboard.cpp) ------------------------------- */

const char *pbx_log_month(int m)
{
   static const char *const n[] = { "???","Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" };
   return n[m >= 1 && m <= 12 ? m : 0];
}
char *months_short[]      = { (char *)"???",(char *)"Jan",(char *)"Feb",(char *)"Mar",(char *)"Apr",(char *)"May",(char *)"Jun",
                              (char *)"Jul",(char *)"Aug",(char *)"Sep",(char *)"Oct",(char *)"Nov",(char *)"Dec" };
char *days_short[]        = { (char *)"Mon",(char *)"Tue",(char *)"Wed",(char *)"Thu",(char *)"Fri",(char *)"Sat",(char *)"Sun" };
char *days_full[]         = { (char *)"Monday",(char *)"Tuesday",(char *)"Wednesday",(char *)"Thursday",
                              (char *)"Friday",(char *)"Saturday",(char *)"Sunday" };
char *date_formats[]      = { (char *)"MM/DD/YY",   (char *)"YY/MM/DD",   (char *)"DD/MM/YY",   NULL };
char *date_formats_long[] = { (char *)"MM/DD/YYYY", (char *)"YYYY/MM/DD", (char *)"DD/MM/YYYY", NULL };

long Message::lastIndex = 0;

bool chatflag       = FALSE;
bool noyell_flag    = FALSE;
bool password_ok    = FALSE;
bool desqview       = FALSE;
bool stopped        = FALSE;
bool quiet          = FALSE;
bool use_ems        = TRUE;
bool use_xms        = FALSE;
word max_node_count = 255;
bool menuchanged    = TRUE;
bool updatemenu     = TRUE;
bool reliable       = TRUE;
bool ignore_carrier = FALSE;
bool fatal          = FALSE;
bool no_hangup      = FALSE;
bool rip_detected   = FALSE;
bool sysop_next     = FALSE;

int  num_yells      = 0;
long totalcalls     = 0;
int  time_limit     = 0;
int  time_removed   = 0;
int  num_limits     = 0;
int  returnvalue    = 0;
int  display_mode   = 1;
int  event_due      = 10080;
byte org_videomode  = 0;
word org_numlines   = 0;
word min_level      = 0;
int  rip_screenlines= 0;
bool newFilesChecked = FALSE;

int  download_limit = 0;
int  download_delay = 0;
word free_download  = 0;
word upload_needed  = 0;

byte current_color;
BinLog lastcaller;
usertimer     timer;
limits        limit[50];
event         nextevent;
command_stack comstack;

Date login_date;
Time login_time;

bool echo_entered   = FALSE;
std::string pbx_msgtmp = "MSGTMP";      // PB-X: programs that work in the system folder take a name of their own
void pbx_own_msgtmp()
{
#ifdef _WIN32
   pbx_msgtmp = "MSGTMP." + std::to_string(_getpid());
#else
   pbx_msgtmp = "MSGTMP." + std::to_string(getpid());
#endif
}
bool net_entered    = FALSE;
bool registered     = TRUE;
int  num_users      = 0;
int  node_number    = 1;
int  pastFirstUse   = 31;

String S_PRESS_ENTER_TO_CONTINUE;
bool pbx_petscii = false;          // PB-X: PETSCII caller (pbx -PETSCII40 / -PETSCII80)

fossilio io;

char user_firstname[36] = "";
char mypath[64]         = "";
std::string pbx_host_sysdir;          // PB-X: system directory (host path), set by pbx
std::string pbx_node_workdir_dos;     // PB-X: the node's working directory, DOS form ("" = system dir)
char syspath[64]        = "";
char curmenu[9]         = "";
char page_reason[81]    = "";

User          user;
Config        cfg;

MarkedMsgList markedmsglist;

int user_recnr = -1;

FileName FN_BINLOG_PB;
FileName FN_TIMELOG_PRO;
FileName FN_ONLINE_PRO;
FileName FN_MSGAREAS_PRO;
FileName FN_PVTFILES_PB;

MsgBaseList msgbase;

MsgBase *squishMsgBase;
MsgBase *hudsonMsgBase;
MsgBase *jamMsgBase;

char *EMPTY_STRING = (char *)"";

/* ---- PB-X session control ------------------------------------------ */

PbxConsole *pbx_session_console = NULL;

static bool msgbasesOpen = false;
bool pbx_session_active = false;

/* What 2.22 readconfig() does to CONFIG.PRO after reading it (the
   language overrides and the first-use date stamp aside) */
void
pbx_normalize_config()
{
   if(!cfg.defaultLanguage[0])
      strcpy(cfg.defaultLanguage, "ENGLISH");

   append_backspace(cfg.txtpath);
   append_backspace(cfg.RIPpath);
   append_backspace(cfg.iconspath);
   append_backspace(cfg.mnupath);
   append_backspace(cfg.msgpath);
   append_backspace(cfg.uploadpath);
   append_backspace(cfg.pexpath);
   append_backspace(cfg.pvtuploadpath);
   append_backspace(cfg.nodelistdir);

   if(cfg.pwdchar == '\0') cfg.pwdchar = '#';

   /* PB-X: settings of the DOS version, no longer in pbxcfg */
   cfg.multiline    = TRUE;            /* files are always shared */
   cfg.fastmode     = TRUE;            /* larger read buffers */
   cfg.doswap       = FALSE;           /* no memory to swap out */
   cfg.IObuffersize = 512;             /* bytes sent to the caller at once */
}

void
pbx_session_start(const char *sysPath, long baud)
{
   if(pbx_session_active) return;
   pbx_session_active = true;

   strncpy(syspath, sysPath, sizeof syspath - 1);
   syspath[sizeof syspath - 1] = '\0';
   pbx_set_data_dir(syspath);          // PB-X: <system>\DATA\ when it exists
   pbx_move_logs();

   FN_BINLOG_PB   (syspath, "BINLOG.PB"   );
   FN_TIMELOG_PRO (syspath, "TIMELOG.PRO" );
   FN_ONLINE_PRO  (syspath, "ONLINE.PRO"  );
   FN_MSGAREAS_PRO(syspath, "MESSAGES.PB" );
   FN_PVTFILES_PB (syspath, "PVTFILES.PB" );

   pbx_normalize_config();
   pbx_set_old_user_dir(cfg.msgpath);                  // PB-X: the user files are in DATA
   _User::setDir(cfg.msgpath);
   if(pbx_session_console)
   {
      char s[200];
      snprintf(s, sizeof s, "PB-X session: system %s, message base %s", syspath, cfg.msgpath);
      pbx_session_console->log(5, s);
   }

   io.init(0, baud);
   if(!ReadLanguage(user.language[0] ? user.language : cfg.defaultLanguage))
      ReadLanguage(cfg.defaultLanguage);

   if(!msgbasesOpen)
   {
      msgbase.add( squishMsgBase = new SquishMsgBase );
      msgbase.add( hudsonMsgBase = new HudsonMsgBase );
      msgbase.add( jamMsgBase    = new JamMsgBase    );
      msgbasesOpen = true;
   }
}

void
pbx_session_end()
{
   if(msgbasesOpen)
   {
      MsgArea::close();
      msgbase.close();
   }
   io.cooldown();
}
