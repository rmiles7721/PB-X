/*
 * pbx_js_user.cpp - PB-X: the User class for JavaScript
 *
 * new User(number) is a live view of a ProBoard user record (USERS.BBS /
 * USERSPB.BBS ...): reading a property reads the record, setting one writes
 * it.  The global `user` is the caller's own record; for that one the node's
 * copy in memory is used (ProBoard saves it when the caller leaves), so a
 * change is seen by the rest of the session at once.
 *
 * Properties as Synchronet's (js_user.cpp): the main ones, plus
 * user.stats.*, user.security.*, user.limits.*.  ProBoard has no fields for
 * some (netmail address, e-mail, QWK settings, ...): those read as "" / 0
 * and setting them does nothing.  compare_ars() understands the usual
 * Synchronet ARS words: LEVEL ($L), FLAG ($F), AGE ($A), SYSOP ($S),
 * NODE ($N), USER ($U), TIME ($T, minutes left), with NOT / !, AND / &,
 * OR / | and brackets.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_MsgBase
#include <string>
#include <vector>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_js_int.hpp"

#ifdef _WIN32
#  define strcasecmp _stricmp
#else
#  include <strings.h>
#endif

static JSClassID g_userClass = 0;

struct JsUser { long rec; int part; };          /* part: 0 main, 1 stats, 2 security, 3 limits */

/* the record: the caller's own is the node's live copy */
static bool loadUser(long rec, User& u, bool& live)
{
   live = rec == user_recnr;
   if(live) { u = user; return true; }
   return rec >= 0 && u.read(rec);
}

static void storeUser(long rec, User& u)
{
   if(rec == user_recnr) { user = u; return; }
   u.write(FALSE);
}

static const limits *limitFor(unsigned level)
{
   const limits *best = nullptr;
   for(int i = 0; i < num_limits; i++)
      if(limit[i].level <= level && (!best || limit[i].level > best->level)) best = &limit[i];
   return best;
}

static time_t dateTime(const Date& d, const Time *t = nullptr)
{
   if(!d.day()) return 0;
   struct tm tm = {};
   tm.tm_mday = d.day(); tm.tm_mon = d.month() - 1; tm.tm_year = d.year() - 1900;
   if(t) { tm.tm_hour = t->hour(); tm.tm_min = t->minute(); tm.tm_sec = t->seconds(); }
   tm.tm_isdst = -1;
   return mktime(&tm);
}

static void setDate(Date& d, time_t t)
{
   if(t <= 0) { d.set(0, 0, 0); return; }
   struct tm *tm = localtime(&t);
   d.set(tm->tm_mday, tm->tm_mon + 1, tm->tm_year + 1900);
}

static uint32_t flagsBits(AccessFlags f)
{
   uint32_t v = 0;
   for(int i = 1; i <= 32; i++) if(f.getflag(i)) v |= 1u << (i - 1);
   return v;
}

static bool isSysop(const User& u)
{
   return !strcasecmp(u.name, (char *)cfg.sysopname) || (u.alias[0] && !strcasecmp(u.alias, (char *)cfg.sysopname));
}

/* ------------------------------------------------------------------ */
/* properties                                                          */
/* ------------------------------------------------------------------ */

enum
{
   /* main */
   P_NUMBER, P_ALIAS, P_NAME, P_HANDLE, P_LANG, P_NOTE, P_IP, P_HOST, P_COMPUTER, P_COMMENT, P_NETMAIL, P_EMAIL,
   P_ADDRESS, P_LOCATION, P_ZIP, P_PHONE, P_BIRTH, P_BYEAR, P_BMONTH, P_BDAY, P_AGE, P_CONNECTION, P_MODEM,
   P_ROWS, P_COLS, P_GENDER, P_CURSUB, P_CURDIR, P_CURXTRN, P_EDITOR, P_SHELL, P_SETTINGS, P_QWK, P_CHAT, P_MAILSET,
   P_TMPEXT, P_NEWFILE, P_NEWSCAN, P_PROTOCOL, P_LOGONTIME, P_CACHED, P_IS_SYSOP, P_IS_GUEST, P_IS_ACTIVE,
   /* stats */
   S_LASTON = 100, S_FIRSTON, S_LOGONS, S_LOGONS_TODAY, S_TIMEON, S_TIMEON_TODAY, S_TIMEON_LAST, S_POSTS, S_EMAILS,
   S_FEEDBACKS, S_EMAIL_TODAY, S_POSTS_TODAY, S_BYTES_DL_TODAY, S_FILES_DL_TODAY, S_BYTES_UL, S_FILES_UL, S_BYTES_DL,
   S_FILES_DL, S_CPS, S_LEECH, S_MAIL_WAITING, S_READ_MAIL, S_UNREAD_MAIL, S_SPAM, S_MAIL_PENDING,
   /* security */
   X_PASSWORD = 200, X_PWDATE, X_LEVEL, X_FLAGS1, X_FLAGS2, X_FLAGS3, X_FLAGS4, X_EXEMPT, X_RESTRICT, X_CREDITS,
   X_FREECRED, X_MINUTES, X_EXTRA, X_EXPIRE, X_DELETE,
   /* limits */
   L_TIME_LOGON = 300, L_TIME_DAY, L_LOGONS_DAY, L_LINES, L_EMAIL_DAY, L_POSTS_DAY, L_FREECRED_DAY, L_DL_DAY,
};

static JSValue userGet(JSContext *ctx, JSValueConst this_val, int, JSValueConst *, int magic)
{
   JsUser *ju = (JsUser *)JS_GetOpaque2(ctx, this_val, g_userClass);
   if(!ju) return JS_EXCEPTION;
   User u;
   bool live;
   if(!loadUser(ju->rec, u, live)) return JS_UNDEFINED;
   auto S = [&](const std::string& s) { return JS_NewString(ctx, s.c_str()); };
   auto N = [&](double v) { return JS_NewFloat64(ctx, v); };
   const limits *lim = limitFor(u.level);
   std::string alias = u.alias[0] ? u.alias : u.name;
   switch(magic)
   {
      case P_NUMBER:   return N(ju->rec + 1);
      case P_ALIAS: case P_HANDLE: return S(alias);
      case P_NAME:     return S(u.name);
      case P_LANG:     return S(u.language);
      case P_NOTE:     return S(u.company);
      case P_IP: case P_HOST:
         return S(live && pbx_session_console ? pbx_session_console->peerAddress() : "");
      case P_COMPUTER: return S("");
      case P_COMMENT:  return S(u.comment);
      case P_NETMAIL: case P_EMAIL: return S(u.forwardTo);
      case P_ADDRESS:  return S(u.address1);
      case P_LOCATION: return S(u.city);
      case P_ZIP:      return S(u.address3);
      case P_PHONE:    return S(u.voicePhone[0] ? u.voicePhone : u.dataPhone);
      case P_BIRTH:
      {
         char b[16];
         if(!u.birthDate.day()) return S("");
         snprintf(b, sizeof b, "%04d%02d%02d", u.birthDate.year(), u.birthDate.month(), u.birthDate.day());
         return S(b);
      }
      case P_BYEAR:  return N(u.birthDate.day() ? u.birthDate.year() : 0);
      case P_BMONTH: return N(u.birthDate.month());
      case P_BDAY:   return N(u.birthDate.day());
      case P_AGE:    { Date today(TODAY); return N(u.birthDate.day() ? today.age(u.birthDate) : 0); }
      case P_CONNECTION: return S(live ? "Telnet" : "");
      case P_MODEM:  return S(live ? "Telnet" : "");
      case P_ROWS:   return N(u.screenLength ? u.screenLength : 24);
      case P_COLS:   return N(u.screenWidth ? u.screenWidth : 80);
      case P_GENDER: return S(u.sex == 1 ? "M" : u.sex == 2 ? "F" : "?");
      case P_CURSUB: return S(std::to_string(u.msgArea));
      case P_CURDIR: return S(std::to_string(u.fileArea));
      case P_CURXTRN: return S("");
      case P_EDITOR: case P_SHELL: return S("");
      case P_SETTINGS:                                  /* only what the terminal has; another user: as in the record */
         return N(pbx_js_term_flags(live ? ansi_mode : (u.uFlags & UFLAG_ANSI) != 0, live && rip_mode, (u.uFlags & UFLAG_NOIBM) != 0));
      case P_QWK: case P_CHAT: case P_MAILSET: return N(0);
      case P_TMPEXT: return S("zip");
      case P_NEWFILE: return N((double)dateTime(u.lastNewFilesCheck));
      case P_NEWSCAN: return N((double)dateTime(u.lastDate, &u.lastTime));
      case P_PROTOCOL: { char p[2] = { char(u.defaultProtocol ? u.defaultProtocol : ' '), 0 }; return S(p); }
      case P_LOGONTIME: return N(live ? (double)dateTime(login_date, &login_time) : (double)dateTime(u.lastDate, &u.lastTime));
      case P_CACHED: return JS_TRUE;
      case P_IS_SYSOP: return JS_NewBool(ctx, isSysop(u));
      case P_IS_GUEST: return JS_FALSE;
      case P_IS_ACTIVE: return JS_TRUE;

      case S_LASTON:  { Date d; Time t; int c; pbx_shown_last_call(u, u.record, d, t, c); return N((double)dateTime(d, &t)); }
      case S_FIRSTON: return N((double)dateTime(u.firstDate));
      case S_LOGONS:  { Date d; Time t; int c; pbx_shown_last_call(u, u.record, d, t, c); return N(c); }
      case S_LOGONS_TODAY: return N(1);
      case S_TIMEON:  return N(u.totalTimeUsed);
      case S_TIMEON_TODAY: return N(u.timeUsed + (live ? timer.online() : 0));
      case S_TIMEON_LAST: return N(live ? timer.online() : 0);
      case S_POSTS:   return N(u.msgsPosted);
      case S_EMAILS: case S_FEEDBACKS: case S_EMAIL_TODAY: case S_POSTS_TODAY: return N(0);
      case S_BYTES_DL_TODAY: return N(double(u.kbToday) * 1024);
      case S_FILES_DL_TODAY: return N(0);
      case S_BYTES_UL: return N(double(u.kbUploaded) * 1024);
      case S_FILES_UL: return N(u.numUploads);
      case S_BYTES_DL: return N(double(u.kbDownloaded) * 1024);
      case S_FILES_DL: return N(u.numDownloads);
      case S_CPS: case S_LEECH: return N(0);
      case S_MAIL_WAITING: case S_READ_MAIL: case S_UNREAD_MAIL: case S_SPAM: case S_MAIL_PENDING: return N(0);

      case X_PASSWORD: return S("");                       /* never handed out */
      case X_PWDATE:  return N((double)dateTime(u.lastPwdChange));
      case X_LEVEL:   return N(u.level);
      case X_FLAGS1:  return N(flagsBits(u.aFlags));
      case X_FLAGS2: case X_FLAGS3: case X_FLAGS4: case X_EXEMPT: case X_RESTRICT: return N(0);
      case X_CREDITS: return N(u.credit);
      case X_FREECRED: return N(0);
      case X_MINUTES: return N(u.tbTimeBalance);
      case X_EXTRA:   return N(0);
      case X_EXPIRE:  return N((double)dateTime(u.expDate));
      case X_DELETE:  return N(0);

      case L_TIME_LOGON: return N(lim ? (lim->sessionlimit ? lim->sessionlimit : lim->timelimit) : 0);
      case L_TIME_DAY:   return N(lim ? lim->timelimit : 0);
      case L_LOGONS_DAY: return N(0);
      case L_LINES:      return N(200);
      case L_EMAIL_DAY: case L_POSTS_DAY: case L_FREECRED_DAY: return N(0);
      case L_DL_DAY:     return N(0);
   }
   return JS_UNDEFINED;
}

static void copyStr(char *d, size_t n, const std::string& s) { strncpy(d, s.c_str(), n - 1); d[n - 1] = 0; }

static JSValue userSet(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, int magic)
{
   JsUser *ju = (JsUser *)JS_GetOpaque2(ctx, this_val, g_userClass);
   if(!ju || argc < 1) return JS_UNDEFINED;
   User u;
   bool live;
   if(!loadUser(ju->rec, u, live)) return JS_UNDEFINED;
   std::string s = jsStr(ctx, argv[0]);
   int64_t v = jsInt(ctx, argv[0], 0);
   switch(magic)
   {
      case P_ALIAS: case P_HANDLE: copyStr(u.alias, sizeof u.alias, s); break;
      case P_NAME:     copyStr(u.name, sizeof u.name, s); break;
      case P_LANG:     copyStr(u.language, sizeof u.language, s); break;
      case P_NOTE:     copyStr(u.company, sizeof u.company, s); break;
      case P_COMMENT:  copyStr(u.comment, sizeof u.comment, s); break;
      case P_NETMAIL: case P_EMAIL: copyStr(u.forwardTo, sizeof u.forwardTo, s); break;
      case P_ADDRESS:  copyStr(u.address1, sizeof u.address1, s); break;
      case P_LOCATION: copyStr(u.city, sizeof u.city, s); break;
      case P_ZIP:      copyStr(u.address3, sizeof u.address3, s); break;
      case P_PHONE:    copyStr(u.voicePhone, sizeof u.voicePhone, s); break;
      case P_ROWS:     u.screenLength = uint16_t(v); break;
      case P_COLS:     u.screenWidth = uint16_t(v); break;
      case P_GENDER:   u.sex = (s == "M" || s == "m") ? 1 : (s == "F" || s == "f") ? 2 : 0; break;
      case P_NEWFILE:  setDate(u.lastNewFilesCheck, (time_t)v); break;
      case S_POSTS:    u.msgsPosted = uint32_t(v); break;
      case S_FILES_UL: u.numUploads = uint32_t(v); break;
      case S_FILES_DL: u.numDownloads = uint32_t(v); break;
      case S_BYTES_UL: u.kbUploaded = uint32_t(v / 1024); break;
      case S_BYTES_DL: u.kbDownloaded = uint32_t(v / 1024); break;
      case X_LEVEL:    u.level = uint16_t(v); break;
      case X_FLAGS1:   for(int i = 1; i <= 32; i++) { if(v & (1LL << (i - 1))) u.aFlags.setflag(i); else u.aFlags.clearflag(i); } break;
      case X_CREDITS:  u.credit = int32_t(v); break;
      case X_MINUTES:  u.tbTimeBalance = int16_t(v); break;
      case X_EXPIRE:   setDate(u.expDate, (time_t)v); break;
      default: return JS_UNDEFINED;                      /* no ProBoard field: ignored */
   }
   storeUser(ju->rec, u);
   return JS_UNDEFINED;
}

/* ------------------------------------------------------------------ */
/* ARS                                                                 */
/* ------------------------------------------------------------------ */

struct Ars
{
   std::vector<std::string> t;
   size_t i = 0;
   const User *u;
   bool live;
   std::string peek() { return i < t.size() ? t[i] : ""; }
   std::string next() { return i < t.size() ? t[i++] : ""; }
   long numArg() { std::string s = next(); return atol(s.c_str()); }
   bool expr()            /* or-list */
   {
      bool r = term();
      while(true)
      {
         std::string p = peek();
         if(p == "OR" || p == "|") { next(); bool b = term(); r = r || b; }
         else break;
      }
      return r;
   }
   bool term()            /* and-list */
   {
      bool r = factor();
      while(true)
      {
         std::string p = peek();
         if(p.empty() || p == "OR" || p == "|" || p == ")") break;
         if(p == "AND" || p == "&") next();
         bool b = factor();
         r = r && b;
      }
      return r;
   }
   bool factor()
   {
      std::string w = next();
      if(w == "NOT" || w == "!") return !factor();
      if(w == "(") { bool r = expr(); if(peek() == ")") next(); return r; }
      bool eq = false;
      if(peek() == "=") { next(); eq = true; }
      if(w == "LEVEL" || w == "$L") { long n = numArg(); return eq ? u->level == n : u->level >= n; }
      if(w == "AGE" || w == "$A") { long n = numArg(); Date t(TODAY); int a = u->birthDate.day() ? t.age(u->birthDate) : 0; return eq ? a == n : a >= n; }
      if(w == "FLAG" || w == "FLAG1" || w == "$F" || w == "$F1")
      {
         std::string f = next();
         for(char c : f)
         {
            int n = c >= 'A' && c <= 'Z' ? c - 'A' + 1 : c >= '1' && c <= '6' ? 27 + (c - '1') : 0;
            if(!n || !const_cast<User *>(u)->aFlags.getflag(n)) return false;
         }
         return true;
      }
      if(w == "SYSOP" || w == "$S") return isSysop(*u);
      if(w == "GUEST" || w == "$G") return false;
      if(w == "NODE" || w == "$N") { long n = numArg(); return eq ? node_number == n : node_number >= n; }
      if(w == "USER" || w == "$U") { long n = numArg(); return live && (user_recnr + 1) == n; }
      if(w == "TIME" || w == "$T") { long n = numArg(); return live && timer.left() >= n; }
      if(w == "ANSI") return live && ansi_mode;
      if(w == "RIP") return live && rip_mode;
      if(w == "REMOTE") return live && io.baud;
      if(w == "LOCAL") return live && !io.baud;
      if(w.empty()) return true;
      return true;                                   /* words ProBoard has nothing for pass */
   }
};

static bool compareArs(const std::string& ars, const User& u, bool live)
{
   Ars a;
   a.u = &u;
   a.live = live;
   std::string cur;
   auto push = [&]() { if(!cur.empty()) { for(char& c : cur) c = char(toupper((unsigned char)c)); a.t.push_back(cur); cur.clear(); } };
   for(size_t i = 0; i < ars.size(); i++)
   {
      char c = ars[i];
      if(c == ' ' || c == '\t') { push(); continue; }
      if(strchr("()!&|=", c)) { push(); a.t.push_back(std::string(1, c)); continue; }
      if(c == '$' && !cur.empty()) push();
      cur += c;
      /* "$L20" -> "$L" "20" */
      if(cur.size() == 2 && cur[0] == '$' && i + 1 < ars.size() && isdigit((unsigned char)ars[i + 1])) push();
   }
   push();
   if(a.t.empty()) return true;
   return a.expr();
}

bool pbx_js_compare_ars(const std::string& ars)
{
   return compareArs(ars, user, true);
}

/* ------------------------------------------------------------------ */
/* methods                                                             */
/* ------------------------------------------------------------------ */

#define UFN(name) static JSValue name(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
#define UREC JsUser *ju = (JsUser *)JS_GetOpaque2(ctx, this_val, g_userClass); if(!ju) return JS_EXCEPTION; \
             User u; bool live; if(!loadUser(ju->rec, u, live)) return JS_FALSE; (void)argc; (void)argv

UFN(u_compare_ars) { UREC; return JS_NewBool(ctx, compareArs(argc ? jsStr(ctx, argv[0]) : "", u, live)); }
UFN(u_adjust_credits) { UREC; u.credit += int32_t(argc ? jsInt(ctx, argv[0], 0) : 0); storeUser(ju->rec, u); return JS_TRUE; }
UFN(u_adjust_minutes)
{
   UREC;
   int64_t m = argc ? jsInt(ctx, argv[0], 0) : 0;
   if(live) timer.changeleft(int(m));
   else { u.tbTimeBalance = int16_t(u.tbTimeBalance + m); storeUser(ju->rec, u); }
   return JS_TRUE;
}
UFN(u_posted_message) { UREC; u.msgsPosted += uint32_t(argc ? jsInt(ctx, argv[0], 1) : 1); storeUser(ju->rec, u); return JS_TRUE; }
UFN(u_sent_email) { UREC; return JS_TRUE; }
UFN(u_uploaded_file)
{
   UREC;
   int64_t bytes = argc ? jsInt(ctx, argv[0], 0) : 0, files = argc > 1 ? jsInt(ctx, argv[1], 1) : 1;
   u.numUploads += uint32_t(files);
   u.kbUploaded += uint32_t(bytes / 1024);
   storeUser(ju->rec, u);
   return JS_TRUE;
}
UFN(u_downloaded_file)
{
   UREC;
   /* (dir, file, bytes, files) or (bytes, files) */
   int b = (argc >= 3 && JS_IsString(argv[0])) ? 2 : 0;
   int64_t bytes = b < argc ? jsInt(ctx, argv[b], 0) : 0, files = b + 1 < argc ? jsInt(ctx, argv[b + 1], 1) : 1;
   u.numDownloads += uint32_t(files);
   u.kbDownloaded += uint32_t(bytes / 1024);
   u.kbToday += int32_t(bytes / 1024);
   storeUser(ju->rec, u);
   return JS_TRUE;
}
UFN(u_get_time_left) { UREC; return JS_NewInt32(ctx, live ? timer.left() * 60 : 0); }
UFN(u_true)  { UREC; return JS_TRUE; }
UFN(u_false) { UREC; return JS_FALSE; }
UFN(u_zero)  { UREC; return JS_NewInt32(ctx, 0); }
UFN(u_close) { UREC; return JS_UNDEFINED; }

bool pbx_js_can_access_sub(const std::string& code);
bool pbx_js_can_access_dir(const std::string& code);
UFN(u_can_access_sub) { UREC; return JS_NewBool(ctx, live && argc && pbx_js_can_access_sub(jsStr(ctx, argv[0]))); }
UFN(u_can_access_dir) { UREC; return JS_NewBool(ctx, live && argc && pbx_js_can_access_dir(jsStr(ctx, argv[0]))); }

/* ------------------------------------------------------------------ */

static JSValue userCtor(JSContext *ctx, JSValueConst newTarget, int argc, JSValueConst *argv);

static void userFinalizer(JSRuntime *, JSValue v) { delete (JsUser *)JS_GetOpaque(v, g_userClass); }

static void prop(JSContext *ctx, JSValue o, const char *name, int magic, bool writable)
{
   JSAtom a = JS_NewAtom(ctx, name);
   JS_DefinePropertyGetSet(ctx, o, a,
      JS_NewCFunctionMagic(ctx, (JSCFunctionMagic *)userGet, name, 0, JS_CFUNC_generic_magic, magic),
      writable ? JS_NewCFunctionMagic(ctx, (JSCFunctionMagic *)userSet, name, 1, JS_CFUNC_generic_magic, magic) : JS_UNDEFINED,
      JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
   JS_FreeAtom(ctx, a);
}

static JSValue newUserObject(JSContext *ctx, long rec, int part)
{
   JSValue o = JS_NewObjectClass(ctx, (int)g_userClass);
   JS_SetOpaque(o, new JsUser{ rec, part });
   return o;
}

static JSValue makeUserObject(JSContext *ctx, long rec)
{
   JSValue o = newUserObject(ctx, rec, 0);
   struct P { const char *n; int m; bool w; };
   static const P mainP[] = {
      { "number", P_NUMBER, false }, { "alias", P_ALIAS, true }, { "name", P_NAME, true }, { "handle", P_HANDLE, true },
      { "lang", P_LANG, true }, { "note", P_NOTE, true }, { "ip_address", P_IP, false }, { "host_name", P_HOST, false },
      { "computer", P_COMPUTER, false }, { "comment", P_COMMENT, true }, { "netmail", P_NETMAIL, true },
      { "email", P_EMAIL, false }, { "address", P_ADDRESS, true }, { "location", P_LOCATION, true },
      { "zipcode", P_ZIP, true }, { "phone", P_PHONE, true }, { "birthdate", P_BIRTH, false },
      { "birthyear", P_BYEAR, false }, { "birthmonth", P_BMONTH, false }, { "birthday", P_BDAY, false },
      { "age", P_AGE, false }, { "connection", P_CONNECTION, false }, { "modem", P_MODEM, false },
      { "screen_rows", P_ROWS, true }, { "screen_columns", P_COLS, true }, { "gender", P_GENDER, true },
      { "cursub", P_CURSUB, false }, { "curdir", P_CURDIR, false }, { "curxtrn", P_CURXTRN, false },
      { "editor", P_EDITOR, false }, { "command_shell", P_SHELL, false }, { "settings", P_SETTINGS, false },
      { "qwk_settings", P_QWK, false }, { "chat_settings", P_CHAT, false }, { "mail_settings", P_MAILSET, false },
      { "temp_file_ext", P_TMPEXT, false }, { "new_file_time", P_NEWFILE, true }, { "newscan_date", P_NEWSCAN, false },
      { "download_protocol", P_PROTOCOL, false }, { "logontime", P_LOGONTIME, false }, { "cached", P_CACHED, false },
      { "is_sysop", P_IS_SYSOP, false }, { "is_guest", P_IS_GUEST, false }, { "is_active", P_IS_ACTIVE, false },
   };
   static const P statsP[] = {
      { "laston_date", S_LASTON, false }, { "firston_date", S_FIRSTON, false }, { "total_logons", S_LOGONS, false },
      { "logons_today", S_LOGONS_TODAY, false }, { "total_timeon", S_TIMEON, false }, { "timeon_today", S_TIMEON_TODAY, false },
      { "timeon_last_logon", S_TIMEON_LAST, false }, { "total_posts", S_POSTS, true }, { "total_emails", S_EMAILS, false },
      { "total_feedbacks", S_FEEDBACKS, false }, { "email_today", S_EMAIL_TODAY, false }, { "posts_today", S_POSTS_TODAY, false },
      { "bytes_downloaded_today", S_BYTES_DL_TODAY, false }, { "files_downloaded_today", S_FILES_DL_TODAY, false },
      { "bytes_uploaded", S_BYTES_UL, true }, { "files_uploaded", S_FILES_UL, true }, { "bytes_downloaded", S_BYTES_DL, true },
      { "files_downloaded", S_FILES_DL, true }, { "download_cps", S_CPS, false }, { "leech_attempts", S_LEECH, false },
      { "mail_waiting", S_MAIL_WAITING, false }, { "read_mail_waiting", S_READ_MAIL, false },
      { "unread_mail_waiting", S_UNREAD_MAIL, false }, { "spam_waiting", S_SPAM, false }, { "mail_pending", S_MAIL_PENDING, false },
   };
   static const P secP[] = {
      { "password", X_PASSWORD, false }, { "password_date", X_PWDATE, false }, { "level", X_LEVEL, true },
      { "flags1", X_FLAGS1, true }, { "flags2", X_FLAGS2, false }, { "flags3", X_FLAGS3, false }, { "flags4", X_FLAGS4, false },
      { "exemptions", X_EXEMPT, false }, { "restrictions", X_RESTRICT, false }, { "credits", X_CREDITS, true },
      { "free_credits", X_FREECRED, false }, { "minutes", X_MINUTES, true }, { "extra_time", X_EXTRA, false },
      { "expiration_date", X_EXPIRE, true }, { "deletion_date", X_DELETE, false },
   };
   static const P limP[] = {
      { "time_per_logon", L_TIME_LOGON, false }, { "time_per_day", L_TIME_DAY, false }, { "logons_per_day", L_LOGONS_DAY, false },
      { "lines_per_message", L_LINES, false }, { "email_per_day", L_EMAIL_DAY, false }, { "posts_per_day", L_POSTS_DAY, false },
      { "free_credits_per_day", L_FREECRED_DAY, false }, { "file_downloads_per_day", L_DL_DAY, false },
   };
   for(const P& p : mainP) prop(ctx, o, p.n, p.m, p.w);
   JSValue st = newUserObject(ctx, rec, 1), se = newUserObject(ctx, rec, 2), li = newUserObject(ctx, rec, 3);
   for(const P& p : statsP) prop(ctx, st, p.n, p.m, p.w);
   for(const P& p : secP)   prop(ctx, se, p.n, p.m, p.w);
   for(const P& p : limP)   prop(ctx, li, p.n, p.m, p.w);
   JS_SetPropertyStr(ctx, o, "stats", st);
   JS_SetPropertyStr(ctx, o, "security", se);
   JS_SetPropertyStr(ctx, o, "limits", li);
   struct M { const char *n; JSCFunction *f; int a; };
   static const M meths[] = {
      { "compare_ars", u_compare_ars, 1 }, { "adjust_credits", u_adjust_credits, 1 }, { "adjust_minutes", u_adjust_minutes, 1 },
      { "posted_message", u_posted_message, 1 }, { "sent_email", u_sent_email, 1 }, { "uploaded_file", u_uploaded_file, 2 },
      { "downloaded_file", u_downloaded_file, 4 }, { "get_time_left", u_get_time_left, 0 }, { "can_send_mail", u_true, 1 },
      { "mailbox_full", u_false, 0 }, { "mailbox_bytes", u_zero, 0 }, { "can_send_from_domain", u_true, 1 },
      { "can_access_sub", u_can_access_sub, 1 }, { "can_access_dir", u_can_access_dir, 1 }, { "close", u_close, 0 },
   };
   for(const M& m : meths) fn(ctx, o, m.n, m.f, m.a);
   JS_SetPropertyStr(ctx, o, "batch_upload_list", JS_NewString(ctx, ""));
   JS_SetPropertyStr(ctx, o, "batch_download_list", JS_NewString(ctx, ""));
   return o;
}

/* new User(number) - 1-based, as Synchronet */
static JSValue userCtor(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv)
{
   long n = argc ? (long)jsInt(ctx, argv[0], 0) : 0;
   User u;
   if(n < 1 || (n - 1 != user_recnr && !u.read(n - 1)))
      return JS_ThrowRangeError(ctx, "Invalid user number: %ld", n);
   return makeUserObject(ctx, n - 1);
}

void pbx_js_define_user(JSContext *ctx, JSValue g)
{
   JSRuntime *rt = JS_GetRuntime(ctx);
   if(!g_userClass) JS_NewClassID(rt, &g_userClass);
   if(!JS_IsRegisteredClass(rt, g_userClass))
   {
      JSClassDef def = {};
      def.class_name = "User";
      def.finalizer = userFinalizer;
      JS_NewClass(rt, g_userClass, &def);
   }
   JSValue ctor = JS_NewCFunction2(ctx, userCtor, "User", 1, JS_CFUNC_constructor_or_func, 0);
   JS_SetPropertyStr(ctx, g, "User", ctor);
   JS_SetPropertyStr(ctx, g, "user", makeUserObject(ctx, user_recnr));
}
