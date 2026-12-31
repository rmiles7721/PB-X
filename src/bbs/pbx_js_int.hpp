/*
 * pbx_js_int.hpp - PB-X: shared helpers for the JavaScript files
 * (pbx_js.cpp and the object files pbx_js_*.cpp)
 */
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <cstring>
extern "C" {
#include "quickjs.h"
}

/* Strings: as in Synchronet, one character is one byte (0-255) of text, a
   CP437 character included.  QuickJS wants UTF-8 at the door. */
inline std::string pbxJsUtf8(const char *p, size_t n)
{
   std::string r;
   r.reserve(n);
   for(size_t i = 0; i < n; i++)
   {
      unsigned char c = (unsigned char)p[i];
      if(c < 0x80) r += char(c);
      else { r += char(0xC0 | (c >> 6)); r += char(0x80 | (c & 0x3F)); }
   }
   return r;
}
inline JSValue pbxJsNewStringLen(JSContext *ctx, const char *p, size_t n)
{
   std::string u = pbxJsUtf8(p, n);
   return JS_NewStringLen(ctx, u.data(), u.size());
}
inline JSValue pbxJsNewString(JSContext *ctx, const char *p) { return pbxJsNewStringLen(ctx, p, p ? strlen(p) : 0); }
#define JS_NewStringLen(c, p, n) pbxJsNewStringLen(c, p, n)
#ifdef JS_NewString
#undef JS_NewString
#endif
#define JS_NewString(c, p) pbxJsNewString(c, p)

/* pbx_js_sm.cpp: SpiderMonkey 1.8.5's JavaScript for QuickJS */
std::string pbx_js_modern(const std::string& s);
extern const char *const pbx_js_prelude;

#define JSFN(name) static JSValue name(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
#define UNUSED (void)this_val; (void)argc; (void)argv

/* the running script */
extern JSRuntime  *g_rt;
extern bool        g_exitRequested;
extern int         g_exitCode;
extern std::string g_execDir, g_modsDir, g_scriptDir, g_dataDir;
extern int         g_attr;
extern int         g_curX, g_curY;

/* files and values */
std::string slash(std::string d);
bool        fileExists(const std::string& p);
bool        dirExists(const std::string& p);
std::string hostPath(const std::string& dos);
std::string jsStr(JSContext *ctx, JSValueConst v);
int64_t     jsInt(JSContext *ctx, JSValueConst v, int64_t def = 0);
bool        jsBool(JSContext *ctx, JSValueConst v, bool def = false);
void        jsLog(int level, const char *fmt, ...);

/* screen and keys */
void rawOut(const std::string& s);
void ansiAttr(int a);
void gotoxy(int x, int y);
void clearScreen();
void clearEol();
void printCtrlA(const std::string& s);
int  visibleLen(const std::string& s);
int  rawKey(int timeoutMs);
int  getKey(int timeoutMs);
void pauseKey();
void showFile(const std::string& path, int mode);
JSValue throwExit(JSContext *ctx);

/* building objects */
void fn(JSContext *ctx, JSValue obj, const char *name, JSCFunction *f, int n);
void getset(JSContext *ctx, JSValue obj, const char *name, JSCFunction *get, JSCFunction *set);
void str(JSContext *ctx, JSValue obj, const char *name, const std::string& v);
void num(JSContext *ctx, JSValue obj, const char *name, double v);

/* the object files */
void pbx_js_define_areas(JSContext *ctx, JSValue global);      /* pbx_js_msg.cpp: msg_area */
void pbx_js_define_msgbase(JSContext *ctx, JSValue global);    /* pbx_js_msg.cpp: MsgBase */
void pbx_js_define_files(JSContext *ctx, JSValue global);      /* pbx_js_files.cpp: file_area */
void pbx_js_define_filebase(JSContext *ctx, JSValue global);   /* pbx_js_files.cpp: FileBase */
void pbx_js_define_user(JSContext *ctx, JSValue global);       /* pbx_js_user.cpp: user, User */
bool pbx_js_compare_ars(const std::string& ars);
void pbx_js_extend_bbs(JSContext *ctx, JSValue bbs);            /* pbx_js_bbs.cpp */
std::string pbx_js_expand_atcodes(const std::string& s);   /* pbx_js_atcode.cpp */
bool pbx_js_atcode(const std::string& code, std::string& v);
int pbx_js_term_flags(bool ansi, bool rip, bool noIbm);         /* pbx_js.cpp: USER_ flags of a terminal */
void pbx_js_extend_console(JSContext *ctx, JSValue con);        /* pbx_js_con.cpp */
extern std::string g_ungot;
void pbx_js_extend_system(JSContext *ctx, JSValue sys);         /* pbx_js_sys.cpp */
void pbx_js_extend_global(JSContext *ctx, JSValue global);       /* pbx_js_glob.cpp */
void pbx_js_define_xtrn(JSContext *ctx, JSValue global, JSValue bbs); /* pbx_js_xtrn.cpp */
