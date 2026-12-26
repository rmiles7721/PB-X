/*
 * pbxdos - PB-X: run a 16-bit DOS door on PB-X's own x86 core
 *
 *   pbxdos [options] PROGRAM[.EXE|.COM|.BAT] [arguments]
 *
 *   -H<socket>     the caller's socket (PB-X *K).  Without it the caller is
 *                  this program's stdin/stdout (PB-X's stdio doors).
 *   -M<X>=<dir>    DOS drive X: is the host folder <dir> (several allowed).
 *                  Without one, C: is the current folder.
 *   -D<X>:\<path>  start in this DOS folder (default: the program's)
 *   -S             STDIO mode: what the program writes to the screen (DOS
 *                  output, BIOS teletype) goes to the caller too.  Without
 *                  it only FOSSIL output (INT 14h) reaches the caller, as
 *                  with NetFoss / BNU.
 *   -T<n>          idle-time cut-off in minutes (default 10)
 *   -G<n>          after a hang-up: seconds the program gets to end by itself
 *                  (default 30); the rest of the batch file then still runs
 *   -V             log what happens to PBXDOS.LOG
 *   environment:   PBXDOS_TRACE=1  every DOS call in the log
 *                  PBXDOS_SAMPLE=1 once a second: where the program is, its
 *                  stack, the interrupts it used; and the stack contents
 *                  each time the stack gets 4 KB lower (hangs, recursion)
 *
 * What the program gets:
 *   - an 8086/80186/80286 CPU (no 386 instructions, no x87),
 *   - DOS 5 services (files, folders, memory, EXEC of child programs, ...),
 *   - a FOSSIL driver (INT 14h, port 0 = COM1) connected to the caller,
 *   - BIOS keyboard (INT 16h) fed with the caller's keys, timer tick
 *     (INT 08h/1Ch at 18.2 Hz), clock, video (INT 10h, a text screen),
 *   - batch files (.BAT): ECHO, REM, CD, X:, SET, IF [NOT] EXIST/ERRORLEVEL/
 *     ==, GOTO, CALL, COPY, DEL, MD, SHIFT, PAUSE, CLS, EXIT; %1-%9, %VAR%.
 * Doors that need a 386, a DOS extender, graphics or their own serial
 * port code (no FOSSIL) need DOSBox-X instead (C:\PB\BATS\PBXNF.BAT).
 */
#include "pbx_dbglog.hpp"
#include "cpu86.h"
#include "x86emu.h"
#include <stdio.h>
#include <stdarg.h>
#include <algorithm>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <string>
#include <vector>
#include <map>
#include <deque>
#include <chrono>
#include <thread>
#include <sys/stat.h>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <io.h>
#include <direct.h>
#undef ERROR
#else
#include <unistd.h>
#include <dirent.h>
#include <poll.h>
#include <sys/socket.h>
#include <fnmatch.h>
#endif

using namespace pex;
typedef Cpu C;

/* ------------------------------------------------------------------ */
/* the caller                                                          */
/* ------------------------------------------------------------------ */

static long  g_sock = -1;
static bool  g_stdio = false, g_verbose = false;
static FILE *g_log = nullptr;
static std::deque<int> g_keys;
static int   g_telnet = 0;            /* IAC state for a socket caller */
static bool  g_gone = false;
static time_t g_lastKey = time(nullptr);
static int   g_idleMinutes = 10;
/* PB-X 12-23: after the caller hangs up, the door gets this long to see
   the carrier drop and end by itself (saving its data) before pbxdos
   stops it; the rest of the batch file then still runs (cleanup lines),
   up to twice this long.  -G<seconds> changes it. */
static int    g_goneGrace = 30;
static time_t g_goneAt = 0;
static bool goneExpired(int factor = 1)
{
   if(!g_gone) return false;
   time_t now = time(nullptr);
   if(!g_goneAt) g_goneAt = now;
   return difftime(now, g_goneAt) >= double(g_goneGrace) * factor;
}

static void logf(const char *fmt, ...)
{
   if(!g_log && !pbx_log_on(PBXL_DEBUG)) return;
   char line[2048];
   va_list ap; va_start(ap, fmt);
   vsnprintf(line, sizeof line, fmt, ap); va_end(ap);
   pbx_dbg("%s", line);
   if(g_log) { fputs(line, g_log); fputc('\n', g_log); fflush(g_log); }
}

static void caller_out(const char *p, size_t n)
{
   if(g_gone || !n) return;
   if(g_sock >= 0)
   {
      std::string b;
      for(size_t i = 0; i < n; i++) { b += p[i]; if((unsigned char)p[i] == 0xFF) b += char(0xFF); }
      size_t sent = 0;
      while(sent < b.size())
      {
         int k = (int)send((
#ifdef _WIN32
            SOCKET
#else
            int
#endif
            )g_sock, b.data() + sent, int(b.size() - sent), 0);
         if(k <= 0) { g_gone = true; return; }
         sent += size_t(k);
      }
   }
   else
   {
      fwrite(p, 1, n, stdout);
      fflush(stdout);
   }
}

/* read what the caller has typed (no waiting) */
static void caller_poll(int waitMs = 0)
{
   if(g_gone) return;
   unsigned char buf[512];
   int n = 0;
   if(g_sock >= 0)
   {
#ifdef _WIN32
      fd_set rs; FD_ZERO(&rs); FD_SET((SOCKET)g_sock, &rs);
      timeval tv = { 0, waitMs * 1000 };
      if(select(0, &rs, NULL, NULL, &tv) <= 0) return;
      n = recv((SOCKET)g_sock, (char *)buf, sizeof buf, 0);
#else
      pollfd pf = { (int)g_sock, POLLIN, 0 };
      if(poll(&pf, 1, waitMs) <= 0) return;
      n = (int)recv((int)g_sock, buf, sizeof buf, 0);
#endif
      if(n <= 0) { g_gone = true; return; }
      for(int i = 0; i < n; i++)
      {
         int c = buf[i];
         switch(g_telnet)
         {
            case 0: if(c == 0xFF) g_telnet = 1; else g_keys.push_back(c); break;
            case 1: if(c == 0xFF) { g_keys.push_back(0xFF); g_telnet = 0; }
                    else if(c >= 251 && c <= 254) g_telnet = 2;
                    else if(c == 250) g_telnet = 3;
                    else g_telnet = 0;
                    break;
            case 2: g_telnet = 0; break;
            case 3: if(c == 0xFF) g_telnet = 4; break;
            case 4: g_telnet = (c == 240) ? 0 : 3; break;
         }
      }
   }
   else
   {
#ifdef _WIN32
      HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
      DWORD avail = 0;
      if(GetFileType(h) == FILE_TYPE_PIPE)
      {
         if(!PeekNamedPipe(h, NULL, 0, NULL, &avail, NULL)) { g_gone = true; return; }
         if(!avail) { if(waitMs) Sleep(DWORD(waitMs)); return; }
         DWORD got = 0;
         if(!ReadFile(h, buf, avail < sizeof buf ? avail : sizeof buf, &got, NULL) || !got) { g_gone = true; return; }
         n = int(got);
      }
      else
      {
         if(WaitForSingleObject(h, DWORD(waitMs)) != WAIT_OBJECT_0) return;
         DWORD got = 0;
         if(!ReadFile(h, buf, 1, &got, NULL) || !got) { g_gone = true; return; }
         n = int(got);
      }
#else
      pollfd pf = { 0, POLLIN, 0 };
      if(poll(&pf, 1, waitMs) <= 0) return;
      n = (int)read(0, buf, sizeof buf);
      if(n <= 0) { g_gone = true; return; }
#endif
      for(int i = 0; i < n; i++) g_keys.push_back(buf[i]);
   }
   if(n > 0) g_lastKey = time(nullptr);
}

/* ------------------------------------------------------------------ */
/* the machine                                                         */
/* ------------------------------------------------------------------ */

static Memory mem;
static Cpu    cpu(mem);
static const uint16_t STUBSEG = 0xF800;       /* default interrupt handlers */
static const uint16_t BIOSSEG = 0x0040;
static const uint16_t MEMTOP  = 0x9FFF;       /* last paragraph of 640 KB  */

struct Block { uint16_t seg, size, owner; };
static std::vector<Block> blocks;             /* allocated memory          */
static uint16_t heapStart = 0x0100;

static uint16_t curPSP = 0;
static uint32_t dta = 0;                      /* linear */
static int      errorLevel = 0;
static bool     breakFlag = false;

/* text screen for INT 10h */
static int curX = 0, curY = 0, scrAttr = 7;

static void wb(uint32_t a, uint8_t v) { mem.setb(a, v); }
static void ww(uint32_t a, uint16_t v) { mem.setw(a, v); }

static bool isStub(int n)
{
   FarPtr v = mem.farPtr(uint32_t(n) * 4);
   return v.seg == STUBSEG && v.off == uint16_t(n * 4);
}

/* raise interrupt n in the guest (as hardware/INT would) */
static void guestInt(int n)
{
   FarPtr v = mem.farPtr(uint32_t(n) * 4);
   cpu.push(cpu.flags);
   cpu.push(cpu.s[C::CS]);
   cpu.push(cpu.ip);
   cpu.setFlag(C::IF, false);
   cpu.setFlag(C::TF, false);
   cpu.s[C::CS] = v.seg;
   cpu.ip = v.off;
}

/* memory blocks ----------------------------------------------------- */
static uint16_t freeAfter(uint16_t seg)
{
   uint16_t end = MEMTOP + 1;
   for(auto& b : blocks) if(b.seg > seg && b.seg - 1 < end) end = uint16_t(b.seg - 1);
   return uint16_t(end - seg);
}

/* INT 21h AH=58h: 0 = first fit, 1 = best fit, 2 = last fit (the top of
   memory).  Borland's 386 start-up code finds the end of its heap by asking
   for one paragraph with last fit (Lord of the Forest: without it the heap
   had no room at all, and running out of memory called itself for ever). */
static uint16_t allocStrategy = 0;

static int allocBlock(uint16_t paras, uint16_t owner, uint16_t& seg, uint16_t& largest, int fit = 0)
{
   /* each block has a 1-paragraph MCB before it */
   uint32_t bestAt = 0, bestRoom = 0;
   std::vector<Block> v = blocks;
   std::sort(v.begin(), v.end(), [](const Block& a, const Block& b) { return a.seg < b.seg; });
   uint16_t at = heapStart;
   largest = 0;
   for(size_t i = 0; i <= v.size(); i++)
   {
      uint32_t end = (i < v.size()) ? uint32_t(v[i].seg - 1) : uint32_t(MEMTOP + 1);
      if(end > uint32_t(at) + 1)
      {
         uint32_t room = end - at - 1;
         if(room >= paras && (!bestAt || fit == 2 || (fit == 1 && room < bestRoom)))
         {
            bestAt = uint32_t(at) + 1;
            bestRoom = room;
            if(fit == 0) break;
         }
         if(room > largest) largest = uint16_t(room);
      }
      if(i < v.size()) at = uint16_t(v[i].seg + v[i].size);
   }
   if(bestAt)
   {
      seg = uint16_t(fit == 2 ? bestAt + bestRoom - paras : bestAt);
      blocks.push_back({ seg, paras, owner });
      /* a DOS-looking MCB */
      uint32_t m = linear(uint16_t(seg - 1), 0);
      wb(m, 'M'); ww(m + 1, owner); ww(m + 3, paras);
      return 0;
   }
   return 8;
}

static Block *findBlock(uint16_t seg)
{
   for(auto& b : blocks) if(b.seg == seg) return &b;
   return nullptr;
}

static int resizeBlock(uint16_t seg, uint16_t paras, uint16_t& maxp)
{
   Block *b = findBlock(seg);
   if(!b) return 9;
   uint16_t room = MEMTOP + 1 - seg;
   for(auto& o : blocks) if(o.seg > seg && o.seg - 1 - seg < room) room = uint16_t(o.seg - 1 - seg);
   if(paras > room) { maxp = room; return 8; }
   b->size = paras;
   ww(linear(uint16_t(seg - 1), 0) + 3, paras);
   return 0;
}

/* ------------------------------------------------------------------ */
/* files and folders                                                   */
/* ------------------------------------------------------------------ */

static std::string drives[26];                /* host folder for X: */
static std::vector<std::pair<std::string, std::string>> prefixes;   /* "C:\\BBS" -> host folder */
static std::string cwd[26];                   /* "\PATH" without drive */
static int curDrive = 2;

static std::string upper(std::string s) { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }

#ifndef _WIN32
/* case-insensitive lookup of each part of a path (Linux) */
static std::string ci(const std::string& base, const std::vector<std::string>& parts, bool lastMayBeNew)
{
   std::string cur = base;
   for(size_t i = 0; i < parts.size(); i++)
   {
      DIR *d = opendir(cur.c_str());
      std::string hit;
      if(d)
      {
         while(dirent *e = readdir(d)) if(!strcasecmp(e->d_name, parts[i].c_str())) { hit = e->d_name; break; }
         closedir(d);
      }
      if(hit.empty())
      {
         std::string rest = cur;
         for(size_t j = i; j < parts.size(); j++) rest += "/" + parts[j];
         (void)lastMayBeNew;
         return rest;
      }
      cur += "/" + hit;
   }
   return cur;
}
#endif

/* "C:\DIR\FILE.EXT" (or relative) -> host path */
static std::string hostPath(const std::string& dosIn, int *driveOut = nullptr)
{
   std::string dos = dosIn;
   for(char& c : dos) if(c == '/') c = '\\';
   int drv = curDrive;
   if(dos.size() >= 2 && dos[1] == ':') { drv = toupper((unsigned char)dos[0]) - 'A'; dos = dos.substr(2); }
   if(drv < 0 || drv > 25) drv = curDrive;
   if(driveOut) *driveOut = drv;
   std::string full = (!dos.empty() && dos[0] == '\\') ? dos : (cwd[drv] == "\\" ? "\\" : cwd[drv] + "\\") + dos;
   /* split, resolve . and .. */
   std::vector<std::string> parts; std::string cur;
   for(size_t i = 0; i <= full.size(); i++)
   {
      if(i == full.size() || full[i] == '\\')
      {
         /* "NAME." is NAME with no extension in DOS (c:\mystic\temp9.) */
         if(cur != "." && cur != "..") while(!cur.empty() && cur.back() == '.') cur.pop_back();
         if(cur == "..") { if(!parts.empty()) parts.pop_back(); }
         else if(!cur.empty() && cur != ".") parts.push_back(cur);
         cur.clear();
      }
      else cur += full[i];
   }
   std::string base = drives[drv].empty() ? std::string(".") : drives[drv];
   /* -MC:\BBS=Q:\ : a folder of a drive somewhere else (longest first) */
   {
      std::string key = std::string(1, char('A' + drv)) + ":";
      for(auto& p : parts) key += "\\" + upper(p);
      for(auto& pm : prefixes)
      {
         const std::string& pre = pm.first;
         if(key.compare(0, pre.size(), pre) == 0 && (key.size() == pre.size() || key[pre.size()] == '\\'))
         {
            size_t skip = 0;
            for(char ch : pre.substr(2)) if(ch == '\\') skip++;
            base = pm.second;
            parts.erase(parts.begin(), parts.begin() + long(skip));
            break;
         }
      }
   }
#ifdef _WIN32
   std::string r = base;
   for(auto& p : parts) { if(r.empty() || (r.back() != '\\' && r.back() != '/')) r += "\\"; r += p; }
   return r;
#else
   return ci(base, parts, true);
#endif
}

static bool isDir(const std::string& h) { struct stat st; return !stat(h.c_str(), &st) && (st.st_mode & S_IFDIR); }
static bool exists(const std::string& h) { struct stat st; return !stat(h.c_str(), &st); }

struct Handle { FILE *f = nullptr; int dev = 0; /* 1 = CON, 2 = NUL */ };
static std::vector<Handle> handles(20);

static std::string readStr(uint16_t seg, uint16_t off, size_t max = 256)
{
   std::string s;
   for(size_t i = 0; i < max; i++) { char c = (char)cpu.rb(seg, uint16_t(off + i)); if(!c) break; s += c; }
   return s;
}

static void writeStr(uint16_t seg, uint16_t off, const std::string& s)
{
   for(size_t i = 0; i < s.size(); i++) cpu.wb(seg, uint16_t(off + i), uint8_t(s[i]));
   cpu.wb(seg, uint16_t(off + s.size()), 0);
}

/* find first / next ------------------------------------------------- */
struct Find { std::vector<std::pair<std::string, std::string>> hits; size_t pos = 0; int attr = 0; };
static Find g_find;

static bool match83(const std::string& name, const std::string& pat)
{
   /* DOS wildcard match on NAME.EXT parts */
   auto split = [](const std::string& s, std::string& n, std::string& e)
   { size_t d = s.rfind('.'); if(d == std::string::npos || d == 0) { n = s; e = ""; } else { n = s.substr(0, d); e = s.substr(d + 1); } };
   std::string pn, pe, nn, ne;
   split(upper(pat), pn, pe); split(upper(name), nn, ne);
   auto part = [](const std::string& p, const std::string& s) -> bool
   {
      size_t i = 0;
      for(; i < p.size(); i++)
      {
         if(p[i] == '*') return true;
         if(i >= s.size()) { for(size_t j = i; j < p.size(); j++) if(p[j] != '?' && p[j] != '*') return false; return true; }
         if(p[i] != '?' && p[i] != s[i]) return false;
      }
      return i >= s.size();
   };
   if(pat.find('.') == std::string::npos && pat != "*") return part(pn, nn) && ne.empty();
   return part(pn, nn) && part(pe, ne);
}

static void fillDTA(const std::string& name, const std::string& host)
{
   struct stat st; stat(host.c_str(), &st);
   bool dir = st.st_mode & S_IFDIR;
   wb(dta + 0x15, dir ? 0x10 : 0x20);
   struct tm *t = localtime(&st.st_mtime);
   uint16_t tm_ = uint16_t((t->tm_hour << 11) | (t->tm_min << 5) | (t->tm_sec / 2));
   uint16_t dt = uint16_t(((t->tm_year - 80) << 9) | ((t->tm_mon + 1) << 5) | t->tm_mday);
   ww(dta + 0x16, tm_); ww(dta + 0x18, dt);
   mem.setw(dta + 0x1A, uint16_t(st.st_size)); mem.setw(dta + 0x1C, uint16_t(uint32_t(st.st_size) >> 16));
   std::string n = upper(name).substr(0, 12);
   for(int i = 0; i < 13; i++) wb(dta + 0x1E + i, i < (int)n.size() ? uint8_t(n[i]) : 0);
}

static bool findFirst(const std::string& spec, int attr)
{
   g_find = Find(); g_find.attr = attr;
   std::string s = spec; for(char& c : s) if(c == '/') c = '\\';
   size_t sl = s.find_last_of("\\:");
   std::string dirPart = sl == std::string::npos ? "" : s.substr(0, sl + 1), pat = sl == std::string::npos ? s : s.substr(sl + 1);
   std::string hdir = hostPath(dirPart.empty() ? "." : (dirPart.back() == ':' ? dirPart + "." : dirPart));
   if(pat.find_first_of("*?") == std::string::npos)
   {
      std::string h = hostPath(s);
      if(exists(h) && (!isDir(h) || (attr & 0x10))) g_find.hits.push_back({ upper(pat), h });
   }
   else
   {
#ifdef _WIN32
      WIN32_FIND_DATAA fd;
      HANDLE fh = FindFirstFileA((hdir + "\\*").c_str(), &fd);
      if(fh != INVALID_HANDLE_VALUE)
      {
         do {
            std::string n = fd.cAlternateFileName[0] ? fd.cAlternateFileName : fd.cFileName;
            if(n == "." || n == "..") continue;
            bool dir = fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
            if(dir && !(attr & 0x10)) continue;
            if(match83(n, pat)) g_find.hits.push_back({ upper(n), hdir + "\\" + fd.cFileName });
         } while(FindNextFileA(fh, &fd));
         FindClose(fh);
      }
#else
      DIR *d = opendir(hdir.c_str());
      if(d)
      {
         while(dirent *e = readdir(d))
         {
            std::string n = e->d_name;
            if(n == "." || n == ".." || n.size() > 12) continue;
            std::string h = hdir + "/" + n;
            if(isDir(h) && !(attr & 0x10)) continue;
            if(match83(n, pat)) g_find.hits.push_back({ upper(n), h });
         }
         closedir(d);
      }
#endif
   }
   return g_find.pos < g_find.hits.size();
}

/* ------------------------------------------------------------------ */
/* programs                                                            */
/* ------------------------------------------------------------------ */

struct Proc
{
   uint16_t psp, parentPSP;
   uint32_t parentDTA;
   /* the parent's CPU state while the child runs */
   uint16_t r[8], s[4], ip, flags;
   std::vector<Handle> parentHandles;
   bool viaStub = false;
   bool viaCommandCom = false;        /* run for COMMAND.COM /C: the parent sees COMMAND.COM's errorlevel (0) */
};
static std::vector<Proc> procs;
static std::string g_env;                     /* environment "A=B\0...\0" */

static uint16_t makeEnv(const std::string& progPath)
{
   std::string e = g_env;
   if(e.empty() || e.back() != '\0') e += '\0';
   e += '\0';
   e += char(1); e += char(0);
   e += progPath; e += '\0';
   uint16_t seg, lg;
   if(allocBlock(uint16_t((e.size() + 15) / 16), 0, seg, lg)) return 0;
   for(size_t i = 0; i < e.size(); i++) wb(linear(seg, 0) + uint32_t(i), uint8_t(e[i]));
   return seg;
}

/* load PROGRAM with command tail; returns false + reason */
static bool loadProgram(const std::string& dosPath, const std::string& tail, std::string& err)
{
   std::string host = hostPath(dosPath);
   FILE *f = fopen(host.c_str(), "rb");
   if(!f) { err = "file not found: " + dosPath; return false; }
   std::vector<uint8_t> d; uint8_t b[8192]; size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0) d.insert(d.end(), b, b + n);
   fclose(f);

   /* the program's full path after the environment (programs find their own
      folder from it): drive, then the current folder if the name was relative */
   std::string fullProg;
   {
      int drv = curDrive;
      std::string rest = dosPath;
      if(rest.size() > 1 && rest[1] == ':') { drv = toupper((unsigned char)rest[0]) - 'A'; rest = rest.substr(2); }
      if(drv < 0 || drv > 25) drv = curDrive;
      if(rest.empty() || rest[0] != '\\') rest = (cwd[drv] == "\\" ? "\\" : cwd[drv] + "\\") + rest;
      fullProg = std::string(1, char('A' + drv)) + ":" + rest;
   }
   uint16_t envSeg = makeEnv(upper(fullProg));
   /* the program gets the biggest free block (like DOS), but an EXE no
      more than its header's maximum (e_maxalloc): Doorway and other
      shells keep only what they need and EXEC the door in the rest */
   uint16_t seg, largest;
   allocBlock(0xFFFF, 0, seg, largest);
   if(largest < 0x100) { err = "not enough memory"; return false; }
   uint16_t give = largest;
   if(d.size() > 28 && ((d[0] == 'M' && d[1] == 'Z') || (d[0] == 'Z' && d[1] == 'M')))
   {
      auto hw = [&](size_t o) { return uint32_t(d[o] | (d[o + 1] << 8)); };
      uint32_t pages = hw(4), last = hw(2), hdr = hw(8) * 16;
      uint32_t size = pages * 512 - (last ? 512 - last : 0);
      uint32_t image = size > hdr ? size - hdr : 0;
      uint32_t want = (image + 15) / 16 + 0x10 + hw(0x0C);       /* PSP + image + e_maxalloc */
      uint32_t need = (image + 15) / 16 + 0x10 + hw(0x0A);       /* ... + e_minalloc */
      if(want < need) want = need;
      if(want < give) give = uint16_t(want);
   }
   allocBlock(give, 0, seg, largest);
   uint16_t psp = seg;
   Block *blk = findBlock(psp); blk->owner = psp;
   ww(linear(uint16_t(psp - 1), 0) + 1, psp);
   for(auto& bl : blocks) if(bl.seg == envSeg) { bl.owner = psp; ww(linear(uint16_t(envSeg - 1), 0) + 1, psp); }

   /* PSP */
   uint32_t p = linear(psp, 0);
   for(int i = 0; i < 256; i++) wb(p + i, 0);
   wb(p, 0xCD); wb(p + 1, 0x20);
   ww(p + 2, uint16_t(psp + blk->size));
   ww(p + 0x16, curPSP ? curPSP : psp);
   for(int i = 0; i < 20; i++) wb(p + 0x18 + i, i < 5 ? uint8_t(i) : 0xFF);
   ww(p + 0x2C, envSeg);
   ww(p + 0x32, 20); ww(p + 0x34, 0x18); ww(p + 0x36, psp);
   wb(p + 0x50, 0xCD); wb(p + 0x51, 0x21); wb(p + 0x52, 0xCB);
   std::string t = tail.substr(0, 126);
   wb(p + 0x80, uint8_t(t.size()));
   for(size_t i = 0; i < t.size(); i++) wb(p + 0x81 + uint32_t(i), uint8_t(t[i]));
   wb(p + 0x81 + uint32_t(t.size()), 0x0D);

   bool exe = d.size() > 28 && ((d[0] == 'M' && d[1] == 'Z') || (d[0] == 'Z' && d[1] == 'M'));
   if(exe)
   {
      auto w = [&](size_t o) { return uint16_t(d[o] | (d[o + 1] << 8)); };
      uint32_t pages = w(4), last = w(2), hdr = uint32_t(w(8)) * 16;
      uint32_t size = pages * 512 - (last ? 512 - last : 0);
      if(size > d.size()) size = uint32_t(d.size());
      uint32_t image = size > hdr ? size - hdr : 0;
      uint16_t loadSeg = uint16_t(psp + 0x10);
      uint32_t need = (image + 15) / 16 + w(0x0A) + 0x10;
      if(need > blk->size) { err = "not enough memory for the program"; return false; }
      for(uint32_t i = 0; i < image; i++) wb(linear(loadSeg, 0) + i, d[hdr + i]);
      uint16_t nrel = w(6), relOff = w(0x18);
      for(uint16_t i = 0; i < nrel; i++)
      {
         size_t ro = relOff + size_t(i) * 4;
         if(ro + 4 > d.size()) break;
         uint16_t off = w(ro), sg = w(ro + 2);
         uint32_t a = linear(uint16_t(loadSeg + sg), off);
         mem.setw(a, uint16_t(mem.w(a) + loadSeg));
      }
      /* MAXALLOC: shrink the block like DOS would? keep all (most do 4Ah) */
      cpu.s[C::SS] = uint16_t(w(0x0E) + loadSeg);
      cpu.r[C::SP] = w(0x10);
      cpu.s[C::CS] = uint16_t(w(0x16) + loadSeg);
      cpu.ip       = w(0x14);
   }
   else
   {
      if(d.size() > 0xFF00) { err = "COM file too big"; return false; }
      for(size_t i = 0; i < d.size(); i++) wb(p + 0x100 + uint32_t(i), d[i]);
      cpu.s[C::SS] = cpu.s[C::CS] = psp;
      cpu.ip = 0x100;
      cpu.r[C::SP] = 0xFFFE;
      cpu.ww(psp, 0xFFFE, 0);
   }
   cpu.s[C::DS] = cpu.s[C::ES] = psp;
   cpu.r[C::AX] = 0; cpu.r[C::BX] = 0; cpu.r[C::CX] = 0xFF; cpu.r[C::DX] = psp;
   cpu.r[C::SI] = cpu.ip; cpu.r[C::DI] = cpu.r[C::SP]; cpu.r[C::BP] = 0x91C;
   cpu.flags = 0x0202;
   curPSP = psp;
   dta = linear(psp, 0x80);
   logf("loaded %s at %04X (%s)", dosPath.c_str(), psp, exe ? "EXE" : "COM");
   return true;
}

static void freeOwnedBy(uint16_t psp)
{
   blocks.erase(std::remove_if(blocks.begin(), blocks.end(), [&](const Block& b) { return b.owner == psp; }), blocks.end());
}

/* the running program ended; true = the top program ended */
static bool endProgram(int code, bool keepResident = false)
{
   errorLevel = code & 0xFF;
   for(size_t i = 5; i < handles.size(); i++) if(handles[i].f) { fclose(handles[i].f); handles[i].f = nullptr; }
   if(!keepResident) freeOwnedBy(curPSP);
   if(procs.empty()) return true;
   Proc pr = procs.back(); procs.pop_back();
   if(pr.viaCommandCom)
   {
      if(errorLevel) logf("(COMMAND.COM /C: the program's errorlevel %d, COMMAND.COM's 0)", errorLevel);
      errorLevel = 0;
   }
   memcpy(cpu.r, pr.r, sizeof cpu.r); memcpy(cpu.s, pr.s, sizeof cpu.s);
   cpu.ip = pr.ip; cpu.flags = pr.flags;
   curPSP = pr.psp; dta = pr.parentDTA;
   handles = pr.parentHandles;
   cpu.setFlag(C::CF, false);
   if(pr.viaStub)                               /* the parent's INT 21h frame is on the stack */
   {
      uint16_t f = cpu.rw(cpu.s[C::SS], uint16_t(cpu.r[C::SP] + 4));
      cpu.ww(cpu.s[C::SS], uint16_t(cpu.r[C::SP] + 4), uint16_t(f & ~1));
   }
   return false;
}

/* ------------------------------------------------------------------ */
/* screen (INT 10h) and output                                         */
/* ------------------------------------------------------------------ */

/* The text screen at B800 (80x25), kept like a real one: Doorway and
   other "direct screen" door shells read it and send it to the caller.
   BIOS output (INT 10h) is plain teletype; DOS console output also goes
   through an ANSI.SYS-style interpreter. */
static void syncCursor()
{
   if(curX < 0) curX = 0; if(curX > 79) curX = 79;
   if(curY < 0) curY = 0; if(curY > 24) curY = 24;
   ww(0x450, uint16_t((curY << 8) | curX));               /* BIOS cursor, page 0 */
}

static void scrollWin(int lines, int top, int left, int bottom, int right, uint8_t attr, bool up)
{
   if(top < 0) top = 0; if(left < 0) left = 0; if(bottom > 24) bottom = 24; if(right > 79) right = 79;
   if(top > bottom || left > right) return;
   int h = bottom - top + 1;
   if(lines <= 0 || lines > h) lines = h;                   /* 0 = clear the window */
   auto cell = [](int y, int x) { return linear(0xB800, uint16_t((y * 80 + x) * 2)); };
   if(up)
      for(int y = top; y <= bottom; y++)
         for(int x = left; x <= right; x++)
         {
            int from = y + lines;
            if(from <= bottom) { wb(cell(y, x), mem.b(cell(from, x))); wb(cell(y, x) + 1, mem.b(cell(from, x) + 1)); }
            else { wb(cell(y, x), ' '); wb(cell(y, x) + 1, attr); }
         }
   else
      for(int y = bottom; y >= top; y--)
         for(int x = left; x <= right; x++)
         {
            int from = y - lines;
            if(from >= top) { wb(cell(y, x), mem.b(cell(from, x))); wb(cell(y, x) + 1, mem.b(cell(from, x) + 1)); }
            else { wb(cell(y, x), ' '); wb(cell(y, x) + 1, attr); }
         }
}

static void lineFeed()
{
   if(curY < 24) curY++;
   else scrollWin(1, 0, 0, 24, 79, 7, true);
}

static void screenChar(uint8_t c, bool toCaller)
{
   if(toCaller && g_stdio) caller_out((const char *)&c, 1);
   switch(c)
   {
      case 13: curX = 0; syncCursor(); return;
      case 10: lineFeed(); syncCursor(); return;
      case 8: if(curX) curX--; syncCursor(); return;
      case 7: return;
      case 9: curX = (curX + 8) & ~7; if(curX > 79) { curX = 0; lineFeed(); } syncCursor(); return;
   }
   uint32_t a = linear(0xB800, uint16_t((curY * 80 + curX) * 2));
   wb(a, c); wb(a + 1, uint8_t(scrAttr));
   if(++curX >= 80) { curX = 0; lineFeed(); }
   syncCursor();
}

/* ANSI.SYS for DOS console output */
static int g_ansiState = 0;                   /* 0 text, 1 ESC, 2 ESC[ */
static std::string g_ansiArgs;
static int g_savedX = 0, g_savedY = 0;
static const uint8_t ansiToPc[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };

static void ansiChar(uint8_t c)
{
   if(g_ansiState == 0)
   {
      if(c == 27) { g_ansiState = 1; return; }
      screenChar(c, false);
      return;
   }
   if(g_ansiState == 1)
   {
      if(c == '[') { g_ansiState = 2; g_ansiArgs.clear(); return; }
      g_ansiState = 0; screenChar(27, false); screenChar(c, false); return;
   }
   if((c >= '0' && c <= '9') || c == ';' || c == '?' || c == '=') { if(g_ansiArgs.size() < 64) g_ansiArgs += char(c); return; }
   g_ansiState = 0;
   std::vector<int> n;
   { std::string a = g_ansiArgs; size_t p = 0;
     while(true) { size_t e = a.find(';', p); std::string t = a.substr(p, e == std::string::npos ? std::string::npos : e - p);
                   while(!t.empty() && (t[0] == '?' || t[0] == '=')) t.erase(0, 1);
                   n.push_back(t.empty() ? -1 : atoi(t.c_str())); if(e == std::string::npos) break; p = e + 1; } }
   auto arg = [&](size_t i, int def) { return (i < n.size() && n[i] >= 0) ? n[i] : def; };
   switch(c)
   {
      case 'H': case 'f': curY = arg(0, 1) - 1; curX = arg(1, 1) - 1; break;
      case 'A': curY -= arg(0, 1); break;
      case 'B': curY += arg(0, 1); break;
      case 'C': curX += arg(0, 1); break;
      case 'D': curX -= arg(0, 1); break;
      case 's': g_savedX = curX; g_savedY = curY; break;
      case 'u': curX = g_savedX; curY = g_savedY; break;
      case 'J':
         if(arg(0, 0) == 2) { scrollWin(0, 0, 0, 24, 79, uint8_t(scrAttr), true); curX = curY = 0; }
         else if(arg(0, 0) == 0) { scrollWin(0, curY, curX, curY, 79, uint8_t(scrAttr), true); if(curY < 24) scrollWin(0, curY + 1, 0, 24, 79, uint8_t(scrAttr), true); }
         else { scrollWin(0, curY, 0, curY, curX, uint8_t(scrAttr), true); if(curY > 0) scrollWin(0, 0, 0, curY - 1, 79, uint8_t(scrAttr), true); }
         break;
      case 'K':
         if(arg(0, 0) == 0) scrollWin(0, curY, curX, curY, 79, uint8_t(scrAttr), true);
         else if(arg(0, 0) == 1) scrollWin(0, curY, 0, curY, curX, uint8_t(scrAttr), true);
         else scrollWin(0, curY, 0, curY, 79, uint8_t(scrAttr), true);
         break;
      case 'm':
         if(n.empty()) n.push_back(0);
         for(int v : n)
         {
            if(v <= 0) scrAttr = 7;
            else if(v == 1) scrAttr |= 0x08;
            else if(v == 5) scrAttr |= 0x80;
            else if(v == 7) scrAttr = ((scrAttr & 0x07) << 4) | ((scrAttr & 0x70) >> 4) | (scrAttr & 0x88);
            else if(v == 22) scrAttr &= ~0x08;
            else if(v >= 30 && v <= 37) scrAttr = (scrAttr & 0xF8) | ansiToPc[v - 30];
            else if(v >= 40 && v <= 47) scrAttr = (scrAttr & 0x8F) | (ansiToPc[v - 40] << 4);
         }
         break;
      default: break;                                        /* 6n, h, l ...: nothing on the screen */
   }
   syncCursor();
}

static FILE *g_redir = nullptr;          /* batch line with >file or >>file */
static void stdoutWrite(const uint8_t *p, size_t n)
{
   if(g_redir) { fwrite(p, 1, n, g_redir); return; }
   for(size_t i = 0; i < n; i++) ansiChar(p[i]);
   if(g_stdio) caller_out((const char *)p, n);
}

/* keys: wait for one (returns -1 when the caller is gone) */
static int runCommand(std::string line, std::vector<std::string>& args, int depth, bool& echo, size_t& pc,
                      const std::vector<std::string>& lines, bool& stop);
static int idleCount = 0;
static void idle()
{
   if(++idleCount >= 50) { idleCount = 0; caller_poll(5); }
   else caller_poll(0);
}

static int getKey(bool wait)
{
   for(;;)
   {
      if(!g_keys.empty()) { int k = g_keys.front(); g_keys.pop_front(); idleCount = 0; return k; }
      if(g_gone) return -1;
      if(!wait) return -2;
      caller_poll(20);
      if(difftime(time(nullptr), g_lastKey) > g_idleMinutes * 60.0) { g_gone = true; return -1; }
   }
}

/* ------------------------------------------------------------------ */
/* interrupts                                                          */
/* ------------------------------------------------------------------ */

static uint16_t &AX() { return cpu.r[C::AX]; }
static uint8_t AH() { return cpu.r8(4); }
static uint8_t AL() { return cpu.r8(0); }
static void setAL(uint8_t v) { cpu.setr8(0, v); }
static void setAH(uint8_t v) { cpu.setr8(4, v); }

static bool flagsOnStack = false;             /* called through a stub: flags are on the stack */
static void setCF(bool on)
{
   if(flagsOnStack)
   {
      uint16_t f = cpu.rw(cpu.s[C::SS], uint16_t(cpu.r[C::SP] + 4));
      f = on ? uint16_t(f | 1) : uint16_t(f & ~1);
      cpu.ww(cpu.s[C::SS], uint16_t(cpu.r[C::SP] + 4), f);
   }
   cpu.setFlag(C::CF, on);
}
static void setZF(bool on)
{
   if(flagsOnStack)
   {
      uint16_t f = cpu.rw(cpu.s[C::SS], uint16_t(cpu.r[C::SP] + 4));
      f = on ? uint16_t(f | 0x40) : uint16_t(f & ~0x40);
      cpu.ww(cpu.s[C::SS], uint16_t(cpu.r[C::SP] + 4), f);
   }
   cpu.setFlag(C::ZF, on);
}
static void dosErr(uint16_t code) { AX() = code; setCF(true); }

static int  g_exitRequested = -1;
static bool g_cpuFailed = false;           /* the door needs more than this CPU: errorlevel 255 */

static std::string findProgram(const std::string& name);
static bool int21();
static bool int10();
static bool int14();
static bool int16();

static int picIsr = 0;                 /* interrupt controller: IRQs in service */
static bool handle(int n)
{
   switch(n)
   {
      case 0x21: return int21();
      case 0x10: return int10();
      case 0x14: return int14();
      case 0x16: return int16();
      case 0x20: if(endProgram(0)) g_exitRequested = 0; return true;
      case 0x08:                                           /* timer tick */
      {
         picIsr &= ~1;                                     /* the BIOS's EOI */
         uint32_t t = mem.w(0x46C) | (uint32_t(mem.w(0x46E)) << 16);
         t++;
         if(t >= 0x1800B0) { t = 0; wb(0x470, 1); }
         ww(0x46C, uint16_t(t)); ww(0x46E, uint16_t(t >> 16));
         return true;
      }
      case 0x1C: case 0x09: case 0x23: case 0x24: case 0x1B: return true;
      case 0x11: AX() = 0x0021; return true;                 /* equipment: 80x25 colour, 1 serial */
      case 0x12: AX() = 640; return true;
      case 0x1A:
      {
         time_t now = time(nullptr); struct tm *t = localtime(&now);
         auto bcd = [](int v) { return uint8_t(((v / 10) << 4) | (v % 10)); };
         switch(AH())
         {
            case 0x00: cpu.r[C::CX] = mem.w(0x46E); cpu.r[C::DX] = mem.w(0x46C); setAL(mem.b(0x470)); wb(0x470, 0); break;
            case 0x02: cpu.setr8(5, bcd(t->tm_hour)); cpu.setr8(1, bcd(t->tm_min)); cpu.setr8(6, bcd(t->tm_sec)); setCF(false); break;
            case 0x04: cpu.setr8(5, bcd((t->tm_year + 1900) / 100)); cpu.setr8(1, bcd(t->tm_year % 100));
                       cpu.setr8(6, bcd(t->tm_mon + 1)); cpu.setr8(2, bcd(t->tm_mday)); setCF(false); break;
            default: setCF(false); break;
         }
         return true;
      }
      case 0x15:
         if(AH() == 0x86) { uint32_t us = (uint32_t(cpu.r[C::CX]) << 16) | cpu.r[C::DX];
                            std::this_thread::sleep_for(std::chrono::microseconds(us)); setCF(false); return true; }
         if(AH() == 0x88) { AX() = 0; setCF(false); return true; }
         setCF(true); setAH(0x86); return true;
      case 0x28: caller_poll(1); return true;               /* DOS idle */
      case 0x2F:
         if(AH() == 0x16 && AL() == 0x80) { caller_poll(1); setAL(0); return true; }   /* release time slice */
         if(AX() == 0x1680) { setAL(0); return true; }
         if(AX() == 0x1000) { setAL(0xFF); return true; }   /* SHARE is installed (doors that need it for multinode) */
         setAL(0); return true;                             /* nothing installed */
      case 0x33: AX() = 0; return true;                     /* no mouse */
      case 0x05: case 0x17: case 0x13: case 0x25: case 0x26: case 0x27: setCF(true); return true;
      case 0x00: logf("divide error at %04X:%04X", cpu.s[C::CS], cpu.ip); if(endProgram(0xFF)) g_exitRequested = 0xFF; return true;
   }
   if(n >= 0x60 && n <= 0x67) return true;                 /* user vectors left at the stub */
   if(n >= 0x70 && n <= 0x77) return true;
   if(n == 0x0A || n == 0x0B || n == 0x0C || n == 0x0D || n == 0x0E || n == 0x0F) return true;
   logf("unhandled INT %02Xh AX=%04X", n, AX());
   return true;                                             /* ignore quietly */
}

/* INT 14h: FOSSIL ----------------------------------------------------- */
static bool int14()
{
   switch(AH())
   {
      case 0x00: AX() = 0x6000 | 0x08; return true;            /* status: THRE, TSRE, DCD */
      case 0x01: { char c = (char)AL(); caller_out(&c, 1); AX() = 0x6000 | 0x08 | (g_gone ? 0 : 0x80); return true; }
      case 0x02: { int k = getKey(true); if(k < 0) { AX() = 0x8000; return true; } AX() = uint16_t(k & 0xFF); return true; }
      case 0x03: { caller_poll(0); if(g_keys.empty()) idle();
                   AX() = uint16_t(0x6000 | (g_keys.empty() ? 0 : 0x0100) | (g_gone ? 0 : 0x80) | 0x08); return true; }
      case 0x04: AX() = 0x1954; cpu.r[C::BX] = 0x1B05; return true;   /* FOSSIL there: rev 5, max fn 1Bh */
      case 0x05: return true;
      case 0x06: if(AL() == 0) { g_gone = true; } return true;          /* DTR low = hang up */
      case 0x08: return true;
      case 0x09: return true;
      case 0x0A: g_keys.clear(); return true;
      case 0x0B: { char c = (char)AL(); caller_out(&c, 1); AX() = 1; return true; }
      case 0x0C: caller_poll(0); if(g_keys.empty()) { idle(); AX() = 0xFFFF; } else AX() = uint16_t(g_keys.front()); return true;
      case 0x0D: AX() = 0xFFFF; return true;                            /* local keyboard: nothing */
      case 0x0E: AX() = 0xFFFF; return true;
      case 0x0F: return true;
      case 0x10: AX() = 0; return true;
      case 0x11: curY = cpu.r8(6); curX = cpu.r8(2); return true;
      case 0x12: cpu.setr8(6, uint8_t(curY)); cpu.setr8(2, uint8_t(curX)); return true;
      case 0x13: screenChar(AL(), false); return true;
      case 0x14: return true;
      case 0x15: screenChar(AL(), false); return true;
      case 0x18:                                                         /* read block */
      {
         caller_poll(0);
         uint16_t n = 0;
         while(n < cpu.r[C::CX] && !g_keys.empty())
         { cpu.wb(cpu.s[C::ES], uint16_t(cpu.r[C::DI] + n), uint8_t(g_keys.front())); g_keys.pop_front(); n++; }
         if(!n) idle();
         AX() = n; return true;
      }
      case 0x19:                                                         /* write block */
      {
         std::string b;
         for(uint16_t i = 0; i < cpu.r[C::CX]; i++) b += (char)cpu.rb(cpu.s[C::ES], uint16_t(cpu.r[C::DI] + i));
         caller_out(b.data(), b.size());
         AX() = cpu.r[C::CX]; return true;
      }
      case 0x1A: return true;
      case 0x1B:                                                         /* driver info */
      {
         static const char ident[] = "PB-X pbxdos FOSSIL";
         uint16_t es = cpu.s[C::ES], di = cpu.r[C::DI];
         /* ident string at F800:0400 */
         for(size_t i = 0; i < sizeof ident; i++) mem.setb(linear(STUBSEG, uint16_t(0x400 + i)), uint8_t(ident[i]));
         uint8_t info[19] = { 19, 0, 5, 1 };
         info[4] = 0x00; info[5] = 0x04; info[6] = STUBSEG & 0xFF; info[7] = STUBSEG >> 8;
         info[8] = 0x00; info[9] = 0x10; info[10] = 0x00; info[11] = 0x08; info[12] = 0x00; info[13] = 0x10; info[14] = 0x00; info[15] = 0x10;   /* output buffer: all free (sent at once) */
         info[16] = 80; info[17] = 25; info[18] = 0x23;
         uint16_t n = cpu.r[C::CX] < 19 ? cpu.r[C::CX] : 19;
         for(uint16_t i = 0; i < n; i++) cpu.wb(es, uint16_t(di + i), info[i]);
         AX() = n; return true;
      }
   }
   return true;
}

/* INT 16h: keyboard = the caller -------------------------------------- */
static uint16_t keyCode(int k)
{
   static const uint8_t scan[128] = {0};
   (void)scan;
   if(k == 13) return 0x1C0D;
   if(k == 8) return 0x0E08;
   if(k == 27) return 0x011B;
   return uint16_t(k & 0xFF);
}

static bool int16()
{
   switch(AH())
   {
      case 0x00: case 0x10:
      {
         int k = getKey(true);
         if(k < 0) { AX() = 0x011B; return true; }
         AX() = keyCode(k); return true;
      }
      case 0x01: case 0x11:
         caller_poll(0);
         if(g_keys.empty()) { idle(); setZF(true); return true; }
         AX() = keyCode(g_keys.front()); setZF(false); return true;
      case 0x02: case 0x12: AX() = 0; return true;
   }
   return true;
}

/* INT 10h: a text screen (kept in B800, never shown) ------------------ */
static bool int10()
{
   switch(AH())
   {
      case 0x00: scrollWin(0, 0, 0, 24, 79, 7, true); curX = curY = 0; syncCursor(); return true;
      case 0x01: return true;
      case 0x02: curY = cpu.r8(6); curX = cpu.r8(2); syncCursor(); return true;
      case 0x03: cpu.setr8(6, uint8_t(curY)); cpu.setr8(2, uint8_t(curX)); cpu.r[C::CX] = 0x0607; return true;
      case 0x05: return true;
      case 0x06: case 0x07:                                    /* scroll a window up / down */
         scrollWin(AL(), cpu.r8(5), cpu.r8(1), cpu.r8(6), cpu.r8(2), cpu.r8(7), AH() == 0x06);
         return true;
      case 0x08: { uint32_t a = linear(0xB800, uint16_t((curY * 80 + curX) * 2)); AX() = uint16_t(mem.b(a) | (mem.b(a + 1) << 8)); return true; }
      case 0x09: case 0x0A:
      {
         uint32_t a = linear(0xB800, uint16_t((curY * 80 + curX) * 2));
         for(uint16_t i = 0; i < cpu.r[C::CX] && i < 2000; i++) { wb(a + i * 2, AL()); if(AH() == 9) wb(a + i * 2 + 1, cpu.r8(3)); }
         if(g_stdio) for(uint16_t i = 0; i < cpu.r[C::CX] && i < 2000; i++) { char c = (char)AL(); caller_out(&c, 1); }
         return true;
      }
      case 0x0E: screenChar(AL(), true); return true;
      case 0x0F: AX() = 0x5003; cpu.setr8(7, 0); return true;    /* 80 columns, mode 3 */
      case 0x10: case 0x11: case 0x12: return true;
      case 0x1A: AX() = 0x001A; cpu.r[C::BX] = 0x0008; return true; /* VGA colour */
   }
   return true;
}

/* INT 21h: DOS -------------------------------------------------------- */
static bool int21()
{
   uint16_t ds = cpu.s[C::DS], dx = cpu.r[C::DX];
   static int trace = getenv("PBXDOS_TRACE") ? 1 : 0;      /* debugging: every DOS call in the log */
   if(trace) logf("21h AX=%04X BX=%04X CX=%04X DX=%04X DS=%04X ES=%04X", AX(), cpu.r[C::BX], cpu.r[C::CX], dx, ds, cpu.s[C::ES]);
   setCF(false);
   switch(AH())
   {
      case 0x01: { int k = getKey(true); if(k < 0) k = 13; setAL(uint8_t(k)); uint8_t c = uint8_t(k); stdoutWrite(&c, 1); return true; }
      case 0x02: { uint8_t c = cpu.r8(2); stdoutWrite(&c, 1); return true; }
      case 0x06:
         if(cpu.r8(2) != 0xFF) { uint8_t c = cpu.r8(2); stdoutWrite(&c, 1); return true; }
         { int k = getKey(false); if(k < 0) { setZF(true); setAL(0); idle(); } else { setZF(false); setAL(uint8_t(k)); } return true; }
      case 0x07: case 0x08: { int k = getKey(true); setAL(uint8_t(k < 0 ? 13 : k)); return true; }
      case 0x09:
      {
         std::string s;
         for(uint16_t o = dx; s.size() < 4000; o++) { char c = (char)cpu.rb(ds, o); if(c == '$') break; s += c; }
         stdoutWrite((const uint8_t *)s.data(), s.size());
         return true;
      }
      case 0x0A:                                                  /* buffered input */
      {
         uint8_t max = cpu.rb(ds, dx);
         std::string line;
         for(;;)
         {
            int k = getKey(true);
            if(k < 0 || k == 13) break;
            if(k == 8) { if(!line.empty()) { line.pop_back(); stdoutWrite((const uint8_t *)"\b \b", 3); } continue; }
            if(line.size() + 1 < max && k >= 32) { line += char(k); uint8_t c = uint8_t(k); stdoutWrite(&c, 1); }
         }
         cpu.wb(ds, uint16_t(dx + 1), uint8_t(line.size()));
         for(size_t i = 0; i < line.size(); i++) cpu.wb(ds, uint16_t(dx + 2 + i), uint8_t(line[i]));
         cpu.wb(ds, uint16_t(dx + 2 + line.size()), 13);
         stdoutWrite((const uint8_t *)"\r\n", 2);
         return true;
      }
      case 0x0B: caller_poll(0); setAL(g_keys.empty() ? 0 : 0xFF); if(g_keys.empty()) idle(); return true;
      case 0x0C: g_keys.clear(); { uint8_t f = AL(); if(f == 1 || f == 6 || f == 7 || f == 8 || f == 0x0A) { setAH(f); return int21(); } } return true;
      case 0x0D: return true;
      case 0x0E: curDrive = cpu.r8(2) < 26 ? cpu.r8(2) : curDrive; setAL(26); return true;
      case 0x19: setAL(uint8_t(curDrive)); return true;
      case 0x1A: dta = linear(ds, dx); return true;
      case 0x25: ww(uint32_t(AL()) * 4, dx); ww(uint32_t(AL()) * 4 + 2, ds); return true;
      case 0x29:                                                  /* parse filename into FCB: blank it */
      {
         uint16_t es = cpu.s[C::ES], di = cpu.r[C::DI];
         cpu.wb(es, di, 0);
         for(int i = 1; i < 12; i++) cpu.wb(es, uint16_t(di + i), ' ');
         setAL(0); return true;
      }
      case 0x2A: { time_t now = time(nullptr); struct tm *t = localtime(&now);
                   cpu.r[C::CX] = uint16_t(t->tm_year + 1900); cpu.setr8(6, uint8_t(t->tm_mon + 1)); cpu.setr8(2, uint8_t(t->tm_mday)); setAL(uint8_t(t->tm_wday)); return true; }
      case 0x2B:                                    /* set date: not done, but a bad date fails as in DOS */
      {                                             /* (DESQview/TopView checks set CX='DE' DX='SQ') */
         int y = cpu.r[C::CX], m = cpu.r[C::DX] >> 8, dd = cpu.r[C::DX] & 0xFF;
         setAL((y >= 1980 && y <= 2099 && m >= 1 && m <= 12 && dd >= 1 && dd <= 31) ? 0 : 0xFF);
         return true;
      }
      case 0x2D:
      {
         int h = cpu.r[C::CX] >> 8, mi = cpu.r[C::CX] & 0xFF, sec = cpu.r[C::DX] >> 8, hs = cpu.r[C::DX] & 0xFF;
         setAL((h < 24 && mi < 60 && sec < 60 && hs < 100) ? 0 : 0xFF);
         return true;
      }
      case 0x2C: { auto now = std::chrono::system_clock::now(); time_t tt = std::chrono::system_clock::to_time_t(now); struct tm *t = localtime(&tt);
                   int cs = int(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000) / 10;
                   cpu.setr8(5, uint8_t(t->tm_hour)); cpu.setr8(1, uint8_t(t->tm_min)); cpu.setr8(6, uint8_t(t->tm_sec)); cpu.setr8(2, uint8_t(cs)); return true; }
      case 0x2E: return true;
      case 0x2F: cpu.s[C::ES] = uint16_t(dta >> 4); cpu.r[C::BX] = uint16_t(dta & 15); return true;
      case 0x30: AX() = 0x0005; cpu.r[C::BX] = 0xFF00; cpu.r[C::CX] = 0; return true;   /* DOS 5.0 */
      case 0x31: { uint16_t keep; resizeBlock(curPSP, cpu.r[C::DX], keep); if(endProgram(AL(), true)) g_exitRequested = AL(); return true; }
      case 0x33:
         if(AL() == 0) cpu.setr8(2, breakFlag); else if(AL() == 1) breakFlag = cpu.r8(2); else if(AL() == 5) cpu.setr8(2, 3);
         else if(AL() == 6) { cpu.r[C::BX] = 0x0005; cpu.r[C::DX] = 0; }
         return true;
      case 0x34: cpu.s[C::ES] = STUBSEG; cpu.r[C::BX] = 0x500; return true;            /* InDOS flag: always 0 */
      case 0x35: { FarPtr v = mem.farPtr(uint32_t(AL()) * 4); cpu.s[C::ES] = v.seg; cpu.r[C::BX] = v.off; return true; }
      case 0x36: AX() = 64; cpu.r[C::BX] = 32000; cpu.r[C::CX] = 512; cpu.r[C::DX] = 65000; return true;
      case 0x37: if(AL() == 0) cpu.setr8(2, '/'); return true;
      case 0x38: for(int i = 0; i < 34; i++) cpu.wb(ds, uint16_t(dx + i), 0); cpu.r[C::BX] = 1; return true;
      case 0x39: { std::string h = hostPath(readStr(ds, dx));
                   if(exists(h)) { dosErr(5); return true; }   /* already there: DOS says "access denied" (BRE checks its folders this way) */
#ifdef _WIN32
                   if(_mkdir(h.c_str()) && !isDir(h)) dosErr(3);
#else
                   if(mkdir(h.c_str(), 0775) && !isDir(h)) dosErr(3);
#endif
                   return true; }
      case 0x3A: { std::string h = hostPath(readStr(ds, dx)); if(rmdir(h.c_str())) dosErr(3); return true; }
      case 0x3B:
      {
         std::string p = readStr(ds, dx);
         int drv; std::string h = hostPath(p, &drv);
         if(!isDir(h)) { dosErr(3); return true; }
         std::string rest = p.size() >= 2 && p[1] == ':' ? p.substr(2) : p;
         for(char& c : rest) if(c == '/') c = '\\';
         std::string full = (!rest.empty() && rest[0] == '\\') ? rest : (cwd[drv] == "\\" ? "\\" : cwd[drv] + "\\") + rest;
         /* normalise */
         std::vector<std::string> parts; std::string cur;
         for(size_t i = 0; i <= full.size(); i++)
            if(i == full.size() || full[i] == '\\') { if(cur == "..") { if(!parts.empty()) parts.pop_back(); } else if(!cur.empty() && cur != ".") parts.push_back(upper(cur)); cur.clear(); }
            else cur += full[i];
         std::string n = "\\"; for(size_t i = 0; i < parts.size(); i++) n += (i ? "\\" : "") + parts[i];
         cwd[drv] = n;
         return true;
      }
      case 0x3C: case 0x3D: case 0x5B: case 0x6C:
      {
         std::string name;
         int mode = AL() & 3;
         bool create = AH() == 0x3C || AH() == 0x5B;
         if(AH() == 0x6C)
         {
            name = readStr(ds, cpu.r[C::SI]);
            mode = cpu.r8(3) & 3;
            uint8_t act = cpu.r8(2);
            create = false;
            std::string h = hostPath(name);
            bool ex = exists(h);
            if(ex && (act & 0x0F) == 2) create = true;
            else if(!ex && (act & 0xF0)) create = true;
            else if(!ex) { dosErr(2); return true; }
            else if((act & 0x0F) == 0) { dosErr(80); return true; }
            cpu.r[C::CX] = ex ? (create ? 3 : 1) : 2;
         }
         else name = readStr(ds, dx);
         std::string un = upper(name);
         size_t sl = un.find_last_of("\\:");
         std::string base = sl == std::string::npos ? un : un.substr(sl + 1);
         if(base.find('.') != std::string::npos) base = base.substr(0, base.find('.'));
         int slot = -1;
         for(size_t i = 5; i < handles.size(); i++) if(!handles[i].f && !handles[i].dev) { slot = int(i); break; }
         if(slot < 0) { if(handles.size() < 255) { handles.push_back(Handle()); slot = int(handles.size() - 1); } else { dosErr(4); return true; } }
         if(base == "NUL") { handles[slot].dev = 2; AX() = uint16_t(slot); return true; }
         if(base == "CON") { handles[slot].dev = 1; AX() = uint16_t(slot); return true; }
         std::string h = hostPath(name);
         if(AH() == 0x5B && exists(h)) { dosErr(80); return true; }
         if(isDir(h)) { dosErr(5); return true; }
         FILE *f = fopen(h.c_str(), create ? "w+b" : (mode == 0 ? "rb" : "r+b"));
         if(!f && !create && mode != 0) f = fopen(h.c_str(), "rb");
         if(!f) { logf("open %s (%s) failed", name.c_str(), h.c_str()); dosErr(create ? 3 : 2); return true; }
         handles[slot].f = f; handles[slot].dev = 0;
         AX() = uint16_t(slot);
         logf("open %s -> %d", name.c_str(), slot);
         return true;
      }
      case 0x3E:
      {
         uint16_t h = cpu.r[C::BX];
         if(h < handles.size()) { if(handles[h].f && h >= 5) fclose(handles[h].f); if(h >= 5) handles[h] = Handle(); }
         return true;
      }
      case 0x3F:
      {
         uint16_t h = cpu.r[C::BX], n = cpu.r[C::CX];
         if(h == 0 || (h < handles.size() && handles[h].dev == 1))
         {
            /* stdin: a line from the caller */
            std::string line;
            for(;;)
            {
               int k = getKey(true);
               if(k < 0) break;
               if(k == 8) { if(!line.empty()) { line.pop_back(); stdoutWrite((const uint8_t *)"\b \b", 3); } continue; }
               if(k == 13) { line += "\r\n"; stdoutWrite((const uint8_t *)"\r\n", 2); break; }
               line += char(k); uint8_t c = uint8_t(k); stdoutWrite(&c, 1);
            }
            uint16_t m = uint16_t(line.size() < n ? line.size() : n);
            for(uint16_t i = 0; i < m; i++) cpu.wb(ds, uint16_t(dx + i), uint8_t(line[i]));
            AX() = m; return true;
         }
         if(h >= handles.size() || (!handles[h].f && !handles[h].dev)) { dosErr(6); return true; }
         if(handles[h].dev == 2) { AX() = 0; return true; }
         std::vector<uint8_t> b(n);
         fseek(handles[h].f, 0, SEEK_CUR);     /* C streams: a read right after a write needs a seek (Windows) */
         size_t got = fread(b.data(), 1, n, handles[h].f);
         for(size_t i = 0; i < got; i++) cpu.wb(ds, uint16_t(dx + i), b[i]);
         AX() = uint16_t(got);
         return true;
      }
      case 0x40:
      {
         uint16_t h = cpu.r[C::BX], n = cpu.r[C::CX];
         std::vector<uint8_t> b(n);
         for(uint16_t i = 0; i < n; i++) b[i] = cpu.rb(ds, uint16_t(dx + i));
         if(h == 1 || h == 2 || (h < handles.size() && handles[h].dev == 1)) { stdoutWrite(b.data(), n); AX() = n; return true; }
         if(h == 3 || h == 4) { AX() = n; return true; }
         if(h >= handles.size() || (!handles[h].f && !handles[h].dev)) { dosErr(6); return true; }
         if(handles[h].dev == 2) { AX() = n; return true; }
         fseek(handles[h].f, 0, SEEK_CUR);       /* C streams: a write right after a read needs a seek - the
                                                    Windows C library fails the write without it (DrugLord's
                                                    Turbo Pascal Append: read, truncate, write -> runtime error 101) */
         if(n == 0)                                                /* truncate here */
         {
            long pos = ftell(handles[h].f);
            fflush(handles[h].f);
#ifdef _WIN32
            _chsize(_fileno(handles[h].f), pos);
#else
            if(ftruncate(fileno(handles[h].f), pos)) {}
#endif
            AX() = 0; return true;
         }
         AX() = uint16_t(fwrite(b.data(), 1, n, handles[h].f));
         fflush(handles[h].f);
         return true;
      }
      case 0x41: { std::string h = hostPath(readStr(ds, dx)); if(remove(h.c_str())) dosErr(2); return true; }
      case 0x42:
      {
         uint16_t h = cpu.r[C::BX];
         if(h >= handles.size() || !handles[h].f) { if(h < 5 || (h < handles.size() && handles[h].dev)) { AX() = 0; cpu.r[C::DX] = 0; return true; } dosErr(6); return true; }
         long off = long(int32_t((uint32_t(cpu.r[C::CX]) << 16) | cpu.r[C::DX]));
         int wh = AL() == 0 ? SEEK_SET : AL() == 1 ? SEEK_CUR : SEEK_END;
         if(fseek(handles[h].f, off, wh)) { dosErr(25); return true; }
         long p = ftell(handles[h].f);
         AX() = uint16_t(p); cpu.r[C::DX] = uint16_t(uint32_t(p) >> 16);
         return true;
      }
      case 0x43:
      {
         std::string dp = readStr(ds, dx), h = hostPath(dp);
         if(!exists(h)) { logf("attributes %s (%s): not found", dp.c_str(), h.c_str()); dosErr(2); return true; }
         if(AL() == 0) cpu.r[C::CX] = isDir(h) ? 0x10 : 0x20;
         return true;
      }
      case 0x44:
      {
         uint16_t h = cpu.r[C::BX];
         switch(AL())
         {
            case 0x00:
               if(h < 3 || (h < handles.size() && handles[h].dev == 1)) cpu.r[C::DX] = 0x80D3;
               else if(h < handles.size() && handles[h].dev == 2) cpu.r[C::DX] = 0x8084;
               else if(h == 3 || h == 4) cpu.r[C::DX] = 0x80C0;
               else if(h < handles.size() && handles[h].f) cpu.r[C::DX] = uint16_t(curDrive);
               else { dosErr(6); }
               return true;
            case 0x01: return true;
            case 0x06: setAL(0xFF); return true;
            case 0x07: setAL(0xFF); return true;
            case 0x08: AX() = 1; return true;
            case 0x09: cpu.r[C::DX] = 0; return true;
            case 0x0E: setAL(0); return true;
         }
         dosErr(1); return true;
      }
      case 0x45: case 0x46:
      {
         uint16_t h = cpu.r[C::BX];
         if(h >= handles.size()) { dosErr(6); return true; }
         Handle src = handles[h];
         FILE *f = nullptr;
         if(src.f)
         {
#ifdef _WIN32
            f = _fdopen(_dup(_fileno(src.f)), "r+b");
#else
            f = fdopen(dup(fileno(src.f)), "r+b");
#endif
            if(f) fseek(f, ftell(src.f), SEEK_SET);
         }
         if(AH() == 0x45)
         {
            int slot = -1;
            for(size_t i = 5; i < handles.size(); i++) if(!handles[i].f && !handles[i].dev) { slot = int(i); break; }
            if(slot < 0) { handles.push_back(Handle()); slot = int(handles.size() - 1); }
            handles[slot].f = f; handles[slot].dev = src.dev ? src.dev : (h < 5 ? 1 : 0);
            AX() = uint16_t(slot);
         }
         else
         {
            uint16_t t = cpu.r[C::CX];
            if(t >= handles.size()) handles.resize(t + 1);
            if(handles[t].f && t >= 5) fclose(handles[t].f);
            handles[t].f = f; handles[t].dev = src.dev ? src.dev : (h < 5 ? 1 : 0);
         }
         return true;
      }
      case 0x47:
      {
         int drv = cpu.r8(2) ? cpu.r8(2) - 1 : curDrive;
         std::string c = cwd[drv].size() > 1 ? cwd[drv].substr(1) : "";
         writeStr(ds, cpu.r[C::SI], c);
         AX() = 0x0100;
         return true;
      }
      case 0x48:
      {
         uint16_t seg, largest;
         uint16_t want = cpu.r[C::BX];
         if(allocBlock(want, curPSP, seg, largest, (allocStrategy & 0x3F) > 2 ? 0 : allocStrategy & 0x3F)) { logf("alloc %04X paras failed, largest %04X", want, largest); cpu.r[C::BX] = largest; dosErr(8); return true; }
         logf("alloc %04X paras -> %04X", want, seg);
         AX() = seg; return true;
      }
      case 0x49:
      {
         uint16_t seg = cpu.s[C::ES];
         for(size_t i = 0; i < blocks.size(); i++) if(blocks[i].seg == seg) { blocks.erase(blocks.begin() + long(i)); return true; }
         dosErr(9); return true;
      }
      case 0x4A:
      {
         uint16_t maxp = 0;
         int e = resizeBlock(cpu.s[C::ES], cpu.r[C::BX], maxp);
         logf("resize %04X to %04X paras -> %s (max %04X)", cpu.s[C::ES], cpu.r[C::BX], e ? "error" : "ok", maxp);
         if(e) { cpu.r[C::BX] = maxp; dosErr(uint16_t(e)); }
         else if(cpu.s[C::ES] == curPSP) ww(linear(curPSP, 2), uint16_t(curPSP + cpu.r[C::BX]));
         return true;
      }
      case 0x4B:                                                  /* EXEC */
      {
         if(AL() != 0) { dosErr(1); return true; }
         std::string prog = readStr(ds, dx);
         uint16_t es = cpu.s[C::ES], bx = cpu.r[C::BX];
         FarPtr tailp; tailp.off = cpu.rw(es, uint16_t(bx + 2)); tailp.seg = cpu.rw(es, uint16_t(bx + 4));
         uint8_t tl = mem.b(tailp.linear());
         std::string tail;
         for(int i = 0; i < tl; i++) tail += (char)mem.b(tailp.linear() + 1 + uint32_t(i));
         Proc pr;
         memcpy(pr.r, cpu.r, sizeof pr.r); memcpy(pr.s, cpu.s, sizeof pr.s);
         pr.ip = cpu.ip; pr.flags = cpu.flags;
         if(flagsOnStack) pr.flags = cpu.rw(cpu.s[C::SS], uint16_t(cpu.r[C::SP] + 4));
         pr.psp = curPSP; pr.parentPSP = curPSP; pr.parentDTA = dta;
         pr.parentHandles = handles;
         pr.viaStub = flagsOnStack;
         std::string up = upper(prog);
         /* COMMAND.COM /C <program> [args] (doors that shell out through
            COMSPEC): run the program itself.  Batch files and DOS's own
            commands aren't run this way. */
         {
            std::string base = up.substr(up.find_last_of("\\:") == std::string::npos ? 0 : up.find_last_of("\\:") + 1);
            if(base == "COMMAND.COM" || base == "COMMAND")
            {
               std::string t = tail; while(!t.empty() && (t[0] == ' ' || t[0] == '\t')) t.erase(0, 1);
               if(upper(t.substr(0, 2)) == "/C")
               {
                  t.erase(0, 2); while(!t.empty() && (t[0] == ' ' || t[0] == '\t')) t.erase(0, 1);
                  std::string cmd = t.substr(0, t.find_first_of(" \t")), rest = t.substr(cmd.size());
                  /* DOS's own commands (TYPE, ECHO, CLS, COPY, DEL ...) run here at
                     once, as COMMAND.COM would (Mission #2: COMMAND.COM /C TYPE M2LOGO.ANS) */
                  {
                     static const char *internal[] = { "TYPE", "ECHO", "CLS", "COPY", "DEL", "ERASE", "MD", "MKDIR",
                                                       "CD", "CHDIR", "SET", "REM", "PATH", NULL };
                     std::string uc = upper(cmd);
                     for(int k = 0; internal[k]; k++)
                        if(uc == internal[k])
                        {
                           std::vector<std::string> noArgs(1, "COMMAND.COM"), noLines;
                           bool echo = false, stop = false;
                           size_t pc = 0;
                           logf("COMMAND.COM /C %s (DOS command)", t.c_str());
                           runCommand(t, noArgs, 1, echo, pc, noLines, stop);
                           errorLevel = 0;
                           AX() = 0;
                           return true;
                        }
                  }
                  std::string f = findProgram(cmd);
                  std::string uf = upper(f);
                  logf("COMMAND.COM /C %s -> %s", t.c_str(), f.empty() ? "not found" : f.c_str());
                  if(f.empty() || (uf.size() > 4 && uf.substr(uf.size() - 4) == ".BAT")) { dosErr(2); return true; }
                  prog = f; tail = rest; up = uf;
                  pr.viaCommandCom = true;
               }
               else { logf("COMMAND.COM %s: no /C (a DOS shell) - not available", tail.c_str()); dosErr(2); return true; }
            }
         }
         if(up.size() > 4 && up.substr(up.size() - 4) == ".BAT") { dosErr(2); return true; }
         procs.push_back(pr);
         std::string err;
         if(!loadProgram(prog, tail, err))
         {
            procs.pop_back();
            memcpy(cpu.r, pr.r, sizeof cpu.r); memcpy(cpu.s, pr.s, sizeof cpu.s); cpu.ip = pr.ip;
            logf("EXEC %s failed: %s", prog.c_str(), err.c_str());
            dosErr(2); return true;
         }
         logf("EXEC %s %s", prog.c_str(), tail.c_str());
         /* the parent continues after its INT 21h when the child ends:
            when called through a stub, pr.ip/cs point into the stub and
            its IRET returns to the parent - right either way */
         return true;
      }
      case 0x4C: { int code = AL(); logf("exit %d", code); if(endProgram(code)) g_exitRequested = code; else { AX() = 0; } return true; }
      case 0x4D: AX() = uint16_t(errorLevel); return true;
      case 0x4E:
      {
         { std::string spec = readStr(ds, dx);
           bool ok = findFirst(spec, cpu.r[C::CX]);
           logf("find %s -> %s", spec.c_str(), ok ? g_find.hits[0].first.c_str() : "nothing");
           if(!ok) { dosErr(18); return true; } }
         fillDTA(g_find.hits[0].first, g_find.hits[0].second); g_find.pos = 1; AX() = 0;
         return true;
      }
      case 0x4F:
         if(g_find.pos >= g_find.hits.size()) { dosErr(18); return true; }
         fillDTA(g_find.hits[g_find.pos].first, g_find.hits[g_find.pos].second); g_find.pos++; AX() = 0;
         return true;
      case 0x50: curPSP = cpu.r[C::BX]; return true;
      case 0x51: case 0x62: cpu.r[C::BX] = curPSP; return true;
      case 0x52: cpu.s[C::ES] = STUBSEG; cpu.r[C::BX] = 0x600; return true;
      case 0x54: setAL(0); return true;
      case 0x56:
      {
         std::string a = hostPath(readStr(ds, dx)), b = hostPath(readStr(cpu.s[C::ES], cpu.r[C::DI]));
         if(rename(a.c_str(), b.c_str())) dosErr(5);
         return true;
      }
      case 0x57:
      {
         uint16_t h = cpu.r[C::BX];
         if(AL() == 0)
         {
            time_t now = time(nullptr);
            if(h < handles.size() && handles[h].f) { struct stat st; if(!fstat(fileno(handles[h].f), &st)) now = st.st_mtime; }
            struct tm *t = localtime(&now);
            cpu.r[C::CX] = uint16_t((t->tm_hour << 11) | (t->tm_min << 5) | (t->tm_sec / 2));
            cpu.r[C::DX] = uint16_t(((t->tm_year - 80) << 9) | ((t->tm_mon + 1) << 5) | t->tm_mday);
         }
         return true;
      }
      case 0x58:
         if(AL() == 1) allocStrategy = cpu.r[C::BX];
         AX() = AL() == 0 ? allocStrategy : 0;               /* no upper memory: 02h/03h say "not linked" */
         return true;
      case 0x59: AX() = 0; cpu.r[C::BX] = 0; return true;
      case 0x5A:
      {
         std::string dir = readStr(ds, dx);
         for(int i = 0; i < 100; i++)
         {
            char nm[16]; snprintf(nm, sizeof nm, "PBX%05d.TMP", (int)(time(nullptr) % 100000) + i);
            std::string full = dir + (dir.empty() || dir.back() == '\\' ? "" : "\\") + nm;
            std::string h = hostPath(full);
            if(exists(h)) continue;
            FILE *f = fopen(h.c_str(), "w+b");
            if(!f) { dosErr(3); return true; }
            int slot = -1;
            for(size_t j = 5; j < handles.size(); j++) if(!handles[j].f && !handles[j].dev) { slot = int(j); break; }
            if(slot < 0) { handles.push_back(Handle()); slot = int(handles.size() - 1); }
            handles[slot].f = f;
            writeStr(ds, dx, full);
            AX() = uint16_t(slot);
            return true;
         }
         dosErr(5); return true;
      }
      case 0x5C: return true;                                       /* lock/unlock: fine */
      case 0x5D: case 0x5E: case 0x5F: dosErr(1); return true;
      case 0x63: dosErr(1); return true;
      case 0x65: case 0x66: AX() = 437; cpu.r[C::BX] = 437; cpu.r[C::DX] = 437; return true;
      case 0x67: return true;
      case 0x68: case 0x6A: if(cpu.r[C::BX] < handles.size() && handles[cpu.r[C::BX]].f) fflush(handles[cpu.r[C::BX]].f); return true;
      case 0x71: AX() = 0x7100; setCF(true); return true;          /* no long file names */
      case 0x00: if(endProgram(0)) g_exitRequested = 0; return true;
   }
   logf("unhandled DOS function %02Xh", AH());
   dosErr(1);
   return true;
}

/* port I/O --------------------------------------------------------- */
/* ------------------------------------------------------------------ */
/* serial ports: a 16550 UART on COM1 (3F8h, IRQ 4) and COM2 (2F8h,    */
/* IRQ 3), both wired to the caller, for doors that drive the serial   */
/* port themselves instead of using a FOSSIL.  Baud rate, parity and   */
/* the like are kept but mean nothing.  Carrier (DCD) is on while the  */
/* caller is connected.  Dropping DTR doesn't hang up: doors do that   */
/* on the way out, and the BBS decides when the call ends.             */
/* ------------------------------------------------------------------ */
struct Uart
{
   uint16_t base; int irq;
   uint8_t ier = 0, lcr = 0x03, mcr = 0, scr = 0, dll = 0x0C, dlm = 0;
   bool fifo = false, threPend = false, used = false;
   bool dlab() const { return (lcr & 0x80) != 0; }
};
static Uart g_com[2] = { { 0x3F8, 4 }, { 0x2F8, 3 } };
static uint8_t picImr = 0xB8;          /* IRQ 3, 4, 5, 7 masked, as the BIOS leaves it */
static int g_lsrEmpty = 0;

static uint8_t uartIIR(Uart& u, bool consume)
{
   uint8_t f = u.fifo ? 0xC0 : 0x00;
   if((u.ier & 1) && !g_keys.empty()) return f | 0x04;
   if((u.ier & 2) && u.threPend) { if(consume) u.threPend = false; return f | 0x02; }
   return f | 0x01;
}

static Uart *uartAt(uint16_t port, int& reg)
{
   for(auto& u : g_com) if(port >= u.base && port < u.base + 8) { reg = port - u.base; return &u; }
   return nullptr;
}

/* an IRQ from a UART that wants one, if the door has a handler for it */
static void uartIrq()
{
   if(!cpu.flag(C::IF)) return;
   for(auto& u : g_com)
   {
      if(!u.used || !(u.mcr & 0x08) || !u.ier) continue;          /* OUT2 gates the IRQ line */
      int bit = 1 << u.irq;
      if((picImr & bit) || (picIsr & ((bit << 1) - 1))) continue; /* masked, or it (or higher) in service */
      if(!(u.ier & 1) || g_keys.empty()) caller_poll(0);
      if(uartIIR(u, false) & 1) continue;
      if(isStub(8 + u.irq)) continue;
      picIsr |= bit;
      guestInt(8 + u.irq);
      return;
   }
}

static uint8_t portIn(uint16_t port)
{
   static uint16_t pit = 0;
   int reg;
   if(Uart *u = uartAt(port, reg))
   {
      u->used = true;
      switch(reg)
      {
         case 0:
            if(u->dlab()) return u->dll;
            caller_poll(0);
            if(g_keys.empty()) return 0;
            { int k = g_keys.front(); g_keys.pop_front(); g_lastKey = time(nullptr); return uint8_t(k); }
         case 1: return u->dlab() ? u->dlm : u->ier;
         case 2: return uartIIR(*u, true);
         case 3: return u->lcr;
         case 4: return u->mcr;
         case 5:
         {
            caller_poll(0);
            if(g_keys.empty())
            {
               /* a door waiting for a key: let the PC rest now and then */
               if(++g_lsrEmpty >= 200) { g_lsrEmpty = 0; caller_poll(2); }
               return 0x60;
            }
            g_lsrEmpty = 0;
            return 0x61;
         }
         case 6: return uint8_t(0x30 | (g_gone ? 0 : 0x80));   /* CTS, DSR, carrier */
         case 7: return u->scr;
      }
   }
   switch(port)
   {
      case 0x40: pit = uint16_t(pit - 97); return uint8_t(pit);   /* a counting PIT */
      case 0x60: return 0;
      case 0x61: return 0x20;
      case 0x3DA: { static uint8_t t = 0; t ^= 0x09; return t; }
      case 0x21: return picImr;
      case 0x20: case 0xA1: return 0;
   }
   return 0xFF;
}

static void portOut(uint16_t port, uint8_t v)
{
   int reg;
   if(Uart *u = uartAt(port, reg))
   {
      u->used = true;
      switch(reg)
      {
         case 0:
            if(u->dlab()) { u->dll = v; return; }
            { char c = char(v); caller_out(&c, 1); }
            u->threPend = true;                           /* sent at once */
            return;
         case 1:
            if(u->dlab()) { u->dlm = v; return; }
            if(!(u->ier & 2) && (v & 2)) u->threPend = true;
            u->ier = v & 0x0F;
            return;
         case 2: u->fifo = (v & 1) != 0; return;
         case 3: u->lcr = v; return;
         case 4: u->mcr = v; return;
         case 7: u->scr = v; return;
      }
      return;
   }
   if(port == 0x21) { picImr = v; return; }
   if(port == 0x20)
   {
      if(v == 0x20) { for(int i = 0; i < 8; i++) if(picIsr & (1 << i)) { picIsr &= ~(1 << i); break; } }  /* EOI */
      else if((v & 0xF8) == 0x60) picIsr &= ~(1 << (v & 7));                                            /* specific EOI */
   }
}

/* ------------------------------------------------------------------ */
/* batch files                                                         */
/* ------------------------------------------------------------------ */

static int runProgram(const std::string& dos, const std::string& tail);
static int runBatch(const std::string& dosPath, std::vector<std::string> args, int depth);

static std::string findProgram(const std::string& name)
{
   std::string up = upper(name);
   bool hasExt = up.find('.', up.find_last_of("\\:") == std::string::npos ? 0 : up.find_last_of("\\:")) != std::string::npos;
   std::vector<std::string> exts = hasExt ? std::vector<std::string>{ "" } : std::vector<std::string>{ ".COM", ".EXE", ".BAT" };
   std::vector<std::string> dirs = { "" };
   if(name.find_first_of("\\:") == std::string::npos)
   {
      size_t p = g_env.find("PATH=");
      if(p != std::string::npos)
      {
         std::string path = g_env.substr(p + 5, g_env.find('\0', p) - p - 5);
         size_t a = 0;
         while(a <= path.size())
         {
            size_t b = path.find(';', a); if(b == std::string::npos) b = path.size();
            std::string d = path.substr(a, b - a);
            if(!d.empty()) dirs.push_back(d.back() == '\\' ? d : d + "\\");
            a = b + 1;
         }
      }
   }
   for(auto& d : dirs)
      for(auto& e : exts)
      {
         std::string cand = d + name + e;
         std::string h = hostPath(cand);
         if(exists(h) && !isDir(h)) return cand;
      }
   return "";
}

static std::string envGet(const std::string& key)
{
   std::string k = upper(key) + "=";
   size_t p = 0;
   while(p < g_env.size())
   {
      size_t e = g_env.find('\0', p); if(e == std::string::npos) e = g_env.size();
      if(g_env.compare(p, k.size(), k) == 0) return g_env.substr(p + k.size(), e - p - k.size());
      p = e + 1;
   }
   /* as CMD/4DOS: %DATE% and %TIME% when not set */
   if(k == "DATE=" || k == "TIME=")
   {
      time_t t = time(nullptr); struct tm *tm = localtime(&t); char b[40];
      if(k == "DATE=") strftime(b, sizeof b, "%a %m/%d/%Y", tm);
      else snprintf(b, sizeof b, "%2d:%02d:%02d.00", tm->tm_hour, tm->tm_min, tm->tm_sec);
      return b;
   }
   return "";
}

static void envSet(const std::string& key, const std::string& val)
{
   std::string k = upper(key) + "=", out;
   size_t p = 0;
   while(p < g_env.size())
   {
      size_t e = g_env.find('\0', p); if(e == std::string::npos) e = g_env.size();
      std::string ent = g_env.substr(p, e - p);
      if(!ent.empty() && ent.compare(0, k.size(), k) != 0) { out += ent; out += '\0'; }
      p = e + 1;
   }
   if(!val.empty()) { out += k + val; out += '\0'; }
   g_env = out;
}

static std::string expandVars(const std::string& s, const std::vector<std::string>& args)
{
   std::string o;
   for(size_t i = 0; i < s.size(); i++)
   {
      if(s[i] == '%' && i + 1 < s.size())
      {
         if(isdigit((unsigned char)s[i + 1])) { size_t n = size_t(s[i + 1] - '0'); if(n < args.size()) o += args[n]; i++; continue; }
         if(s[i + 1] == '%') { o += '%'; i++; continue; }
         size_t e = s.find('%', i + 1);
         if(e != std::string::npos && e > i + 1) { o += envGet(s.substr(i + 1, e - i - 1)); i = e; continue; }
      }
      o += s[i];
   }
   return o;
}

static void say(const std::string& s) { stdoutWrite((const uint8_t *)s.data(), s.size()); }

static int runCommand(std::string line, std::vector<std::string>& args, int depth, bool& echo, size_t& pc,
                      const std::vector<std::string>& lines, bool& stop)
{
   /* strip redirection to NUL and leading @ */
   while(!line.empty() && (line[0] == ' ' || line[0] == '\t' || line[0] == '@')) line.erase(0, 1);
   if(line.empty() || line[0] == ':') return 0;
   /* cmd.exe's own syntax ("(for /f ...) > file", "for /f"): not DOS.  The line is left out, and the file after
      its > isn't touched - an empty one was copied over DOOR.SYS (Worldwide Programming doors) */
   if(line[0] == '(' || upper(line.substr(0, 6)) == "FOR /F") { logf("batch line for cmd.exe skipped: %.60s", line.c_str()); return 0; }
   for(const char *r : { ">nul", ">NUL", "> nul", "> NUL", ">>nul", ">>NUL" })
   {
      size_t p = line.find(r);
      if(p != std::string::npos) line = line.substr(0, p);
   }
   while(!line.empty() && isspace((unsigned char)line.back())) line.pop_back();
   /* >file / >>file: this line's output goes to the file */
   if(!g_redir)
   {
      size_t gt = line.find('>');
      if(gt != std::string::npos && upper(line.substr(0, 3)) != "IF ")
      {
         bool app = gt + 1 < line.size() && line[gt + 1] == '>';
         std::string fn = line.substr(gt + (app ? 2 : 1));
         while(!fn.empty() && fn[0] == ' ') fn.erase(0, 1);
         fn = fn.substr(0, fn.find_first_of(" \t"));
         std::string before = line.substr(0, gt);
         while(!before.empty() && isspace((unsigned char)before.back())) before.pop_back();
         if(!fn.empty())
         {
            g_redir = fopen(hostPath(fn).c_str(), app ? "ab" : "wb");
            if(!g_redir) logf("cannot open %s for output", fn.c_str());
            int rc = runCommand(before, args, depth, echo, pc, lines, stop);
            if(g_redir) { fclose(g_redir); g_redir = nullptr; }
            return rc;
         }
      }
   }
   std::string cmd = line.substr(0, line.find_first_of(" \t")), rest;
   if(cmd.size() < line.size()) rest = line.substr(cmd.size() + 1);
   while(!rest.empty() && (rest[0] == ' ' || rest[0] == '\t')) rest.erase(0, 1);
   std::string uc = upper(cmd);

   if(uc == "REM" || uc == "::" || uc == "CTTY" || uc == "BREAK" || uc == "VERIFY" || uc == "PROMPT" || uc == "TITLE"
      || uc == "MODE" || uc == "SHARE" || uc == "SMARTDRV" || uc == "LOADHIGH" || uc == "LH") return 0;
   if(uc.size() == 2 && uc[1] == ':' && isalpha((unsigned char)uc[0])) { curDrive = uc[0] - 'A'; return 0; }
   if(uc.size() == 3 && uc[1] == ':' && uc[2] == '\\' && isalpha((unsigned char)uc[0]))   /* "C:\" alone: not a command - */
   { logf("batch line \"%s\" skipped", cmd.c_str()); return 0; }                          /* skip it (BIGSTATE.BAT) */
   if(uc == "ECHO" || uc == "ECHO." )
   {
      std::string u = upper(rest);
      if(uc == "ECHO." ) { say("\r\n"); return 0; }
      if(u == "OFF") { echo = false; return 0; }
      if(u == "ON") { echo = true; return 0; }
      say((line.size() > 5 ? line.substr(5) : rest) + "\r\n"); return 0;
   }
   if(uc == "CLS") { say("\x1b[2J\x1b[H"); return 0; }
   if(uc == "TYPE")                                       /* the file to the screen, up to ^Z */
   {
      std::string fn = rest.substr(0, rest.find_first_of(" \t"));
      FILE *tf = fopen(hostPath(fn).c_str(), "rb");
      if(!tf) { say("File not found - " + fn + "\r\n"); return 1; }
      std::string d;
      char tb[4096];
      size_t tn;
      while((tn = fread(tb, 1, sizeof tb, tf)) > 0) d.append(tb, tn);
      fclose(tf);
      size_t z = d.find('\x1a');
      if(z != std::string::npos) d.resize(z);
      say(d);
      return 0;
   }
   if(uc == "PAUSE") return 0;
   if(uc == "EXIT") { stop = true; return 0; }
   if(uc == "SET")
   {
      size_t eq = rest.find('=');
      if(eq != std::string::npos) envSet(rest.substr(0, eq), rest.substr(eq + 1));
      return 0;
   }
   if(uc == "PATH") { if(!rest.empty()) envSet("PATH", rest[0] == '=' ? rest.substr(1) : rest); return 0; }
   if(uc == "CD" || uc == "CHDIR" || (uc.size() > 2 && (uc.compare(0, 3, "CD\\") == 0 || uc.compare(0, 3, "CD.") == 0)))
   {
      std::string p = uc.size() > 2 && uc != "CHDIR" ? line.substr(2) + (rest.empty() ? "" : " " + rest) : rest;
      while(!p.empty() && p[0] == ' ') p.erase(0, 1);
      if(p.empty()) return 0;
      int drv; std::string h = hostPath(p, &drv);
      if(!isDir(h)) { say("Invalid directory\r\n"); return 0; }
      cpu.setr8(4, 0x3B);
      /* reuse the DOS code: put the path in memory */
      writeStr(STUBSEG, 0x700, p);
      cpu.s[C::DS] = STUBSEG; cpu.r[C::DX] = 0x700;
      flagsOnStack = false;
      int21();
      return 0;
   }
   if(uc == "MD" || uc == "MKDIR") { std::string h = hostPath(rest);
#ifdef _WIN32
      _mkdir(h.c_str());
#else
      mkdir(h.c_str(), 0775);
#endif
      return 0; }
   if(uc == "DEL" || uc == "ERASE")
   {
      /* every word that isn't a switch (/Q /P /F ...) is a file name or pattern */
      std::string t;
      std::vector<std::string> specs;
      for(size_t i = 0; i <= rest.size(); i++)
      {
         char ch = i < rest.size() ? rest[i] : ' ';
         if(ch == ' ' || ch == '\t' || ch == '/')
         {
            if(!t.empty()) { specs.push_back(t); t.clear(); }
            if(ch == '/') { while(i + 1 < rest.size() && rest[i + 1] != ' ' && rest[i + 1] != '\t' && rest[i + 1] != '/') i++; }
            continue;
         }
         t += ch;
      }
      for(const std::string& spec : specs)
      {
         if(spec.find_first_of("*?") == std::string::npos) { remove(hostPath(spec).c_str()); continue; }
         if(findFirst(spec, 0)) for(auto& h : g_find.hits) remove(h.second.c_str());
      }
      return 0;
   }
   if(uc == "COPY")
   {
      /* the words that aren't switches: source, then target (switches such as /Y can
         come first: "copy /y c:\mystic\temp1\door.sys door.sys") */
      std::vector<std::string> w;
      {
         std::string t;
         for(size_t i = 0; i <= rest.size(); i++)
         {
            char ch = i < rest.size() ? rest[i] : ' ';
            if(ch == ' ' || ch == '\t' || ch == '/')
            {
               if(!t.empty()) { w.push_back(t); t.clear(); }
               if(ch == '/') { while(i + 1 < rest.size() && rest[i + 1] != ' ' && rest[i + 1] != '\t' && rest[i + 1] != '/') i++; }   /* a switch */
               continue;
            }
            t += ch;
         }
      }
      if(w.empty()) return 1;
      std::string a = w[0], b = w.size() > 1 ? w[1] : ".";
      std::vector<std::pair<std::string, std::string>> src;
      if(a.find_first_of("*?") != std::string::npos) { if(findFirst(a, 0)) src = g_find.hits; }
      else { std::string h = hostPath(a); size_t sl = a.find_last_of("\\:"); src.push_back({ upper(sl == std::string::npos ? a : a.substr(sl + 1)), h }); }
      std::string hb = hostPath(b);
      for(auto& s : src)
      {
         std::string to = isDir(hb) ? hb +
#ifdef _WIN32
            "\\"
#else
            "/"
#endif
            + s.first : hb;
         FILE *in = fopen(s.second.c_str(), "rb"); if(!in) continue;
         FILE *out = fopen(to.c_str(), "wb"); if(!out) { fclose(in); continue; }
         char buf[8192]; size_t n;
         while((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
         fclose(in); fclose(out);
      }
      return 0;
   }
   if(uc == "SHIFT") { if(args.size() > 1) args.erase(args.begin() + 1); return 0; }
   if(uc == "GOTO")
   {
      std::string lab = upper(rest); if(!lab.empty() && lab[0] == ':') lab.erase(0, 1);
      for(size_t i = 0; i < lines.size(); i++)
      {
         std::string l = lines[i]; while(!l.empty() && (l[0] == ' ' || l[0] == '\t')) l.erase(0, 1);
         if(!l.empty() && l[0] == ':' && upper(l.substr(1, l.find_first_of(" \t") - 1)) == lab) { pc = i + 1; return 0; }
      }
      stop = true; return 0;
   }
   if(uc == "IF")
   {
      bool neg = false;
      std::string r = rest;
      if(upper(r.substr(0, 4)) == "NOT ") { neg = true; r = r.substr(4); while(!r.empty() && r[0] == ' ') r.erase(0, 1); }
      bool cond = false; std::string then;
      std::string ur = upper(r);
      if(ur.compare(0, 6, "EXIST ") == 0)
      {
         std::string x = r.substr(6); while(!x.empty() && x[0] == ' ') x.erase(0, 1);
         std::string f = x.substr(0, x.find(' ')); then = x.find(' ') == std::string::npos ? "" : x.substr(x.find(' ') + 1);
         cond = f.find_first_of("*?") != std::string::npos ? findFirst(f, 0x10) : exists(hostPath(f));
      }
      else if(ur.compare(0, 11, "ERRORLEVEL ") == 0)
      {
         std::string x = r.substr(11); while(!x.empty() && x[0] == ' ') x.erase(0, 1);
         cond = errorLevel >= atoi(x.c_str());
         then = x.find(' ') == std::string::npos ? "" : x.substr(x.find(' ') + 1);
      }
      else
      {
         size_t eq = r.find("==");
         if(eq == std::string::npos) return 0;
         std::string a = r.substr(0, eq); while(!a.empty() && a.back() == ' ') a.pop_back();
         std::string x = r.substr(eq + 2); while(!x.empty() && x[0] == ' ') x.erase(0, 1);
         std::string b = x.substr(0, x.find(' '));
         then = x.find(' ') == std::string::npos ? "" : x.substr(x.find(' ') + 1);
         cond = upper(a) == upper(b);
      }
      if(cond != neg) return runCommand(then, args, depth, echo, pc, lines, stop);
      return 0;
   }
   if(uc == "CALL")
   {
      std::string p = rest.substr(0, rest.find(' '));
      std::vector<std::string> a2 = { p };
      std::string r2 = rest.find(' ') == std::string::npos ? "" : rest.substr(rest.find(' ') + 1);
      size_t q = 0; while(q < r2.size()) { while(q < r2.size() && r2[q] == ' ') q++; size_t e = r2.find(' ', q); if(e == std::string::npos) e = r2.size(); if(e > q) a2.push_back(r2.substr(q, e - q)); q = e; }
      std::string f = findProgram(p);
      if(f.empty()) { say("Bad command or file name\r\n"); return 0; }
      if(upper(f).size() > 4 && upper(f).substr(upper(f).size() - 4) == ".BAT") return runBatch(f, a2, depth + 1);
      return runProgram(f, r2.empty() ? "" : " " + r2);
   }
   /* a program (or batch file: replaces this one, as in DOS) */
   std::string f = findProgram(cmd);
   if(f.empty()) { logf("not found: %s", cmd.c_str()); say("Bad command or file name\r\n"); return 0; }
   if(upper(f).size() > 4 && upper(f).substr(upper(f).size() - 4) == ".BAT")
   {
      std::vector<std::string> a2 = { cmd };
      size_t q = 0; while(q < rest.size()) { while(q < rest.size() && rest[q] == ' ') q++; size_t e = rest.find(' ', q); if(e == std::string::npos) e = rest.size(); if(e > q) a2.push_back(rest.substr(q, e - q)); q = e; }
      runBatch(f, a2, depth + 1);
      stop = true;
      return 0;
   }
   return runProgram(f, rest.empty() ? "" : " " + rest);
}

static int runBatch(const std::string& dosPath, std::vector<std::string> args, int depth)
{
   if(depth > 8) return 0;
   FILE *f = fopen(hostPath(dosPath).c_str(), "rb");
   if(!f) return 1;
   std::vector<std::string> lines; std::string cur; int c;
   while((c = fgetc(f)) != EOF) { if(c == '\n') { if(!cur.empty() && cur.back() == '\r') cur.pop_back(); lines.push_back(cur); cur.clear(); } else if(c != 0x1A) cur += char(c); }
   if(!cur.empty()) lines.push_back(cur);
   fclose(f);
   logf("batch %s", dosPath.c_str());
   bool echo = false, stop = false;
   size_t pc = 0;
   while(pc < lines.size() && !stop && !g_cpuFailed)
   {
      if(goneExpired(2)) { logf("caller gone - rest of %s not run (time limit)", dosPath.c_str()); break; }
      std::string l = expandVars(lines[pc++], args);
      runCommand(l, args, depth, echo, pc, lines, stop);
   }
   return errorLevel;
}

/* ------------------------------------------------------------------ */
/* 386 instructions: libx86emu (src/ext/libx86emu)                     */
/*                                                                      */
/* The 8086/286 core (cpu86) runs a program until it meets an          */
/* instruction it doesn't have (a 386 one: 66h/67h prefixes, FS/GS,    */
/* 0Fh opcodes ...).  Then the program goes on in libx86emu from that  */
/* very instruction, with the same memory, and every program after it  */
/* in this run uses libx86emu too.  The DOS/BIOS side is unchanged:    */
/* interrupts are handed to the same code through `cpu` (its           */
/* registers are copied over and back).                                */
/* ------------------------------------------------------------------ */
static x86emu_t *g_emu = nullptr;
static bool g_use386 = false;
static std::string g_emuError;
static x86emu_memio_handler_t g_vmMemio = nullptr;

static void toEmu()
{
   auto& x = g_emu->x86;
   x.R_EAX = (x.R_EAX & 0xFFFF0000u) | cpu.r[C::AX];
   x.R_ECX = (x.R_ECX & 0xFFFF0000u) | cpu.r[C::CX];
   x.R_EDX = (x.R_EDX & 0xFFFF0000u) | cpu.r[C::DX];
   x.R_EBX = (x.R_EBX & 0xFFFF0000u) | cpu.r[C::BX];
   x.R_ESP = cpu.r[C::SP];                 /* real mode: 16-bit stack */
   x.R_EBP = (x.R_EBP & 0xFFFF0000u) | cpu.r[C::BP];
   x.R_ESI = (x.R_ESI & 0xFFFF0000u) | cpu.r[C::SI];
   x.R_EDI = (x.R_EDI & 0xFFFF0000u) | cpu.r[C::DI];
   x86emu_set_seg_register(g_emu, x.R_ES_SEL, cpu.s[C::ES]);
   x86emu_set_seg_register(g_emu, x.R_CS_SEL, cpu.s[C::CS]);
   x86emu_set_seg_register(g_emu, x.R_SS_SEL, cpu.s[C::SS]);
   x86emu_set_seg_register(g_emu, x.R_DS_SEL, cpu.s[C::DS]);
   x.R_EIP = cpu.ip;
   x.R_EFLG = (x.R_EFLG & 0xFFFF0000u) | cpu.flags;
}

static void fromEmu()
{
   auto& x = g_emu->x86;
   cpu.r[C::AX] = uint16_t(x.R_EAX); cpu.r[C::CX] = uint16_t(x.R_ECX);
   cpu.r[C::DX] = uint16_t(x.R_EDX); cpu.r[C::BX] = uint16_t(x.R_EBX);
   cpu.r[C::SP] = uint16_t(x.R_ESP); cpu.r[C::BP] = uint16_t(x.R_EBP);
   cpu.r[C::SI] = uint16_t(x.R_ESI); cpu.r[C::DI] = uint16_t(x.R_EDI);
   cpu.s[C::ES] = x.R_ES; cpu.s[C::CS] = x.R_CS; cpu.s[C::SS] = x.R_SS; cpu.s[C::DS] = x.R_DS;
   cpu.ip = uint16_t(x.R_EIP);
   cpu.flags = uint16_t(x.R_EFLG);
}

static void emuFail(const std::string& why)
{
   char where[32];
   snprintf(where, sizeof where, " at %04X:%04X", g_emu->x86.saved_cs, unsigned(g_emu->x86.saved_eip));
   g_emuError = why + where;
   x86emu_stop(g_emu);
}

static int emuIntr(x86emu_t *e, u8 n, unsigned type)
{
   if((type & 0xFF) == INTR_TYPE_FAULT)
   {
      emuFail(n == 6 ? "invalid instruction" : "CPU fault " + std::to_string(n));
      return 1;
   }
   if(type & INTR_MODE_RESTART) e->x86.R_EIP = e->x86.saved_eip;    /* divide error: at the DIV */
   fromEmu();
   bool ok = cpu.onInterrupt(cpu, n);
   toEmu();
   if(!ok || cpu.status == C::ERROR) { emuFail(cpu.error.empty() ? "unhandled interrupt" : cpu.error); return 1; }
   if(g_exitRequested >= 0 || goneExpired()) x86emu_stop(e);
   return 1;
}

static unsigned emuMemio(x86emu_t *e, u32 addr, u32 *val, unsigned type)
{
   unsigned kind = type & ~0xFFu, bits = type & 0xFF;
   int n = bits == X86EMU_MEMIO_32 ? 4 : bits == X86EMU_MEMIO_16 ? 2 : 1;
   if(kind == X86EMU_MEMIO_I)
   {
      uint32_t v = 0;
      for(int i = 0; i < n; i++) v |= uint32_t(portIn(uint16_t(addr + i))) << (8 * i);
      *val = v;
      return 0;
   }
   if(kind == X86EMU_MEMIO_O)
   {
      for(int i = 0; i < n; i++) portOut(uint16_t(addr + i), uint8_t(*val >> (8 * i)));
      return 0;
   }
   return g_vmMemio(e, addr, val, type);
}

/* Turbo Pascal's CRT Delay.  At start-up CRT counts how often its delay loop
   runs in a timer tick; Delay(ms) then runs it that often, one call per
   millisecond.  A door that counted on the fast 8086 core and then went on in
   the slower 386 emulator (LORD) waited about 15 times too long at every Delay:
   36 s at "LOADING THE REALM...".  So here a call of the loop simply takes one
   millisecond, by the clock.
     SUB AX,1 / SBB DX,0 / JC x / CMP BL,ES:[DI] / JE loop / x: RET
   The counting itself starts at -28 (DX = FFFF) and runs as it is. */
static void crtDelay(x86emu_t *e, uint32_t a)
{
   static const uint8_t loop[14] = { 0x2D,1,0, 0x83,0xDA,0, 0x72,5, 0x26,0x3A,0x1D, 0x74,0xF3, 0xC3 };
   for(int i = 0; i < 14; i++) if(mem.b(a + i) != loop[i]) return;
   auto& x = e->x86;
   if((x.R_EDX & 0xFFFF) >= 0x8000) return;
   if(mem.b((uint32_t(x.R_ES) << 4) + (x.R_EDI & 0xFFFF)) != (x.R_EBX & 0xFF)) return;
   x.R_EAX |= 0xFFFF;
   x.R_EDX |= 0xFFFF;
   x.R_EIP += 13;                                           /* the RET */

   using clk = std::chrono::steady_clock;
   static clk::time_point due;
   auto now = clk::now();
   if(due < now - std::chrono::milliseconds(50)) due = now;  /* a new wait (50 ms: Sleep's overshoot is made up) */
   due += std::chrono::milliseconds(1);
   if(due - now >= std::chrono::milliseconds(10))
   {
      std::this_thread::sleep_until(due);
      x86emu_stop(e);                                       /* let the timer tick and the caller's keys in */
   }
}

/* x87 instructions: libx86emu skips them, which would give wrong
   results, so the door goes to DOSBox-X instead */
static int emuCodeCheck(x86emu_t *e)
{
   uint32_t a = e->x86.R_CS_BASE + e->x86.R_EIP;
   if(mem.b(a) == 0x2D) { crtDelay(e, a); return 0; }
   for(int i = 0; i < 6; i++)
   {
      uint8_t op = mem.b(a + i);
      if(op == 0x26 || op == 0x2E || op == 0x36 || op == 0x3E || op == 0x64 || op == 0x65
         || op == 0x66 || op == 0x67 || op == 0xF0 || op == 0xF2 || op == 0xF3) continue;
      if(op >= 0xD8 && op <= 0xDF)
      {
         uint8_t mrm = mem.b(a + i + 1);                    /* FPU probes do nothing: no coprocessor */
         if(pex::x87Control(op, mrm >> 6, (mrm >> 3) & 7, mrm & 7)) return 0;
         g_emuError = "floating-point (x87) instruction"; return 1;
      }
      return 0;
   }
   return 0;
}

static void emuStart()
{
   if(g_emu) return;
   g_emu = x86emu_new(X86EMU_PERM_R | X86EMU_PERM_W | X86EMU_PERM_X, 0);
   for(uint32_t a = 0; a < Memory::SIZE; a += X86EMU_PAGE_SIZE)
      x86emu_set_page(g_emu, a, mem.at(a));                 /* the same memory as cpu86 */
   x86emu_set_perm(g_emu, 0, Memory::SIZE - 1, X86EMU_PERM_R | X86EMU_PERM_W | X86EMU_PERM_X | X86EMU_PERM_VALID);
   g_vmMemio = x86emu_set_memio_handler(g_emu, emuMemio);
   x86emu_set_intr_handler(g_emu, emuIntr);
   x86emu_set_code_handler(g_emu, emuCodeCheck);
   g_use386 = true;
}

/* the 18.2 Hz timer (INT 8, then INT 1Ch) */
static void timerTick(std::chrono::steady_clock::time_point& lastTick)
{
   const auto tick = std::chrono::microseconds(54925);
   auto now = std::chrono::steady_clock::now();
   if(now - lastTick >= tick && !g_gone)
   {
      /* notice a hang-up even when the program isn't reading keys */
      static auto lastPoll = now;
      if(now - lastPoll >= tick) { lastPoll = now; caller_poll(0); if(g_gone) logf("caller hung up"); }
   }
   if(now - lastTick >= tick && cpu.flag(C::IF))
   {
      lastTick += tick;
      if(now - lastTick > tick * 10) lastTick = now;
      if(isStub(8))
      {
         flagsOnStack = false;
         handle(8);
         if(!isStub(0x1C)) guestInt(0x1C);
      }
      else { picIsr |= 1; guestInt(8); }
   }
}

static void cpuFailed(const std::string& why)
{
   /* only in the log: the door goes on in DOSBox-X (PBXNF/PBXDX.BAT), and
      the caller shouldn't see why */
   logf("CPU stopped: %s - the door needs DOSBox", why.c_str());
   g_exitRequested = 255;
   g_cpuFailed = true;
}

/* PB-X 12-23 debugging (PBXDOS_SAMPLE=1 in the environment): once a second
   the log gets where the program is (CS:IP, SS:SP, the lowest SP since the
   last line) and how many times it used each interrupt - for doors that
   hang or crash without a DOS call to show it (LOTF) */
static bool     g_sample = getenv("PBXDOS_SAMPLE") != nullptr;
static uint32_t g_intCount[256];
static uint32_t g_minSp = 0xFFFFFFFF;
static void sampleNote(uint32_t sp, uint16_t ss = 0, uint16_t cs = 0, uint32_t ip = 0)
{
   if(sp < g_minSp) g_minSp = sp;
   /* the stack running low: log where, and what's on it (each 4 KB lower) */
   static uint32_t nextMark = 0xC000;
   static uint16_t markSs = 0;
   static bool armed = false;                   /* once the stack has been set up high */
   if(ss != markSs) { markSs = ss; nextMark = 0xC000; armed = false; }
   if((sp & 0xFFFF) >= 0xD000) armed = true;
   if(armed && sp < nextMark && nextMark >= 0x1000)
   {
      std::string st;
      uint32_t base = uint32_t(ss) << 4;
      for(int i = 0; i < 16; i++) { char b[8]; snprintf(b, sizeof b, " %04X", mem.w(base + ((sp + i * 2) & 0xFFFF))); st += b; }
      logf("stack low: SS:SP %04X:%04X at %04X:%08X, stack:%s", ss, sp & 0xFFFF, cs, ip, st.c_str());
      nextMark -= 0x1000;
   }
}
static void sampleLog(uint16_t cs, uint32_t ip, uint16_t ss, uint32_t sp, bool in386, uint64_t instr)
{
   static auto last = std::chrono::steady_clock::now();
   auto now = std::chrono::steady_clock::now();
   if(now - last < std::chrono::seconds(1)) return;
   last = now;
   std::string ints;
   for(int i = 0; i < 256; i++)
      if(g_intCount[i]) { char b[24]; snprintf(b, sizeof b, " %02X:%u", i, g_intCount[i]); ints += b; g_intCount[i] = 0; }
   uint32_t w = (uint32_t(cs) << 4) + ip;
   char code[40] = "";
   for(int i = 0; i < 8; i++) snprintf(code + i * 3, 4, "%02X ", mem.b(w + i));
   logf("sample %s %04X:%08X SS:SP %04X:%08X (lowest %08X) instr %llu code %s ints%s",
        in386 ? "386" : "86 ", cs, ip, ss, sp, g_minSp, (unsigned long long)instr, code, ints.empty() ? " none" : ints.c_str());
   g_minSp = 0xFFFFFFFF;
}

/* run one program to its end; returns its exit code */
static int runProgram(const std::string& dos, const std::string& tail)
{
   std::string err;
   if(!loadProgram(dos, tail, err)) { say(err + "\r\n"); logf("%s", err.c_str()); errorLevel = 1; return 1; }
   g_exitRequested = -1;
   auto lastTick = std::chrono::steady_clock::now();
   uint64_t n = 0;
   while(g_exitRequested < 0 && !g_use386)
   {
      cpu.step();
      if(cpu.status != C::RUNNING)
      {
         if(cpu.status == C::ERROR)
         {
            /* a 386 instruction: go on in libx86emu from it */
            if(cpu.error.compare(0, 18, "unsupported opcode") == 0 || cpu.error.compare(0, 22, "string port I/O instru") == 0)
            {
               logf("%s - going on with the 386 emulator", cpu.error.c_str());
               cpu.ip = cpu.instrStart();
               cpu.status = C::RUNNING;
               cpu.error.clear();
               emuStart();
               break;
            }
            cpuFailed(cpu.error);
            break;
         }
         cpu.status = C::RUNNING;
      }
      if(g_sample) sampleNote(cpu.r[C::SP], cpu.s[C::SS], cpu.s[C::CS], cpu.ip);
      if((++n & 0x3FF) == 0)
      {
         if(g_sample) sampleLog(cpu.s[C::CS], cpu.ip, cpu.s[C::SS], cpu.r[C::SP], false, n);
         if(goneExpired()) { logf("caller gone - the program didn't end within %d s, stopped", g_goneGrace); while(!endProgram(254)) {} g_exitRequested = 254; break; }
         timerTick(lastTick);
         uartIrq();
      }
   }
   while(g_exitRequested < 0 && g_use386)
   {
      toEmu();
      g_emu->max_instr = g_emu->x86.R_TSC + (g_sample ? 8 : 1024);
      x86emu_run(g_emu, X86EMU_RUN_MAX_INSTR);
      if(g_sample)
      {
         sampleNote(g_emu->x86.R_ESP, uint16_t(g_emu->x86.R_SS), uint16_t(g_emu->x86.R_CS), g_emu->x86.R_EIP);
         sampleLog(uint16_t(g_emu->x86.R_CS), g_emu->x86.R_EIP, uint16_t(g_emu->x86.R_SS), g_emu->x86.R_ESP, true, g_emu->x86.R_TSC);
      }
      fromEmu();
      if(!g_emuError.empty()) { cpuFailed(g_emuError); break; }
      if(g_exitRequested >= 0) break;
      if(goneExpired()) { logf("caller gone - the program didn't end within %d s, stopped", g_goneGrace); while(!endProgram(254)) {} g_exitRequested = 254; break; }
      timerTick(lastTick);
      uartIrq();
   }
   int code = g_exitRequested;
   /* -V: what the program left on its local screen (often why it stopped) */
   if(g_verbose && g_log)
   {
      for(int y = 0; y < 25; y++)
      {
         std::string line;
         for(int x = 0; x < 80; x++)
         {
            uint8_t c = mem.b(linear(0xB800, uint16_t((y * 80 + x) * 2)));
            line += (c >= 32 && c < 127) ? char(c) : (c == 0 ? ' ' : '.');
         }
         while(!line.empty() && line.back() == ' ') line.pop_back();
         if(!line.empty()) logf("screen %2d| %s", y + 1, line.c_str());
      }
   }
   /* drop whatever the program left running (TSRs keep their memory) */
   while(!procs.empty()) endProgram(code);
   errorLevel = code & 0xFF;
   return code;
}

/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
   pbx_log_args(argc, argv);                          /* PB-X: --log=<level> */
   std::string startDir, prog;
   std::vector<std::string> progArgs;
   for(int i = 1; i < argc; i++)
   {
      const char *a = argv[i];
      if(prog.empty() && (a[0] == '-' || a[0] == '/') && a[1])
      {
         switch(toupper((unsigned char)a[1]))
         {
            case 'H': g_sock = atol(a + 2); continue;
            case 'S': g_stdio = true; continue;
            case 'V': g_verbose = true; continue;
            case 'T': g_idleMinutes = atoi(a + 2); continue;
            case 'G': g_goneGrace = atoi(a + 2) > 0 ? atoi(a + 2) : 30; continue;   /* PB-X 12-23 */
            case 'D': startDir = a + 2; continue;
            case 'M':
            {
               const char *eq = strchr(a + 2, '=');
               if(!eq || !isalpha((unsigned char)a[2])) continue;
               std::string left(a + 2, eq), right = eq + 1;
               while(!right.empty() && (right.back() == '\\' || right.back() == '/') && right.size() > 3) right.pop_back();
               if(left.size() <= 2) drives[toupper((unsigned char)a[2]) - 'A'] = right;
               else
               {
                  left = upper(left);
                  while(left.size() > 3 && left.back() == '\\') left.pop_back();
                  if(left.size() == 3 && left[2] == '\\') { drives[left[0] - 'A'] = right; continue; }
                  prefixes.push_back({ left, right });
                  std::sort(prefixes.begin(), prefixes.end(), [](const std::pair<std::string, std::string>& x, const std::pair<std::string, std::string>& y)
                            { return x.first.size() > y.first.size(); });
               }
               continue;
            }
         }
      }
      if(prog.empty()) prog = a; else progArgs.push_back(a);
   }
   if(prog.empty())
   {
      fprintf(stderr, "usage: pbxdos [-H<socket>] [-M<X>=<dir>] [-D<X>:\\dir] [-S] [-V] PROGRAM [args]\n");
      return 2;
   }
#ifdef _WIN32
   WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
   _setmode(_fileno(stdout), 0x8000);
   _setmode(_fileno(stdin), 0x8000);
#endif
   if(g_verbose)
   {
      /* next to the other logs when a node started us (PBX_LOG = level;format;folder) */
      const char *e = getenv("PBX_LOG");
      e = e ? strrchr(e, ';') : NULL;
      g_log = fopen(e && e[1] ? (std::string(e + 1) + "/PBXDOS-V.LOG").c_str() : "PBXDOS.LOG", "a");
   }
   pbx_log_from_env("PBXDOS");
   pbx_logf(PBXL_NORMAL, "pbxdos start: %s", prog.c_str());
   logf("--- pbxdos %s", prog.c_str());

   for(int i = 0; i < 26; i++) cwd[i] = "\\";
   if(drives[2].empty())
   {
      char here[1024];
#ifdef _WIN32
      if(_getcwd(here, sizeof here)) drives[2] = here;
#else
      if(getcwd(here, sizeof here)) drives[2] = here;
#endif
   }
   curDrive = 2;

   /* environment */
   envSet("COMSPEC", "C:\\COMMAND.COM");
   envSet("PATH", "C:\\");
   envSet("PROMPT", "$P$G");

   /* the machine */
   cpu.hostSeg = 0xFFFF;                       /* never used: no host calls */
   for(int n = 0; n < 256; n++)
   {
      /* stub n: INT FEh, n, IRET */
      uint32_t a = linear(STUBSEG, uint16_t(n * 4));
      wb(a, 0xCD); wb(a + 1, 0xFE); wb(a + 2, uint8_t(n)); wb(a + 3, 0xCF);
      ww(uint32_t(n) * 4, uint16_t(n * 4)); ww(uint32_t(n) * 4 + 2, STUBSEG);
   }
   /* BIOS data area */
   ww(0x400, 0x3F8);                            /* COM1 */
   ww(0x410, 0x0021);
   ww(0x413, 640);
   wb(0x449, 3); ww(0x44A, 80); wb(0x484, 24);
   ww(0x463, 0x3D4);
   { time_t now = time(nullptr); struct tm *t = localtime(&now);
     uint32_t ticks = uint32_t((t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec) * 18.2065);
     ww(0x46C, uint16_t(ticks)); ww(0x46E, uint16_t(ticks >> 16)); }

   cpu.onInterrupt = [](Cpu& c, uint8_t n) -> bool
   {
      if(g_sample) g_intCount[n]++;
      if(n == 0xFE)
      {
         /* a stub: the guest called the default handler (INT or chained) */
         uint8_t real = c.rb(c.s[C::CS], c.ip);
         c.ip = uint16_t(c.ip + 1);
         flagsOnStack = true;
         bool ok = handle(real);
         flagsOnStack = false;
         return ok;
      }
      if(isStub(n)) { flagsOnStack = false; return handle(n); }
      guestInt(n);
      return true;
   };
   cpu.onPortIn  = portIn;
   cpu.onPortOut = portOut;

   /* start folder */
   if(!startDir.empty())
   {
      std::string sd = startDir;
      if(sd.size() >= 2 && sd[1] == ':') { curDrive = toupper((unsigned char)sd[0]) - 'A'; sd = sd.substr(2); }
      if(!sd.empty()) cwd[curDrive] = upper(sd[0] == '\\' ? sd : "\\" + sd);
   }

   std::string f = findProgram(prog);
   if(f.empty()) { std::string m = "pbxdos: can't find " + prog + "\r\n"; caller_out(m.data(), m.size()); fprintf(stderr, "%s", m.c_str()); return 2; }
   int rc;
   std::string uf = upper(f);
   if(uf.size() > 4 && uf.substr(uf.size() - 4) == ".BAT")
   {
      std::vector<std::string> a = { prog };
      for(auto& x : progArgs) a.push_back(x);
      rc = runBatch(f, a, 0);
   }
   else
   {
      std::string tail;
      for(auto& x : progArgs) tail += " " + x;
      rc = runProgram(f, tail);
   }
   if(g_cpuFailed) rc = 255;
   else if(rc == 255) rc = 254;               /* 255 means "use DOSBox" to PBXNF.BAT */
   logf("done, errorlevel %d", rc);
   return rc & 0xFF;
}
