/*
 * pbx_js.cpp - PB-X: JavaScript (QuickJS) with a Synchronet-style API
 *
 * Task 17.  Runs Synchronet JavaScript doors and modules inside a PB-X
 * node: the |JS<script args>| display code and menu function 81 (Run
 * JavaScript module) call pbx_js_run().
 *
 * The objects Synchronet gives a script (www.synchro.net/docs/jsobjs.html)
 * are here as far as a ProBoard node can fill them: console (Ctrl-A
 * colour codes, keys as Synchronet's KEY_* characters), bbs, user,
 * system, js, the File class (text files and .ini files) and the usual
 * global functions (load, require, exit, format, strftime, file_*,
 * directory, mswait, random, time, log ...).  Synchronet's own libraries
 * (sbbsdefs.js, key_defs.js, ...) are not part of PB-X: put Synchronet's
 * exec\ and exec\load\ files in the folder PBX.INI [JS] ExecDir names
 * (default <system>\JS\exec\); doors/modules go in [JS] ModsDir
 * (default <system>\JS\mods\) or anywhere with a full path.  load() looks
 * in ModsDir, ExecDir, ExecDir\load and the script's own folder.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <ctime>
#include <cstdarg>
#include <chrono>
#include <thread>
#include <sys/stat.h>
#ifndef _WIN32
#  include <unistd.h>
#  include <strings.h>
#endif
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "session.hpp"
#include "pbx_settings.hpp"
#include "pbx_version.h"
#include "pbx_codes.hpp"
#include "extprog.hpp"
#include "fossil.hpp"
#include "pbx_jsplat.hpp"
#include "pbx_js_int.hpp"
#ifdef _WIN32
#  include <direct.h>
#  include <io.h>
#  define strcasecmp _stricmp
#endif
extern "C" {
#include "quickjs.h"
}

/* ------------------------------------------------------------------ */
/* state of the running script                                         */
/* ------------------------------------------------------------------ */

JSRuntime  *g_rt = nullptr;
bool        g_exitRequested = false;
int         g_exitCode = 0;
std::string g_execDir, g_modsDir, g_scriptDir, g_dataDir;
int         g_attr = 7;               /* console.attributes (DOS order) */
int         g_curX = 1, g_curY = 1;   /* best guess of the cursor */
static std::vector<std::string> g_loading;   /* load() nesting, for messages */

std::string slash(std::string d)
{
   if(!d.empty() && d.back() != '\\' && d.back() != '/')
#ifdef _WIN32
      d += '\\';
#else
      d += '/';
#endif
   return d;
}

bool fileExists(const std::string& p)
{
   struct stat st;
   return !p.empty() && stat(p.c_str(), &st) == 0 && !(st.st_mode & S_IFDIR);
}

bool dirExists(const std::string& p)
{
   struct stat st;
   std::string q = p;
   while(q.size() > 1 && (q.back() == '\\' || q.back() == '/')) q.pop_back();
   return !q.empty() && stat(q.c_str(), &st) == 0 && (st.st_mode & S_IFDIR);
}

std::string hostPath(const std::string& dos)
{
   char host[1024];
   pbx_host_path(dos.c_str(), host, sizeof host);
   return host;
}

std::string jsStr(JSContext *ctx, JSValueConst v)
{
   size_t n = 0;
   const char *s = JS_ToCStringLen(ctx, &n, v);
   if(!s) return "";
   std::string r;
   r.reserve(n);
   for(size_t i = 0; i < n; i++)          /* UTF-8 -> one byte a character */
   {
      unsigned char c = (unsigned char)s[i];
      if(c < 0x80) { r += char(c); continue; }
      int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
      unsigned long u = c & (0x3F >> more);
      while(more-- > 0 && i + 1 < n) u = (u << 6) | ((unsigned char)s[++i] & 0x3F);
      r += u < 0x100 ? char(u) : '?';
   }
   JS_FreeCString(ctx, s);
   return r;
}

int64_t jsInt(JSContext *ctx, JSValueConst v, int64_t def)
{
   if(JS_IsUndefined(v) || JS_IsNull(v)) return def;
   int64_t r = def;
   if(JS_ToInt64(ctx, &r, v)) return def;
   return r;
}

bool jsBool(JSContext *ctx, JSValueConst v, bool def)
{
   if(JS_IsUndefined(v)) return def;
   return JS_ToBool(ctx, v) > 0;
}


/* ProBoard's LOG() formats into a 200-byte buffer: keep lines short */
void jsLog(int level, const char *fmt, ...)
{
   char b[512];
   va_list va;
   va_start(va, fmt);
   vsnprintf(b, sizeof b, fmt, va);
   va_end(va);
   b[150] = 0;
   for(char *p = b; *p; p++) if(*p == '\n' || *p == '\r') *p = ' ';
   LOG(level, (char *)"%s", b);
}

/* ------------------------------------------------------------------ */
/* output                                                              */
/* ------------------------------------------------------------------ */

/* the colour the caller's screen has now; -1 = not known.  A colour that is
   there already is not sent again: games print every character with its own */
static int g_sentAttr = -1;
static bool g_atGoto = false;             /* nothing was printed since the last gotoxy */

void rawOut(const std::string& s)
{
   if(s.find('\x1b') != std::string::npos) g_sentAttr = -1;
   if(!s.empty()) g_atGoto = false;
   for(unsigned char c : s)
   {
      if(c == 0xFF) c = ' ';                 /* io: 0xFF means "flush" */
      io << char(c);
      if(c == '\r') g_curX = 1;
      else if(c == '\n') g_curY++;
      else if(c == 8) { if(g_curX > 1) g_curX--; }
      else if(c >= 32) g_curX++;
   }
}

void ansiAttr(int a)
{
   static const int ansi[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };
   g_attr = a & 0xFF;
   if(!ansi_mode || g_attr == g_sentAttr) return;
   g_sentAttr = g_attr;
   char s[32];
   snprintf(s, sizeof s, "\x1b[0;%s%s3%d;4%dm", (a & 8) ? "1;" : "", (a & 0x80) ? "5;" : "",
            ansi[a & 7], ansi[(a >> 4) & 7]);
   for(const char *p = s; *p; p++) io << *p;
}

void gotoxy(int x, int y)
{
   if(x < 1) x = 1;
   if(y < 1) y = 1;
   if(g_atGoto && x == g_curX && y == g_curY) return;      /* frame.js puts the cursor back in every round */
   g_curX = x; g_curY = y;
   if(!ansi_mode) return;
   g_atGoto = true;
   char s[24];
   snprintf(s, sizeof s, "\x1b[%d;%dH", y, x);
   for(const char *p = s; *p; p++) io << *p;
}

void clearScreen()
{
   if(ansi_mode) { const char *s = "\x1b[2J\x1b[H"; for(; *s; s++) io << *s; }
   else io << char(12);
   g_curX = g_curY = 1;
   g_atGoto = false;
   linecounter(0);
}

void clearEol()
{
   if(ansi_mode) { const char *s = "\x1b[K"; for(; *s; s++) io << *s; }
}

void pauseKey();

/* Synchronet Ctrl-A codes (www.synchro.net/docs/attr_codes.html) */
void printCtrlA(const std::string& s)
{
   static const char fg[] = "krgybmcw";      /* DOS order: k b g c r m y w  */
   static const int  dos[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };   /* k r g y b m c w -> DOS */
   std::string plain;
   auto flushPlain = [&]() { if(!plain.empty()) { rawOut(plain); plain.clear(); } };
   for(size_t i = 0; i < s.size(); i++)
   {
      unsigned char c = (unsigned char)s[i];
      if(c != 1 || i + 1 >= s.size()) { if(c == '\n' && (i == 0 || s[i - 1] != '\r')) plain += '\r'; plain += char(c); continue; }
      char k = s[++i];
      flushPlain();
      char lk = char(tolower((unsigned char)k));
      const char *f = strchr(fg, lk);
      if(f && *f)
      {
         int col = dos[f - fg];
         if(isupper((unsigned char)k)) ansiAttr((g_attr & 0x0F) | (col << 4));          /* upper case: background (old style) */
         else ansiAttr((g_attr & 0xF8) | col);
         continue;
      }
      if(k >= '0' && k <= '7') { ansiAttr((g_attr & 0x8F) | (dos[k - '0'] << 4)); continue; }
      switch(lk)
      {
         case 'n': ansiAttr(7); break;
         case 'h': ansiAttr(g_attr | 0x08); break;
         case 'i': ansiAttr(g_attr | 0x80); break;
         case 'e': ansiAttr(g_attr | 0x80); break;
         case 'f': ansiAttr(g_attr | 0x80); break;
         case '-': ansiAttr(7); break;
         case '_': ansiAttr(7); break;
         case 'l': clearScreen(); break;
         case "'"[0]: gotoxy(1, 1); break;
         case '>': clearEol(); break;
         case '<': rawOut("\b"); break;
         case '[': rawOut("\r"); break;
         case ']': rawOut("\n"); break;
         case '/': if(g_curX > 1) rawOut("\r\n"); break;
         case '\\': rawOut("\r\n"); break;
         case 'p': case 'q': pauseKey(); break;
         case 'z': break;                              /* end of message marker */
         default:
            if((unsigned char)k >= 0x7F)               /* cursor right (k - 0x7F) */
            {
               int n = (unsigned char)k - 0x7F;
               plain.append(size_t(n), ' ');
            }
            break;
      }
   }
   flushPlain();
}

int visibleLen(const std::string& s)
{
   int n = 0;
   for(size_t i = 0; i < s.size(); i++)
   {
      if(s[i] == 1) { i++; continue; }
      if(s[i] == 27) { while(i < s.size() && !isalpha((unsigned char)s[i])) i++; continue; }
      if((unsigned char)s[i] >= 32) n++;
   }
   return n;
}

/* ------------------------------------------------------------------ */
/* input                                                               */
/* ------------------------------------------------------------------ */

/* A hang-up (or the end of the caller's time) may not jump out through the
   script engine: the script is stopped, js.on_exit() code still runs - doors
   free their locks there - and only then the node ends the call. */
static bool g_hungUp = false, g_exitPending = false, g_closing = false;
static int  g_exitLevel = 0;
static bool noCaller()
{
   if(g_closing || !io.baud || fos_carrier(io.port)) return false;
   if(!g_hungUp) jsLog(1, "JS: the caller hung up");
   g_hungUp = true;
   g_exitRequested = true;
   return true;
}
static byte jsReadkey()
{
   if(g_closing || g_exitRequested || noCaller()) return 0;
   try { return io.readkey(); }
   catch(PbxExit& e) { g_exitPending = true; g_exitLevel = e.level; g_exitRequested = true; }
   return 0;
}

static int g_pending = -1;
std::string g_ungot;                     /* console.ungetstr / ungetkeys: read before the caller's keys */

int rawKey(int timeoutMs)       /* -1 = none in time */
{
   if(g_pending >= 0) { int k = g_pending; g_pending = -1; return k; }
   if(!g_ungot.empty()) { int k = (unsigned char)g_ungot[0]; g_ungot.erase(0, 1); return k; }
   auto start = std::chrono::steady_clock::now();
   for(;;)
   {
      io.flush();
      byte k = jsReadkey();
      if(k) return k;
      if(g_exitRequested || g_closing) return -1;
      if(timeoutMs >= 0 &&
         std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(timeoutMs)) return -1;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
   }
}

/* one key as Synchronet gives it: arrows etc. as KEY_* control characters */
int getKey(int timeoutMs)
{
   int c = rawKey(timeoutMs);
   if(c < 0) return -1;
   if(c == 13)
   {
      int d = rawKey(20);
      if(d >= 0 && d != 10 && d != 0) g_pending = d;
      return 13;
   }
   if(c == 0) return getKey(timeoutMs);
   if(c != 27) return c;
   int d = rawKey(100);
   if(d < 0) return 27;
   if(d != '[' && d != 'O') { g_pending = d; return 27; }
   std::string p;
   int e;
   for(;;)
   {
      e = rawKey(200);
      if(e < 0) return 27;
      if(isdigit(e) || e == ';') { p += char(e); continue; }
      break;
   }
   switch(e)
   {
      case 'A': return 0x1E;               /* KEY_UP    */
      case 'B': return 0x0A;               /* KEY_DOWN  */
      case 'C': return 0x06;               /* KEY_RIGHT */
      case 'D': return 0x1D;               /* KEY_LEFT  */
      case 'H': return 0x02;               /* KEY_HOME  */
      case 'F': case 'K': return 0x05;     /* KEY_END   */
      case 'V': return 0x10;               /* SyncTERM's own: page up, page down, insert */
      case 'U': return 0x0E;
      case '@': return 0x16;
      case '~':
         switch(atoi(p.c_str()))
         {
            case 1: case 7: return 0x02;
            case 2: return 0x16;           /* KEY_INSERT */
            case 3: return 0x7F;           /* KEY_DEL    */
            case 4: case 8: return 0x05;
            case 5: return 0x10;           /* KEY_PAGEUP */
            case 6: return 0x0E;           /* KEY_PAGEDN */
         }
         return getKey(timeoutMs);
   }
   return getKey(timeoutMs);               /* something else: skip it */
}

void pauseKey()
{
   std::string p = "\x01n\x01h[Hit a key] ";
   printCtrlA(p);
   getKey(-1);
   rawOut("\r");
   clearEol();
   linecounter(0);
}

/* Synchronet K_* mode bits used here */
enum { K_UPPER = 1 << 0, K_UPRLWR = 1 << 1, K_NUMBER = 1 << 2, K_LINE = 1 << 6, K_EDIT = 1 << 7,
       K_NOCRLF = 1 << 9, K_ALPHA = 1 << 10, K_NOEXASC = 1 << 13, K_AUTODEL = 1 << 15,
       K_NOECHO = 1 << 17, K_TRIM = 1 << 23 };

static std::string getStr(std::string s, int max, int mode)
{
   if(max <= 0) max = 128;
   if(!(mode & K_EDIT)) s.clear();
   if((int)s.size() > max) s.resize(max);
   if(!(mode & K_NOECHO)) rawOut(s);
   bool first = true;
   for(;;)
   {
      int k = getKey(-1);
      if(k == 13) break;
      if(k == 8 || k == 0x7F || k == 0x1D)
      {
         if(!s.empty()) { s.pop_back(); if(!(mode & K_NOECHO)) rawOut("\b \b"); }
         first = false;
         continue;
      }
      if(k == 0x18 || k == 0x15)            /* ctrl-X / ctrl-U: erase line */
      {
         while(!s.empty()) { s.pop_back(); if(!(mode & K_NOECHO)) rawOut("\b \b"); }
         continue;
      }
      if(k < 32 || k == 0x7F) continue;
      if((mode & K_NOEXASC) && k > 126) continue;
      if((mode & K_NUMBER) && !isdigit(k)) continue;
      if((mode & K_ALPHA) && !isalpha(k)) continue;
      if((mode & K_EDIT) && (mode & K_AUTODEL) && first)
      {
         while(!s.empty()) { s.pop_back(); if(!(mode & K_NOECHO)) rawOut("\b \b"); }
      }
      first = false;
      if((int)s.size() >= max) continue;
      char c = char(k);
      if(mode & K_UPPER) c = char(toupper(k));
      else if(mode & K_UPRLWR) c = char((s.empty() || s.back() == ' ') ? toupper(k) : tolower(k));
      s += c;
      if(!(mode & K_NOECHO)) rawOut(std::string(1, c));
      else rawOut("*");
   }
   if(!(mode & K_NOCRLF)) rawOut("\r\n");
   if(mode & K_TRIM)
   {
      size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
      s = a == std::string::npos ? "" : s.substr(a, b - a + 1);
   }
   return s;
}

/* ------------------------------------------------------------------ */
/* the interrupt handler: exit() and hang-ups end the script           */
/* ------------------------------------------------------------------ */

static std::chrono::steady_clock::time_point g_closeBy;     /* on_exit code gets 10 seconds */
static int interruptHandler(JSContext *, void *)
{
   static auto last = std::chrono::steady_clock::now();
   auto now = std::chrono::steady_clock::now();
   if(g_closing) return now > g_closeBy ? 1 : 0;
   if(now - last > std::chrono::milliseconds(500)) { last = now; noCaller(); }       /* a script that never reads a key */
   return g_exitRequested ? 1 : 0;
}

JSValue throwExit(JSContext *ctx)
{
   g_exitRequested = true;
   JSValue e = JS_NewError(ctx);
   JS_SetPropertyStr(ctx, e, "message", JS_NewString(ctx, "exit"));
   JS_SetUncatchableError(ctx, e);
   return JS_Throw(ctx, e);
}

/* ------------------------------------------------------------------ */
/* console                                                             */
/* ------------------------------------------------------------------ */


/* print(value, ...) or, as in Synchronet, print(text, mode): the P_ mode isn't text */
JSFN(con_print)
{
   UNUSED;
   if(argc == 2 && JS_IsString(argv[0]) && (JS_IsNumber(argv[1]) || JS_IsNull(argv[1]) || JS_IsUndefined(argv[1]))) argc = 1;
   for(int i = 0; i < argc; i++) printCtrlA(jsStr(ctx, argv[i]));
   return JS_UNDEFINED;
}
JSFN(con_write)   { UNUSED; for(int i = 0; i < argc; i++) rawOut(jsStr(ctx, argv[i])); return JS_UNDEFINED; }
JSFN(con_writeln) { UNUSED; for(int i = 0; i < argc; i++) rawOut(jsStr(ctx, argv[i])); rawOut("\r\n"); return JS_UNDEFINED; }
JSFN(con_crlf)    { UNUSED; int n = argc ? (int)jsInt(ctx, argv[0], 1) : 1; while(n-- > 0) rawOut("\r\n"); return JS_UNDEFINED; }
JSFN(con_clear)   { UNUSED; if(argc && JS_IsNumber(argv[0])) ansiAttr((int)jsInt(ctx, argv[0], 7)); clearScreen(); return JS_UNDEFINED; }
JSFN(con_home)    { UNUSED; gotoxy(1, 1); return JS_UNDEFINED; }
JSFN(con_cleartoeol) { UNUSED; clearEol(); return JS_UNDEFINED; }
JSFN(con_clearline)  { UNUSED; rawOut("\r"); clearEol(); return JS_UNDEFINED; }
JSFN(con_beep)    { UNUSED; rawOut("\a"); return JS_UNDEFINED; }
JSFN(con_flush)   { UNUSED; io.flush(); return JS_UNDEFINED; }
JSFN(con_pause)   { UNUSED; pauseKey(); return JS_TRUE; }

JSFN(con_gotoxy)
{
   UNUSED;
   int x = 1, y = 1;
   if(argc >= 1 && JS_IsObject(argv[0]))
   {
      JSValue vx = JS_GetPropertyStr(ctx, argv[0], "x"), vy = JS_GetPropertyStr(ctx, argv[0], "y");
      x = (int)jsInt(ctx, vx, 1); y = (int)jsInt(ctx, vy, 1);
      JS_FreeValue(ctx, vx); JS_FreeValue(ctx, vy);
   }
   else { if(argc >= 1) x = (int)jsInt(ctx, argv[0], 1); if(argc >= 2) y = (int)jsInt(ctx, argv[1], 1); }
   gotoxy(x, y);
   return JS_UNDEFINED;
}

JSFN(con_getxy)
{
   UNUSED;
   JSValue o = JS_NewObject(ctx);
   JS_SetPropertyStr(ctx, o, "x", JS_NewInt32(ctx, g_curX));
   JS_SetPropertyStr(ctx, o, "y", JS_NewInt32(ctx, g_curY));
   return o;
}

static void ansiMove(const char *code, int n)
{
   if(!ansi_mode || n <= 0) return;
   char s[24];
   snprintf(s, sizeof s, "\x1b[%d%s", n, code);
   for(const char *p = s; *p; p++) io << *p;
}
JSFN(con_up)    { UNUSED; int n = argc ? (int)jsInt(ctx, argv[0], 1) : 1; ansiMove("A", n); g_curY -= n; if(g_curY < 1) g_curY = 1; return JS_UNDEFINED; }
JSFN(con_down)  { UNUSED; int n = argc ? (int)jsInt(ctx, argv[0], 1) : 1; ansiMove("B", n); g_curY += n; return JS_UNDEFINED; }
JSFN(con_right) { UNUSED; int n = argc ? (int)jsInt(ctx, argv[0], 1) : 1; ansiMove("C", n); g_curX += n; return JS_UNDEFINED; }
JSFN(con_left)  { UNUSED; int n = argc ? (int)jsInt(ctx, argv[0], 1) : 1; ansiMove("D", n); g_curX -= n; if(g_curX < 1) g_curX = 1; return JS_UNDEFINED; }

JSFN(con_center)
{
   UNUSED;
   std::string s = argc ? jsStr(ctx, argv[0]) : "";
   int w = user.screenWidth ? user.screenWidth : 80;
   int pad = (w - 1 - visibleLen(s)) / 2;
   if(pad > 0) rawOut(std::string(size_t(pad), ' '));
   printCtrlA(s);
   rawOut("\r\n");
   return JS_UNDEFINED;
}

JSFN(con_strlen) { UNUSED; return JS_NewInt32(ctx, visibleLen(argc ? jsStr(ctx, argv[0]) : "")); }

JSFN(con_inkey)
{
   UNUSED;
   int mode = argc >= 1 ? (int)jsInt(ctx, argv[0], 0) : 0;
   int tmo  = argc >= 2 ? (int)jsInt(ctx, argv[1], 0) : 0;
   JSValue pt = JS_GetPropertyStr(ctx, this_val, "ctrlkey_passthru");
   bool raw = (jsInt(ctx, pt) >> 27) & 1;            /* ESC passed through: the caller's bytes as they are */
   JS_FreeValue(ctx, pt);
   int k = raw ? rawKey(tmo) : getKey(tmo);
   if(k < 0)
   {
      if(tmo <= 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));   /* a game that only polls: leave the processor some air */
      return JS_NewString(ctx, "");
   }
   if(mode & K_UPPER) k = toupper(k);
   char c = char(k);
   return JS_NewStringLen(ctx, &c, 1);
}

JSFN(con_getkey)
{
   UNUSED;
   int mode = argc >= 1 ? (int)jsInt(ctx, argv[0], 0) : 0;
   int k = getKey(-1);
   if(mode & K_UPPER) k = toupper(k);
   char c = char(k);
   return JS_NewStringLen(ctx, &c, 1);
}

JSFN(con_getstr)
{
   UNUSED;
   /* getstr([string,] maxlen, mode) */
   std::string def;
   int a = 0;
   if(argc > 0 && JS_IsString(argv[0])) { def = jsStr(ctx, argv[0]); a = 1; }
   int max  = argc > a ? (int)jsInt(ctx, argv[a], 128) : 128;
   int mode = argc > a + 1 ? (int)jsInt(ctx, argv[a + 1], 0) : 0;
   if(!def.empty()) mode |= K_EDIT;
   std::string s = getStr(def, max, mode);
   return JS_NewStringLen(ctx, s.data(), s.size());
}

JSFN(con_getnum)
{
   UNUSED;
   int max = argc ? (int)jsInt(ctx, argv[0], 99999) : 99999;
   int def = argc > 1 ? (int)jsInt(ctx, argv[1], 0) : 0;
   int digits = 1;
   for(int m = max; m >= 10; m /= 10) digits++;
   std::string s = getStr("", digits, K_NUMBER);
   if(s.empty()) return JS_NewInt32(ctx, def);
   int v = atoi(s.c_str());
   if(v > max) v = max;
   return JS_NewInt32(ctx, v);
}

JSFN(con_getkeys)
{
   UNUSED;
   std::string keys = argc ? jsStr(ctx, argv[0]) : "";
   int max = argc > 1 ? (int)jsInt(ctx, argv[1], 0) : 0;
   for(char& c : keys) c = char(toupper((unsigned char)c));
   std::string num;
   for(;;)
   {
      int k = toupper(getKey(-1));
      if(max > 0 && isdigit(k))
      {
         num += char(k); rawOut(std::string(1, char(k)));
         if(atoi(num.c_str()) * 10 > max) { rawOut("\r\n"); return JS_NewInt32(ctx, atoi(num.c_str())); }
         continue;
      }
      if(k == 13 && !num.empty()) { rawOut("\r\n"); return JS_NewInt32(ctx, atoi(num.c_str())); }
      if(k == 13 && keys.find('\r') == std::string::npos) { rawOut("\r\n"); return JS_NewString(ctx, ""); }
      if(keys.find(char(k)) != std::string::npos || k == 13)
      {
         char c = char(k);
         if(k >= 32) rawOut(std::string(1, c));
         rawOut("\r\n");
         return JS_NewStringLen(ctx, &c, 1);
      }
   }
}

static bool askYesNo(JSContext *ctx, JSValueConst q, bool defYes)
{
   printCtrlA("\x01n\x01h\x01" "b" + jsStr(ctx, q) + (defYes ? " (Y/n)? " : " (y/N)? "));
   for(;;)
   {
      int k = toupper(getKey(-1));
      if(k == 'Y') { rawOut("Yes\r\n"); return true; }
      if(k == 'N') { rawOut("No\r\n"); return false; }
      if(k == 13)  { rawOut(defYes ? "Yes\r\n" : "No\r\n"); return defYes; }
   }
}
JSFN(con_yesno) { UNUSED; return JS_NewBool(ctx, askYesNo(ctx, argc ? argv[0] : JS_UNDEFINED, true)); }
JSFN(con_noyes) { UNUSED; return JS_NewBool(ctx, !askYesNo(ctx, argc ? argv[0] : JS_UNDEFINED, false)); }

void showFile(const std::string& path, int mode)
{
   struct Forget { ~Forget() { g_sentAttr = -1; g_atGoto = false; } } forget;      /* the file may have colours of its own */
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return;
   std::string s;
   char buf[4096];
   size_t n;
   while((n = fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
   fclose(f);
   size_t z = s.find('\x1a');                 /* SAUCE */
   if(z != std::string::npos) s.resize(z);
   if(!(mode & (1 << 2))) s = pbx_js_expand_atcodes(s);      /* unless P_NOATCODES */
   printCtrlA(s);
}
JSFN(con_printfile)
{
   UNUSED;
   std::string p = argc ? jsStr(ctx, argv[0]) : "";
   int mode = argc > 1 ? (int)jsInt(ctx, argv[1], 0) : 0;
   if(!fileExists(p)) return JS_FALSE;
   showFile(p, mode);
   return JS_TRUE;
}
/* word-wrap text with Ctrl-A codes to width (codes don't count) */
static std::string wrapCtrlA(const std::string& s, int width)
{
   std::string out, line, word;
   int lineLen = 0, wordLen = 0;
   auto addWord = [&]() {
      if(word.empty()) return;
      if(lineLen && lineLen + 1 + wordLen > width) { out += line + "\r\n"; line.clear(); lineLen = 0; }
      if(lineLen) { line += ' '; lineLen++; }
      line += word; lineLen += wordLen;
      word.clear(); wordLen = 0;
   };
   for(size_t i = 0; i < s.size(); i++)
   {
      char c = s[i];
      if(c == 1 && i + 1 < s.size()) { word += c; word += s[++i]; continue; }
      if(c == '\r') continue;
      if(c == '\n') { addWord(); out += line + "\r\n"; line.clear(); lineLen = 0; continue; }
      if(c == ' ' || c == '\t') { addWord(); continue; }
      word += c; wordLen++;
   }
   addWord();
   if(!line.empty() || lineLen) out += line + "\r\n";
   return out;
}

JSFN(con_putmsg)
{
   UNUSED;
   std::string t = argc ? jsStr(ctx, argv[0]) : "";
   int mode = argc > 1 ? (int)jsInt(ctx, argv[1], 0) : 0;
   if(!(mode & (1 << 2))) t = pbx_js_expand_atcodes(t);      /* @-codes unless P_NOATCODES */
   if(mode & (1 << 7))                              /* P_WORDWRAP */
      t = wrapCtrlA(t, (user.screenWidth ? user.screenWidth : 80) - 1);
   printCtrlA(t);
   return JS_TRUE;
}
JSFN(con_ansi)
{
   UNUSED;
   static const int ansi[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };
   int a = argc ? (int)jsInt(ctx, argv[0], 7) : 7;
   char s[32];
   snprintf(s, sizeof s, "\x1b[0;%s%s3%d;4%dm", (a & 8) ? "1;" : "", (a & 0x80) ? "5;" : "", ansi[a & 7], ansi[(a >> 4) & 7]);
   return JS_NewString(ctx, s);
}
JSFN(con_ungetstr) { UNUSED; std::string s = argc ? jsStr(ctx, argv[0]) : ""; g_ungot += s; return JS_UNDEFINED; }
JSFN(con_noop)    { UNUSED; return JS_UNDEFINED; }
JSFN(con_true)    { UNUSED; return JS_TRUE; }

/* what the caller's terminal can do, as Synchronet's USER_ flags (userdefs.js).
   Text goes out as CP437 (a Commodore's is translated afterwards), so never UTF-8 or PETSCII */
int pbx_js_term_flags(bool ansi, bool rip, bool noIbm)
{
   int f = 0;
   if(ansi) f |= 1 << 1 | 1 << 2;                         /* USER_ANSI, USER_COLOR */
   if(rip) f |= 1 << 3;                                   /* USER_RIP */
   if(noIbm) f |= 1 << 15;                                /* USER_NO_EXASCII */
   return f;
}
static int termFlags() { return pbx_js_term_flags(ansi_mode, rip_mode, (user.uFlags & UFLAG_NOIBM) != 0); }
/* term_supports(flags): all of them?  term_supports(): the flags */
JSFN(con_term_supports)
{
   UNUSED;
   if(!argc || JS_IsUndefined(argv[0]) || JS_IsNull(argv[0])) return JS_NewInt32(ctx, termFlags());
   const uint32_t want = uint32_t(jsInt(ctx, argv[0], 0));
   return JS_NewBool(ctx, (uint32_t(termFlags()) & want) == want);
}

/* properties */
JSFN(con_get_attr)  { UNUSED; return JS_NewInt32(ctx, g_attr); }
JSFN(con_set_attr)
{
   UNUSED;
   if(!argc) return JS_UNDEFINED;
   if(JS_IsString(argv[0]))
   {
      /* "NYH": attribute letters as in Ctrl-A codes */
      std::string a = jsStr(ctx, argv[0]), codes;
      for(char c : a) { codes += '\x01'; codes += c; }
      printCtrlA(codes);
   }
   else ansiAttr((int)jsInt(ctx, argv[0], 7));
   return JS_UNDEFINED;
}
JSFN(con_get_lc)    { UNUSED; return JS_NewInt32(ctx, linecounter()); }
JSFN(con_set_lc)    { UNUSED; if(argc) linecounter((int)jsInt(ctx, argv[0], 0)); return JS_UNDEFINED; }
JSFN(con_get_rows)  { UNUSED; return JS_NewInt32(ctx, user.screenLength ? user.screenLength : 24); }
JSFN(con_get_cols)  { UNUSED; return JS_NewInt32(ctx, user.screenWidth ? user.screenWidth : 80); }
JSFN(con_get_false) { UNUSED; return JS_FALSE; }
JSFN(con_get_term)  { UNUSED; return JS_NewString(ctx, ansi_mode ? "ANSI" : "DUMB"); }
JSFN(con_get_status){ UNUSED; return JS_NewInt32(ctx, ansi_mode ? 1 : 0); }

/* ------------------------------------------------------------------ */
/* helpers to build objects                                            */
/* ------------------------------------------------------------------ */

void fn(JSContext *ctx, JSValue obj, const char *name, JSCFunction *f, int n)
{
   JS_SetPropertyStr(ctx, obj, name, JS_NewCFunction(ctx, f, name, n));
}

/* Synchronet's read-only properties take an assignment and ignore it, in
   'use strict' scripts too */
JSFN(set_ignore) { (void)ctx; UNUSED; return JS_UNDEFINED; }

void getset(JSContext *ctx, JSValue obj, const char *name, JSCFunction *get, JSCFunction *set)
{
   JSAtom a = JS_NewAtom(ctx, name);
   JS_DefinePropertyGetSet(ctx, obj, a,
                           JS_NewCFunction(ctx, get, name, 0),
                           JS_NewCFunction(ctx, set ? set : set_ignore, name, 1),
                           JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
   JS_FreeAtom(ctx, a);
}

void str(JSContext *ctx, JSValue obj, const char *name, const std::string& v)
{
   JS_SetPropertyStr(ctx, obj, name, JS_NewStringLen(ctx, v.data(), v.size()));
}

void num(JSContext *ctx, JSValue obj, const char *name, double v)
{
   JS_SetPropertyStr(ctx, obj, name, JS_NewFloat64(ctx, v));
}

/* ------------------------------------------------------------------ */
/* bbs / user / system / js                                            */
/* ------------------------------------------------------------------ */

JSFN(bbs_get_timeleft) { UNUSED; return JS_NewInt32(ctx, timer.left() * 60); }
JSFN(bbs_get_online)   { UNUSED; return JS_NewInt32(ctx, io.baud ? 1 : 2); }   /* ON_REMOTE / ON_LOCAL */
JSFN(bbs_exec)
{
   UNUSED;
   std::string cmd = argc ? jsStr(ctx, argv[0]) : "";
   if(cmd.empty()) return JS_NewInt32(ctx, -1);
   io.flush();
   int rc = pbx_run_program(cmd.c_str(), PBX_RUN_STDIO, g_scriptDir.empty() ? NULL : g_scriptDir.c_str());
   return JS_NewInt32(ctx, rc);
}
JSFN(bbs_log_str) { UNUSED; std::string s = argc ? jsStr(ctx, argv[0]) : ""; jsLog(1, "JS: %s", s.c_str()); return JS_TRUE; }
bool pbx_js_atcode(const std::string& code, std::string& v);
std::string pbx_js_expand_atcodes(const std::string& s);
JSFN(bbs_atcode)
{
   UNUSED;
   std::string c = argc ? jsStr(ctx, argv[0]) : "", v;
   if(!pbx_js_atcode(c, v)) return JS_NULL;
   return JS_NewString(ctx, v.c_str());
}

JSFN(sys_datestr)
{
   UNUSED;
   time_t t = argc ? time_t(jsInt(ctx, argv[0], 0)) : time(nullptr);
   if(argc && JS_IsString(argv[0])) return JS_NewInt32(ctx, 0);
   char b[16];
   struct tm *tm = localtime(&t);
   strftime(b, sizeof b, "%m/%d/%y", tm);
   return JS_NewString(ctx, b);
}
JSFN(sys_timestr)
{
   UNUSED;
   time_t t = argc ? time_t(jsInt(ctx, argv[0], 0)) : time(nullptr);
   char b[48];
   struct tm *tm = localtime(&t);
   strftime(b, sizeof b, "%a %b %d %Y %I:%M %p", tm);
   return JS_NewString(ctx, b);
}
JSFN(sys_secondstr)
{
   UNUSED;
   long s = argc ? (long)jsInt(ctx, argv[0], 0) : 0;
   char b[32];
   snprintf(b, sizeof b, "%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
   return JS_NewString(ctx, b);
}
JSFN(sys_matchuser)
{
   UNUSED;
   std::string n = argc ? jsStr(ctx, argv[0]) : "";
   if(!strcasecmp(n.c_str(), user.name) || (user.alias[0] && !strcasecmp(n.c_str(), user.alias)))
      return JS_NewInt32(ctx, user_recnr + 1);
   return JS_NewInt32(ctx, 0);
}
JSFN(sys_username)
{
   UNUSED;
   int n = argc ? (int)jsInt(ctx, argv[0], 0) : 0;
   if(n == user_recnr + 1) return JS_NewString(ctx, user.alias[0] ? user.alias : user.name);
   return JS_NewString(ctx, "");
}
JSFN(sys_get_timer) { UNUSED; return JS_NewFloat64(ctx, double(clock()) / CLOCKS_PER_SEC); }

/* ------------------------------------------------------------------ */
/* global functions                                                    */
/* ------------------------------------------------------------------ */

JSFN(g_load);
JSFN(g_require);
int runFile(JSContext *ctx, const std::string& path, JSValue *result, JSValueConst scope);

std::string findScript(std::string name)
{
   if(name.empty()) return "";
   if(fileExists(name)) return name;
   if(name.compare(0, 3, "../") == 0 || name.compare(0, 3, "..\\") == 0)       /* "../xtrn/door/x.js": from exec, as in Synchronet */
      if(!g_execDir.empty() && fileExists(g_execDir + name)) return g_execDir + name;
   std::vector<std::string> dirs = { g_modsDir, g_execDir, g_execDir.empty() ? "" : slash(g_execDir + "load"), g_scriptDir };
   for(int ext = 0; ext < 2; ext++)
   {
      std::string n = ext ? name + ".js" : name;
      for(const std::string& d : dirs)
         if(!d.empty() && fileExists(d + n)) return d + n;
   }
   return "";
}

static JSContext *g_mainCtx = nullptr;     /* the main script's; load(scope, ...) makes others */

/* js.load_path_list: folders a script added itself (dorkit) */
static std::string findInPathList(JSContext *ctx, const std::string& name)
{
   std::string found;
   JSValue g = JS_GetGlobalObject(ctx), j = JS_GetPropertyStr(ctx, g, "js"), l = JS_GetPropertyStr(ctx, j, "load_path_list");
   if(JS_IsArray(l))
   {
      JSValue ln = JS_GetPropertyStr(ctx, l, "length");
      int n = (int)jsInt(ctx, ln);
      JS_FreeValue(ctx, ln);
      for(int i = 0; i < n && found.empty(); i++)
      {
         JSValue e = JS_GetPropertyUint32(ctx, l, uint32_t(i));
         std::string d = slash(jsStr(ctx, e));
         JS_FreeValue(ctx, e);
         for(const std::string& f : { d + name, d + name + ".js", g_execDir + d + name })
            if(found.empty() && fileExists(f)) found = f;
      }
   }
   JS_FreeValue(ctx, l); JS_FreeValue(ctx, j); JS_FreeValue(ctx, g);
   return found;
}

/* load(true, file, args...): Synchronet runs it in a thread of its own.  Here
   it is a program of its own, pbxjs, and what the call returns is a queue with
   nothing in it: the doors' background scripts talk through their database */
bool pbx_js_background = false;
JSFN(q_none) { UNUSED; return JS_UNDEFINED; }
JSFN(q_false) { UNUSED; return JS_FALSE; }
static JSValue emptyQueue(JSContext *ctx)
{
   JSValue q = JS_NewObject(ctx);
   fn(ctx, q, "poll", q_false, 1); fn(ctx, q, "read", q_none, 1); fn(ctx, q, "peek", q_none, 1); fn(ctx, q, "write", q_false, 1);
   num(ctx, q, "data_waiting", 0); num(ctx, q, "read_level", 0); num(ctx, q, "write_level", 0);
   return q;
}
bool pbx_run_beside(const std::string& sysDir, const std::vector<std::string>& v);    /* extprog.cpp */

/* load([scope,] file [, args...]) */
JSFN(g_load)
{
   UNUSED;
   int a = 0;
   JSValueConst scope = JS_UNDEFINED;
   if(argc > 0 && (JS_IsObject(argv[0]) || JS_IsBool(argv[0]))) { scope = argv[0]; a = 1; }
   if(argc <= a) return JS_ThrowTypeError(ctx, "load: no file");
   if(JS_IsBool(scope) && JS_ToBool(ctx, scope))
   {
      std::string name = jsStr(ctx, argv[a]), path = findInPathList(ctx, name);
      if(path.empty()) path = findScript(name);
      if(path.empty()) return JS_ThrowReferenceError(ctx, "load: can't find %s", name.c_str());
      std::vector<std::string> v = { path };
      for(int i = a + 1; i < argc; i++) v.push_back(jsStr(ctx, argv[i]));
      if(!pbx_run_beside(hostPath(syspath), v)) jsLog(1, "JS: can't start pbxjs for %s", path.c_str());
      return emptyQueue(ctx);
   }
   if(JS_IsBool(scope)) scope = JS_UNDEFINED;
   if(JS_IsObject(scope) && g_mainCtx)            /* load(js.global, file): the same as load(file) from the main script */
   {
      JSValue mg = JS_GetGlobalObject(g_mainCtx), tg = JS_GetGlobalObject(ctx);
      bool isMain = JS_VALUE_GET_PTR(mg) == JS_VALUE_GET_PTR(scope), isThis = JS_VALUE_GET_PTR(tg) == JS_VALUE_GET_PTR(scope);
      JS_FreeValue(g_mainCtx, mg); JS_FreeValue(ctx, tg);
      if(isMain || isThis) scope = JS_UNDEFINED;
      if(isMain) ctx = g_mainCtx;
   }
   std::string name = jsStr(ctx, argv[a]);
   std::string path = findInPathList(ctx, name);
   if(path.empty()) path = findScript(name);
   if(path.empty()) return JS_ThrowReferenceError(ctx, "load: can't find %s", name.c_str());
   /* argv for the loaded script */
   JSValue glob = JS_GetGlobalObject(ctx);
   JSValue oldArgv = JS_GetPropertyStr(ctx, glob, "argv");
   JSValue arr = JS_NewArray(ctx);
   for(int i = a + 1; i < argc; i++) JS_SetPropertyUint32(ctx, arr, uint32_t(i - a - 1), JS_DupValue(ctx, argv[i]));
   JS_SetPropertyStr(ctx, glob, "argv", arr);
   JS_SetPropertyStr(ctx, glob, "argc", JS_NewInt32(ctx, argc - a - 1));
   JSValue res = JS_UNDEFINED;
   int rc = runFile(ctx, path, &res, scope);
   JS_SetPropertyStr(ctx, glob, "argv", oldArgv);
   JS_FreeValue(ctx, glob);
   if(rc < 0) { JS_FreeValue(ctx, res); return JS_EXCEPTION; }
   return res;
}

/* require([scope,] file, symbol): load once, unless the symbol already exists */
JSFN(g_require)
{
   UNUSED;
   int a = (argc > 0 && JS_IsObject(argv[0])) ? 1 : 0;
   if(argc > a + 1)
   {
      std::string sym = jsStr(ctx, argv[a + 1]);
      JSValue glob = JS_GetGlobalObject(ctx);
      JSValue v = JS_GetPropertyStr(ctx, a ? argv[0] : glob, sym.c_str());
      bool have = !JS_IsUndefined(v);
      JS_FreeValue(ctx, v);
      JS_FreeValue(ctx, glob);
      if(have) return JS_UNDEFINED;
   }
   return g_load(ctx, this_val, a + 1, argv);
}

JSFN(g_exit)
{
   UNUSED;
   g_exitCode = argc ? (int)jsInt(ctx, argv[0], 0) : 0;
   return throwExit(ctx);
}

JSFN(g_log)
{
   UNUSED;
   std::string s;
   int a = (argc > 1 && JS_IsNumber(argv[0])) ? 1 : 0;
   for(int i = a; i < argc; i++) s += jsStr(ctx, argv[i]);
   jsLog(1, "JS: %s", s.c_str());
   return JS_UNDEFINED;
}

JSFN(g_mswait)
{
   UNUSED;
   int ms = argc ? (int)jsInt(ctx, argv[0], 1) : 1;
   io.flush();
   while(ms > 0 && !g_exitRequested)
   {
      int step = ms > 50 ? 50 : ms;
      std::this_thread::sleep_for(std::chrono::milliseconds(step));
      ms -= step;
      byte k = jsReadkey();                     /* keeps carrier/time checks going */
      if(k) g_pending = k;
   }
   return JS_UNDEFINED;
}

JSFN(g_random) { UNUSED; int n = argc ? (int)jsInt(ctx, argv[0], 0) : 0; return JS_NewInt32(ctx, n > 0 ? rand() % n : 0); }
JSFN(g_time)   { UNUSED; return JS_NewInt64(ctx, (int64_t)time(nullptr)); }

/* printf-style formatting with JS values */
static std::string jsFormat(JSContext *ctx, int argc, JSValueConst *argv)
{
   if(argc < 1) return "";
   std::string f = jsStr(ctx, argv[0]), out;
   int a = 1;
   for(size_t i = 0; i < f.size(); i++)
   {
      if(f[i] != '%') { out += f[i]; continue; }
      if(i + 1 < f.size() && f[i + 1] == '%') { out += '%'; i++; continue; }
      size_t j = i + 1;
      while(j < f.size() && strchr("-+ #0123456789.*lh", f[j])) j++;
      if(j >= f.size()) { out += f.substr(i); break; }
      std::string spec = f.substr(i, j - i);
      std::string star;
      size_t sp;
      while((sp = spec.find('*')) != std::string::npos)
      {
         star = std::to_string(a < argc ? (int)jsInt(ctx, argv[a++], 0) : 0);
         spec.replace(sp, 1, star);
      }
      spec.erase(std::remove(spec.begin(), spec.end(), 'l'), spec.end());
      spec.erase(std::remove(spec.begin(), spec.end(), 'h'), spec.end());
      char conv = f[j];
      char buf[512];
      JSValueConst v = a < argc ? argv[a] : JS_UNDEFINED;
      a++;
      switch(conv)
      {
         case 'd': case 'i': case 'u': case 'c': case 'x': case 'X': case 'o':
         {
            long long n = (long long)jsInt(ctx, v, 0);
            if(conv == 'c') { if(JS_IsString(v)) { std::string s = jsStr(ctx, v); n = s.empty() ? ' ' : (unsigned char)s[0]; } snprintf(buf, sizeof buf, (spec + "c").c_str(), int(n)); }
            else snprintf(buf, sizeof buf, (spec + "ll" + conv).c_str(), n);
            out += buf;
            break;
         }
         case 'f': case 'e': case 'g': case 'E': case 'G':
         {
            double d = 0;
            JS_ToFloat64(ctx, &d, v);
            snprintf(buf, sizeof buf, (spec + conv).c_str(), d);
            out += buf;
            break;
         }
         default:
         {
            std::string s = JS_IsUndefined(v) ? "undefined" : jsStr(ctx, v);
            snprintf(buf, sizeof buf, (spec + "s").c_str(), s.c_str());
            out += buf;
            break;
         }
      }
      i = j;
   }
   return out;
}

JSFN(g_format)  { UNUSED; std::string s = jsFormat(ctx, argc, argv); return JS_NewStringLen(ctx, s.data(), s.size()); }
JSFN(g_printf)  { UNUSED; printCtrlA(jsFormat(ctx, argc, argv)); return JS_UNDEFINED; }
JSFN(g_print)   { UNUSED; std::string s; for(int i = 0; i < argc; i++) s += jsStr(ctx, argv[i]); printCtrlA(s + "\r\n"); return JS_UNDEFINED; }
JSFN(g_write)   { UNUSED; for(int i = 0; i < argc; i++) printCtrlA(jsStr(ctx, argv[i])); return JS_UNDEFINED; }
JSFN(g_writeln) { UNUSED; for(int i = 0; i < argc; i++) printCtrlA(jsStr(ctx, argv[i])); rawOut("\r\n"); return JS_UNDEFINED; }
JSFN(g_alert)   { UNUSED; printCtrlA("\x01n\x01h\x01r" + (argc ? jsStr(ctx, argv[0]) : "") + "\x01n\r\n"); return JS_UNDEFINED; }

JSFN(g_strftime)
{
   UNUSED;
   std::string f = argc ? jsStr(ctx, argv[0]) : "%c";
   time_t t = argc > 1 ? time_t(jsInt(ctx, argv[1], 0)) : time(nullptr);
   char b[256];
   struct tm *tm = localtime(&t);
   if(!tm || !strftime(b, sizeof b, f.c_str(), tm)) b[0] = 0;
   return JS_NewString(ctx, b);
}

JSFN(g_truncsp)
{
   UNUSED;
   std::string s = argc ? jsStr(ctx, argv[0]) : "";
   while(!s.empty() && isspace((unsigned char)s.back())) s.pop_back();
   return JS_NewStringLen(ctx, s.data(), s.size());
}
JSFN(g_truncstr)
{
   UNUSED;
   std::string s = argc ? jsStr(ctx, argv[0]) : "", set = argc > 1 ? jsStr(ctx, argv[1]) : "";
   size_t p = s.find_first_of(set);
   if(p != std::string::npos) s.resize(p);
   return JS_NewStringLen(ctx, s.data(), s.size());
}
JSFN(g_ascii)
{
   UNUSED;
   if(argc && JS_IsNumber(argv[0])) { char c = char(jsInt(ctx, argv[0], 32)); return JS_NewStringLen(ctx, &c, 1); }
   std::string s = argc ? jsStr(ctx, argv[0]) : "";
   return JS_NewInt32(ctx, s.empty() ? 0 : (unsigned char)s[0]);
}
JSFN(g_strip_ctrl)
{
   UNUSED;
   std::string s = argc ? jsStr(ctx, argv[0]) : "", r;
   for(size_t i = 0; i < s.size(); i++)
   {
      if(s[i] == 1) { i++; continue; }
      if((unsigned char)s[i] >= 32) r += s[i];
   }
   return JS_NewStringLen(ctx, r.data(), r.size());
}
JSFN(g_strip_exascii)
{
   UNUSED;
   std::string s = argc ? jsStr(ctx, argv[0]) : "", r;
   for(char c : s) if((unsigned char)c < 128) r += c;
   return JS_NewStringLen(ctx, r.data(), r.size());
}
JSFN(g_backslash) { UNUSED; std::string s = slash(argc ? jsStr(ctx, argv[0]) : ""); return JS_NewString(ctx, s.c_str()); }
JSFN(g_fullpath)  { UNUSED; return JS_DupValue(ctx, argc ? argv[0] : JS_UNDEFINED); }

static std::string baseName(const std::string& p)
{
   size_t c = p.find_last_of("/\\:");
   return c == std::string::npos ? p : p.substr(c + 1);
}
JSFN(g_file_getname) { UNUSED; std::string s = baseName(argc ? jsStr(ctx, argv[0]) : ""); return JS_NewString(ctx, s.c_str()); }
JSFN(g_file_getext)
{
   UNUSED;
   std::string s = baseName(argc ? jsStr(ctx, argv[0]) : "");
   size_t d = s.rfind('.');
   if(d == std::string::npos) return JS_UNDEFINED;
   return JS_NewString(ctx, s.substr(d).c_str());
}
JSFN(g_file_exists) { UNUSED; std::string p = argc ? jsStr(ctx, argv[0]) : ""; return JS_NewBool(ctx, fileExists(p) || dirExists(p)); }
/* file_cfgname(path, name): Synchronet looks for host-specific copies first */
JSFN(g_file_cfgname)
{
   UNUSED;
   std::string dir = argc > 0 ? jsStr(ctx, argv[0]) : "", name = argc > 1 ? jsStr(ctx, argv[1]) : "";
   std::string p = dir.empty() ? name : slash(dir) + name;
   return JS_NewString(ctx, p.c_str());
}
JSFN(g_file_touch)
{
   UNUSED;
   std::string p = argc ? jsStr(ctx, argv[0]) : "";
   FILE *f = fopen(p.c_str(), "ab");
   if(!f) return JS_FALSE;
   fclose(f);
   return JS_TRUE;
}
JSFN(g_file_isdir)  { UNUSED; return JS_NewBool(ctx, dirExists(argc ? jsStr(ctx, argv[0]) : "")); }
JSFN(g_file_remove) { UNUSED; return JS_NewBool(ctx, remove((argc ? jsStr(ctx, argv[0]) : "").c_str()) == 0); }
JSFN(g_file_rename)
{
   UNUSED;
   std::string a = argc ? jsStr(ctx, argv[0]) : "", b = argc > 1 ? jsStr(ctx, argv[1]) : "";
   return JS_NewBool(ctx, rename(a.c_str(), b.c_str()) == 0);
}
JSFN(g_file_copy)
{
   UNUSED;
   std::string a = argc ? jsStr(ctx, argv[0]) : "", b = argc > 1 ? jsStr(ctx, argv[1]) : "";
   FILE *in = fopen(a.c_str(), "rb");
   if(!in) return JS_FALSE;
   FILE *out = fopen(b.c_str(), "wb");
   if(!out) { fclose(in); return JS_FALSE; }
   char buf[8192]; size_t n;
   while((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
   fclose(in); fclose(out);
   return JS_TRUE;
}
JSFN(g_file_date)
{
   UNUSED;
   struct stat st;
   if(stat((argc ? jsStr(ctx, argv[0]) : "").c_str(), &st)) return JS_NewInt32(ctx, -1);
   return JS_NewInt64(ctx, (int64_t)st.st_mtime);
}
JSFN(g_file_size)
{
   UNUSED;
   struct stat st;
   if(stat((argc ? jsStr(ctx, argv[0]) : "").c_str(), &st)) return JS_NewInt32(ctx, -1);
   return JS_NewInt64(ctx, (int64_t)st.st_size);
}
JSFN(g_mkdir)
{
   UNUSED;
   std::string p = argc ? jsStr(ctx, argv[0]) : "";
#ifdef _WIN32
   return JS_NewBool(ctx, _mkdir(p.c_str()) == 0);
#else
   return JS_NewBool(ctx, ::mkdir(p.c_str(), 0775) == 0);
#endif
}
JSFN(g_rmdir)
{
   UNUSED;
   std::string p = argc ? jsStr(ctx, argv[0]) : "";
#ifdef _WIN32
   return JS_NewBool(ctx, _rmdir(p.c_str()) == 0);
#else
   return JS_NewBool(ctx, ::rmdir(p.c_str()) == 0);
#endif
}

/* directory(pattern): matching paths, sorted */
JSFN(g_directory)
{
   UNUSED;
   std::vector<std::string> v = jsplat_dir(argc ? jsStr(ctx, argv[0]) : "*");
   JSValue arr = JS_NewArray(ctx);
   for(size_t i = 0; i < v.size(); i++) JS_SetPropertyUint32(ctx, arr, uint32_t(i), JS_NewString(ctx, v[i].c_str()));
   return arr;
}

JSFN(g_word_wrap)
{
   UNUSED;
   std::string s = argc ? jsStr(ctx, argv[0]) : "";
   int w = argc > 1 ? (int)jsInt(ctx, argv[1], 79) : 79;
   std::string out, line, word;
   auto addWord = [&]() {
      if(word.empty()) return;
      if((int)(line.size() + word.size() + (line.empty() ? 0 : 1)) > w) { out += line + "\r\n"; line.clear(); }
      if(!line.empty()) line += ' ';
      line += word; word.clear();
   };
   for(char c : s)
   {
      if(c == '\r') continue;
      if(c == '\n') { addWord(); out += line + "\r\n"; line.clear(); continue; }
      if(c == ' ' || c == '\t') { addWord(); continue; }
      word += c;
   }
   addWord();
   if(!line.empty()) out += line + "\r\n";
   return JS_NewStringLen(ctx, out.data(), out.size());
}

static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
JSFN(g_base64_encode)
{
   UNUSED;
   std::string s = argc ? jsStr(ctx, argv[0]) : "", r;
   for(size_t i = 0; i < s.size(); i += 3)
   {
      unsigned v = (unsigned char)s[i] << 16;
      if(i + 1 < s.size()) v |= (unsigned char)s[i + 1] << 8;
      if(i + 2 < s.size()) v |= (unsigned char)s[i + 2];
      r += b64[(v >> 18) & 63]; r += b64[(v >> 12) & 63];
      r += i + 1 < s.size() ? b64[(v >> 6) & 63] : '=';
      r += i + 2 < s.size() ? b64[v & 63] : '=';
   }
   return JS_NewString(ctx, r.c_str());
}
JSFN(g_base64_decode)
{
   UNUSED;
   std::string s = argc ? jsStr(ctx, argv[0]) : "", r;
   unsigned v = 0; int bits = 0;
   for(char c : s)
   {
      const char *p = strchr(b64, c);
      if(!p || !c) continue;
      v = (v << 6) | unsigned(p - b64); bits += 6;
      if(bits >= 8) { bits -= 8; r += char((v >> bits) & 0xFF); }
   }
   return JS_NewStringLen(ctx, r.data(), r.size());
}

/* ------------------------------------------------------------------ */
/* File class                                                          */
/* ------------------------------------------------------------------ */

static JSClassID g_fileClass = 0;

struct JsFile
{
   std::string name, mode;
   FILE *f = nullptr;
   int error = 0;
   bool ini_dirty = false;
};

static void fileFinalizer(JSRuntime *, JSValue v)
{
   JsFile *jf = (JsFile *)JS_GetOpaque(v, g_fileClass);
   if(jf) { if(jf->f) fclose(jf->f); delete jf; }
}

static JsFile *thisFile(JSContext *ctx, JSValueConst t) { return (JsFile *)JS_GetOpaque2(ctx, t, g_fileClass); }

static JSValue fileCtor(JSContext *ctx, JSValueConst newTarget, int argc, JSValueConst *argv)
{
   JSValue proto = JS_GetPropertyStr(ctx, newTarget, "prototype");
   JSValue obj = JS_NewObjectProtoClass(ctx, proto, g_fileClass);
   JS_FreeValue(ctx, proto);
   JsFile *jf = new JsFile;
   jf->name = argc ? jsStr(ctx, argv[0]) : "";
   JS_SetOpaque(obj, jf);
   return obj;
}

#define FILEFN(name) JSFN(name) { UNUSED; JsFile *jf = thisFile(ctx, this_val); if(!jf) return JS_EXCEPTION;
FILEFN(file_open)
   std::string m = argc ? jsStr(ctx, argv[0]) : "w+";
   if(jf->f) { fclose(jf->f); jf->f = nullptr; }
   std::string cm;
   for(char c : m) if(strchr("rwab+", c)) cm += c;
   if(cm.find('b') == std::string::npos) cm += 'b';
   if(cm[0] == 'r' && cm.find('+') != std::string::npos && !fileExists(jf->name))
      cm = "w+b";                                   /* Synchronet: r+ creates */
   jf->f = fopen(jf->name.c_str(), cm.c_str());
   jf->mode = m;
   jf->error = jf->f ? 0 : errno;
   return JS_NewBool(ctx, jf->f != nullptr);
}
FILEFN(file_close) if(jf->f) { fclose(jf->f); jf->f = nullptr; } return JS_UNDEFINED; }
FILEFN(file_flush) if(jf->f) fflush(jf->f); return JS_TRUE; }
FILEFN(file_read)
   if(!jf->f) return JS_NULL;
   long n = argc ? (long)jsInt(ctx, argv[0], -1) : -1;
   std::string s;
   char buf[8192]; size_t got;
   fseek(jf->f, 0, SEEK_CUR);
   while(n != 0 && (got = fread(buf, 1, n > 0 && n < (long)sizeof buf ? size_t(n) : sizeof buf, jf->f)) > 0)
   { s.append(buf, got); if(n > 0) n -= long(got); }
   return JS_NewStringLen(ctx, s.data(), s.size());
}
FILEFN(file_readln)
   if(!jf->f) return JS_NULL;
   fseek(jf->f, 0, SEEK_CUR);
   std::string s; int c; bool any = false;
   while((c = fgetc(jf->f)) != EOF) { any = true; if(c == '\n') break; s += char(c); }
   if(!any) return JS_NULL;
   if(!s.empty() && s.back() == '\r') s.pop_back();
   return JS_NewStringLen(ctx, s.data(), s.size());
}
FILEFN(file_readAll)
   JSValue arr = JS_NewArray(ctx);
   if(!jf->f) return arr;
   fseek(jf->f, 0, SEEK_CUR);
   std::string s; int c; uint32_t i = 0; bool any = false;
   while((c = fgetc(jf->f)) != EOF)
   {
      any = true;
      if(c == '\n') { if(!s.empty() && s.back() == '\r') s.pop_back(); JS_SetPropertyUint32(ctx, arr, i++, JS_NewStringLen(ctx, s.data(), s.size())); s.clear(); any = false; continue; }
      s += char(c);
   }
   if(any) { if(!s.empty() && s.back() == '\r') s.pop_back(); JS_SetPropertyUint32(ctx, arr, i++, JS_NewStringLen(ctx, s.data(), s.size())); }
   return arr;
}
FILEFN(file_write)
   if(!jf->f) return JS_FALSE;
   fseek(jf->f, 0, SEEK_CUR);
   std::string s = argc ? jsStr(ctx, argv[0]) : "";
   return JS_NewBool(ctx, fwrite(s.data(), 1, s.size(), jf->f) == s.size());
}
FILEFN(file_writeln)
   if(!jf->f) return JS_FALSE;
   fseek(jf->f, 0, SEEK_CUR);
   std::string s = (argc ? jsStr(ctx, argv[0]) : "") + "\r\n";
   return JS_NewBool(ctx, fwrite(s.data(), 1, s.size(), jf->f) == s.size());
}
FILEFN(file_writeAll)
   if(!jf->f || !argc) return JS_FALSE;
   fseek(jf->f, 0, SEEK_CUR);
   int64_t len = 0;
   JSValue l = JS_GetPropertyStr(ctx, argv[0], "length"); len = jsInt(ctx, l, 0); JS_FreeValue(ctx, l);
   for(int64_t i = 0; i < len; i++)
   {
      JSValue v = JS_GetPropertyUint32(ctx, argv[0], uint32_t(i));
      std::string s = jsStr(ctx, v) + "\r\n";
      JS_FreeValue(ctx, v);
      fwrite(s.data(), 1, s.size(), jf->f);
   }
   return JS_TRUE;
}
FILEFN(file_readBin)
   if(!jf->f) return JS_NewInt32(ctx, -1);
   int n = argc ? (int)jsInt(ctx, argv[0], 4) : 4;
   fseek(jf->f, 0, SEEK_CUR);
   unsigned char b[4] = { 0, 0, 0, 0 };
   if(n < 1 || n > 4 || fread(b, 1, size_t(n), jf->f) != size_t(n)) return JS_NewInt32(ctx, -1);
   uint32_t v = b[0] | (b[1] << 8) | (b[2] << 16) | (uint32_t(b[3]) << 24);
   return JS_NewInt64(ctx, v);
}
FILEFN(file_writeBin)
   if(!jf->f) return JS_FALSE;
   uint32_t v = argc ? uint32_t(jsInt(ctx, argv[0], 0)) : 0;
   int n = argc > 1 ? (int)jsInt(ctx, argv[1], 4) : 4;
   fseek(jf->f, 0, SEEK_CUR);
   unsigned char b[4] = { uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24) };
   return JS_NewBool(ctx, n >= 1 && n <= 4 && fwrite(b, 1, size_t(n), jf->f) == size_t(n));
}
FILEFN(file_truncate)
   if(!jf->f) return JS_FALSE;
   long n = argc ? (long)jsInt(ctx, argv[0], 0) : 0;
   fflush(jf->f);
#ifdef _WIN32
   return JS_NewBool(ctx, _chsize(_fileno(jf->f), n) == 0);
#else
   return JS_NewBool(ctx, ftruncate(fileno(jf->f), n) == 0);
#endif
}
FILEFN(file_remove) if(jf->f) { fclose(jf->f); jf->f = nullptr; } return JS_NewBool(ctx, remove(jf->name.c_str()) == 0); }
FILEFN(file_lock)   return JS_TRUE; }

FILEFN(file_get_name)    return JS_NewString(ctx, jf->name.c_str()); }
FILEFN(file_get_exists)  return JS_NewBool(ctx, fileExists(jf->name)); }
FILEFN(file_get_is_open) return JS_NewBool(ctx, jf->f != nullptr); }
FILEFN(file_get_error)   return JS_NewInt32(ctx, jf->error); }
FILEFN(file_get_date)
   struct stat st;
   if(stat(jf->name.c_str(), &st)) return JS_NewInt32(ctx, -1);
   return JS_NewInt64(ctx, (int64_t)st.st_mtime);
}
FILEFN(file_get_length)
   if(jf->f) { fflush(jf->f); long p = ftell(jf->f); fseek(jf->f, 0, SEEK_END); long n = ftell(jf->f); fseek(jf->f, p, SEEK_SET); return JS_NewInt64(ctx, n); }
   struct stat st;
   if(stat(jf->name.c_str(), &st)) return JS_NewInt32(ctx, -1);
   return JS_NewInt64(ctx, (int64_t)st.st_size);
}
FILEFN(file_get_eof)
   if(!jf->f) return JS_TRUE;
   int c = fgetc(jf->f);
   if(c == EOF) return JS_TRUE;
   ungetc(c, jf->f);
   return JS_FALSE;
}
FILEFN(file_get_pos) return JS_NewInt64(ctx, jf->f ? (int64_t)ftell(jf->f) : 0); }
FILEFN(file_set_pos) if(jf->f && argc) fseek(jf->f, (long)jsInt(ctx, argv[0], 0), SEEK_SET); return JS_UNDEFINED; }

/* .ini files: read the whole file (open or not), change, write back */
static std::vector<std::string> iniLines(JsFile *jf)
{
   std::vector<std::string> v;
   FILE *f = jf->f;
   long pos = 0;
   if(f) { fflush(f); pos = ftell(f); fseek(f, 0, SEEK_SET); }
   else f = fopen(jf->name.c_str(), "rb");
   if(!f) return v;
   std::string s; int c;
   while((c = fgetc(f)) != EOF) { if(c == '\n') { if(!s.empty() && s.back() == '\r') s.pop_back(); v.push_back(s); s.clear(); } else s += char(c); }
   if(!s.empty()) v.push_back(s);
   if(jf->f) fseek(f, pos, SEEK_SET); else fclose(f);
   return v;
}

static void iniSave(JsFile *jf, const std::vector<std::string>& v)
{
   std::string s;
   for(const std::string& l : v) s += l + "\r\n";
   if(jf->f)
   {
      fflush(jf->f);
      fseek(jf->f, 0, SEEK_SET);
      fwrite(s.data(), 1, s.size(), jf->f);
      fflush(jf->f);
#ifdef _WIN32
      _chsize(_fileno(jf->f), long(s.size()));
#else
      if(ftruncate(fileno(jf->f), long(s.size()))) {}
#endif
   }
   else
   {
      FILE *f = fopen(jf->name.c_str(), "wb");
      if(f) { fwrite(s.data(), 1, s.size(), f); fclose(f); }
   }
}

static std::string trim(const std::string& s)
{
   size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
   return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

static std::string lower(std::string s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }

/* section "" = before the first [section] (Synchronet: null/undefined) */
static bool iniSection(const std::string& line, std::string& name)
{
   std::string t = trim(line);
   if(t.size() < 2 || t[0] != '[' || t.back() != ']') return false;
   name = trim(t.substr(1, t.size() - 2));
   return true;
}

static bool iniKeyVal(const std::string& line, std::string& k, std::string& v)
{
   std::string t = trim(line);
   if(t.empty() || t[0] == ';' || t[0] == '#' || t[0] == '[') return false;
   size_t e = t.find_first_of("=:");
   if(e == std::string::npos) { k = t; v = ""; return true; }
   k = trim(t.substr(0, e)); v = trim(t.substr(e + 1));
   return true;
}

static std::string sectionArg(JSContext *ctx, JSValueConst v)
{
   return (JS_IsUndefined(v) || JS_IsNull(v)) ? std::string() : jsStr(ctx, v);
}

/* value from a string: number / boolean / string as Synchronet's default type */
static JSValue typedValue(JSContext *ctx, const std::string& v, JSValueConst def)
{
   if(JS_IsNumber(def)) { double d = atof(v.c_str()); if(v.size() > 2 && v[0] == '0' && (v[1] == 'x' || v[1] == 'X')) d = double(strtoll(v.c_str(), nullptr, 16)); return JS_NewFloat64(ctx, d); }
   if(JS_IsBool(def))
   {
      std::string l = lower(v);
      return JS_NewBool(ctx, l == "true" || l == "yes" || l == "on" || atoi(v.c_str()) != 0);
   }
   return JS_NewStringLen(ctx, v.data(), v.size());
}

/* plain value: a number when it looks like one, else a string */
static JSValue autoValue(JSContext *ctx, const std::string& v)
{
   char *end = nullptr;
   double d = strtod(v.c_str(), &end);
   if(!v.empty() && end && !*end && !isspace((unsigned char)v[0])) return JS_NewFloat64(ctx, d);
   std::string l = lower(v);
   if(l == "true") return JS_TRUE;
   if(l == "false") return JS_FALSE;
   return JS_NewStringLen(ctx, v.data(), v.size());
}

FILEFN(file_iniGetValue)
   std::string sec = argc > 0 ? sectionArg(ctx, argv[0]) : "", key = argc > 1 ? lower(jsStr(ctx, argv[1])) : "";
   JSValueConst def = argc > 2 ? argv[2] : JS_UNDEFINED;
   std::string cur;
   for(const std::string& l : iniLines(jf))
   {
      std::string n, k, v;
      if(iniSection(l, n)) { cur = n; continue; }
      if(lower(cur) == lower(sec) && iniKeyVal(l, k, v) && lower(k) == key) return typedValue(ctx, v, def);
   }
   return JS_DupValue(ctx, def);
}

FILEFN(file_iniSetValue)
   std::string sec = argc > 0 ? sectionArg(ctx, argv[0]) : "", key = argc > 1 ? jsStr(ctx, argv[1]) : "";
   std::string val = argc > 2 ? (JS_IsBool(argv[2]) ? (JS_ToBool(ctx, argv[2]) ? "true" : "false") : jsStr(ctx, argv[2])) : "";
   std::vector<std::string> v = iniLines(jf);
   std::string cur;
   int lastInSec = sec.empty() ? -1 : -2;      /* -2: section not found yet */
   for(size_t i = 0; i < v.size(); i++)
   {
      std::string n, k, x;
      if(iniSection(v[i], n)) { cur = n; if(lower(n) == lower(sec)) lastInSec = int(i); continue; }
      if(lower(cur) != lower(sec)) continue;
      if(!trim(v[i]).empty()) lastInSec = int(i);
      if(iniKeyVal(v[i], k, x) && lower(k) == lower(key)) { v[i] = key + " = " + val; iniSave(jf, v); return JS_TRUE; }
   }
   if(lastInSec == -2) { if(!v.empty() && !trim(v.back()).empty()) v.push_back(""); v.push_back("[" + sec + "]"); v.push_back(key + " = " + val); }
   else v.insert(v.begin() + (lastInSec + 1), key + " = " + val);
   iniSave(jf, v);
   return JS_TRUE;
}

FILEFN(file_iniGetSections)
   std::string prefix = argc ? lower(sectionArg(ctx, argv[0])) : "";
   JSValue arr = JS_NewArray(ctx);
   uint32_t i = 0;
   for(const std::string& l : iniLines(jf))
   {
      std::string n;
      if(iniSection(l, n) && lower(n).compare(0, prefix.size(), prefix) == 0)
         JS_SetPropertyUint32(ctx, arr, i++, JS_NewString(ctx, n.c_str()));
   }
   return arr;
}

FILEFN(file_iniGetKeys)
   std::string sec = argc ? lower(sectionArg(ctx, argv[0])) : "";
   JSValue arr = JS_NewArray(ctx);
   uint32_t i = 0;
   std::string cur;
   for(const std::string& l : iniLines(jf))
   {
      std::string n, k, v;
      if(iniSection(l, n)) { cur = lower(n); continue; }
      if(cur == sec && iniKeyVal(l, k, v)) JS_SetPropertyUint32(ctx, arr, i++, JS_NewString(ctx, k.c_str()));
   }
   return arr;
}

static JSValue sectionObject(JSContext *ctx, JsFile *jf, const std::string& sec)
{
   JSValue o = JS_NewObject(ctx);
   std::string cur;
   bool found = sec.empty();
   for(const std::string& l : iniLines(jf))
   {
      std::string n, k, v;
      if(iniSection(l, n)) { cur = lower(n); if(cur == lower(sec)) found = true; continue; }
      if(cur == lower(sec) && iniKeyVal(l, k, v)) JS_SetPropertyStr(ctx, o, k.c_str(), autoValue(ctx, v));
   }
   if(!found) { JS_FreeValue(ctx, o); return JS_NULL; }
   return o;
}

FILEFN(file_iniGetObject) return sectionObject(ctx, jf, argc ? sectionArg(ctx, argv[0]) : ""); }

FILEFN(file_iniGetAllObjects)
   std::string nameProp = argc > 0 && !JS_IsUndefined(argv[0]) ? jsStr(ctx, argv[0]) : "name";
   std::string prefix = argc > 1 ? lower(sectionArg(ctx, argv[1])) : "";
   JSValue arr = JS_NewArray(ctx);
   uint32_t i = 0;
   for(const std::string& l : iniLines(jf))
   {
      std::string n;
      if(!iniSection(l, n) || lower(n).compare(0, prefix.size(), prefix)) continue;
      JSValue o = sectionObject(ctx, jf, n);
      JS_SetPropertyStr(ctx, o, nameProp.c_str(), JS_NewString(ctx, n.substr(prefix.size()).c_str()));
      JS_SetPropertyUint32(ctx, arr, i++, o);
   }
   return arr;
}

FILEFN(file_iniSetObject)
   if(argc < 2 || !JS_IsObject(argv[1])) return JS_FALSE;
   JSPropertyEnum *props = nullptr; uint32_t n = 0;
   if(JS_GetOwnPropertyNames(ctx, &props, &n, argv[1], JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY)) return JS_FALSE;
   for(uint32_t i = 0; i < n; i++)
   {
      JSValue k = JS_AtomToString(ctx, props[i].atom);
      JSValue v = JS_GetProperty(ctx, argv[1], props[i].atom);
      JSValueConst a[3] = { argv[0], k, v };
      JSValue r = file_iniSetValue(ctx, this_val, 3, a);
      JS_FreeValue(ctx, r); JS_FreeValue(ctx, k); JS_FreeValue(ctx, v);
   }
   JS_FreePropertyEnum(ctx, props, n);
   return JS_TRUE;
}

FILEFN(file_iniRemoveKey)
   std::string sec = argc > 0 ? lower(sectionArg(ctx, argv[0])) : "", key = argc > 1 ? lower(jsStr(ctx, argv[1])) : "";
   std::vector<std::string> v = iniLines(jf);
   std::string cur;
   for(size_t i = 0; i < v.size(); i++)
   {
      std::string n, k, x;
      if(iniSection(v[i], n)) { cur = lower(n); continue; }
      if(cur == sec && iniKeyVal(v[i], k, x) && lower(k) == key) { v.erase(v.begin() + i); iniSave(jf, v); return JS_TRUE; }
   }
   return JS_FALSE;
}

FILEFN(file_iniRemoveSection)
   std::string sec = argc > 0 ? lower(sectionArg(ctx, argv[0])) : "";
   std::vector<std::string> v = iniLines(jf), out;
   bool in = false, found = false;
   for(const std::string& l : v)
   {
      std::string n;
      if(iniSection(l, n)) { in = lower(n) == sec; if(in) { found = true; continue; } }
      if(!in) out.push_back(l);
   }
   if(found) iniSave(jf, out);
   return JS_NewBool(ctx, found);
}

/* PB-X: the rest of Synchronet's File class */
FILEFN(file_rewind) if(!jf->f) return JS_FALSE; rewind(jf->f); return JS_TRUE; }
FILEFN(file_clearError) jf->error = 0; if(jf->f) clearerr(jf->f); return JS_UNDEFINED; }
FILEFN(file_raw_read)
   if(!jf->f) return JS_NULL;
   int n = argc ? (int)jsInt(ctx, argv[0], 1) : 1;
   std::string b(size_t(n > 0 ? n : 1), '\0');
   size_t got = fread(&b[0], 1, b.size(), jf->f);
   b.resize(got);
   return JS_NewStringLen(ctx, b.data(), b.size());
}
FILEFN(file_raw_write)
   if(!jf->f || !argc) return JS_FALSE;
   std::string d = jsStr(ctx, argv[0]);
   return JS_NewBool(ctx, fwrite(d.data(), 1, d.size(), jf->f) == d.size());
}
FILEFN(file_raw_pollin) return JS_NewBool(ctx, jf->f && !feof(jf->f)); }
/* iniReadAll(): every line as an array */
FILEFN(file_iniReadAll)
   std::vector<std::string> v = iniLines(jf);
   JSValue a = JS_NewArray(ctx);
   for(size_t i = 0; i < v.size(); i++) JS_SetPropertyUint32(ctx, a, uint32_t(i), JS_NewString(ctx, v[i].c_str()));
   return a;
}
/* iniRemoveSections([prefix]) */
FILEFN(file_iniRemoveSections)
   std::string pfx = argc > 0 && !JS_IsUndefined(argv[0]) ? lower(jsStr(ctx, argv[0])) : "";
   std::vector<std::string> v = iniLines(jf), out;
   bool in = false, any = false;
   for(const std::string& l : v)
   {
      std::string n;
      if(iniSection(l, n)) { in = lower(n).compare(0, pfx.size(), pfx) == 0; if(in) { any = true; continue; } }
      if(!in) out.push_back(l);
   }
   if(any) iniSave(jf, out);
   return JS_TRUE;
}
/* iniSetAllObjects(array [,name_property="name"]) */
FILEFN(file_iniSetAllObjects)
   if(!argc || !JS_IsArray(argv[0])) return JS_FALSE;
   std::string key = argc > 1 ? jsStr(ctx, argv[1]) : "name";
   JSValue lv = JS_GetPropertyStr(ctx, argv[0], "length");
   int64_t len = jsInt(ctx, lv, 0);
   JS_FreeValue(ctx, lv);
   for(int64_t i = 0; i < len; i++)
   {
      JSValue o = JS_GetPropertyUint32(ctx, argv[0], uint32_t(i));
      JSValue nm = JS_GetPropertyStr(ctx, o, key.c_str());
      JSValue copy = JS_NewObject(ctx);
      JSPropertyEnum *props = nullptr; uint32_t n = 0;
      if(JS_GetOwnPropertyNames(ctx, &props, &n, o, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) == 0)
      {
         for(uint32_t k = 0; k < n; k++)
         {
            const char *pn = JS_AtomToCString(ctx, props[k].atom);
            if(pn && key != pn) JS_SetProperty(ctx, copy, props[k].atom, JS_GetProperty(ctx, o, props[k].atom));
            if(pn) JS_FreeCString(ctx, pn);
         }
         JS_FreePropertyEnum(ctx, props, n);
      }
      JSValueConst args[2] = { nm, copy };
      JSValue r = file_iniSetObject(ctx, this_val, 2, args);
      JS_FreeValue(ctx, r); JS_FreeValue(ctx, copy); JS_FreeValue(ctx, nm); JS_FreeValue(ctx, o);
   }
   return JS_TRUE;
}

static void defineFileClass(JSContext *ctx)
{
   JSRuntime *rt = JS_GetRuntime(ctx);
   if(!g_fileClass) JS_NewClassID(rt, &g_fileClass);
   if(!JS_IsRegisteredClass(rt, g_fileClass))
   {
      JSClassDef def;
      memset(&def, 0, sizeof def);
      def.class_name = "File";
      def.finalizer = fileFinalizer;
      JS_NewClass(rt, g_fileClass, &def);
   }
   JSValue proto = JS_NewObject(ctx);
   fn(ctx, proto, "open", file_open, 1);
   fn(ctx, proto, "close", file_close, 0);
   fn(ctx, proto, "flush", file_flush, 0);
   fn(ctx, proto, "read", file_read, 1);
   fn(ctx, proto, "readln", file_readln, 1);
   fn(ctx, proto, "readAll", file_readAll, 0);
   fn(ctx, proto, "write", file_write, 1);
   fn(ctx, proto, "writeln", file_writeln, 1);
   fn(ctx, proto, "writeAll", file_writeAll, 1);
   fn(ctx, proto, "readBin", file_readBin, 1);
   fn(ctx, proto, "writeBin", file_writeBin, 2);
   fn(ctx, proto, "truncate", file_truncate, 1);
   fn(ctx, proto, "remove", file_remove, 0);
   fn(ctx, proto, "lock", file_lock, 0);
   fn(ctx, proto, "unlock", file_lock, 0);
   fn(ctx, proto, "iniGetValue", file_iniGetValue, 3);
   fn(ctx, proto, "iniSetValue", file_iniSetValue, 3);
   fn(ctx, proto, "iniGetSections", file_iniGetSections, 1);
   fn(ctx, proto, "iniGetKeys", file_iniGetKeys, 1);
   fn(ctx, proto, "iniGetObject", file_iniGetObject, 1);
   fn(ctx, proto, "iniGetAllObjects", file_iniGetAllObjects, 2);
   fn(ctx, proto, "iniSetObject", file_iniSetObject, 2);
   fn(ctx, proto, "iniRemoveKey", file_iniRemoveKey, 2);
   fn(ctx, proto, "iniRemoveSection", file_iniRemoveSection, 1);
   fn(ctx, proto, "iniRemoveSections", file_iniRemoveSections, 1);
   fn(ctx, proto, "iniReadAll", file_iniReadAll, 0);
   fn(ctx, proto, "iniSetAllObjects", file_iniSetAllObjects, 2);
   fn(ctx, proto, "rewind", file_rewind, 0);
   fn(ctx, proto, "clearError", file_clearError, 0); fn(ctx, proto, "clear_error", file_clearError, 0);
   fn(ctx, proto, "raw_read", file_raw_read, 1); fn(ctx, proto, "raw_write", file_raw_write, 1);
   fn(ctx, proto, "raw_pollin", file_raw_pollin, 1);
   getset(ctx, proto, "name", file_get_name, nullptr);
   getset(ctx, proto, "exists", file_get_exists, nullptr);
   getset(ctx, proto, "is_open", file_get_is_open, nullptr);
   getset(ctx, proto, "error", file_get_error, nullptr);
   getset(ctx, proto, "date", file_get_date, nullptr);
   getset(ctx, proto, "length", file_get_length, nullptr);
   getset(ctx, proto, "eof", file_get_eof, nullptr);
   getset(ctx, proto, "position", file_get_pos, file_set_pos);
   JS_SetClassProto(ctx, g_fileClass, JS_DupValue(ctx, proto));
   JSValue ctor = JS_NewCFunction2(ctx, fileCtor, "File", 1, JS_CFUNC_constructor, 0);
   JS_SetConstructor(ctx, ctor, proto);
   JS_FreeValue(ctx, proto);
   JSValue glob = JS_GetGlobalObject(ctx);
   JS_SetPropertyStr(ctx, glob, "File", ctor);
   JS_FreeValue(ctx, glob);
}


/* ------------------------------------------------------------------ */
/* Socket class (TCP client: what json-client.js and doors use)        */
/* ------------------------------------------------------------------ */

static JSClassID g_sockClass = 0;

struct JsSock
{
   intptr_t s = -1;
   int error = 0;
   std::string rbuf;
   bool connected = false;
};

static void sockFinalizer(JSRuntime *, JSValue v)
{
   JsSock *js = (JsSock *)JS_GetOpaque(v, g_sockClass);
   if(js) { if(js->s >= 0) jsplat_close(js->s); delete js; }
}

static JsSock *thisSock(JSContext *ctx, JSValueConst t) { return (JsSock *)JS_GetOpaque2(ctx, t, g_sockClass); }

static JSValue sockCtor(JSContext *ctx, JSValueConst newTarget, int, JSValueConst *)
{
   JSValue proto = JS_GetPropertyStr(ctx, newTarget, "prototype");
   JSValue obj = JS_NewObjectProtoClass(ctx, proto, g_sockClass);
   JS_FreeValue(ctx, proto);
   JS_SetOpaque(obj, new JsSock);
   return obj;
}

/* seconds, also a part of one (0.25), as milliseconds */
static int jsSecs(JSContext *ctx, JSValueConst v, int def)
{
   double d = def;
   if(!JS_IsUndefined(v) && !JS_IsNull(v) && (JS_ToFloat64(ctx, &d, v) < 0 || d != d)) d = def;
   return d <= 0 ? 0 : d > 2000000 ? 2000000000 : int(d * 1000 + .5);
}

/* read what has arrived into rbuf; false when the other side closed */
static bool sockFill(JsSock *js, int ms)
{
   if(js->s < 0) return false;
   char buf[4096];
   int n = jsplat_recv(js->s, buf, sizeof buf, ms);
   if(n < 0) { js->connected = false; return false; }
   js->rbuf.append(buf, size_t(n));
   return true;
}

#define SOCKFN(name) JSFN(name) { UNUSED; JsSock *js = thisSock(ctx, this_val); if(!js) return JS_EXCEPTION;
SOCKFN(sock_connect)
   std::string host = argc ? jsStr(ctx, argv[0]) : "";
   int port = argc > 1 ? (int)jsInt(ctx, argv[1], 0) : 0;
   int tmo = argc > 2 ? jsSecs(ctx, argv[2], 10) : 10000;
   if(js->s >= 0) { jsplat_close(js->s); js->s = -1; }
   js->s = jsplat_connect(host.c_str(), port, tmo, &js->error);
   js->connected = js->s >= 0;
   js->rbuf.clear();
   return JS_NewBool(ctx, js->connected);
}
SOCKFN(sock_send)
   if(js->s < 0) return JS_FALSE;
   std::string d = argc ? jsStr(ctx, argv[0]) : "";
   if(!jsplat_send(js->s, d.data(), d.size())) { js->connected = false; return JS_FALSE; }
   return JS_TRUE;
}
SOCKFN(sock_sendline)
   if(js->s < 0) return JS_FALSE;
   std::string d = (argc ? jsStr(ctx, argv[0]) : "") + "\r\n";
   if(!jsplat_send(js->s, d.data(), d.size())) { js->connected = false; return JS_FALSE; }
   return JS_TRUE;
}
SOCKFN(sock_recv)
   int max = argc > 0 ? (int)jsInt(ctx, argv[0], 512) : 512;
   int tmo = argc > 1 ? jsSecs(ctx, argv[1], 0) : 0;
   if(js->rbuf.empty()) sockFill(js, tmo);
   if(js->rbuf.empty()) return JS_NULL;
   size_t n = std::min(js->rbuf.size(), size_t(max > 0 ? max : 512));
   std::string r = js->rbuf.substr(0, n);
   js->rbuf.erase(0, n);
   return JS_NewStringLen(ctx, r.data(), r.size());
}
SOCKFN(sock_recvline)
   int max = argc > 0 ? (int)jsInt(ctx, argv[0], 512) : 512;
   int tmo = argc > 1 ? jsSecs(ctx, argv[1], 30) : 30000;
   auto start = std::chrono::steady_clock::now();
   for(;;)
   {
      size_t nl = js->rbuf.find('\n');
      if(nl != std::string::npos || (int)js->rbuf.size() >= max)
      {
         size_t n = nl != std::string::npos ? nl : size_t(max);
         std::string r = js->rbuf.substr(0, n);
         js->rbuf.erase(0, nl != std::string::npos ? n + 1 : n);
         if(!r.empty() && r.back() == '\r') r.pop_back();
         return JS_NewStringLen(ctx, r.data(), r.size());
      }
      int left = tmo - (int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
      if(left <= 0 || !sockFill(js, left < 100 ? left : 100)) { if(!js->connected || left <= 0) return JS_NULL; }
   }
}
SOCKFN(sock_poll)
   int tmo = argc > 0 ? jsSecs(ctx, argv[0], 0) : 0;
   /* poll(t, true) asks whether it can send, as Synchronet's http.js does before each line: sends block here, so yes */
   if(argc > 1 && JS_ToBool(ctx, argv[1])) return JS_NewInt32(ctx, js->s >= 0 && js->connected);
   if(!js->rbuf.empty()) return JS_NewInt32(ctx, 1);
   if(js->s < 0) return JS_NewInt32(ctx, 0);
   return JS_NewInt32(ctx, jsplat_wait(js->s, tmo));
}
SOCKFN(sock_close) if(js->s >= 0) { jsplat_close(js->s); js->s = -1; } js->connected = false; return JS_UNDEFINED; }
SOCKFN(sock_get_connected)
   if(js->s < 0 || !js->connected) return JS_FALSE;
   if(js->rbuf.empty()) sockFill(js, 0);
   return JS_NewBool(ctx, js->connected || !js->rbuf.empty());
}
SOCKFN(sock_get_waiting)
   if(js->rbuf.empty()) sockFill(js, 0);
   return JS_NewBool(ctx, !js->rbuf.empty());
}
SOCKFN(sock_get_nread)
   if(js->rbuf.empty()) sockFill(js, 0);
   return JS_NewInt32(ctx, int(js->rbuf.size()));
}
SOCKFN(sock_get_error) return JS_NewInt32(ctx, js->error); }
SOCKFN(sock_get_desc)  return JS_NewInt64(ctx, (int64_t)js->s); }

/* PB-X: server sockets, TLS, binary data, peek - the rest of Synchronet's Socket */
struct JsSockExtra { std::string bindAddr; int bindPort = 0; };
static std::map<JsSock *, JsSockExtra> g_sockExtra;

SOCKFN(sock_bind)
   g_sockExtra[js].bindPort = argc ? (int)jsInt(ctx, argv[0], 0) : 0;
   g_sockExtra[js].bindAddr = argc > 1 ? jsStr(ctx, argv[1]) : "";
   return JS_TRUE;
}
SOCKFN(sock_listen)
   JsSockExtra& x = g_sockExtra[js];
   if(js->s >= 0) { jsplat_close(js->s); js->s = -1; }
   int bound = 0;
   js->s = jsplat_listen(x.bindAddr.c_str(), x.bindPort, argc ? (int)jsInt(ctx, argv[0], 5) : 5, &bound);
   if(js->s < 0) { js->error = -1; return JS_FALSE; }
   x.bindPort = bound;
   return JS_TRUE;
}
SOCKFN(sock_accept)
   if(js->s < 0) return JS_NULL;
   std::string peer;
   int pport = 0;
   intptr_t c = jsplat_accept(js->s, argc ? jsSecs(ctx, argv[0], 0) : -1, &peer, &pport);
   if(c < 0) return JS_NULL;
   JSValue glob = JS_GetGlobalObject(ctx);
   JSValue ctor = JS_GetPropertyStr(ctx, glob, "Socket");
   JSValue o = JS_CallConstructor(ctx, ctor, 0, nullptr);
   JS_FreeValue(ctx, ctor); JS_FreeValue(ctx, glob);
   JsSock *n = (JsSock *)JS_GetOpaque(o, g_sockClass);
   if(n) { n->s = c; n->connected = true; }
   return o;
}
SOCKFN(sock_connectTLS)
   JSValue r = sock_connect(ctx, this_val, argc, argv);
   if(!JS_ToBool(ctx, r)) return r;
   std::string host = argc ? jsStr(ctx, argv[0]) : "";
   if(!jsplat_tls_start(js->s, host.c_str())) { jsplat_close(js->s); js->s = -1; js->connected = false; return JS_FALSE; }
   return JS_TRUE;
}
/* sendBin(value, bytes=4) / recvBin(bytes=4): network byte order */
SOCKFN(sock_sendBin)
   if(js->s < 0 || !argc) return JS_FALSE;
   int64_t v = jsInt(ctx, argv[0], 0);
   int n = argc > 1 ? (int)jsInt(ctx, argv[1], 4) : 4;
   if(n != 1 && n != 2 && n != 4) n = 4;
   char b[4];
   for(int i = 0; i < n; i++) b[i] = char((v >> (8 * (n - 1 - i))) & 0xFF);
   return JS_NewBool(ctx, jsplat_send(js->s, b, size_t(n)));
}
SOCKFN(sock_recvBin)
   int n = argc ? (int)jsInt(ctx, argv[0], 4) : 4;
   if(n != 1 && n != 2 && n != 4) n = 4;
   auto start = std::chrono::steady_clock::now();
   while((int)js->rbuf.size() < n && std::chrono::steady_clock::now() - start < std::chrono::seconds(30))
      if(!sockFill(js, 100) && !js->connected) break;
   if((int)js->rbuf.size() < n) return JS_NULL;
   int64_t v = 0;
   for(int i = 0; i < n; i++) v = (v << 8) | (unsigned char)js->rbuf[size_t(i)];
   js->rbuf.erase(0, size_t(n));
   return JS_NewInt64(ctx, v);
}
SOCKFN(sock_peek)
   int max = argc ? (int)jsInt(ctx, argv[0], 512) : 512;
   if(js->rbuf.empty()) sockFill(js, 0);
   if(js->rbuf.empty()) return JS_NULL;
   std::string r = js->rbuf.substr(0, size_t(max > 0 ? max : 512));
   return JS_NewStringLen(ctx, r.data(), r.size());
}
SOCKFN(sock_sendfile)
   if(js->s < 0 || !argc) return JS_FALSE;
   FILE *f = fopen(jsStr(ctx, argv[0]).c_str(), "rb");
   if(!f) return JS_FALSE;
   char b[8192];
   size_t n;
   bool ok = true;
   while(ok && (n = fread(b, 1, sizeof b, f)) > 0) ok = jsplat_send(js->s, b, n);
   fclose(f);
   return JS_NewBool(ctx, ok);
}
SOCKFN(sock_true) return JS_TRUE; }
SOCKFN(sock_zero) return JS_NewInt32(ctx, 0); }
static JSValue sockAddr(JSContext *ctx, JsSock *js, bool local, bool wantPort)
{
   std::string h;
   int p = 0;
   if(js->s < 0 || !jsplat_peer(js->s, local, h, p)) return wantPort ? JS_NewInt32(ctx, 0) : JS_NewString(ctx, "");
   return wantPort ? JS_NewInt32(ctx, p) : JS_NewString(ctx, h.c_str());
}
SOCKFN(sock_get_local_ip)    return sockAddr(ctx, js, true, false); }
SOCKFN(sock_get_local_port)  return sockAddr(ctx, js, true, true); }
SOCKFN(sock_get_remote_ip)   return sockAddr(ctx, js, false, false); }
SOCKFN(sock_get_remote_port) return sockAddr(ctx, js, false, true); }
SOCKFN(sock_get_is_writeable) return JS_NewBool(ctx, js->s >= 0); }

static void defineSocketClass(JSContext *ctx)
{
   JSRuntime *rt = JS_GetRuntime(ctx);
   if(!g_sockClass) JS_NewClassID(rt, &g_sockClass);
   if(!JS_IsRegisteredClass(rt, g_sockClass))
   {
      JSClassDef def;
      memset(&def, 0, sizeof def);
      def.class_name = "Socket";
      def.finalizer = sockFinalizer;
      JS_NewClass(rt, g_sockClass, &def);
   }
   JSValue proto = JS_NewObject(ctx);
   fn(ctx, proto, "connect", sock_connect, 3);
   fn(ctx, proto, "send", sock_send, 1);       fn(ctx, proto, "write", sock_send, 1);
   fn(ctx, proto, "sendline", sock_sendline, 1); fn(ctx, proto, "writeln", sock_sendline, 1);
   fn(ctx, proto, "recv", sock_recv, 2);       fn(ctx, proto, "read", sock_recv, 2);
   fn(ctx, proto, "recvline", sock_recvline, 2); fn(ctx, proto, "readln", sock_recvline, 2);
   fn(ctx, proto, "poll", sock_poll, 1);
   fn(ctx, proto, "close", sock_close, 0);
   fn(ctx, proto, "bind", sock_bind, 2);       fn(ctx, proto, "listen", sock_listen, 1);
   fn(ctx, proto, "accept", sock_accept, 1);   fn(ctx, proto, "acceptTLS", sock_accept, 1);
   fn(ctx, proto, "connectTLS", sock_connectTLS, 3);
   fn(ctx, proto, "sendBin", sock_sendBin, 2); fn(ctx, proto, "writeBin", sock_sendBin, 2);
   fn(ctx, proto, "recvBin", sock_recvBin, 1); fn(ctx, proto, "readBin", sock_recvBin, 1);
   fn(ctx, proto, "peek", sock_peek, 1);       fn(ctx, proto, "readline", sock_recvline, 2);
   fn(ctx, proto, "sendfile", sock_sendfile, 1);
   fn(ctx, proto, "sendto", sock_send, 3);     fn(ctx, proto, "recvfrom", sock_recv, 2);
   fn(ctx, proto, "getoption", sock_zero, 1);  fn(ctx, proto, "setoption", sock_true, 2);
   fn(ctx, proto, "ioctl", sock_zero, 2);
   fn(ctx, proto, "once", sock_zero, 2);       fn(ctx, proto, "on", sock_zero, 2);
   fn(ctx, proto, "clearOn", sock_true, 2);    fn(ctx, proto, "clearOnce", sock_true, 2);
   getset(ctx, proto, "local_ip_address", sock_get_local_ip, nullptr);
   getset(ctx, proto, "local_port", sock_get_local_port, nullptr);
   getset(ctx, proto, "remote_ip_address", sock_get_remote_ip, nullptr);
   getset(ctx, proto, "remote_port", sock_get_remote_port, nullptr);
   getset(ctx, proto, "is_writeable", sock_get_is_writeable, nullptr);
   getset(ctx, proto, "ssl_session", sock_get_is_writeable, nullptr);
   getset(ctx, proto, "is_connected", sock_get_connected, nullptr);
   getset(ctx, proto, "data_waiting", sock_get_waiting, nullptr);
   getset(ctx, proto, "nread", sock_get_nread, nullptr);
   getset(ctx, proto, "error", sock_get_error, nullptr);
   getset(ctx, proto, "last_error", sock_get_error, nullptr);
   getset(ctx, proto, "descriptor", sock_get_desc, nullptr);
   JS_SetClassProto(ctx, g_sockClass, JS_DupValue(ctx, proto));
   JSValue ctor = JS_NewCFunction2(ctx, sockCtor, "Socket", 2, JS_CFUNC_constructor, 0);
   JS_SetConstructor(ctx, ctor, proto);
   JS_FreeValue(ctx, proto);
   JSValue glob = JS_GetGlobalObject(ctx);
   JS_SetPropertyStr(ctx, glob, "Socket", ctor);
   num(ctx, glob, "SOCK_STREAM", 1);
   num(ctx, glob, "SOCK_DGRAM", 2);
   JS_FreeValue(ctx, glob);
}

/* ------------------------------------------------------------------ */
/* running                                                             */
/* ------------------------------------------------------------------ */

static void showError(JSContext *ctx)
{
   JSValue e = JS_GetException(ctx);
   if(g_exitRequested) { JS_FreeValue(ctx, e); return; }
   std::string msg = jsStr(ctx, e);
   JSValue st = JS_GetPropertyStr(ctx, e, "stack");
   std::string stack = JS_IsUndefined(st) ? "" : jsStr(ctx, st);
   JS_FreeValue(ctx, st);
   JS_FreeValue(ctx, e);
   jsLog(1, "JS error: %s %s", msg.c_str(), stack.c_str());
   {
      size_t a = stack.find("at "), b = a == std::string::npos ? a : stack.find('\n', a);
      std::string at = a == std::string::npos ? "" : stack.substr(a, b == std::string::npos ? b : b - a);
      size_t sl = at.find_last_of("/\\");
      if(sl != std::string::npos) at = at.substr(sl + 1);
      while(!at.empty() && at.back() == ')') at.pop_back();
      if(!at.empty()) msg += " (" + at + ")";
   }
   printCtrlA("\r\n\x01n\x01h\x01r!JavaScript error: " + msg + "\x01n\r\n");
}

/* returns 0, or -1 with the exception left in ctx */
int runFile(JSContext *ctx, const std::string& path, JSValue *result, JSValueConst scope)
{
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) { JS_ThrowReferenceError(ctx, "can't open %s", path.c_str()); return -1; }
   std::string src;
   char buf[16384]; size_t n;
   while((n = fread(buf, 1, sizeof buf, f)) > 0) src.append(buf, n);
   fclose(f);
   if(src.size() > 2 && src[0] == '#' && src[1] == '!') src[0] = src[1] = '/';
   if(src.compare(0, 3, "\xEF\xBB\xBF") == 0) src.erase(0, 3);
   src = pbx_js_modern(src);
   src = pbxJsUtf8(src.data(), src.size());
   std::string saveDir = g_scriptDir;
   size_t cut = path.find_last_of("/\\");
   g_scriptDir = cut == std::string::npos ? "" : path.substr(0, cut + 1);
   JSValue r;
   if(JS_IsObject(scope))
   {
      /* load(scope, file): the file runs with its own global object, which
         starts with everything the main one has; what it defines is then
         put on scope, and "this" as the result means scope */
      JSContext *c2 = JS_NewContext(JS_GetRuntime(ctx));
      JSValue g1 = JS_GetGlobalObject(ctx), g2 = JS_GetGlobalObject(c2);
      JS_FreeValue(c2, JS_Eval(c2, pbx_js_prelude, strlen(pbx_js_prelude), "<prelude>", JS_EVAL_TYPE_GLOBAL));
      fn(c2, g2, "load", g_load, 1);        /* what it loads goes to the same place */
      fn(c2, g2, "require", g_require, 2);
      JSPropertyEnum *props = nullptr; uint32_t np = 0;
      std::vector<std::string> before;
      if(!JS_GetOwnPropertyNames(ctx, &props, &np, g1, JS_GPN_STRING_MASK))
      {
         for(uint32_t i = 0; i < np; i++)
         {
            const char *n = JS_AtomToCString(ctx, props[i].atom);
            if(n)
            {
               JSValue v2 = JS_GetPropertyStr(c2, g2, n);
               bool builtin = !JS_IsUndefined(v2);          /* Object, Math ... of c2 */
               JS_FreeValue(c2, v2);
               if(!builtin) JS_SetPropertyStr(c2, g2, n, JS_GetPropertyStr(ctx, g1, n));
               before.push_back(n);
               JS_FreeCString(ctx, n);
            }
         }
         JS_FreePropertyEnum(ctx, props, np);
      }
      /* the scope's own properties come first */
      if(!JS_GetOwnPropertyNames(ctx, &props, &np, scope, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY))
      {
         for(uint32_t i = 0; i < np; i++)
            JS_SetProperty(c2, g2, props[i].atom, JS_GetProperty(ctx, scope, props[i].atom));
         JS_FreePropertyEnum(ctx, props, np);
      }
      r = JS_Eval(c2, src.data(), src.size(), path.c_str(), JS_EVAL_TYPE_GLOBAL);
      if(JS_IsException(r))
      {
         JS_Throw(ctx, JS_GetException(c2));
      }
      else
      {
         /* new names -> scope */
         if(!JS_GetOwnPropertyNames(c2, &props, &np, g2, JS_GPN_STRING_MASK))
         {
            for(uint32_t i = 0; i < np; i++)
            {
               const char *n = JS_AtomToCString(c2, props[i].atom);
               if(n && std::find(before.begin(), before.end(), std::string(n)) == before.end())
               {
                  JSValue v = JS_GetPropertyStr(c2, g2, n);
                  bool builtin = false;
                  { JSValue t = JS_GetPropertyStr(ctx, g1, n); builtin = !JS_IsUndefined(t) && JS_IsFunction(ctx, t) && JS_IsFunction(ctx, v) && false; JS_FreeValue(ctx, t); }
                  if(!builtin) JS_SetPropertyStr(ctx, scope, n, v); else JS_FreeValue(c2, v);
               }
               if(n) JS_FreeCString(c2, n);
            }
            JS_FreePropertyEnum(c2, props, np);
         }
         if(JS_IsObject(r) && JS_VALUE_GET_PTR(r) == JS_VALUE_GET_PTR(g2))
         {
            JS_FreeValue(c2, r);
            r = JS_DupValue(ctx, scope);
         }
      }
      JS_FreeValue(ctx, g1);
      JS_FreeValue(c2, g2);
      JS_FreeContext(c2);
   }
   else r = JS_Eval(ctx, src.data(), src.size(), path.c_str(), JS_EVAL_TYPE_GLOBAL);
   g_scriptDir = saveDir;
   if(JS_IsException(r)) return -1;
   if(result) *result = r; else JS_FreeValue(ctx, r);
   return 0;
}

/* js.on_exit("code"): run when the script ends, the last one first */
static std::vector<std::string> g_onExit;
JSFN(js_on_exit) { UNUSED; if(argc) g_onExit.push_back(jsStr(ctx, argv[0])); return JS_UNDEFINED; }

static std::string g_qwkId;

static void setupGlobals(JSContext *ctx, const std::string& script)
{
   JSValue g = JS_GetGlobalObject(ctx);

   /* console */
   JSValue c = JS_NewObject(ctx);
   fn(ctx, c, "print", con_print, 1);       fn(ctx, c, "write", con_write, 1);
   fn(ctx, c, "writeln", con_writeln, 1);   fn(ctx, c, "crlf", con_crlf, 0);
   fn(ctx, c, "clear", con_clear, 0);       fn(ctx, c, "home", con_home, 0);
   fn(ctx, c, "cleartoeol", con_cleartoeol, 0); fn(ctx, c, "clearline", con_clearline, 0);
   fn(ctx, c, "beep", con_beep, 0);         fn(ctx, c, "flush", con_flush, 0);
   fn(ctx, c, "pause", con_pause, 0);       fn(ctx, c, "gotoxy", con_gotoxy, 2);
   fn(ctx, c, "getxy", con_getxy, 0);       fn(ctx, c, "up", con_up, 1);
   fn(ctx, c, "down", con_down, 1);         fn(ctx, c, "left", con_left, 1);
   fn(ctx, c, "right", con_right, 1);       fn(ctx, c, "center", con_center, 1);
   fn(ctx, c, "strlen", con_strlen, 1);     fn(ctx, c, "inkey", con_inkey, 2);
   fn(ctx, c, "getkey", con_getkey, 1);     fn(ctx, c, "getstr", con_getstr, 3);
   fn(ctx, c, "getnum", con_getnum, 2);     fn(ctx, c, "getkeys", con_getkeys, 2);
   fn(ctx, c, "yesno", con_yesno, 1);       fn(ctx, c, "noyes", con_noyes, 1);
   fn(ctx, c, "printfile", con_printfile, 2); fn(ctx, c, "putmsg", con_putmsg, 2);
   fn(ctx, c, "ansi", con_ansi, 1);         fn(ctx, c, "ungetstr", con_ungetstr, 1);
   fn(ctx, c, "status", con_noop, 0);       fn(ctx, c, "add_hotspot", con_noop, 0);
   fn(ctx, c, "clear_hotspots", con_noop, 0); fn(ctx, c, "lock_input", con_noop, 0);
   fn(ctx, c, "handle_ctrlkey", con_noop, 0); fn(ctx, c, "term_supports", con_term_supports, 1);
   getset(ctx, c, "attributes", con_get_attr, con_set_attr);
   getset(ctx, c, "line_counter", con_get_lc, con_set_lc);
   getset(ctx, c, "screen_rows", con_get_rows, nullptr);
   getset(ctx, c, "screen_columns", con_get_cols, nullptr);
   getset(ctx, c, "aborted", con_get_false, nullptr);
   getset(ctx, c, "terminal", con_get_term, nullptr);
   getset(ctx, c, "status", con_get_status, nullptr);
   num(ctx, c, "ctrlkey_passthru", 0);
   num(ctx, c, "mouse_mode", 0);
   num(ctx, c, "inactivity_hangup", 0);
   num(ctx, c, "autoterm", termFlags());
   num(ctx, c, "inactivity_warning", 0);
   num(ctx, c, "max_socket_inactivity", 0);
   str(ctx, c, "charset", "CP437");
   pbx_js_extend_console(ctx, c);        /* the rest of console (pbx_js_con.cpp) */
   JS_SetPropertyStr(ctx, g, "console", c);

   /* bbs */
   JSValue b = JS_NewObject(ctx);
   num(ctx, b, "node_num", node_number);
   num(ctx, b, "sys_status", 1 << 3);           /* SS_USERON */
   num(ctx, b, "node_action", 0);
   getset(ctx, b, "time_left", bbs_get_timeleft, nullptr);
   getset(ctx, b, "online", bbs_get_online, nullptr);
   fn(ctx, b, "exec", bbs_exec, 2);
   JS_SetPropertyStr(ctx, b, "mods", JS_NewObject(ctx));   /* scripts keep shared things here */
   fn(ctx, b, "log_str", bbs_log_str, 1);
   fn(ctx, b, "atcode", bbs_atcode, 1);
   fn(ctx, b, "nodesync", con_noop, 0);
   fn(ctx, b, "hangup", g_exit, 0);
   pbx_js_extend_bbs(ctx, b);            /* the rest of bbs (pbx_js_bbs.cpp) */
   JS_SetPropertyStr(ctx, g, "bbs", b);

   /* user */
   pbx_js_define_user(ctx, g);           /* user and the User class (pbx_js_user.cpp) */

   /* system */
   JSValue s = JS_NewObject(ctx);
   str(ctx, s, "name", (char *)cfg.bbsname);
   str(ctx, s, "operator", (char *)cfg.sysopname);
   str(ctx, s, "location", (char *)cfg.location);
   str(ctx, s, "qwk_id", g_qwkId);        /* PBX.INI [JS] QwkId: doors keep their players by it */
   str(ctx, s, "inet_addr", "");
   str(ctx, s, "version", PBX_VERSION);
   str(ctx, s, "revision", "");
   str(ctx, s, "version_str", std::string("PB-X v") + PBX_VERSION);
   str(ctx, s, "full_version", std::string("PB-X v") + PBX_VERSION + " (ProBoard 2.22, QuickJS)");
   str(ctx, s, "version_notice", std::string("PB-X v") + PBX_VERSION);
   num(ctx, s, "version_num", 0x31A00);
#ifdef _WIN32
   str(ctx, s, "platform", "Win32");
   str(ctx, s, "devnull", "NUL");
#else
   str(ctx, s, "platform", "Linux");
   str(ctx, s, "devnull", "/dev/null");
#endif
   str(ctx, s, "exec_dir", g_execDir);
   str(ctx, s, "mods_dir", g_modsDir);
   str(ctx, s, "data_dir", g_dataDir);
   str(ctx, s, "ctrl_dir", g_dataDir);
   str(ctx, s, "text_dir", slash(hostPath((char *)cfg.txtpath)));
   str(ctx, s, "temp_dir", g_dataDir);
   str(ctx, s, "node_dir", g_dataDir);
   str(ctx, s, "local_host_name", "localhost");
   str(ctx, s, "host_name", "localhost");
   num(ctx, s, "nodes", cfg.numnodes);
   num(ctx, s, "lastnode", cfg.numnodes);
   num(ctx, s, "timezone", 0);
   num(ctx, s, "settings", 0);
   num(ctx, s, "uptime", double(time(nullptr)));
   getset(ctx, s, "timer", sys_get_timer, nullptr);
   fn(ctx, s, "datestr", sys_datestr, 1);
   fn(ctx, s, "timestr", sys_timestr, 1);
   fn(ctx, s, "secondstr", sys_secondstr, 1);
   fn(ctx, s, "matchuser", sys_matchuser, 1);
   fn(ctx, s, "username", sys_username, 1);
   pbx_js_extend_system(ctx, s);         /* node_list, stats, the system.* functions (pbx_js_sys.cpp) */
   JS_SetPropertyStr(ctx, g, "system", s);

   /* message areas and the MsgBase class (pbx_js_msg.cpp) */
   pbx_js_define_areas(ctx, g);
   pbx_js_define_msgbase(ctx, g);
   /* file areas and the FileBase class (pbx_js_files.cpp) */
   pbx_js_define_files(ctx, g);
   pbx_js_define_filebase(ctx, g);
   /* client (the caller's connection) and server (this node's service) */
   {
      JSValue c = JS_NewObject(ctx);
      std::string ip = pbx_session_console ? pbx_session_console->peerAddress() : "";
      std::string proto = pbx_session_console ? pbx_session_console->protocol() : "local";
      str(ctx, c, "ip_address", ip);
      str(ctx, c, "host_name", ip);
      str(ctx, c, "protocol", proto);
      str(ctx, c, "user_name", user.name);
      num(ctx, c, "user_number", user_recnr + 1);
      num(ctx, c, "port", 0);
      num(ctx, c, "connect_time", double(time(nullptr) - long(timer.online()) * 60));
      JSValue so = JS_NewObject(ctx);
      num(ctx, so, "descriptor", pbx_session_console ? double(pbx_session_console->socketHandle()) : -1.0);
      str(ctx, so, "remote_ip_address", ip);
      JS_SetPropertyStr(ctx, c, "socket", so);
      JS_SetPropertyStr(ctx, g, "client", c);
      JSValue sv = JS_NewObject(ctx);
      str(ctx, sv, "version", std::string("PB-X v") + PBX_VERSION);
      str(ctx, sv, "version_detail", std::string("PB-X v") + PBX_VERSION + " (pbxd)");
      str(ctx, sv, "interface_ip_address", "0.0.0.0");
      JSValue ifl = JS_NewArray(ctx);
      JS_SetPropertyUint32(ctx, ifl, 0, JS_NewString(ctx, "0.0.0.0"));
      JS_SetPropertyStr(ctx, sv, "interface_ip_addr_list", ifl);
      num(ctx, sv, "options", 0);
      num(ctx, sv, "clients", 1);
      JS_SetPropertyStr(ctx, g, "server", sv);
   }
   /* door areas from the menus' run-a-program items (pbx_js_xtrn.cpp) */
   {
      JSValue bo = JS_GetPropertyStr(ctx, g, "bbs");
      pbx_js_define_xtrn(ctx, g, bo);
      JS_FreeValue(ctx, bo);
   }

   /* js */
   JSValue j = JS_NewObject(ctx);
   JS_SetPropertyStr(ctx, j, "global", JS_DupValue(ctx, g));
   num(ctx, j, "terminated", 0);
   num(ctx, j, "auto_terminate", 1);
   num(ctx, j, "counter", 0);
   num(ctx, j, "time_limit", 0);
   str(ctx, j, "version", "QuickJS");
   str(ctx, j, "exec_dir", g_scriptDir);
   str(ctx, j, "startup_dir", g_scriptDir);
   str(ctx, j, "exec_file", baseName(script));
   str(ctx, j, "exec_path", script);
   JS_SetPropertyStr(ctx, j, "load_path_list", JS_NewArray(ctx));
   fn(ctx, j, "gc", con_noop, 0); fn(ctx, j, "flatten_string", con_noop, 1);
   fn(ctx, j, "on_exit", js_on_exit, 1);
   JS_SetPropertyStr(ctx, g, "js", j);

   {
      static const char *const lv[] = { "LOG_EMERG", "LOG_ALERT", "LOG_CRIT", "LOG_ERR", "LOG_WARNING", "LOG_NOTICE", "LOG_INFO", "LOG_DEBUG" };
      for(int i = 0; i < 8; i++) num(ctx, g, lv[i], i);
      num(ctx, g, "LOG_ERROR", 3);
   }
   /* server: not a server script */
   /* global functions */
   fn(ctx, g, "load", g_load, 1);            fn(ctx, g, "require", g_require, 2);
   fn(ctx, g, "exit", g_exit, 1);            fn(ctx, g, "log", g_log, 2);
   fn(ctx, g, "mswait", g_mswait, 1);        fn(ctx, g, "sleep", g_mswait, 1);
   fn(ctx, g, "random", g_random, 1);        fn(ctx, g, "time", g_time, 0);
   fn(ctx, g, "format", g_format, 1);        fn(ctx, g, "printf", g_printf, 1);
   fn(ctx, g, "print", g_print, 1);          fn(ctx, g, "write", g_write, 1);
   fn(ctx, g, "writeln", g_writeln, 1);      fn(ctx, g, "alert", g_alert, 1);
   fn(ctx, g, "strftime", g_strftime, 2);    fn(ctx, g, "truncsp", g_truncsp, 1);
   fn(ctx, g, "truncstr", g_truncstr, 2);    fn(ctx, g, "ascii", g_ascii, 1);
   fn(ctx, g, "strip_ctrl", g_strip_ctrl, 1); fn(ctx, g, "strip_exascii", g_strip_exascii, 1);
   fn(ctx, g, "backslash", g_backslash, 1);  fn(ctx, g, "fullpath", g_fullpath, 1);
   fn(ctx, g, "file_getname", g_file_getname, 1); fn(ctx, g, "getfilename", g_file_getname, 1);
   fn(ctx, g, "file_getext", g_file_getext, 1);   fn(ctx, g, "file_exists", g_file_exists, 1);
   fn(ctx, g, "file_isdir", g_file_isdir, 1);     fn(ctx, g, "file_remove", g_file_remove, 1);
   fn(ctx, g, "file_rename", g_file_rename, 2);   fn(ctx, g, "file_copy", g_file_copy, 2);
   fn(ctx, g, "file_date", g_file_date, 1);       fn(ctx, g, "file_size", g_file_size, 1);
   fn(ctx, g, "file_getcase", g_fullpath, 1);
   fn(ctx, g, "file_cfgname", g_file_cfgname, 2); fn(ctx, g, "file_touch", g_file_touch, 1);
   fn(ctx, g, "mkdir", g_mkdir, 1);          fn(ctx, g, "rmdir", g_rmdir, 1);
   fn(ctx, g, "directory", g_directory, 1);  fn(ctx, g, "word_wrap", g_word_wrap, 2);
   fn(ctx, g, "base64_encode", g_base64_encode, 1); fn(ctx, g, "base64_decode", g_base64_decode, 1);
   pbx_js_extend_global(ctx, g);         /* hashes, text/file helpers, Queue (pbx_js_glob.cpp) */
   if(pbx_js_background) JS_SetPropertyStr(ctx, g, "parent_queue", emptyQueue(ctx));
   JS_FreeValue(ctx, g);

   defineFileClass(ctx);
   defineSocketClass(ctx);
}

/* "script.js arg1 arg2" (quotes allowed) */
static std::vector<std::string> splitArgs(const std::string& s)
{
   std::vector<std::string> v;
   std::string cur;
   bool q = false, any = false;
   for(char c : s)
   {
      if(c == '"') { q = !q; any = true; continue; }
      if(c == ' ' && !q) { if(any || !cur.empty()) v.push_back(cur); cur.clear(); any = false; continue; }
      cur += c;
   }
   if(any || !cur.empty()) v.push_back(cur);
   return v;
}

int
pbx_js_run(const char *args)
{
   std::vector<std::string> a = splitArgs(args ? args : "");
   if(a.empty()) return -1;

   PbxSettings st;
   st.load(syspath);
   std::string sys = slash(hostPath(syspath));
   g_execDir = st.get("JS", "ExecDir"); if(g_execDir.empty()) g_execDir = sys + "JS/exec/";
   g_modsDir = st.get("JS", "ModsDir"); if(g_modsDir.empty()) g_modsDir = sys + "JS/mods/";
   g_qwkId   = st.get("JS", "QwkId");   if(g_qwkId.empty()) g_qwkId = "PBX";
   g_dataDir = st.get("JS", "DataDir"); if(g_dataDir.empty()) g_dataDir = sys + "JS/data/";
   g_execDir = slash(hostPath(g_execDir));
   g_modsDir = slash(hostPath(g_modsDir));
   g_dataDir = slash(hostPath(g_dataDir));
#ifdef _WIN32
   for(std::string *d : { &g_execDir, &g_modsDir, &g_dataDir }) for(char& c : *d) if(c == '/') c = '\\';
#endif
   g_scriptDir.clear();
   std::string path = findScript(a[0]);
   if(path.empty())
   {
      jsLog(1, "JS: can't find %s (ModsDir %s, ExecDir %s)", a[0].c_str(), g_modsDir.c_str(), g_execDir.c_str());
      pbx_say((char *)S_JS_NOT_FOUND, { a[0] });
      return -1;
   }

   g_exitRequested = false;
   g_exitCode = 0;
   g_attr = 7;
   g_sentAttr = -1;
   g_atGoto = false;
   g_pending = -1;
   g_ungot.clear();
   JSRuntime *rt = JS_NewRuntime();
   if(!rt) return -1;
   JS_SetMaxStackSize(rt, 1024 * 1024);
   JS_SetInterruptHandler(rt, interruptHandler, nullptr);
   JSContext *ctx = JS_NewContext(rt);
   JSRuntime *saveRt = g_rt;
   JSContext *saveMain = g_mainCtx;
   bool saveCarrier = ignore_carrier;
   ignore_carrier = TRUE;
   g_mainCtx = ctx;
   g_rt = rt;
   size_t cut = path.find_last_of("/\\");
   g_scriptDir = cut == std::string::npos ? "" : path.substr(0, cut + 1);   /* js.exec_dir */
   setupGlobals(ctx, path);
   JSValue g = JS_GetGlobalObject(ctx);
   JSValue arr = JS_NewArray(ctx);
   for(size_t i = 1; i < a.size(); i++) JS_SetPropertyUint32(ctx, arr, uint32_t(i - 1), JS_NewString(ctx, a[i].c_str()));
   JS_SetPropertyStr(ctx, g, "argv", arr);
   JS_SetPropertyStr(ctx, g, "argc", JS_NewInt32(ctx, int(a.size() - 1)));
   JS_FreeValue(ctx, g);

   {
      JSValue p = JS_Eval(ctx, pbx_js_prelude, strlen(pbx_js_prelude), "<prelude>", JS_EVAL_TYPE_GLOBAL);
      if(JS_IsException(p)) showError(ctx);
      JS_FreeValue(ctx, p);
   }
   std::vector<std::string> saveExit;
   saveExit.swap(g_onExit);
   jsLog(2, "JS: running %s", path.c_str());
   int rc = 0;
   if(runFile(ctx, path, nullptr, JS_UNDEFINED) < 0)
   {
      showError(ctx);
      rc = g_exitRequested ? g_exitCode : 1;
   }
   else rc = g_exitCode;
   g_closing = true;
   g_closeBy = std::chrono::steady_clock::now() + std::chrono::seconds(10);
   while(!g_onExit.empty())
   {
      std::string code = g_onExit.back();
      g_onExit.pop_back();
      g_exitRequested = false;
      code = pbx_js_modern(code);
      code = pbxJsUtf8(code.data(), code.size());
      JSValue r = JS_Eval(ctx, code.data(), code.size(), "on_exit", JS_EVAL_TYPE_GLOBAL);
      if(JS_IsException(r)) showError(ctx);
      JS_FreeValue(ctx, r);
   }
   g_onExit.swap(saveExit);
   g_closing = false;
   g_exitRequested = false;
   g_sentAttr = -1;
   ansiAttr(7);
   g_sentAttr = -1;
   io.flush();

   JS_FreeContext(ctx);
   JS_FreeRuntime(rt);
   g_rt = saveRt;
   g_mainCtx = saveMain;
   ignore_carrier = saveCarrier;
   if(g_mainCtx) { if(g_hungUp || g_exitPending) g_exitRequested = true; return rc; }        /* a script run by a script: that one ends too */
   if(g_exitPending) { g_exitPending = g_hungUp = false; throw PbxExit(g_exitLevel); }
   if(g_hungUp) { g_hungUp = false; io.readkey(); }                                          /* the node ends the call */
   return rc;
}

/* the |JS| display code (pbx_codes.cpp) calls this */
int pbx_js_hook(const char *args) { pbx_js_run(args); return 0; }
