/*
 * dropfile.cpp - PB-X: door drop files
 *
 * ProBoard 2.22 wrote DORINFOx.DEF, DOOR.SYS and EXITINFO.BBS (shell.cpp
 * still does, as it did).  PB-X also writes, into the node's own
 * directory (<syspath>NODE<n>\, *U on a door's command line), every
 * other common drop file, so a door that wants one of them finds it:
 *
 *   DOOR32.SYS    DOOR32 (Mystic, EleBBS, Synchronet ...)
 *   DOOR.SYS      52-line GAP/DOOR.SYS
 *   DORINFO1.DEF  RBBS / QuickBBS / RemoteAccess
 *   CHAIN.TXT     WWIV
 *   CALLINFO.BBS  Wildcat 3
 *   PCBOARD.SYS + USERS.SYS   PCBoard 15
 *   SFDOORS.DAT   Spitfire
 *   DOORFILE.SR   Solar Realms
 *   TRIBBS.SYS    TriBBS
 *   GTUSER.BBS    GT Power (one line; GT19HOST.DOC, "GTUSER.BBS")
 *   DOORDROP.INI  named-value drop file (Synchronet's DOORDROP.INI 1.0)
 *
 * Field orders follow each format's documentation, with Synchronet's
 * xtrn_sec.cpp (GPLv2 or later) and pcbdefs.hpp (LGPL) as reference.
 * Passwords are never written: the fields are left empty.
 */
#include "extprog.hpp"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <string>

#include "proboard.hpp"
#include "session.hpp"
#include "dropfile.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include <algorithm>
#include <sys/stat.h>
#ifdef _WIN32
#  include <direct.h>
#endif
std::string pbx_userx_get(const std::string& key, const std::string& def);
void pbx_userx_set(const std::string& key, const std::string& value);

namespace {

/* the facts every format draws from */
struct Caller
{
   std::string name, alias, first, last, city, voice, data, comment;
   std::string bbs, sysop, sysopFirst, sysopLast;
   int  node, level, minutesLeft, rows, cols, recno, baud;
   long calls, uploads, downloads, kbUp, kbDown, kbToday, msgs, kbLimit;
   bool ansi, avt, rip, expert, sysopUser, local;
   char sex, protocol;
   Date birth, lastOn, expiry;
   Time lastTime, loginTime;
   intptr_t socket;
};

std::string mdy(const Date& d)            /* MM/DD/YY, as the formats want */
{
   if(!d.ok()) return "01/01/80";
   char b[12];
   snprintf(b, sizeof b, "%02d/%02d/%02d", d.month(), d.day(), d.year() % 100);
   return b;
}

std::string hhmm(const Time& t)
{
   char b[8];
   snprintf(b, sizeof b, "%02d:%02d", t.hour(), t.minute());
   return b;
}

void split(const std::string& full, std::string& first, std::string& rest)
{
   size_t sp = full.find(' ');
   first = full.substr(0, sp);
   rest  = sp == std::string::npos ? "" : full.substr(sp + 1);
}

Caller collect(int mode)
{
   Caller c;
   PbxConsole *con = pbx_session_console;

   c.name   = user.name;
   c.alias  = user.alias[0] ? user.alias : user.name;
   split(c.name, c.first, c.last);
   c.city   = user.city;
   c.voice  = user.voicePhone;
   c.data   = user.dataPhone;
   c.comment = user.comment;
   c.bbs    = cfg.bbsname;
   c.sysop  = cfg.sysopname;
   split(c.sysop, c.sysopFirst, c.sysopLast);

   c.node   = node_number;
   c.level  = user.level;
   c.minutesLeft = timer.left();
   c.rows   = user.screenLength ? user.screenLength : 24;
   c.cols   = con ? con->termCols() : 80;
   c.recno  = user_recnr + 1;                   /* drop files count from 1 */
   c.baud   = io.baud ? int(io.baud) : 38400;
   c.calls  = long(user.timesCalled);
   c.uploads = long(user.numUploads);
   c.downloads = long(user.numDownloads);
   c.kbUp   = long(user.kbUploaded);
   c.kbDown = long(user.kbDownloaded);
   c.kbToday = long(user.kbToday);
   c.kbLimit = download_limit;
   c.msgs   = long(user.msgsPosted);
   c.ansi   = ansi_mode != 0;
   c.avt    = avatar != 0;
   c.rip    = rip_mode != 0;
   c.expert = false;
   c.sysopUser = !stricmp(user.name, cfg.sysopname);
   c.sex    = user.sex == 1 ? 'M' : user.sex == 2 ? 'F' : '?';
   c.protocol = user.defaultProtocol ? char(user.defaultProtocol) : 'Z';
   c.birth  = user.birthDate;
   c.lastOn = user.lastDate;
   c.expiry = user.expDate;
   c.lastTime = user.lastTime;
   c.loginTime = login_time;
   c.socket = (mode == 1 && con) ? pbx_door_socket() : -1;   // PB-X: IPv4 bridge for IPv6 callers
   c.local  = c.socket == -1 && (!con || strcmp(con->protocol(), "local") == 0);
   return c;
}

/* a DOS path (C:\PB\...) as this system names it, for what doors read */
std::string native(const std::string& dos)
{
   char b[1024];
   pbx_host_path(dos.c_str(), b, sizeof b);
   return b;
}

FILE *create(const std::string& dir, const char *name, bool text = true)
{
   std::string p = dir + name;
   char native[1024];
   pbx_host_path(p.c_str(), native, sizeof native);
   return fopen(native, text ? "w" : "wb");
}

/* lines end in CR LF, as DOS doors expect, on every system */
void line(FILE *f, const std::string& s) { fputs(s.c_str(), f); fputs("\r\n", f); }
void line(FILE *f, long v)               { fprintf(f, "%ld\r\n", v); }

void doorsys(const std::string& dir, const Caller& c)
{
   FILE *f = create(dir, "DOOR.SYS", false);
   if(!f) return;
   line(f, c.local ? "COM0:" : "COM1:");
   line(f, c.baud); line(f, 8); line(f, c.node); line(f, c.baud);
   line(f, "Y"); line(f, "Y"); line(f, "Y"); line(f, "Y");
   line(f, c.name); line(f, c.city); line(f, c.voice); line(f, c.data);
   line(f, "X");                                      /* 14: password - never the real one; some doors
                                                         (Worldwide Programming) stop on an empty line */
   line(f, c.level); line(f, c.calls); line(f, mdy(c.lastOn));
   line(f, long(c.minutesLeft) * 60); line(f, c.minutesLeft);
   line(f, c.ansi ? "GR" : "NG");
   line(f, c.rows); line(f, c.expert ? "Y" : "N"); line(f, ""); line(f, 1);
   line(f, mdy(c.expiry)); line(f, c.recno); line(f, std::string(1, c.protocol));
   line(f, c.uploads); line(f, c.downloads); line(f, c.kbToday); line(f, c.kbLimit);
   line(f, mdy(c.birth)); line(f, native(syspath)); line(f, native(syspath)); line(f, c.sysop);
   line(f, c.alias); line(f, "00:00"); line(f, "Y");
   line(f, c.ansi ? "N" : "Y"); line(f, "Y"); line(f, 7); line(f, 0);
   line(f, mdy(c.lastOn)); line(f, hhmm(c.loginTime)); line(f, hhmm(c.lastTime));
   line(f, 32767); line(f, 0); line(f, c.kbUp); line(f, c.kbDown);
   line(f, c.comment); line(f, 0); line(f, c.msgs);
   fclose(f);
}

void door32(const std::string& dir, const Caller& c)
{
   FILE *f = create(dir, "DOOR32.SYS", false);
   if(!f) return;
   line(f, c.socket == -1 ? 0 : 2);              /* 0 local, 2 telnet */
   line(f, c.socket == -1 ? 0L : long(c.socket));
   line(f, c.baud);
   line(f, "PB-X " PBX_DROP_VERSION);
   line(f, c.recno);
   line(f, c.name);
   line(f, c.alias);
   line(f, c.level);
   line(f, c.minutesLeft);
   line(f, c.rip ? 3 : c.avt ? 2 : c.ansi ? 1 : 0);
   line(f, c.node);
   fclose(f);
}

void dorinfo(const std::string& dir, const Caller& c)
{
   FILE *f = create(dir, "DORINFO1.DEF", false);
   if(!f) return;
   std::string first, last;
   split(c.name, first, last);
   for(auto& ch : last) if(ch == ' ') ch = '_';
   std::string sl = c.sysopLast;
   for(auto& ch : sl) if(ch == ' ') ch = '_';
   line(f, c.bbs); line(f, c.sysopFirst); line(f, sl);
   line(f, c.local ? "COM0" : "COM1");
   line(f, std::to_string(c.baud) + " BAUD,N,8,1");
   line(f, 0); line(f, first); line(f, last); line(f, c.city);
   line(f, (c.ansi ? 1 : 0) + (c.avt ? 2 : 0));
   line(f, c.level); line(f, c.minutesLeft);
   fclose(f);
}

void chaintxt(const std::string& dir, const Caller& c)
{
   FILE *f = create(dir, "CHAIN.TXT", false);
   if(!f) return;
   time_t now = time(NULL);
   struct tm *t = localtime(&now);
   long onSecs = long(t->tm_hour) * 3600 + t->tm_min * 60 + t->tm_sec;
   long logon = long(c.loginTime.hour()) * 3600 + c.loginTime.minute() * 60 + c.loginTime.seconds();
   int age = c.birth.ok() ? Date(TODAY).age(c.birth) : 0;
   line(f, c.recno); line(f, c.alias); line(f, c.name); line(f, ""); line(f, age);
   line(f, std::string(1, c.sex)); line(f, 0); line(f, mdy(c.lastOn));
   line(f, c.cols); line(f, c.rows); line(f, c.level);
   line(f, 0); line(f, c.sysopUser ? 1 : 0); line(f, c.ansi ? 1 : 0); line(f, c.local ? 0 : 1);
   line(f, long(c.minutesLeft) * 60); line(f, native(syspath)); line(f, native(syspath));
   line(f, "NODE.LOG"); line(f, c.baud); line(f, c.local ? 0 : 1);
   line(f, c.bbs); line(f, c.sysop); line(f, logon);
   line(f, onSecs > logon ? onSecs - logon : 0);
   line(f, c.kbUp); line(f, c.uploads); line(f, c.kbDown); line(f, c.downloads); line(f, "8N1");
   fclose(f);
}

void callinfo(const std::string& dir, const Caller& c)
{
   FILE *f = create(dir, "CALLINFO.BBS", false);
   if(!f) return;
   time_t now = time(NULL);
   struct tm *t = localtime(&now);
   char nowHM[8], nowDate[20];
   snprintf(nowHM, sizeof nowHM, "%02d:%02d", t->tm_hour, t->tm_min);
   snprintf(nowDate, sizeof nowDate, "%02d/%02d/%02d", t->tm_mon + 1, t->tm_mday, t->tm_year % 100);
   line(f, c.alias); line(f, c.local ? 5 : 6); line(f, c.city); line(f, c.level);
   line(f, c.minutesLeft); line(f, c.ansi ? "COLOR" : "MONO"); line(f, ""); line(f, c.recno);
   line(f, long(c.minutesLeft) * 60); line(f, nowHM);
   line(f, std::string(nowHM) + " " + nowDate); line(f, "");
   line(f, 0); line(f, 0); line(f, c.kbToday); line(f, c.kbLimit); line(f, c.voice);
   line(f, mdy(c.lastOn) + " " + hhmm(c.lastTime));
   line(f, c.expert ? "EXPERT" : "NOVICE"); line(f, "All"); line(f, mdy(c.lastOn));
   line(f, c.calls); line(f, c.rows); line(f, 0); line(f, c.uploads); line(f, c.downloads);
   line(f, 8); line(f, c.local ? "LOCAL" : "REMOTE"); line(f, c.local ? "COM0" : "COM1");
   line(f, mdy(c.birth)); line(f, c.baud); line(f, "FALSE"); line(f, "Normal Connection");
   line(f, std::string(nowDate) + " " + nowHM); line(f, c.node); line(f, 0);
   fclose(f);
}

void sfdoors(const std::string& dir, const Caller& c)
{
   FILE *f = create(dir, "SFDOORS.DAT", false);
   if(!f) return;
   time_t now = time(NULL);
   struct tm *t = localtime(&now);
   long nowSecs = long(t->tm_hour) * 3600 + t->tm_min * 60 + t->tm_sec;
   long logon = long(c.loginTime.hour()) * 3600 + c.loginTime.minute() * 60 + c.loginTime.seconds();
   line(f, c.recno); line(f, c.alias); line(f, ""); line(f, c.first); line(f, c.baud);
   line(f, c.local ? 0 : 1); line(f, c.minutesLeft); line(f, nowSecs); line(f, native(dir));
   line(f, c.ansi ? "TRUE" : "FALSE"); line(f, c.level); line(f, c.uploads); line(f, c.downloads);
   line(f, time_limit); line(f, logon); line(f, 0); line(f, "FALSE"); line(f, "FALSE");
   line(f, "FALSE"); line(f, c.baud); line(f, "FALSE"); line(f, 0); line(f, 0);
   line(f, c.node); line(f, 0); line(f, 0); line(f, c.kbLimit * 1024L); line(f, c.kbToday * 1024L);
   line(f, c.kbUp); line(f, c.kbDown); line(f, c.voice); line(f, c.city);
   fclose(f);
}

void doorfilesr(const std::string& dir, const Caller& c)
{
   FILE *f = create(dir, "DOORFILE.SR", false);
   if(!f) return;
   line(f, c.alias); line(f, c.ansi ? 1 : 0); line(f, 1); line(f, c.rows);
   line(f, c.baud); line(f, c.local ? 0 : 1); line(f, c.minutesLeft); line(f, c.name);
   fclose(f);
}

void tribbs(const std::string& dir, const Caller& c)
{
   FILE *f = create(dir, "TRIBBS.SYS", false);
   if(!f) return;
   line(f, c.recno); line(f, c.name); line(f, ""); line(f, c.level);
   line(f, c.expert ? "Y" : "N"); line(f, c.ansi ? "Y" : "N"); line(f, c.minutesLeft);
   line(f, c.voice); line(f, c.city); line(f, mdy(c.birth)); line(f, c.node);
   line(f, c.local ? 0 : 1); line(f, c.local ? 0 : c.baud); line(f, c.baud);
   line(f, "Y"); line(f, "Y"); line(f, c.bbs); line(f, c.sysop); line(f, c.alias);
   fclose(f);
}

/* GTUSER.BBS - GT Power.  One line, fields separated by spaces
 * (GT19HOST.DOC, GT Power 19.00):
 *
 *   L 1st-Name Last-Name auth baud ANSI-opt last-on limit event time
 *
 * L        access level, one of 0-9 A-Z a-z, "0" highest.  ProBoard levels
 *          don't map onto GT's; the sysop gets "0" and everyone else "A".
 * Last     ";" when the caller has one name.  Spaces inside a name would
 *          shift every later field, so they become "_".
 * auth     GTPASSWD.BBS authorisations, comma separated.
 * baud     LOCAL for a local logon.  GT 19 writes DTE:DCE, older GT one
 *          number; a single number is read correctly by both kinds of door
 *          (Ted Harper's GTUSER unit splits on "," and falls back to one
 *          value), so that is what is written.
 * ANSI-opt ANSI, NOANSI or RIPSCRIP.
 * last-on  GT's own date form, e.g. 4-03-94.
 * limit    minutes left this call; event: minutes to the next event.
 * time     current time, HH:MM.
 */
std::string gtword(std::string s)
{
   for(char& ch : s) if(ch == ' ') ch = '_';
   return s;
}

void gtuser(const std::string& dir, const Caller& c)
{
   FILE *f = create(dir, "GTUSER.BBS", false);
   if(!f) return;

   std::string last = c.last.empty() ? ";" : gtword(c.last);
   std::string auth = c.sysopUser ? "UP,DN,PR,KL,MS,DR,SY,SH" : "UP,DN,PR,MS,DR";
   char baud[16];
   if(c.local) strcpy(baud, "LOCAL");
   else        snprintf(baud, sizeof baud, "%d", c.baud);
   const char *ansi = c.rip ? "RIPSCRIP" : c.ansi ? "ANSI" : "NOANSI";

   char last_on[16];
   if(c.lastOn.ok())
      snprintf(last_on, sizeof last_on, "%d-%02d-%02d", c.lastOn.month(), c.lastOn.day(), c.lastOn.year() % 100);
   else
      strcpy(last_on, "1-01-80");

   int event = nextevent.enabled ? nextevent.minutesleft() : 1440;
   if(event < 0) event = 1440;

   time_t now = time(NULL);
   struct tm *t = localtime(&now);

   fprintf(f, "%c %s %s %s %s %s %s %d %d %02d:%02d\r\n",
           c.sysopUser ? '0' : 'A', gtword(c.first.empty() ? c.name : c.first).c_str(), last.c_str(),
           auth.c_str(), baud, ansi, last_on, c.minutesLeft, event, t->tm_hour, t->tm_min);
   fclose(f);
}

/* ---- PCBOARD.SYS and USERS.SYS (binary, PCBoard 15) ---------------- */

#pragma pack(push, 1)
struct PcbSys
{
   char     Screen[2], PrintLog[2], PageBell[2], Alarm[2];
   char     SysopFlag;
   char     ErrorCorrected[2];
   char     GraphicsMode, UserNetStatus;
   char     ModemSpeed[5], CarrierSpeed[5];
   uint16_t UserRecNo;
   char     FirstName[15], Password[12];
   uint16_t LogonMinute;
   int16_t  TimeUsed;
   char     LogonTime[5];
   int16_t  PwrdTimeAllowed, MaxKBytesAllowed;
   char     Conference, ConfJoined[5], ConfScanned[5];
   int16_t  ConfAddTime, CreditMinutes;
   char     MultiLangExt[4];
   char     Name[25];
   int16_t  MinutesLeft;
   uint8_t  NodeNum;
   char     EventTime[5];
   char     EventActive[2], EventSlide[2];
   char     MemorizeNum[4];
   char     ComPortNumber, PackFlag;
   uint8_t  Reserve;
   int8_t   UseAnsi;
   int16_t  Country, CodePage;
   char     YesChar, NoChar;
   int8_t   Language;
   char     Reserve2[3];
   int8_t   RemoteDOS, RunningEvent, StopUploads;
   uint16_t Conference2;
};

struct PcbUsersHdr
{
   uint16_t Version;
   int32_t  RecNo;
   uint16_t SizeOfRec, NumOfAreas, NumOfBitFields, SizeOfBitFields;
   char     AppName[15];
   uint16_t AppVersion, AppSizeOfRec, AppSizeOfConfRec;
   int32_t  AppRecOffset;
   int8_t   Updated;
};

struct PcbUsersFixed
{
   char     Name[26], City[25], Password[13], BusDataPhone[14], HomeVoicePhone[14];
   uint16_t LastDateOn;
   char     LastTimeOn[6];
   int8_t   ExpertMode;
   char     Protocol;
   uint8_t  PackedFlags;
   uint16_t DateLastDirRead;
   int16_t  SecurityLevel;
   uint16_t NumTimesOn;
   uint8_t  PageLen;
   uint16_t NumUploads, NumDownloads;
   uint32_t DailyDnldBytes;
   char     UserComment[31], SysopComment[31];
   int16_t  ElapsedTimeOn;
   uint16_t RegExpDate;
   int16_t  ExpSecurityLevel;
   uint16_t LastConference;
   uint32_t ulTotDnldBytes, ulTotUpldBytes;
   int8_t   DeleteFlag;
   int32_t  RecNum;
   uint8_t  Flags;
   char     Reserved[8];
   uint32_t MsgsRead, MsgsLeft;
};
#pragma pack(pop)

static_assert(sizeof(PcbSys) == 144, "PCBOARD.SYS (PCBoard 15) is 144 bytes");

void abool(char *f, bool v)  { memcpy(f, v ? "-1" : " 0", 2); }

void spaced(char *f, size_t n, const std::string& s)   /* space padded, no NUL */
{
   memset(f, ' ', n);
   memcpy(f, s.data(), s.size() < n ? s.size() : n);
}

void nul(char *f, size_t n, const std::string& s)       /* NUL terminated */
{
   memset(f, 0, n);
   memcpy(f, s.data(), s.size() < n - 1 ? s.size() : n - 1);
}

/* PCBoard dates: days since 1 Jan 1900 */
uint16_t pcbJulian(const Date& d)
{
   if(!d.ok()) return 0;
   return uint16_t(long(d) - long(Date(1, 1, 1900)));
}

void pcboard(const std::string& dir, const Caller& c)
{
   PcbSys s;
   memset(&s, 0, sizeof s);
   abool(s.Screen, true); abool(s.PrintLog, false); abool(s.PageBell, false); abool(s.Alarm, false);
   s.SysopFlag = ' ';
   abool(s.ErrorCorrected, true);
   s.GraphicsMode = c.ansi ? 'Y' : 'N';
   s.UserNetStatus = 'A';
   spaced(s.ModemSpeed, 5, std::to_string(c.baud));
   spaced(s.CarrierSpeed, 5, std::to_string(c.baud));
   s.UserRecNo = uint16_t(c.recno);
   spaced(s.FirstName, 15, c.first);
   spaced(s.Password, 12, "");
   s.LogonMinute = uint16_t(c.loginTime.hour() * 60 + c.loginTime.minute());
   s.TimeUsed = int16_t(-timer.used());
   spaced(s.LogonTime, 5, hhmm(c.loginTime));
   s.PwrdTimeAllowed = int16_t(time_limit);
   s.MaxKBytesAllowed = int16_t(c.kbLimit > 32767 ? 32767 : c.kbLimit);
   memset(s.MultiLangExt, ' ', 4);
   spaced(s.Name, 25, c.name);
   s.MinutesLeft = int16_t(c.minutesLeft);
   s.NodeNum = uint8_t(c.node);
   spaced(s.EventTime, 5, "00:00");
   abool(s.EventActive, false); abool(s.EventSlide, false);
   s.ComPortNumber = c.local ? '0' : '1';
   s.PackFlag = ' ';
   s.UseAnsi = c.ansi ? 1 : 0;
   s.YesChar = 'Y'; s.NoChar = 'N';

   if(FILE *f = create(dir, "PCBOARD.SYS", false)) { fwrite(&s, sizeof s, 1, f); fclose(f); }

   struct { PcbUsersHdr h; PcbUsersFixed u; } r;
   memset(&r, 0, sizeof r);
   r.h.Version = 1530;
   r.h.RecNo = c.recno;
   r.h.SizeOfRec = sizeof r.u;
   nul(r.u.Name, sizeof r.u.Name, c.name);
   nul(r.u.City, sizeof r.u.City, c.city);
   nul(r.u.BusDataPhone, sizeof r.u.BusDataPhone, c.data);
   nul(r.u.HomeVoicePhone, sizeof r.u.HomeVoicePhone, c.voice);
   r.u.LastDateOn = pcbJulian(c.lastOn);
   nul(r.u.LastTimeOn, sizeof r.u.LastTimeOn, hhmm(c.lastTime));
   r.u.ExpertMode = c.expert ? 1 : 0;
   r.u.Protocol = c.protocol;
   r.u.SecurityLevel = int16_t(c.level);
   r.u.NumTimesOn = uint16_t(c.calls);
   r.u.PageLen = uint8_t(c.rows);
   r.u.NumUploads = uint16_t(c.uploads);
   r.u.NumDownloads = uint16_t(c.downloads);
   r.u.DailyDnldBytes = uint32_t(c.kbToday) * 1024u;
   nul(r.u.UserComment, sizeof r.u.UserComment, c.comment);
   r.u.ElapsedTimeOn = int16_t(timer.used());
   r.u.RegExpDate = pcbJulian(c.expiry);
   r.u.ulTotDnldBytes = uint32_t(c.kbDown) * 1024u;
   r.u.ulTotUpldBytes = uint32_t(c.kbUp) * 1024u;
   r.u.RecNum = c.recno;
   r.u.MsgsLeft = uint32_t(c.msgs);

   if(FILE *f = create(dir, "USERS.SYS", false)) { fwrite(&r, sizeof r, 1, f); fclose(f); }
}

/* ---- DOORDROP.INI ---------------------------------------------------- */

std::string clean(std::string s)        /* no control characters, trimmed */
{
   for(auto& ch : s) if((unsigned char)ch < 32 || (unsigned char)ch == 255) ch = (ch == 255 ? ' ' : '?');
   size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
   return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

void key(FILE *f, const char *k, const std::string& v, bool required = false)
{
   std::string s = clean(v);
   if(s.empty() && !required) return;
   fprintf(f, "%s=%s\r\n", k, s.empty() ? "?" : s.c_str());
}

void key(FILE *f, const char *k, long v) { fprintf(f, "%s=%ld\r\n", k, v); }

void doordrop(const std::string& dir, const Caller& c, int mode)
{
   FILE *f = create(dir, "DOORDROP.INI", false);
   if(!f) return;

   time_t now = time(NULL);
   char ft[40];
   strftime(ft, sizeof ft, "%Y-%m-%dT%H:%M:%S", localtime(&now));

   const char *comm = mode == 1 && c.socket != -1 ? "telnet"
                    : mode == 2 || c.local ? "local" : "stdio";

   fprintf(f, "; Written by PB-X " PBX_DROP_VERSION "\r\n");
   fprintf(f, "[file]\r\n");
   key(f, "FILE_TIME", ft, true);
   fprintf(f, "[system]\r\n");
   key(f, "SYS_SOFTWARE", "PB-X " PBX_DROP_VERSION, true);
   key(f, "SYS_VENDOR", "PBX");
   key(f, "SYS_VERSION", PBX_DROP_VERSION);
   key(f, "SYS_NAME", c.bbs, true);
   key(f, "SYS_OP", c.sysop, true);
   key(f, "SYS_NODE_NUM", c.node);
   key(f, "SYS_NODE_COUNT", cfg.numnodes > 0 ? cfg.numnodes : 1);
   key(f, "SYS_DATE_FORMAT", cfg.europe ? "dmy" : "mdy");
   fprintf(f, "[comm]\r\n");
   key(f, "COMM_TYPE", comm, true);
   key(f, "COMM_CHARSET", "CP437");
   if(strcmp(comm, "telnet") == 0) key(f, "COMM_HANDLE", long(c.socket));

   fprintf(f, "[user]\r\n");
   key(f, "USER_ALIAS", c.alias, true);
   key(f, "USER_NUMBER", c.recno);
   char ukey[48];
   snprintf(ukey, sizeof ukey, "%d-%02d%02d%04d", c.recno,
            user.firstDate.month(), user.firstDate.day(), user.firstDate.ok() ? user.firstDate.year() : 0);
   key(f, "USER_KEY", ukey, true);
   key(f, "USER_ROLE", c.sysopUser ? "sysop" : "user");
   key(f, "USER_REALNAME", c.name);
   key(f, "USER_LOCATION", c.city);
   if(c.birth.ok())
   {
      char b[16];
      snprintf(b, sizeof b, "%04d-%02d-%02d", c.birth.year(), c.birth.month(), c.birth.day());
      key(f, "USER_BIRTHDATE", b);
   }
   if(c.sex != '?') key(f, "USER_GENDER", std::string(1, c.sex));
   if(pbx_session_console)
   {
      key(f, "USER_IP", pbx_session_console->peerAddress());
      if(!c.local) key(f, "USER_PROTOCOL", pbx_session_console->protocol());
   }
   if(user.alias[0]) key(f, "USER_HANDLE", user.alias);

   fprintf(f, "[terminal]\r\n");
   key(f, "TERM_TYPE", c.avt ? "avatar" : c.ansi ? "ansi" : "dumb", true);
   key(f, "TERM_COLS", c.cols);
   /* the caller's own setting; on a narrow screen (a phone) the height it has now */
   const int live = pbx_session_console ? pbx_session_console->termRows() : 0;
   key(f, "TERM_ROWS", c.cols < 80 && live > 10 ? live : c.rows);
   if(c.rip) key(f, "TERM_RIP", "unknown");
   key(f, "TERM_CHARSET", "CP437");

   fprintf(f, "[session]\r\n");
   key(f, "TIME_LEFT", long(c.minutesLeft) * 60);
   key(f, "TEMP_DIR", native(dir));
   fclose(f);
}

} /* namespace */

/* PB-X: the node's drop file directory as a DOS path, <syspath>NODE<n>\
   (created), or pbx -T<dir>; pbx_node_dir_native() is the same as this
   system names it */
std::string pbx_drop_template;

std::string
pbx_node_dir()
{
   char d[300];
   if(!pbx_drop_template.empty())             /* e.g. C:\MYSTIC\TEMP# for doors set up for Mystic */
   {
      std::string t;
      for(char ch : pbx_drop_template)
         if(ch == '#') t += std::to_string(node_number); else t += ch;
      if(t.back() != '\\') t += '\\';
      snprintf(d, sizeof d, "%s", t.c_str());
   }
   else
      snprintf(d, sizeof d, "%sNODE%d\\", syspath, node_number);
   pbx_mkdir(d);
   return d;
}

/* mode: 0 = the door uses standard input/output, 1 = DOOR32 socket door,
   2 = nothing connected */
std::string
pbx_node_dir_native()
{
   std::string n = native(pbx_node_dir());
#ifndef _WIN32
   if(!n.empty() && n.back() != '/') n += '/';
#endif
   return n;
}

/* ---- Synchronet: XTRN.DAT ------------------------------------------------
   For doors made with its door kit (XSDK: Blackjack, Domain Poker, The Beast's
   Domain).  Layout: xtrn_sec.cpp and xsdk.c of Synchronet.  Those doors also
   read the list of nodes (NODE.DAB) and of user names (user\NAME.DAT): PB-X
   keeps both in DATA\SBBS.  A door finds XTRN.DAT by SBBSNODE=.  What it
   writes about the caller's credits (MODUSER.DAT) is added afterwards: PB-X
   keeps door credits per caller, 10,000,000 to begin with, so nobody runs out. */
static std::string sbbs_dir()
{
   std::string d = pbx_data_dir() ? pbx_data_dir() : syspath;
   if(!d.empty() && d.back() != '\\' && d.back() != '/') d += '\\';
   return d + "SBBS\\";
}

static void sbbs_node(const Caller& c, bool on)
{
   char p[1024];
   pbx_host_path((sbbs_dir() + "node.dab").c_str(), p, sizeof p);
   FILE *f = fopen(p, "r+b");
   if(!f) f = fopen(p, "w+b");
   if(!f) return;
   int nodes = cfg.numnodes > c.node ? cfg.numnodes : c.node;
   fseek(f, 0, SEEK_END);
   for(long n = ftell(f); n < nodes * 15L; n++) fputc(0, f);
   unsigned char r[15] = { 0 };                 /* status, errors, action, user, connection, misc, aux, extaux */
   if(on)
   {
      r[0] = 3;                                 /* in use */
      r[2] = 8;                                 /* running an external program */
      r[3] = (unsigned char)c.recno; r[4] = (unsigned char)(c.recno >> 8);
      r[5] = r[6] = 0xFF;                       /* telnet */
   }
   fseek(f, (c.node - 1) * 15L, SEEK_SET);
   fwrite(r, 1, sizeof r, f);
   fclose(f);
}

static void sbbs_name(const Caller& c)
{
   char p[1024];
   pbx_host_path((sbbs_dir() + "user\\name.dat").c_str(), p, sizeof p);
   FILE *f = fopen(p, "r+b");
   if(!f) f = fopen(p, "w+b");
   if(!f) return;
   std::string empty(25, char(3)), n = c.alias.substr(0, 25);
   fseek(f, 0, SEEK_END);
   for(long i = ftell(f) / 27; i < c.recno - 1; i++) { fseek(f, i * 27, SEEK_SET); fwrite((empty + "\r\n").data(), 1, 27, f); }
   n.resize(25, char(3));
   fseek(f, (c.recno - 1) * 27L, SEEK_SET);
   fwrite((n + "\r\n").data(), 1, 27, f);
   fclose(f);
}

static void xtrndat(const std::string& dir, const Caller& c)
{
   if(c.recno < 1 || c.node < 1) return;
   for(const char *s : { "", "user", "msgs" })
   {
      char p[1024];
      std::string d = sbbs_dir() + s;
      while(d.size() > 3 && d.back() == '\\') d.pop_back();
      pbx_host_path(d.c_str(), p, sizeof p);
#ifdef _WIN32
      _mkdir(p);
#else
      mkdir(p, 0775);
#endif
   }
   sbbs_node(c, true);
   sbbs_name(c);
   PbxSettings st;
   st.load(syspath);
   std::string id = st.get("JS", "QwkId", "PBX");
   std::string credits = pbx_userx_get("DoorCredits", "");
   if(credits.empty()) credits = "10000000";
   std::string base = native(sbbs_dir()), node = native(dir);
   {
      char p[1024];
      pbx_host_path((dir + "MODUSER.DAT").c_str(), p, sizeof p);
      remove(p);
#ifdef _WIN32
      _putenv(("SBBSNODE=" + node).c_str());
      _putenv(("SBBSNNUM=" + std::to_string(c.node)).c_str());
#else
      setenv("SBBSNODE", node.c_str(), 1);
      setenv("SBBSNNUM", std::to_string(c.node).c_str(), 1);
#endif
   }
   FILE *f = create(dir, "XTRN.DAT", false);
   if(!f) return;
   line(f, c.alias.substr(0, 25)); line(f, c.bbs); line(f, c.sysop); line(f, c.sysop);
   line(f, base); line(f, base); line(f, std::max(int(cfg.numnodes), c.node)); line(f, c.node);
   line(f, long(c.minutesLeft) * 60); line(f, c.ansi ? "Yes" : "No"); line(f, c.rows); line(f, credits);
   int level = c.sysopUser ? 99 : std::min(int(c.level), 89);          /* 90 and up is a sysop there */
   line(f, level); line(f, level); line(f, mdy(c.birth)); line(f, std::string(1, c.sex)); line(f, c.recno); line(f, c.voice);
   line(f, 0); line(f, 4); line(f, "3f8"); line(f, 38400); line(f, "Yes"); line(f, "Yes");   /* COM port 0: the socket, or the program's own screen */
   for(int i = 0; i < 6; i++) line(f, "");                             /* modem strings */
   line(f, 0); line(f, 0);                                             /* modem status address; other programs */
   for(int i = 0; i < 4; i++) line(f, "");                             /* flags, exemptions, restrictions */
   line(f, 0); line(f, ""); line(f, c.city); line(f, "");              /* expiry, address, place, postal code */
   line(f, ""); line(f, ""); line(f, 0); line(f, c.name.substr(0, 25)); line(f, 38400);
   line(f, base); line(f, base); line(f, node); line(f, id); line(f, 0);
   line(f, long(c.socket));
   fclose(f);
}

static void xtrndat_done(const std::string& dir)
{
   Caller c;
   c.node = node_number; c.recno = user_recnr + 1;
   if(c.recno < 1 || c.node < 1) return;
   sbbs_node(c, false);
   char p[1024], b[40] = "";
   pbx_host_path((dir + "MODUSER.DAT").c_str(), p, sizeof p);
   if(FILE *f = fopen(p, "r"))
   {
      long change = fgets(b, sizeof b, f) ? atol(b) : 0;
      fclose(f);
      remove(p);
      if(change)
      {
         PbxSettings st;
         st.load(syspath);
         std::string had = pbx_userx_get("DoorCredits", "");
         if(had.empty()) had = "10000000";
         long now = std::max(0L, atol(had.c_str()) + change);
         pbx_userx_set("DoorCredits", std::to_string(now));
         LOG(2, "Door credits: %ld, now %ld", change, now);
      }
   }
}

void
pbx_write_dropfiles(const std::string& dir, int mode)
{
   Caller c = collect(mode);
   doorsys(dir, c);
   door32(dir, c);
   dorinfo(dir, c);
   chaintxt(dir, c);
   callinfo(dir, c);
   pcboard(dir, c);
   sfdoors(dir, c);
   doorfilesr(dir, c);
   tribbs(dir, c);
   gtuser(dir, c);
   xtrndat(dir, c);
   doordrop(dir, c, mode);
}

void
pbx_remove_dropfiles(const std::string& dir)
{
   xtrndat_done(dir);
   static const char *names[] = { "DOOR.SYS", "DOOR32.SYS", "DORINFO1.DEF", "CHAIN.TXT",
                                  "CALLINFO.BBS", "PCBOARD.SYS", "USERS.SYS", "SFDOORS.DAT",
                                  "DOORFILE.SR", "TRIBBS.SYS", "GTUSER.BBS", "DOORDROP.INI", "XTRN.DAT" };
   for(const char *n : names)
   {
      char native[1024];
      pbx_host_path((dir + n).c_str(), native, sizeof native);
      remove(native);
   }
}
