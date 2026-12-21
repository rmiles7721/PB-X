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
#include "session.hpp"

/* ---- globals (from 2.22 proboard.cpp) ------------------------------- */

char *months_short[]      = { (char *)"???",(char *)"Jan",(char *)"Feb",(char *)"Mar",(char *)"Apr",(char *)"May",(char *)"Jun",
                              (char *)"Jul",(char *)"Aug",(char *)"Sep",(char *)"Oct",(char *)"Nov",(char *)"Dec" };
char *days_short[]        = { (char *)"Mon",(char *)"Tue",(char *)"Wed",(char *)"Thu",(char *)"Fri",(char *)"Sat",(char *)"Sun" };
char *days_full[]         = { (char *)"Monday",(char *)"Tuesday",(char *)"Wednesday",(char *)"Thursday",
                              (char *)"Friday",(char *)"Saturday",(char *)"Sunday" };
char *date_formats[]      = { (char *)"MM/DD/YY",   (char *)"YY/MM/DD",   (char *)"DD/MM/YY",   NULL };
char *date_formats_long[] = { (char *)"MM/DD/YYYY", (char *)"YYYY/MM/DD", (char *)"DD/MM/YYYY", NULL };

/* declared static in struct Message; its definition isn't in the 2.22
   archive */
long Message::lastIndex = 0;

bool echo_entered   = FALSE;
bool net_entered    = FALSE;
bool registered     = TRUE;
int  num_users      = 0;
int  node_number    = 1;
int  pastFirstUse   = 31;

String S_PRESS_ENTER_TO_CONTINUE;
LanguageString *pb_lang = NULL;

fossilio io;

char user_firstname[36] = "";
char mypath[64]         = "";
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

   if(cfg.numnodes > 1) cfg.multiline = TRUE;

   if(cfg.IObuffersize < 1 || cfg.IObuffersize > 9999)
      cfg.IObuffersize = 1;
}

void
pbx_session_start(const char *sysPath)
{
   strncpy(syspath, sysPath, sizeof syspath - 1);
   syspath[sizeof syspath - 1] = '\0';

   FN_BINLOG_PB   (syspath, "BINLOG.PB"   );
   FN_TIMELOG_PRO (syspath, "TIMELOG.PRO" );
   FN_ONLINE_PRO  (syspath, "ONLINE.PRO"  );
   FN_MSGAREAS_PRO(syspath, "MESSAGES.PB" );
   FN_PVTFILES_PB (syspath, "PVTFILES.PB" );

   pbx_normalize_config();
   _User::setDir(cfg.msgpath);
   if(pbx_session_console)
   {
      char s[200];
      snprintf(s, sizeof s, "PB-X session: system %s, message base %s", syspath, cfg.msgpath);
      pbx_session_console->log(5, s);
   }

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
}

/* ---- logging and errors (not in the 2.22 archive) ------------------ */

static void
vlog(int level, const char *fmt, va_list v)
{
   char s[512];
   vsnprintf(s, sizeof s, fmt, v);
   if(pbx_session_console) pbx_session_console->log(level, s);
}

void LOG(char *fmt ...)            { va_list v; va_start(v, fmt); vlog(0, fmt, v); va_end(v); }   /* 2.22: level 0 */
void LOG(int level, char *fmt ...) { va_list v; va_start(v, fmt); vlog(level, fmt, v); va_end(v); }

char *
dos_error_message(int err)
{
   return strerror(err);
}

void
fatalerror(char *s)
{
   LOG((char *)"FATAL ERROR: %s", s);
   throw PbxFatal(s);
}

void
file_error(char *fn, int err)
{
   char s[300];
   snprintf(s, sizeof s, "Error accessing %s (%s)", fn, err ? strerror(err) : "not found");
   LOG((char *)"%s", s);
   throw PbxFatal(s);
}

void
file_error(int fn, int err)
{
   char s[64];
   snprintf(s, sizeof s, "file #%d", fn);
   file_error(s, err);
}

void
exit_proboard(int level)
{
   throw PbxExit(level);
}

/* ---- from 2.22 MISC.CPP --------------------------------------------- */

char *
strstrl(char *s, char *f)
{
   int lf = int(strlen(f));
   int l  = int(strlen(s)) - lf + 1;

   for(int i = 0; i < l; i++)
      if(!memicmp(&s[i], f, lf))
         return &s[i];

   return NULL;
}

/* ---- access checks --------------------------------------------------- */

/* Same rule as 2.22 MISC.CPP: the user's level must be at least 'level', the user must have every
   flag in 'flags' and none of the flags in 'flagsNot'. */
int
check_access(unsigned level, AccessFlags flags, AccessFlags flagsNot)
{
   dword have = dword(user.aFlags);

   if(user.level < level)                     return 0;
   if((have & dword(flags)) != dword(flags))  return 0;
   if(have & dword(flagsNot))                 return 0;

   return 1;
}

int
check_access(unsigned level, AccessFlags flags)
{
   AccessFlags none;
   none = 0;
   return check_access(level, flags, none);
}

/* ---- fossilio: the 2.22 I/O object, routed to the PB-X console ------- */

fossilio::~fossilio() {}

void fossilio::flush() { if(pbx_session_console) pbx_session_console->flush(); }

fossilio&
fossilio::operator<<(char c)
{
   /* char(0xFF) is ProBoard's "flush now" marker */
   if(pbx_session_console && byte(c) != 0xFF) pbx_session_console->out(std::string(1, c));
   return *this;
}

fossilio&
fossilio::operator<<(char *s)
{
   if(pbx_session_console && s) pbx_session_console->out(s);
   return *this;
}

byte
fossilio::wait()
{
   return pbx_session_console ? byte(pbx_session_console->waitKey()) : 0;
}

void fossilio::fullcolor(byte c) { if(pbx_session_console) pbx_session_console->fullColor(c); }
void fossilio::clreol()          { if(pbx_session_console) pbx_session_console->clrEol(); }
void fossilio::move(int x, int y){ if(pbx_session_console) pbx_session_console->gotoXY(x, y); }
