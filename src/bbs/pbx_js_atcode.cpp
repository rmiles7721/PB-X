/*
 * pbx_js_atcode.cpp - PB-X: Synchronet @-codes for JavaScript output
 *
 * console.putmsg(), console.printfile() (unless P_NOATCODES) and
 * bbs.expand_atcodes()/bbs.atcode() replace Synchronet @-codes
 * (www.synchro.net/docs/atcodes.html) with ProBoard's values.
 *
 * Format suffixes: @CODE-L20@ (left, width 20), -R (right), -C (centre),
 * -Z (zero-padded number), -T (cut to the width), and the old @CODE|20@ /
 * @CODE>20@ forms.  Codes that act (CLS, PAUSE, BEEP, CRLF, CLR2EOL,
 * GOTOXY:x,y, HOME, PUSHXY/POPXY, DELAY:ms) become terminal output.
 * An unknown code is left as it is, as Synchronet does.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_MsgBase
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <thread>
#include <chrono>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_version.h"
#include "pbx_js_int.hpp"

#ifdef _WIN32
#  define strcasecmp _stricmp
#else
#  include <strings.h>
#endif

static std::string fmtTime(const char *f, time_t t = 0)
{
   if(!t) t = time(nullptr);
   char b[64];
   strftime(b, sizeof b, f, localtime(&t));
   return b;
}

static std::string dateOf(const Date& d)
{
   if(!d.day()) return "00/00/00";
   char b[16];
   snprintf(b, sizeof b, "%02d/%02d/%02d", d.month(), d.day(), d.year() % 100);
   return b;
}

/* the value of one code (no format suffix); false = unknown */
static bool atValue(const std::string& code, std::string& v)
{
   std::string c = code;
   for(char& ch : c) ch = char(toupper((unsigned char)ch));
   std::string alias = user.alias[0] ? user.alias : user.name;
   auto N = [&](long n) { v = std::to_string(n); return true; };
   auto S = [&](const std::string& s) { v = s; return true; };

   /* actions */
   if(c == "CLS" || c == "CLEAR") return S("\x01l");
   if(c == "PAUSE" || c == "MORE") return S("\x01p");
   if(c == "BEEP" || c == "BELL") return S("\a");
   if(c == "CRLF") return S("\r\n");
   if(c == "CLR2EOL" || c == "CLREOL") return S("\x01>");
   if(c == "CLRLINE") return S("\r\x01>");
   if(c == "CLR2EOS") return S("\x1b[J");
   if(c == "HOME") return S("\x01'");
   if(c == "PUSHXY") return S("\x1b[s");
   if(c == "POPXY") return S("\x1b[u");
   if(c == "NOPAUSE" || c == "POFF" || c == "PON" || c == "QUIET" || c == "HOT" || c == "RESETPAUSE") return S("");
   if(c.compare(0, 7, "GOTOXY:") == 0)
   {
      int x = 1, y = 1;
      sscanf(c.c_str() + 7, "%d,%d", &x, &y);
      return S("\x1b[" + std::to_string(y) + ";" + std::to_string(x) + "H");
   }
   if(c.compare(0, 6, "DELAY:") == 0)
   {
      io.flush();
      std::this_thread::sleep_for(std::chrono::milliseconds(atoi(c.c_str() + 6)));
      return S("");
   }
   if(c.compare(0, 4, "POS:") == 0) return S("\x1b[" + c.substr(4) + "G");

   /* the user */
   if(c == "ALIAS" || c == "USER" || c == "HANDLE" || c == "NAME" || c == "UN") return S(alias);
   if(c == "REALNAME" || c == "REAL") return S(user.name);
   if(c == "FIRST") { std::string a = alias; return S(a.substr(0, a.find(' '))); }
   if(c == "FIRSTREAL") { std::string a = user.name; return S(a.substr(0, a.find(' '))); }
   if(c == "LAST") { std::string a = alias; size_t s = a.rfind(' '); return S(s == std::string::npos ? "" : a.substr(s + 1)); }
   if(c == "USERNUM" || c == "UN#" || c == "USERID") return N(user_recnr + 1);
   if(c == "LOCATION" || c == "FROM" || c == "CITY") return S(user.city);
   if(c == "STATE") return S(user.state);
   if(c == "ZIP") return S(user.address3);
   if(c == "ADDR1") return S(user.address1);
   if(c == "ADDR2") return S(user.address2);
   if(c == "COMPANY") return S(user.company);
   if(c == "PHONE" || c == "HOMEPHONE") return S(user.voicePhone);
   if(c == "DATAPHONE") return S(user.dataPhone);
   if(c == "NOTE" || c == "MEMO" || c == "MEMO1") return S(user.comment);
   if(c == "SEX" || c == "GENDER") return S(user.sex == 1 ? "M" : user.sex == 2 ? "F" : "?");
   if(c == "BIRTH" || c == "BDATE") return S(dateOf(user.birthDate));
   if(c == "AGE") { Date t(TODAY); return N(user.birthDate.day() ? t.age(user.birthDate) : 0); }
   if(c == "SECURITY" || c == "SL" || c == "SEC" || c == "LEVEL") return N(user.level);
   if(c == "EXDATE" || c == "EXPDATE") return S(dateOf(user.expDate));
   if(c == "LOGONS" || c == "NUMTIMESON" || c == "CALLS" || c == "TCALLS") return N(user.timesCalled);
   if(c == "FIRSTON" || c == "FIRSTDATEON") return S(dateOf(user.firstDate));
   if(c == "LASTON" || c == "LASTDATEON") return S(dateOf(user.lastDate));
   if(c == "LASTTIMEON") { char b[8]; snprintf(b, sizeof b, "%02d:%02d", user.lastTime.hour(), user.lastTime.minute()); return S(b); }
   if(c == "MSGS" || c == "POSTS" || c == "MSGSLEFT") return N(user.msgsPosted);
   if(c == "UPS" || c == "UPFILES" || c == "ULS") return N(user.numUploads);
   if(c == "DOWNS" || c == "DLFILES" || c == "DLS") return N(user.numDownloads);
   if(c == "UPK" || c == "UPBYTES") return N(c == "UPK" ? long(user.kbUploaded) : long(user.kbUploaded) * 1024);
   if(c == "DOWNK" || c == "DLBYTES") return N(c == "DOWNK" ? long(user.kbDownloaded) : long(user.kbDownloaded) * 1024);
   if(c == "DTODAY" || c == "KTODAY") return N(user.kbToday);
   if(c == "CDT" || c == "CREDITS") return N(user.credit);
   if(c == "ROWS" || c == "TERMROWS") return N(user.screenLength ? user.screenLength : 24);
   if(c == "COLS" || c == "TERMCOLS") return N(user.screenWidth ? user.screenWidth : 80);
   if(c == "TERM" || c == "TERMTYPE") return S(ansi_mode ? "ANSI" : "TTY");
   if(c == "ANSI") return S(ansi_mode ? "On" : "Off");
   if(c == "IP" || c == "HOST" || c == "HOSTNAME" || c == "CID" || c == "CALLID")
      return S(pbx_session_console ? pbx_session_console->peerAddress() : "127.0.0.1");
   if(c == "CONN" || c == "CONNECT" || c == "PROTOCOL") return S("Telnet");
   if(c == "BPS" || c == "BAUD") return N(io.baud ? io.baud : 38400);

   /* time */
   if(c == "TLEFT" || c == "TIMELEFT" || c == "MINLEFT" || c == "LEFT") return N(timer.left());
   if(c == "TUSED" || c == "TIMEUSED") return N(timer.online());
   if(c == "TIMELIMIT" || c == "TLIMIT") return N(time_limit);
   if(c == "TIME" || c == "SYSTIME") return S(fmtTime("%I:%M %p"));
   if(c == "DATE" || c == "SYSDATE") return S(fmtTime("%m/%d/%y"));
   if(c == "TIMEZONE") return S(fmtTime("%Z"));
   if(c == "TIME_UTC") { time_t t = time(nullptr); char b[16]; strftime(b, sizeof b, "%H:%M", gmtime(&t)); return S(b); }
   if(c == "DATE_UTC") { time_t t = time(nullptr); char b[16]; strftime(b, sizeof b, "%m/%d/%y", gmtime(&t)); return S(b); }

   /* the system */
   if(c == "BBS" || c == "BOARDNAME") return S((char *)cfg.bbsname);
   if(c == "SYSOP") return S((char *)cfg.sysopname);
   if(c == "LOCATION_BBS") return S((char *)cfg.location);
   if(c == "NODE" || c == "NN") return N(node_number);
   if(c == "TNODES" || c == "TNODE" || c == "NODES") return N(cfg.numnodes);
   if(c == "VER" || c == "VERSION") return S(PBX_VERSION);
   if(c == "FULL_VER" || c == "VER_NOTICE") return S(std::string("PB-X v") + PBX_VERSION);
   if(c == "PLATFORM" || c == "OS_VER")
#ifdef _WIN32
      return S("Win32");
#else
      return S("Linux");
#endif
   if(c == "QWKID") return S("PBX");
   if(c == "JS_VER") return S("QuickJS");
   if(c == "COPYRIGHT") return S("Copyright PB-X contributors");

   /* areas */
   if(c == "SUB" || c == "SUBL" || c == "SMB_SUB" || c == "SN")
   {
      MsgArea ma;
      return S(ma.read(user.msgArea) ? std::string(ma.name) : "");
   }
   if(c == "DIR" || c == "DIRL" || c == "FILE_AREA" || c == "DN")
   {
      FileArea fa;
      return S(fa.read(user.fileArea) ? std::string(fa.name) : "");
   }
   if(c == "SUB#" || c == "SMB_SUB_NUM") return N(user.msgArea);
   if(c == "DIR#" || c == "FILE_DIR_NUM") return N(user.fileArea);
   return false;
}

/* one @...@ code with its format suffix */
static bool expandOne(const std::string& inner, std::string& out)
{
   std::string code = inner;
   char align = 0;
   int width = 0;
   bool trunc = false;
   /* -L20 / -R20 / -C20 / -Z5 / -T */
   size_t dash = code.find_last_of('-');
   if(dash != std::string::npos && dash > 0 && dash + 1 < code.size() && strchr("LRCZT", toupper((unsigned char)code[dash + 1])))
   {
      std::string sfx = code.substr(dash + 1);
      bool ok = true;
      for(size_t i = 1; i < sfx.size(); i++) if(!isdigit((unsigned char)sfx[i])) ok = false;
      if(ok)
      {
         align = char(toupper((unsigned char)sfx[0]));
         width = atoi(sfx.c_str() + 1);
         if(align == 'T') { trunc = true; align = 'L'; }
         code = code.substr(0, dash);
      }
   }
   /* |20 (left) and >20 (right), the old forms */
   size_t bar = code.find_first_of("|>");
   if(bar != std::string::npos && bar > 0 && bar + 1 < code.size() && isdigit((unsigned char)code[bar + 1]))
   {
      align = code[bar] == '|' ? 'L' : 'R';
      width = atoi(code.c_str() + bar + 1);
      code = code.substr(0, bar);
   }
   std::string v;
   if(!atValue(code, v)) return false;
   if(width > 0)
   {
      if(trunc || (int)v.size() > width) { if((int)v.size() > width) v.resize(size_t(width)); }
      int pad = width - (int)v.size();
      if(pad > 0)
      {
         if(align == 'R') v = std::string(size_t(pad), ' ') + v;
         else if(align == 'C') v = std::string(size_t(pad / 2), ' ') + v + std::string(size_t(pad - pad / 2), ' ');
         else if(align == 'Z') v = std::string(size_t(pad), '0') + v;
         else v += std::string(size_t(pad), ' ');
      }
   }
   out = v;
   return true;
}

std::string pbx_js_expand_atcodes(const std::string& s)
{
   std::string out;
   for(size_t i = 0; i < s.size(); i++)
   {
      if(s[i] != '@') { out += s[i]; continue; }
      size_t e = s.find('@', i + 1);
      if(e == std::string::npos || e == i + 1 || e - i > 64) { out += s[i]; continue; }
      std::string inner = s.substr(i + 1, e - i - 1);
      if(inner.find_first_of(" \r\n\t") != std::string::npos) { out += s[i]; continue; }
      std::string v;
      if(expandOne(inner, v)) { out += v; i = e; }
      else out += s[i];
   }
   return out;
}

/* bbs.atcode("NAME") - one code without @s; null if unknown */
bool pbx_js_atcode(const std::string& code, std::string& v)
{
   return expandOne(code, v);
}
