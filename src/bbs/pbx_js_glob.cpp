/*
 * pbx_js_glob.cpp - PB-X: the rest of Synchronet's global functions, and Queue
 *
 * Checksums and hashes (crc16/crc32/chksum, md5/sha1/sha256 through
 * Mbed TLS), text helpers (strip_ansi, strip_ctrl_a, html_encode/decode,
 * utf8_*, wildmatch, rot13, lfexpand, skipsp, ...), file helpers
 * (file_attrib, file_backup, file_compare, mkpath, rmfiles, ...), name
 * lookups (resolve_ip, resolve_host), and Queue (named queues shared by the
 * scripts of this node: one node runs one script at a time, so a Queue is
 * a list a script and the modules it loads share).
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <string>
#include <vector>
#include <map>
#include <deque>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cerrno>
#include <thread>
#include <chrono>
#include <sys/stat.h>
#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
#include "mbedtls/md5.h"
#include "mbedtls/sha1.h"
#include "mbedtls/sha256.h"
#include "pbx_js_int.hpp"
#include "pbx_jsplat.hpp"

#ifdef _WIN32
#  include <direct.h>
#  include <io.h>
#  include <sys/utime.h>
#  define strcasecmp _stricmp
#else
#  include <unistd.h>
#  include <utime.h>
#  include <strings.h>
#endif

#define GFN(name) static JSValue name(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
#define G UNUSED

static std::string a(JSContext *ctx, int argc, JSValueConst *argv, int i) { return i < argc ? jsStr(ctx, argv[i]) : ""; }
static JSValue S(JSContext *ctx, const std::string& s) { return JS_NewStringLen(ctx, s.data(), s.size()); }

/* the data of a string or of a file (the second argument true = a file) */
static bool dataArg(JSContext *ctx, int argc, JSValueConst *argv, std::string& d)
{
   (void)argc;
   d = a(ctx, argc, argv, 0);           /* Synchronet: (text [,hex]) - text only */
   return true;
}

static std::string hex(const unsigned char *p, size_t n)
{
   static const char h[] = "0123456789abcdef";
   std::string r;
   for(size_t i = 0; i < n; i++) { r += h[p[i] >> 4]; r += h[p[i] & 15]; }
   return r;
}

static std::string b64(const unsigned char *p, size_t n)
{
   static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   std::string r;
   for(size_t i = 0; i < n; i += 3)
   {
      unsigned v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
      r += t[(v >> 18) & 63]; r += t[(v >> 12) & 63];
      r += i + 1 < n ? t[(v >> 6) & 63] : '=';
      r += i + 2 < n ? t[v & 63] : '=';
   }
   return r;
}

/* md5_calc(text [,hex=false -> base64]) */
GFN(g_md5)
{
   G;
   std::string d;
   if(!dataArg(ctx, argc, argv, d)) return JS_NULL;
   unsigned char o[16];
   mbedtls_md5((const unsigned char *)d.data(), d.size(), o);
   bool asHex = argc > 1 ? jsBool(ctx, argv[1]) : false;
   return S(ctx, asHex ? hex(o, 16) : b64(o, 16));
}
GFN(g_sha1)
{
   G;
   std::string d;
   if(!dataArg(ctx, argc, argv, d)) return JS_NULL;
   unsigned char o[20];
   mbedtls_sha1((const unsigned char *)d.data(), d.size(), o);
   bool asHex = argc > 1 ? jsBool(ctx, argv[1]) : false;
   return S(ctx, asHex ? hex(o, 20) : b64(o, 20));
}
GFN(g_sha256)
{
   G;
   std::string d;
   if(!dataArg(ctx, argc, argv, d)) return JS_NULL;
   unsigned char o[32];
   mbedtls_sha256((const unsigned char *)d.data(), d.size(), o, 0);
   bool asHex = argc > 1 ? jsBool(ctx, argv[1]) : false;
   return S(ctx, asHex ? hex(o, 32) : b64(o, 32));
}
GFN(g_crc16)
{
   G;
   std::string d;
   if(!dataArg(ctx, argc, argv, d)) return JS_NULL;
   unsigned crc = 0;
   for(unsigned char c : d)
   {
      crc ^= unsigned(c) << 8;
      for(int i = 0; i < 8; i++) crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) : (crc << 1);
      crc &= 0xFFFF;
   }
   return JS_NewInt32(ctx, int(crc));
}
GFN(g_crc32)
{
   G;
   std::string d;
   if(!dataArg(ctx, argc, argv, d)) return JS_NULL;
   uint32_t crc = 0xFFFFFFFFu;
   for(unsigned char c : d)
   {
      crc ^= c;
      for(int i = 0; i < 8; i++) crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
   }
   return JS_NewInt64(ctx, int64_t(int32_t(~crc)));
}
GFN(g_chksum)
{
   G;
   std::string d;
   if(!dataArg(ctx, argc, argv, d)) return JS_NULL;
   uint32_t s = 0;
   for(unsigned char c : d) s += c;
   return JS_NewInt64(ctx, s);
}

/* text */
GFN(g_strip_ansi)
{
   G;
   std::string s = a(ctx, argc, argv, 0), o;
   for(size_t i = 0; i < s.size(); i++)
   {
      if(s[i] == 27 && i + 1 < s.size() && s[i + 1] == '[')
      {
         i += 2;
         while(i < s.size() && !(s[i] >= '@' && s[i] <= '~')) i++;
         continue;
      }
      o += s[i];
   }
   return S(ctx, o);
}
GFN(g_strip_ctrl_a)
{
   G;
   std::string s = a(ctx, argc, argv, 0), o;
   for(size_t i = 0; i < s.size(); i++) { if(s[i] == 1 && i + 1 < s.size()) { i++; continue; } o += s[i]; }
   return S(ctx, o);
}
GFN(g_str_has_ctrl) { G; std::string s = a(ctx, argc, argv, 0); for(unsigned char c : s) if(c < 32 && c != 9) return JS_TRUE; return JS_FALSE; }
GFN(g_str_is_ascii) { G; std::string s = a(ctx, argc, argv, 0); for(unsigned char c : s) if(c > 127) return JS_FALSE; return JS_TRUE; }
GFN(g_str_is_utf8)
{
   G;
   std::string s = a(ctx, argc, argv, 0);
   bool any = false;
   for(size_t i = 0; i < s.size();)
   {
      unsigned char c = (unsigned char)s[i];
      int n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
      if(n < 0) return JS_FALSE;
      if(n) any = true;
      for(int k = 1; k <= n; k++) if(i + size_t(k) >= s.size() || ((unsigned char)s[i + size_t(k)] & 0xC0) != 0x80) return JS_FALSE;
      i += size_t(n) + 1;
   }
   return JS_NewBool(ctx, any);
}
GFN(g_false) { G; return JS_FALSE; }
/* utf8_encode(CP437 string) / utf8_decode(UTF-8 -> CP437) */
static const unsigned short cp437[128] = {
   0x00C7,0x00FC,0x00E9,0x00E2,0x00E4,0x00E0,0x00E5,0x00E7,0x00EA,0x00EB,0x00E8,0x00EF,0x00EE,0x00EC,0x00C4,0x00C5,
   0x00C9,0x00E6,0x00C6,0x00F4,0x00F6,0x00F2,0x00FB,0x00F9,0x00FF,0x00D6,0x00DC,0x00A2,0x00A3,0x00A5,0x20A7,0x0192,
   0x00E1,0x00ED,0x00F3,0x00FA,0x00F1,0x00D1,0x00AA,0x00BA,0x00BF,0x2310,0x00AC,0x00BD,0x00BC,0x00A1,0x00AB,0x00BB,
   0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,0x2555,0x2563,0x2551,0x2557,0x255D,0x255C,0x255B,0x2510,
   0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0x255E,0x255F,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0x2567,
   0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256B,0x256A,0x2518,0x250C,0x2588,0x2584,0x258C,0x2590,0x2580,
   0x03B1,0x00DF,0x0393,0x03C0,0x03A3,0x03C3,0x00B5,0x03C4,0x03A6,0x0398,0x03A9,0x03B4,0x221E,0x03C6,0x03B5,0x2229,
   0x2261,0x00B1,0x2265,0x2264,0x2320,0x2321,0x00F7,0x2248,0x00B0,0x2219,0x00B7,0x221A,0x207F,0x00B2,0x25A0,0x00A0 };
static void putUtf8(std::string& o, unsigned u)
{
   if(u < 0x80) o += char(u);
   else if(u < 0x800) { o += char(0xC0 | (u >> 6)); o += char(0x80 | (u & 63)); }
   else { o += char(0xE0 | (u >> 12)); o += char(0x80 | ((u >> 6) & 63)); o += char(0x80 | (u & 63)); }
}
GFN(g_utf8_encode)
{
   G;
   std::string o;
   if(argc && JS_IsNumber(argv[0])) { putUtf8(o, unsigned(jsInt(ctx, argv[0], 0))); return S(ctx, o); }
   std::string s = a(ctx, argc, argv, 0);
   for(unsigned char c : s) putUtf8(o, c < 128 ? c : cp437[c - 128]);
   return S(ctx, o);
}
GFN(g_utf8_decode)
{
   G;
   std::string s = a(ctx, argc, argv, 0), o;
   for(size_t i = 0; i < s.size();)
   {
      unsigned char c = (unsigned char)s[i];
      unsigned u;
      int n;
      if(c < 0x80) { u = c; n = 1; }
      else if((c & 0xE0) == 0xC0 && i + 1 < s.size()) { u = (c & 31) << 6 | (s[i + 1] & 63); n = 2; }
      else if((c & 0xF0) == 0xE0 && i + 2 < s.size()) { u = (c & 15) << 12 | (s[i + 1] & 63) << 6 | (s[i + 2] & 63); n = 3; }
      else if((c & 0xF8) == 0xF0 && i + 3 < s.size()) { u = '?'; n = 4; }
      else { u = c; n = 1; }
      i += size_t(n);
      if(u < 128) { o += char(u); continue; }
      char out = '?';
      for(int k = 0; k < 128; k++) if(cp437[k] == u) { out = char(128 + k); break; }
      o += out;
   }
   return S(ctx, o);
}
GFN(g_utf8_get_width)
{
   G;
   std::string s = a(ctx, argc, argv, 0);
   long w = 0;
   for(unsigned char c : s) if((c & 0xC0) != 0x80) w++;
   return JS_NewInt64(ctx, w);
}
GFN(g_html_encode)
{
   G;
   std::string s = a(ctx, argc, argv, 0), o;
   for(char c : s)
      switch(c) { case '<': o += "&lt;"; break; case '>': o += "&gt;"; break; case '&': o += "&amp;"; break;
                  case '"': o += "&quot;"; break; case '\'': o += "&#39;"; break; default: o += c; }
   return S(ctx, o);
}
GFN(g_html_decode)
{
   G;
   std::string s = a(ctx, argc, argv, 0), o;
   static const struct { const char *e; char c; } ents[] = { { "&lt;", '<' }, { "&gt;", '>' }, { "&amp;", '&' }, { "&quot;", '"' }, { "&#39;", '\'' }, { "&apos;", '\'' }, { "&nbsp;", ' ' } };
   for(size_t i = 0; i < s.size(); i++)
   {
      bool done = false;
      if(s[i] == '&')
      {
         for(auto& e : ents) if(s.compare(i, strlen(e.e), e.e) == 0) { o += e.c; i += strlen(e.e) - 1; done = true; break; }
         if(!done && i + 2 < s.size() && s[i + 1] == '#')
         {
            size_t semi = s.find(';', i);
            if(semi != std::string::npos && semi - i < 8) { putUtf8(o, unsigned(atoi(s.c_str() + i + 2))); i = semi; done = true; }
         }
      }
      if(!done) o += s[i];
   }
   return S(ctx, o);
}
GFN(g_lfexpand)
{
   G;
   std::string s = a(ctx, argc, argv, 0), o;
   for(size_t i = 0; i < s.size(); i++) { if(s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) o += '\r'; o += s[i]; }
   return S(ctx, o);
}
GFN(g_skipsp) { G; std::string s = a(ctx, argc, argv, 0); size_t p = s.find_first_not_of(" \t"); return S(ctx, p == std::string::npos ? "" : s.substr(p)); }
GFN(g_rot13)
{
   G;
   std::string s = a(ctx, argc, argv, 0);
   for(char& c : s)
   {
      if(c >= 'a' && c <= 'z') c = char('a' + (c - 'a' + 13) % 26);
      else if(c >= 'A' && c <= 'Z') c = char('A' + (c - 'A' + 13) % 26);
   }
   return S(ctx, s);
}
static bool wild(const char *p, const char *s, bool ci)
{
   for(; *p; p++, s++)
   {
      if(*p == '*') { for(p++; ; s++) { if(wild(p, s, ci)) return true; if(!*s) return false; } }
      if(!*s) return false;
      if(*p != '?' && (ci ? tolower((unsigned char)*p) != tolower((unsigned char)*s) : *p != *s)) return false;
   }
   return !*s;
}
/* wildmatch([case_sensitive,] filename [,spec="*"] [,path=false]) */
GFN(g_wildmatch)
{
   G;
   int i = 0;
   bool cs = false;
   if(argc && JS_IsBool(argv[0])) { cs = jsBool(ctx, argv[0]); i = 1; }
   std::string f = a(ctx, argc, argv, i), spec = i + 1 < argc ? jsStr(ctx, argv[i + 1]) : "*";
   return JS_NewBool(ctx, wild(spec.c_str(), f.c_str(), !cs));
}
GFN(g_ascii_str)
{
   G;
   std::string s = a(ctx, argc, argv, 0);
   for(char& c : s) if((unsigned char)c >= 128) c = '?';
   return S(ctx, s);
}
GFN(g_ctrl)
{
   G;
   std::string s = a(ctx, argc, argv, 0);
   if(s.empty()) return S(ctx, "");
   return S(ctx, std::string(1, char(toupper((unsigned char)s[0]) & 0x1F)));
}
GFN(g_flags_str)
{
   G;
   if(argc && JS_IsNumber(argv[0]))
   {
      int64_t v = jsInt(ctx, argv[0], 0);
      std::string o;
      for(int i = 0; i < 26; i++) if(v & (1LL << i)) o += char('A' + i);
      return S(ctx, o);
   }
   std::string s = a(ctx, argc, argv, 0);
   int64_t v = 0;
   for(char c : s) { c = char(toupper((unsigned char)c)); if(c >= 'A' && c <= 'Z') v |= 1LL << (c - 'A'); }
   return JS_NewInt64(ctx, v);
}
GFN(g_bool_search) { G; return JS_FALSE; }
GFN(g_quote_msg)
{
   G;
   std::string s = a(ctx, argc, argv, 0), pfx = argc > 2 ? jsStr(ctx, argv[2]) : " > ", o, line;
   for(size_t i = 0; i <= s.size(); i++)
   {
      if(i == s.size() || s[i] == '\n') { while(!line.empty() && line.back() == '\r') line.pop_back(); if(i < s.size() || !line.empty()) o += pfx + line + "\r\n"; line.clear(); }
      else line += s[i];
   }
   return S(ctx, o);
}
GFN(g_strerror) { G; return S(ctx, strerror(argc ? (int)jsInt(ctx, argv[0], 0) : errno)); }
GFN(g_yield) { G; std::this_thread::yield(); return JS_UNDEFINED; }
GFN(g_sound) { G; rawOut("\a"); return JS_TRUE; }

/* files */
GFN(g_file_attrib) { G; struct stat st; return JS_NewInt32(ctx, stat(a(ctx, argc, argv, 0).c_str(), &st) == 0 ? (int)(st.st_mode & 07777) : -1); }
GFN(g_file_mode) { G; struct stat st; return JS_NewInt32(ctx, stat(a(ctx, argc, argv, 0).c_str(), &st) == 0 ? (int)st.st_mode : -1); }
GFN(g_file_cdate) { G; struct stat st; return JS_NewFloat64(ctx, stat(a(ctx, argc, argv, 0).c_str(), &st) == 0 ? double(st.st_ctime) : -1); }
GFN(g_file_islink)
{
   G;
#ifdef _WIN32
   return JS_FALSE;
#else
   struct stat st;
   return JS_NewBool(ctx, lstat(a(ctx, argc, argv, 0).c_str(), &st) == 0 && S_ISLNK(st.st_mode));
#endif
}
GFN(g_file_chmod)
{
   G;
#ifdef _WIN32
   return JS_TRUE;
#else
   return JS_NewBool(ctx, chmod(a(ctx, argc, argv, 0).c_str(), mode_t(argc > 1 ? jsInt(ctx, argv[1], 0644) : 0644)) == 0);
#endif
}
GFN(g_file_utime)
{
   G;
   std::string p = a(ctx, argc, argv, 0);
   time_t at = argc > 1 ? (time_t)jsInt(ctx, argv[1], time(nullptr)) : time(nullptr);
   time_t mt = argc > 2 ? (time_t)jsInt(ctx, argv[2], at) : at;
#ifdef _WIN32
   struct _utimbuf u = { at, mt };
   return JS_NewBool(ctx, _utime(p.c_str(), &u) == 0);
#else
   struct utimbuf u = { at, mt };
   return JS_NewBool(ctx, utime(p.c_str(), &u) == 0);
#endif
}
static bool readAll(const std::string& p, std::string& d)
{
   FILE *f = fopen(p.c_str(), "rb");
   if(!f) return false;
   char b[8192];
   size_t n;
   d.clear();
   while((n = fread(b, 1, sizeof b, f)) > 0) d.append(b, n);
   fclose(f);
   return true;
}
GFN(g_file_compare) { G; std::string x, y; return JS_NewBool(ctx, readAll(a(ctx, argc, argv, 0), x) && readAll(a(ctx, argc, argv, 1), y) && x == y); }
/* file_backup(path [,limit=5] [,ren=false]): path.0, path.1 ... */
GFN(g_file_backup)
{
   G;
   std::string p = a(ctx, argc, argv, 0);
   int limit = argc > 1 ? (int)jsInt(ctx, argv[1], 5) : 5;
   bool ren = argc > 2 && jsBool(ctx, argv[2]);
   if(!fileExists(p) || limit < 1) return JS_FALSE;
   for(int i = limit - 1; i > 0; i--) rename((p + "." + std::to_string(i - 1)).c_str(), (p + "." + std::to_string(i)).c_str());
   std::string to = p + ".0";
   if(ren) return JS_NewBool(ctx, rename(p.c_str(), to.c_str()) == 0);
   std::string d;
   if(!readAll(p, d)) return JS_FALSE;
   FILE *f = fopen(to.c_str(), "wb");
   if(!f) return JS_FALSE;
   fwrite(d.data(), 1, d.size(), f);
   fclose(f);
   return JS_TRUE;
}
GFN(g_file_realpath) { G; return S(ctx, a(ctx, argc, argv, 0)); }
GFN(g_file_getdosname) { G; return S(ctx, a(ctx, argc, argv, 0)); }
GFN(g_file_removecase)
{
   G;
   std::string p = a(ctx, argc, argv, 0);
   if(remove(p.c_str()) == 0) return JS_TRUE;
   size_t s = p.find_last_of("\\/");
   std::string dir = s == std::string::npos ? "." : p.substr(0, s), name = s == std::string::npos ? p : p.substr(s + 1);
   for(const std::string& f : jsplat_dir(slash(dir) + "*"))
   {
      size_t q = f.find_last_of("\\/");
      std::string fn = q == std::string::npos ? f : f.substr(q + 1);
      if(!strcasecmp(fn.c_str(), name.c_str())) return JS_NewBool(ctx, remove(f.c_str()) == 0);
   }
   return JS_FALSE;
}
/* file_mutex(path [,text] [,max_age]): create path only if it isn't there */
GFN(g_file_mutex)
{
   G;
   std::string p = a(ctx, argc, argv, 0);
   long maxAge = argc > 2 ? (long)jsInt(ctx, argv[2], 0) : 0;
   struct stat st;
   if(stat(p.c_str(), &st) == 0)
   {
      if(!maxAge || time(nullptr) - st.st_mtime < maxAge) return JS_FALSE;
      remove(p.c_str());
   }
   /* only one of two scripts at the same moment gets it (msvcrt has no "x") */
   int fd = open(p.c_str(), O_CREAT | O_EXCL | O_WRONLY
#ifdef _WIN32
                 | O_BINARY, _S_IREAD | _S_IWRITE);
#else
                 , 0644);
#endif
   if(fd < 0) return JS_FALSE;
   FILE *f = fdopen(fd, "wb");
   if(!f) { close(fd); return JS_FALSE; }
   std::string t = argc > 1 ? jsStr(ctx, argv[1]) : "PB-X";
   fputs(t.c_str(), f);
   fclose(f);
   return JS_TRUE;
}
GFN(g_mkpath)
{
   G;
   std::string p = a(ctx, argc, argv, 0), cur;
   for(size_t i = 0; i < p.size(); i++)
   {
      cur += p[i];
      if((p[i] == '/' || p[i] == '\\' || i + 1 == p.size()) && cur.size() > 1 && !(cur.size() == 3 && cur[1] == ':'))
#ifdef _WIN32
         _mkdir(cur.c_str());
#else
         mkdir(cur.c_str(), 0775);
#endif
   }
   return JS_NewBool(ctx, dirExists(p));
}
/* rmfiles(path [,spec="*"] [,keep=0]) */
GFN(g_rmfiles)
{
   G;
   std::string dir = slash(a(ctx, argc, argv, 0)), spec = argc > 1 ? jsStr(ctx, argv[1]) : "*";
   long removed = 0;
   for(const std::string& f : jsplat_dir(dir + spec))
   {
      if(!f.empty() && (f.back() == '/' || f.back() == '\\')) continue;
      if(remove(f.c_str()) == 0) removed++;
   }
   return JS_NewInt64(ctx, removed);
}
GFN(g_disk_free)
{
   G;
   std::string p = a(ctx, argc, argv, 0);
   (void)p;
   JSValue sys = JS_GetGlobalObject(ctx);
   JSValue s = JS_GetPropertyStr(ctx, sys, "system");
   JSValue v = JS_GetPropertyStr(ctx, s, "freediskspace");
   JS_FreeValue(ctx, s); JS_FreeValue(ctx, sys);
   return v;
}

/* name lookups */
GFN(g_resolve_ip)
{
   G;
   std::string host = a(ctx, argc, argv, 0);
   int err = 0;
   std::string ip = jsplat_resolve(host, &err);
   return ip.empty() ? JS_NULL : S(ctx, ip);
}
GFN(g_resolve_host)
{
   G;
   std::string ip = a(ctx, argc, argv, 0);
   std::string h = jsplat_reverse(ip);
   return h.empty() ? JS_NULL : S(ctx, h);
}
GFN(g_netaddr_type)
{
   G;
   std::string s = a(ctx, argc, argv, 0);
   int z, n, f;
   if(s.find('@') != std::string::npos) return JS_NewInt32(ctx, 5);              /* NET_INTERNET */
   if(sscanf(s.c_str(), "%d:%d/%d", &z, &n, &f) == 3) return JS_NewInt32(ctx, 2); /* NET_FIDO */
   return JS_NewInt32(ctx, 0);
}
GFN(g_socket_strerror) { G; return S(ctx, strerror(argc ? (int)jsInt(ctx, argv[0], 0) : 0)); }

/* ------------------------------------------------------------------ */
/* Queue                                                               */
/* ------------------------------------------------------------------ */

static std::map<std::string, std::deque<std::string>> g_queues;     /* values stored as JSON */
static JSClassID g_qClass = 0;
struct JsQueue { std::string name; };

static void qFinal(JSRuntime *, JSValue v) { delete (JsQueue *)JS_GetOpaque(v, g_qClass); }
static JsQueue *thisQ(JSContext *ctx, JSValueConst t) { return (JsQueue *)JS_GetOpaque2(ctx, t, g_qClass); }
static int g_anon = 0;

static JSValue qCtor(JSContext *ctx, JSValueConst newTarget, int argc, JSValueConst *argv)
{
   JSValue proto = JS_GetPropertyStr(ctx, newTarget, "prototype");
   JSValue o = JS_NewObjectProtoClass(ctx, proto, g_qClass);
   JS_FreeValue(ctx, proto);
   JsQueue *q = new JsQueue;
   q->name = argc && !JS_IsUndefined(argv[0]) ? jsStr(ctx, argv[0]) : "anon" + std::to_string(++g_anon);
   g_queues[q->name];
   JS_SetOpaque(o, q);
   return o;
}
GFN(q_write)
{
   G;
   JsQueue *q = thisQ(ctx, this_val);
   if(!q || !argc) return JS_FALSE;
   JSValue j = JS_JSONStringify(ctx, argv[0], JS_UNDEFINED, JS_UNDEFINED);
   g_queues[q->name].push_back(jsStr(ctx, j));
   JS_FreeValue(ctx, j);
   return JS_TRUE;
}
static JSValue qTake(JSContext *ctx, JsQueue *q, int timeout, bool remove)
{
   auto& d = g_queues[q->name];
   auto start = std::chrono::steady_clock::now();
   while(d.empty() && timeout > 0 && std::chrono::steady_clock::now() - start < std::chrono::milliseconds(timeout))
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
   if(d.empty()) return JS_UNDEFINED;
   std::string s = d.front();
   if(remove) d.pop_front();
   return JS_ParseJSON(ctx, s.c_str(), s.size(), "<queue>");
}
GFN(q_read) { G; JsQueue *q = thisQ(ctx, this_val); return q ? qTake(ctx, q, argc && JS_IsNumber(argv[0]) ? (int)jsInt(ctx, argv[0], 0) : 0, true) : JS_UNDEFINED; }
GFN(q_peek) { G; JsQueue *q = thisQ(ctx, this_val); return q ? qTake(ctx, q, argc ? (int)jsInt(ctx, argv[0], 0) : 0, false) : JS_UNDEFINED; }
GFN(q_poll)
{
   G;
   JsQueue *q = thisQ(ctx, this_val);
   if(!q) return JS_FALSE;
   int timeout = argc ? (int)jsInt(ctx, argv[0], 0) : 0;
   auto& d = g_queues[q->name];
   auto start = std::chrono::steady_clock::now();
   while(d.empty() && timeout > 0 && std::chrono::steady_clock::now() - start < std::chrono::milliseconds(timeout))
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
   return d.empty() ? JS_FALSE : JS_TRUE;
}
GFN(q_get_name) { G; JsQueue *q = thisQ(ctx, this_val); return q ? S(ctx, q->name) : JS_UNDEFINED; }
GFN(q_get_waiting) { G; JsQueue *q = thisQ(ctx, this_val); return JS_NewBool(ctx, q && !g_queues[q->name].empty()); }
GFN(q_get_count) { G; JsQueue *q = thisQ(ctx, this_val); return JS_NewInt32(ctx, q ? (int)g_queues[q->name].size() : 0); }
GFN(g_list_named_queues)
{
   G;
   JSValue arr = JS_NewArray(ctx);
   uint32_t k = 0;
   for(auto& q : g_queues) if(q.first.compare(0, 4, "anon")) JS_SetPropertyUint32(ctx, arr, k++, S(ctx, q.first));
   return arr;
}

void pbx_js_extend_global(JSContext *ctx, JSValue g)
{
   struct { const char *n; JSCFunction *f; int a; } fns[] = {
      { "md5_calc", g_md5, 3 }, { "sha1_calc", g_sha1, 3 }, { "sha256_calc", g_sha256, 3 }, { "crc16_calc", g_crc16, 2 },
      { "crc32_calc", g_crc32, 2 }, { "chksum_calc", g_chksum, 2 }, { "strip_ansi", g_strip_ansi, 1 },
      { "strip_ctrl_a", g_strip_ctrl_a, 1 }, { "str_has_ctrl", g_str_has_ctrl, 1 }, { "str_is_ascii", g_str_is_ascii, 1 },
      { "str_is_utf8", g_str_is_utf8, 1 }, { "str_is_utf16", g_false, 1 }, { "utf8_encode", g_utf8_encode, 1 },
      { "utf8_decode", g_utf8_decode, 1 }, { "utf8_get_width", g_utf8_get_width, 1 }, { "html_encode", g_html_encode, 1 },
      { "html_decode", g_html_decode, 1 }, { "lfexpand", g_lfexpand, 1 }, { "skipsp", g_skipsp, 1 },
      { "rot13_translate", g_rot13, 1 }, { "wildmatch", g_wildmatch, 4 }, { "ascii_str", g_ascii_str, 1 }, { "ctrl", g_ctrl, 1 },
      { "flags_str", g_flags_str, 1 }, { "bool_search", g_bool_search, 2 }, { "quote_msg", g_quote_msg, 3 },
      { "strerror", g_strerror, 1 }, { "yield", g_yield, 0 }, { "sound", g_sound, 1 },
      { "file_attrib", g_file_attrib, 1 }, { "file_mode", g_file_mode, 1 }, { "file_cdate", g_file_cdate, 1 },
      { "file_islink", g_file_islink, 1 }, { "file_chmod", g_file_chmod, 2 }, { "file_utime", g_file_utime, 3 },
      { "file_compare", g_file_compare, 2 }, { "file_backup", g_file_backup, 3 }, { "file_realpath", g_file_realpath, 1 },
      { "file_getdosname", g_file_getdosname, 1 }, { "file_removecase", g_file_removecase, 1 }, { "file_mutex", g_file_mutex, 3 },
      { "mkpath", g_mkpath, 1 }, { "rmfiles", g_rmfiles, 3 }, { "dir_freespace", g_disk_free, 1 }, { "disk_size", g_disk_free, 1 },
      { "resolve_ip", g_resolve_ip, 2 }, { "gethostbyname", g_resolve_ip, 1 }, { "resolve_host", g_resolve_host, 1 },
      { "gethostbyaddr", g_resolve_host, 1 }, { "netaddr_type", g_netaddr_type, 1 }, { "socket_strerror", g_socket_strerror, 1 },
      { "list_named_queues", g_list_named_queues, 0 },
   };
   for(auto& f : fns) fn(ctx, g, f.n, f.f, f.a);

   JSRuntime *rt = JS_GetRuntime(ctx);
   if(!g_qClass) JS_NewClassID(rt, &g_qClass);
   if(!JS_IsRegisteredClass(rt, g_qClass))
   {
      JSClassDef def = {};
      def.class_name = "Queue";
      def.finalizer = qFinal;
      JS_NewClass(rt, g_qClass, &def);
   }
   JSValue proto = JS_NewObject(ctx);
   fn(ctx, proto, "write", q_write, 2);
   fn(ctx, proto, "read", q_read, 1);
   fn(ctx, proto, "peek", q_peek, 1);
   fn(ctx, proto, "poll", q_poll, 1);
   getset(ctx, proto, "name", q_get_name, nullptr);
   getset(ctx, proto, "data_waiting", q_get_waiting, nullptr);
   getset(ctx, proto, "read_level", q_get_count, nullptr);
   getset(ctx, proto, "write_level", q_get_count, nullptr);
   JS_SetClassProto(ctx, g_qClass, JS_DupValue(ctx, proto));
   JSValue ctor = JS_NewCFunction2(ctx, qCtor, "Queue", 1, JS_CFUNC_constructor, 0);
   JS_SetConstructor(ctx, ctor, proto);
   JS_FreeValue(ctx, proto);
   JS_SetPropertyStr(ctx, g, "Queue", ctor);
}
