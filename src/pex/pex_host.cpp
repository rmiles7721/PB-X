/*
 * pex_host.cpp - runs ProBoard 2.x PEX files on the built-in x86 CPU
 *
 * Function numbers, argument lists and behaviour follow ProBoard 2.22's
 * own LOADPEX.CPP: every hook there is "hook_xxx(long, args...)", the
 * dummy long being the PEX caller's return address.
 */
#include "pex_host.h"

#include <cctype>
#include <cerrno>
#include <cstdarg>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/stat.h>

#ifdef _WIN32
#  include <io.h>
#  include <direct.h>
#else
#  include <unistd.h>
#endif

#include "pbx_platform.h"
#include "dirport.h"
#include "../pb2/pb2_sdk.h"
#include "tslib.hpp"   /* get_ini_var */

#ifdef ERROR            /* <windows.h> */
#  undef ERROR
#endif

namespace pex {

/* ------------------------------------------------------------------ */
/* Function table                                                      */
/* ------------------------------------------------------------------ */

static const char *const fnames[] = {
#include "pex_functions.inc"
};
static_assert(sizeof fnames / sizeof fnames[0] == PexHost::NUM_FUNCTIONS,
              "the PEX function table has 229 slots");

const char *
PexHost::functionName(int slot)
{
   return (slot >= 0 && slot < NUM_FUNCTIONS) ? fnames[slot] : "?";
}

/* ------------------------------------------------------------------ */
/* PexBBS defaults                                                     */
/* ------------------------------------------------------------------ */

char
PexBBS::waitKeys(const std::string& allowed)
{
   for(;;)
   {
      char c = waitKey();
      if(c == 0 || c == '\r')
      {
         if(allowed.find('\r') != std::string::npos) return '\r';
         if(c == 0) return 0;
      }
      for(char a : allowed)
         if(toupper((unsigned char)a) == toupper((unsigned char)c))
            return a;
   }
}

void
PexBBS::menuFunction(int func, const std::string& data)
{
   out("[menu function " + std::to_string(func) + " \"" + data + "\"]\n");
}

/* ------------------------------------------------------------------ */
/* Construction, loading, running                                      */
/* ------------------------------------------------------------------ */

PexHost::PexHost(PexBBS& b) : bbs(b), cpu(mem), heapTop(linear(HEAP_SEG, 0))
{
   cpu.hostSeg    = HOST_SEG;
   cpu.onHostCall = [this](Cpu&, uint16_t slot) { return hostCall(slot); };
   cpu.onInterrupt = [this](Cpu& c, uint8_t n) -> bool
   {
      DosRegs r;
      r.ax = c.r[Cpu::AX]; r.bx = c.r[Cpu::BX]; r.cx = c.r[Cpu::CX]; r.dx = c.r[Cpu::DX];
      r.si = c.r[Cpu::SI]; r.di = c.r[Cpu::DI]; r.ds = c.s[Cpu::DS]; r.es = c.s[Cpu::ES];
      r.cf = c.flag(Cpu::CF); r.zf = c.flag(Cpu::ZF);
      if(!interrupt(n, r)) return false;
      c.r[Cpu::AX] = r.ax; c.r[Cpu::BX] = r.bx; c.r[Cpu::CX] = r.cx; c.r[Cpu::DX] = r.dx;
      c.r[Cpu::SI] = r.si; c.r[Cpu::DI] = r.di; c.s[Cpu::DS] = r.ds; c.s[Cpu::ES] = r.es;
      c.setFlag(Cpu::CF, r.cf); c.setFlag(Cpu::ZF, r.zf);
      if(exited) c.stop();
      return true;
   };
   cpu.onPortIn  = [this](uint16_t p) { return portIn(p); };
   cpu.onPortOut = [this](uint16_t p, uint8_t v) { portOut(p, v); };
   files.resize(MAX_FILES, nullptr);
}

PexHost::~PexHost()
{
   for(FILE *f : files) if(f) fclose(f);
   for(auto& fd : fds)  ::close(fd.second);
}

bool
PexHost::load(const std::string& path)
{
   pexInfo = pex::load(mem, path, LOAD_SEG);
   if(!pexInfo.error.empty())
   {
      err = pexInfo.error;
      return false;
   }

   /* header word 0: ProBoard writes its DS here; the stubs load it
      into DS before calling us.  We don't need it, but keep it valid. */
   mem.setw(pexInfo.hdrAddr, DATA_SEG);

   /* function table: slot n -> F000:n */
   uint32_t ft = pexInfo.funcTable.linear();
   for(int i = 0; i < NUM_FUNCTIONS; i++)
   {
      mem.setw(ft + i * 4,     uint16_t(i));
      mem.setw(ft + i * 4 + 2, HOST_SEG);
   }

   loaded = true;
   syncIn();

   if(!pexInfo.constructor.null() && !callFar(pexInfo.constructor))
      return false;

   return true;
}

/* Fill emulated memory with the current host data and the data table */
void
PexHost::syncIn()
{
   uint32_t d = linear(DATA_SEG, 0);

   for(size_t i = 0; i < sizeof user;   i++) mem.setb(d + D_USER + i,   user[i]);
   for(size_t i = 0; i < sizeof config; i++) mem.setb(d + D_CONFIG + i, config[i]);
   for(size_t i = 0; i < limits.size() && i < 0x4F0; i++) mem.setb(d + D_LIMITS + i, limits[i]);

   time_t now = time(nullptr);
   struct tm t = *localtime(&now);
   mem.setb(d + D_LOGIN_DATE,     uint8_t(t.tm_mday));
   mem.setb(d + D_LOGIN_DATE + 1, uint8_t(t.tm_mon + 1));
   mem.setb(d + D_LOGIN_DATE + 2, uint8_t(t.tm_year));
   mem.setb(d + D_LOGIN_TIME,     uint8_t(t.tm_hour));
   mem.setb(d + D_LOGIN_TIME + 1, uint8_t(t.tm_min));
   mem.setb(d + D_LOGIN_TIME + 2, uint8_t(t.tm_sec));

   auto put = [&](uint16_t off, const std::string& s, size_t max)
   {
      std::string v = s.substr(0, max - 1);
      for(size_t i = 0; i < max; i++) mem.setb(d + off + i, i < v.size() ? uint8_t(v[i]) : 0);
   };
   put(D_CURMENU,    curMenu,    9);
   put(D_FIRSTNAME,  firstName,  36);
   put(D_LASTUSER,   lastCaller, 36);
   put(D_MYPATH,     myPath,     80);
   put(D_SYSPATH,    sysPath,    80);
   put(D_PAGEREASON, pageReason, 80);

   /* data table: 21 far "pointers"; some carry plain values */
   uint32_t dt = pexInfo.dataTable.linear();
   auto ptr = [&](int i, uint16_t off) { mem.setw(dt + i * 4, off); mem.setw(dt + i * 4 + 2, DATA_SEG); };
   auto val = [&](int i, int32_t v)    { mem.setw(dt + i * 4, uint16_t(v)); mem.setw(dt + i * 4 + 2, uint16_t(uint32_t(v) >> 16)); };

   ptr(0,  D_USER);
   ptr(1,  D_LOGIN_DATE);
   ptr(2,  D_LOGIN_TIME);
   val(3,  int32_t(userRecNr));
   ptr(4,  D_LIMITS);
   val(5,  int32_t(limits.size() / 28));
   val(6,  0);                   /* net_entered  */
   val(7,  0);                   /* echo_entered */
   val(8,  int32_t(numUsers));
   val(9,  nodeNumber);
   ptr(10, D_CURMENU);
   ptr(11, D_FIRSTNAME);
   ptr(12, D_LASTUSER);
   ptr(13, D_MYPATH);
   ptr(14, D_SYSPATH);
   ptr(15, D_CONFIG);
   val(16, version);
   val(17, baud);
   val(18, 0);                   /* beta */
   ptr(19, D_PAGEREASON);
   ptr(20, D_NUMYELLS);
}

/* Copy back what a PEX may have changed (CurUser, Config) */
void
PexHost::syncOut()
{
   uint32_t d = linear(DATA_SEG, 0);
   for(size_t i = 0; i < sizeof user;   i++) user[i]   = mem.b(d + D_USER + i);
   for(size_t i = 0; i < sizeof config; i++) config[i] = mem.b(d + D_CONFIG + i);
}

bool
PexHost::callFar(FarPtr target, uint64_t limit)
{
   uint16_t saveSP = cpu.r[Cpu::SP];

   cpu.status = Cpu::RUNNING;
   cpu.farCall(target);
   Cpu::Status st = cpu.run(limit);

   if(st == Cpu::ERROR)
   {
      if(err.empty()) err = cpu.error;
      return false;
   }
   if(st == Cpu::RUNNING)
   {
      err = "PEX did not finish (instruction limit reached)";
      return false;
   }
   if(st == Cpu::HALTED)
   {
      err = "PEX executed HLT";
      return false;
   }

   cpu.r[Cpu::SP] = saveSP;
   return true;
}

int
PexHost::run(const std::vector<std::string>& args)
{
   if(!loaded) { err = "no PEX loaded"; return -1; }
   err.clear();

   syncIn();
   startSession();
   exited = false;

   cpu.s[Cpu::SS] = STACK_SEG;
   cpu.r[Cpu::SP] = 0xFFF0;
   cpu.s[Cpu::DS] = cpu.s[Cpu::ES] = DATA_SEG;

   /* argv: far pointer array, then the strings */
   int argc = int(args.size());
   uint32_t a = linear(DATA_SEG, D_ARGV);
   uint16_t strOff = uint16_t(D_ARGV + (argc + 1) * 4);
   for(int i = 0; i < argc; i++)
   {
      mem.setw(a + i * 4,     strOff);
      mem.setw(a + i * 4 + 2, DATA_SEG);
      writeStr(FarPtr{strOff, DATA_SEG}, args[i]);
      strOff = uint16_t(strOff + args[i].size() + 1);
   }
   mem.setw(a + argc * 4, 0);
   mem.setw(a + argc * 4 + 2, 0);

   cpu.push(DATA_SEG);
   cpu.push(D_ARGV);
   cpu.push(uint16_t(argc));

   bool ok = callFar(pexInfo.entry);
   int result = exited ? exitCode : int(int16_t(cpu.r[Cpu::AX]));
   cpu.r[Cpu::SP] = uint16_t(cpu.r[Cpu::SP] + 6);

   syncOut();
   return ok ? result : -1;
}

void
PexHost::unload()
{
   if(loaded && !pexInfo.destructor.null())
   {
      cpu.s[Cpu::SS] = STACK_SEG;
      cpu.r[Cpu::SP] = 0xFFF0;
      callFar(pexInfo.destructor);
   }
   loaded = false;
}

/* ------------------------------------------------------------------ */
/* Memory helpers                                                      */
/* ------------------------------------------------------------------ */

uint16_t PexHost::arg16(int o) const { return cpu.rw(cpu.s[Cpu::SS], uint16_t(argBase() + o)); }
uint32_t PexHost::arg32(int o) const { return arg16(o) | (uint32_t(arg16(o + 2)) << 16); }
FarPtr   PexHost::argPtr(int o) const { FarPtr p; p.off = arg16(o); p.seg = arg16(o + 2); return p; }

FarPtr
PexHost::fromLinear(uint32_t a)
{
   FarPtr p;
   p.seg = uint16_t(a >> 4);
   p.off = uint16_t(a & 15);
   return p;
}

FarPtr
PexHost::add(FarPtr p, uint32_t n)
{
   /* keep the segment, like Borland's far pointer arithmetic does,
      unless the offset would wrap */
   uint32_t off = uint32_t(p.off) + n;
   if(off <= 0xFFFF) { p.off = uint16_t(off); return p; }
   return fromLinear(lin(p) + n);
}

std::string
PexHost::readStr(FarPtr p, size_t max) const
{
   std::string s;
   uint32_t a = lin(p);
   for(size_t i = 0; i < max; i++)
   {
      char c = char(mem.b(a + i));
      if(!c) break;
      s += c;
   }
   return s;
}

void
PexHost::writeStr(FarPtr p, const std::string& s)
{
   uint32_t a = lin(p);
   for(size_t i = 0; i < s.size(); i++) mem.setb(a + i, uint8_t(s[i]));
   mem.setb(a + s.size(), 0);
}

void
PexHost::readBytes(FarPtr p, void *dst, size_t n) const
{
   uint32_t a = lin(p);
   uint8_t *d = (uint8_t *)dst;
   for(size_t i = 0; i < n; i++) d[i] = mem.b(a + i);
}

void
PexHost::writeBytes(FarPtr p, const void *src, size_t n)
{
   uint32_t a = lin(p);
   const uint8_t *s = (const uint8_t *)src;
   for(size_t i = 0; i < n; i++) mem.setb(a + i, s[i]);
}

/* ------------------------------------------------------------------ */
/* Heap: first fit inside 8000:0000-EFFF:FFFF, 16-byte granules        */
/* ------------------------------------------------------------------ */

FarPtr
PexHost::hmalloc(uint32_t n)
{
   if(n == 0) n = 1;
   n = (n + 15) & ~15u;

   uint32_t start = linear(HEAP_SEG, 0), end = linear(HEAP_END, 0);
   uint32_t pos = start;
   for(auto& b : blocks)
   {
      if(b.first - pos >= n) break;
      pos = b.first + b.second;
   }
   if(pos + n > end) return FarPtr();

   blocks[pos] = n;
   for(uint32_t i = 0; i < n; i++) mem.setb(pos + i, 0);

   FarPtr p;
   p.seg = uint16_t(pos >> 4);   /* pos is 16-byte aligned: offset 0 */
   p.off = 0;
   return p;
}

void
PexHost::hfree(FarPtr p)
{
   if(!p.null()) blocks.erase(lin(p));
}

/* ------------------------------------------------------------------ */
/* FILE emulation                                                      */
/* ------------------------------------------------------------------ */

FarPtr
PexHost::newFile(FILE *f)
{
   for(int i = 0; i < MAX_FILES; i++)
      if(!files[i])
      {
         files[i] = f;
         FarPtr p{uint16_t(D_FILES + i * FILE_SIZE), DATA_SEG};
         for(int j = 0; j < FILE_SIZE; j++) mem.setb(lin(p) + j, 0);
         mem.setb(lin(p) + 4, uint8_t(5 + i));      /* fd field */
         return p;
      }
   fclose(f);
   return FarPtr();
}

int
PexHost::fileIndex(FarPtr p) const
{
   if(p.seg != DATA_SEG || p.off < D_FILES) return -1;
   int i = (p.off - D_FILES) / FILE_SIZE;
   if(i >= MAX_FILES || (p.off - D_FILES) % FILE_SIZE) return -1;
   return i;
}

FILE *
PexHost::getFile(FarPtr p) const
{
   int i = fileIndex(p);
   return i < 0 ? nullptr : files[i];
}

std::string
PexHost::hostPath(FarPtr dosPath)
{
   return bbs.mapPath(readStr(dosPath, 260));
}

std::string
PexHost::hostPathStr(const std::string& dosPath)
{
   return bbs.mapPath(dosPath);
}

/* struct find_t / DOS DTA: 21 reserved bytes, attrib, time, date,
   size, name[13] */
void
PexHost::putFindData(uint32_t a, const struct pbx_dirent& ff)
{
   mem.setb(a + 21, uint8_t(ff.attr));
   mem.setw(a + 22, uint16_t((ff.hour << 11) | (ff.minute << 5) | (ff.second / 2)));
   mem.setw(a + 24, uint16_t(((ff.year - 1980) << 9) | (ff.month << 5) | ff.day));
   mem.setw(a + 26, uint16_t(ff.size)); mem.setw(a + 28, uint16_t(uint32_t(ff.size) >> 16));
   std::string nm = ff.name;
   for(char& c : nm) c = char(toupper((unsigned char)c));
   if(nm.size() > 12) nm.resize(12);
   for(size_t i = 0; i < 13; i++) mem.setb(a + 30 + i, i < nm.size() ? uint8_t(nm[i]) : 0);
}

/* ------------------------------------------------------------------ */
/* struct tm (Borland: 9 ints)                                         */
/* ------------------------------------------------------------------ */

void
PexHost::putTm(FarPtr dst, const struct tm& t)
{
   int v[9] = { t.tm_sec, t.tm_min, t.tm_hour, t.tm_mday, t.tm_mon,
                t.tm_year, t.tm_wday, t.tm_yday, t.tm_isdst > 0 };
   for(int i = 0; i < 9; i++) mem.setw(lin(dst) + i * 2, uint16_t(v[i]));
}

struct tm
PexHost::getTm(FarPtr src) const
{
   struct tm t;
   memset(&t, 0, sizeof t);
   int16_t v[9];
   for(int i = 0; i < 9; i++) v[i] = int16_t(mem.w(lin(src) + i * 2));
   t.tm_sec = v[0]; t.tm_min = v[1]; t.tm_hour = v[2]; t.tm_mday = v[3];
   t.tm_mon = v[4]; t.tm_year = v[5]; t.tm_wday = v[6]; t.tm_yday = v[7];
   t.tm_isdst = -1;
   return t;
}

/* ------------------------------------------------------------------ */
/* printf formatting with 16-bit large-model arguments                 */
/* ------------------------------------------------------------------ */

std::string
PexHost::format(const std::string& f, uint32_t args)
{
   std::string out;
   char buf[512];

   for(size_t i = 0; i < f.size(); i++)
   {
      if(f[i] != '%') { out += f[i]; continue; }

      size_t start = i++;
      std::string spec = "%";

      while(i < f.size() && strchr("-+ #0", f[i])) spec += f[i++];

      if(i < f.size() && f[i] == '*')
      {
         spec += std::to_string(int16_t(mem.w(args))); args += 2; i++;
      }
      else while(i < f.size() && isdigit((unsigned char)f[i])) spec += f[i++];

      if(i < f.size() && f[i] == '.')
      {
         spec += f[i++];
         if(i < f.size() && f[i] == '*')
         {
            spec += std::to_string(int16_t(mem.w(args))); args += 2; i++;
         }
         else while(i < f.size() && isdigit((unsigned char)f[i])) spec += f[i++];
      }

      bool isLong = false, isFar = true;
      while(i < f.size() && strchr("hlLNF", f[i]))
      {
         if(f[i] == 'l' || f[i] == 'L') isLong = true;
         if(f[i] == 'N') isFar = false;
         i++;
      }
      if(i >= f.size()) { out += f.substr(start); break; }

      char conv = f[i];
      switch(conv)
      {
         case 'd': case 'i':
         {
            long v;
            if(isLong) { v = int32_t(mem.w(args) | (uint32_t(mem.w(args + 2)) << 16)); args += 4; }
            else       { v = int16_t(mem.w(args)); args += 2; }
            snprintf(buf, sizeof buf, (spec + "l" + conv).c_str(), v);
            out += buf;
            break;
         }
         case 'u': case 'o': case 'x': case 'X':
         {
            unsigned long v;
            if(isLong) { v = mem.w(args) | (uint32_t(mem.w(args + 2)) << 16); args += 4; }
            else       { v = mem.w(args); args += 2; }
            snprintf(buf, sizeof buf, (spec + "l" + conv).c_str(), v);
            out += buf;
            break;
         }
         case 'c':
            snprintf(buf, sizeof buf, (spec + "c").c_str(), int(uint8_t(mem.w(args))));
            args += 2;
            out += buf;
            break;
         case 's':
         {
            FarPtr p;
            p.off = mem.w(args);
            if(isFar) { p.seg = mem.w(args + 2); args += 4; }
            else      { p.seg = DATA_SEG;        args += 2; }
            std::string s = p.null() ? "(null)" : readStr(p);
            /* snprintf %s can't be used for long strings in buf: do it by hand */
            int width = 0, prec = -1;
            bool left = spec.find('-') != std::string::npos;
            size_t k = 1;
            while(k < spec.size() && strchr("-+ #0", spec[k])) k++;
            width = atoi(spec.c_str() + k);
            size_t dot = spec.find('.');
            if(dot != std::string::npos) prec = atoi(spec.c_str() + dot + 1);
            if(prec >= 0 && s.size() > size_t(prec)) s.resize(prec);
            if(int(s.size()) < width)
               s = left ? s + std::string(width - s.size(), ' ') : std::string(width - s.size(), ' ') + s;
            out += s;
            break;
         }
         case 'p':
         {
            uint16_t off = mem.w(args), seg = mem.w(args + 2);
            args += isFar ? 4 : 2;
            snprintf(buf, sizeof buf, "%04X:%04X", seg, off);
            out += buf;
            break;
         }
         case 'e': case 'E': case 'f': case 'g': case 'G':
         {
            double v;
            uint8_t raw[8];
            for(int k = 0; k < 8; k++) raw[k] = mem.b(args + k);
            memcpy(&v, raw, 8);
            args += 8;
            snprintf(buf, sizeof buf, (spec + conv).c_str(), v);
            out += buf;
            break;
         }
         case 'n':
         {
            FarPtr p; p.off = mem.w(args); p.seg = mem.w(args + 2); args += 4;
            mem.setw(lin(p), uint16_t(out.size()));
            break;
         }
         case '%':
            out += '%';
            break;
         default:
            out += f.substr(start, i - start + 1);
      }
   }
   return out;
}

/* ------------------------------------------------------------------ */
/* Function dispatch                                                   */
/* ------------------------------------------------------------------ */

bool
PexHost::hostCall(uint16_t slot)
{
   if(slot >= NUM_FUNCTIONS)
   {
      err = "PEX made a far call into the host segment at slot " + std::to_string(slot);
      return false;
   }
   if(trace)
      fprintf(stderr, "[pex] %04X:%04X %s\n", cpu.rw(cpu.s[Cpu::SS], uint16_t(cpu.r[Cpu::SP] + 6)),
              cpu.rw(cpu.s[Cpu::SS], uint16_t(cpu.r[Cpu::SP] + 4)), fnames[slot]);
   if(!dispatch(slot))
   {
      if(err.empty()) err = std::string("PEX function ") + fnames[slot] + " failed";
      return false;
   }
   if(bbs.stopRequested())
   {
      err = "the BBS ended the PEX (caller gone)";
      return false;
   }
   return true;
}

bool
PexHost::unimplemented(int slot)
{
   err = std::string("PEX called ") + fnames[slot] + "(), which PB-X does not provide yet";
   return false;
}

bool
PexHost::dispatch(int slot)
{
   const std::string fn = fnames[slot];

   /* ---- long arithmetic helpers ---- */
   if(fn == "l_mul")  { ret32(uint32_t(int32_t(arg32(0)) * int32_t(arg32(4)))); return true; }
   if(fn == "l_div" || fn == "l_mod")
   {
      int32_t a = int32_t(arg32(0)), b = int32_t(arg32(4));
      if(b == 0) { err = "PEX divided by zero (" + fn + ")"; return false; }
      int64_t r = (fn == "l_div") ? int64_t(a) / b : int64_t(a) % b;
      ret32(uint32_t(int32_t(r)));
      return true;
   }
   if(fn == "ul_div" || fn == "ul_mod")
   {
      uint32_t a = arg32(0), b = arg32(4);
      if(b == 0) { err = "PEX divided by zero (" + fn + ")"; return false; }
      ret32(fn == "ul_div" ? a / b : a % b);
      return true;
   }
   if(fn == "l_shl" || fn == "ul_shl") { unsigned n = arg16(4) & 31; ret32(arg32(0) << n); return true; }
   if(fn == "l_shr")  { unsigned n = arg16(4) & 31; ret32(uint32_t(int32_t(arg32(0)) >> n)); return true; }
   if(fn == "ul_shr") { unsigned n = arg16(4) & 31; ret32(arg32(0) >> n); return true; }

   /* ---- stdio ---- */
   if(fn == "fopen")
   {
      std::string path = hostPath(argPtr(0));
      std::string mode = readStr(argPtr(4), 16);
      std::string m;
      for(char c : mode) if(c != 't') m += c;
      if(m.find('b') == std::string::npos) m += 'b';   /* DOS files: keep CR/LF as is */
      FILE *f = fopen(path.c_str(), m.c_str());
      if(trace) fprintf(stderr, "[pex]    fopen(\"%s\" -> %s, \"%s\") %s\n", readStr(argPtr(0)).c_str(),
                        path.c_str(), mode.c_str(), f ? "ok" : strerror(errno));
      retPtr(f ? newFile(f) : FarPtr());
      return true;
   }
   if(fn == "fclose")
   {
      int i = fileIndex(argPtr(0));
      if(i < 0 || !files[i]) { ret16(uint16_t(-1)); return true; }
      fclose(files[i]); files[i] = nullptr;
      ret16(0);
      return true;
   }
   if(fn == "fseek")
   {
      FILE *f = getFile(argPtr(0));
      ret16(f ? uint16_t(fseek(f, int32_t(arg32(4)), int16_t(arg16(8)))) : uint16_t(-1));
      return true;
   }
   if(fn == "ftell")  { FILE *f = getFile(argPtr(0)); ret32(f ? uint32_t(ftell(f)) : uint32_t(-1)); return true; }
   if(fn == "rewind") { FILE *f = getFile(argPtr(0)); if(f) rewind(f); return true; }
   if(fn == "feof")   { FILE *f = getFile(argPtr(0)); ret16(f ? uint16_t(feof(f) ? 1 : 0) : 1); return true; }
   if(fn == "fflush") { FILE *f = getFile(argPtr(0)); ret16(f ? uint16_t(fflush(f)) : 0); return true; }
   if(fn == "clearerr") { FILE *f = getFile(argPtr(0)); if(f) clearerr(f); return true; }
   if(fn == "setbuf" || fn == "setvbuf") { ret16(0); return true; }
   if(fn == "fgets")
   {
      FarPtr buf = argPtr(0);
      int n = int16_t(arg16(4));
      FILE *f = getFile(argPtr(6));
      if(!f || n <= 0) { retPtr(FarPtr()); return true; }
      std::string s;
      int c = EOF;
      while(int(s.size()) < n - 1 && (c = fgetc(f)) != EOF)
      {
         if(c == '\r')             /* text mode: CR LF -> LF */
         {
            int c2 = fgetc(f);
            if(c2 == '\n') c = '\n'; else if(c2 != EOF) ungetc(c2, f);
         }
         s += char(c);
         if(c == '\n') break;
      }
      if(s.empty() && c == EOF) { retPtr(FarPtr()); return true; }
      writeStr(buf, s);
      retPtr(buf);
      return true;
   }
   if(fn == "fgetc" || fn == "getc")
   {
      FILE *f = getFile(argPtr(0));
      int c = f ? fgetc(f) : EOF;
      if(c == '\r' && f) { int c2 = fgetc(f); if(c2 == '\n') c = '\n'; else if(c2 != EOF) ungetc(c2, f); }
      ret16(uint16_t(c));
      return true;
   }
   if(fn == "fputc" || fn == "putc")
   {
      FILE *f = getFile(argPtr(2));
      int c = uint8_t(arg16(0));
      if(f && c == '\n') fputc('\r', f);
      ret16(f ? uint16_t(fputc(c, f)) : uint16_t(EOF));
      return true;
   }
   if(fn == "fputs")
   {
      FILE *f = getFile(argPtr(4));
      std::string s = readStr(argPtr(0)), t;
      for(char c : s) { if(c == '\n') t += '\r'; t += c; }
      ret16(f ? uint16_t(fputs(t.c_str(), f) < 0 ? EOF : 0) : uint16_t(EOF));
      return true;
   }
   if(fn == "fread" || fn == "fwrite")
   {
      FarPtr buf = argPtr(0);
      uint32_t size = arg16(4), count = arg16(6);
      FILE *f = getFile(argPtr(8));
      if(!f || !size) { ret16(0); return true; }
      std::vector<uint8_t> tmp(size * count);
      size_t n;
      if(fn == "fread")
      {
         n = fread(tmp.data(), size, count, f);
         writeBytes(buf, tmp.data(), n * size);
      }
      else
      {
         readBytes(buf, tmp.data(), tmp.size());
         n = fwrite(tmp.data(), size, count, f);
      }
      ret16(uint16_t(n));
      return true;
   }
   if(fn == "printf" || fn == "vprintf")
   {
      uint32_t args = (fn == "printf") ? linear(cpu.s[Cpu::SS], uint16_t(argBase() + 4)) : lin(argPtr(4));
      std::string s = format(readStr(argPtr(0)), args);
      bbs.out(s);
      ret16(uint16_t(s.size()));
      return true;
   }
   if(fn == "fprintf" || fn == "vfprintf")
   {
      FILE *f = getFile(argPtr(0));
      uint32_t args = (fn == "fprintf") ? linear(cpu.s[Cpu::SS], uint16_t(argBase() + 8)) : lin(argPtr(8));
      std::string s = format(readStr(argPtr(4)), args), t;
      for(char c : s) { if(c == '\n') t += '\r'; t += c; }
      if(f) fwrite(t.data(), 1, t.size(), f);
      ret16(f ? uint16_t(s.size()) : uint16_t(-1));
      return true;
   }
   if(fn == "sprintf" || fn == "vsprintf")
   {
      uint32_t args = (fn == "sprintf") ? linear(cpu.s[Cpu::SS], uint16_t(argBase() + 8)) : lin(argPtr(8));
      std::string s = format(readStr(argPtr(4)), args);
      writeStr(argPtr(0), s);
      ret16(uint16_t(s.size()));
      return true;
   }
   if(fn == "form")
   {
      std::string s = format(readStr(argPtr(0)), linear(cpu.s[Cpu::SS], uint16_t(argBase() + 4)));
      if(s.size() > 511) s.resize(511);
      if(formIndex + s.size() + 1 > 1024) formIndex = 0;
      FarPtr p{uint16_t(D_FORM + formIndex), DATA_SEG};
      writeStr(p, s);
      formIndex += int(s.size()) + 1;
      retPtr(p);
      return true;
   }
   if(fn == "putchar") { bbs.out(std::string(1, char(arg16(0)))); ret16(uint8_t(arg16(0))); return true; }
   if(fn == "puts")    { bbs.out(readStr(argPtr(0)) + "\n"); ret16(0); return true; }
   if(fn == "getchar") { ret16(uint8_t(bbs.waitKey())); return true; }
   if(fn == "gets")
   {
      std::string s = bbs.input(80, 0);
      writeStr(argPtr(0), s);
      retPtr(argPtr(0));
      return true;
   }
   if(fn == "rename")
   {
      std::string a = hostPath(argPtr(0)), b = hostPath(argPtr(4));
      ret16(uint16_t(::rename(a.c_str(), b.c_str())));
      return true;
   }
   if(fn == "unlink" || fn == "remove") { ret16(uint16_t(::remove(hostPath(argPtr(0)).c_str()))); return true; }
   if(fn == "access")
   {
      std::string p = hostPath(argPtr(0));
      int mode = arg16(4);
#ifdef _WIN32
      ret16(uint16_t(_access(p.c_str(), mode & 6)));
#else
      ret16(uint16_t(::access(p.c_str(), (mode & 2 ? W_OK : 0) | (mode & 4 ? R_OK : 0) | F_OK)));
#endif
      return true;
   }
   if(fn == "mkdir") { ret16(uint16_t(pbx_mkdir(hostPath(argPtr(0)).c_str()))); return true; }
   if(fn == "rmdir") { ret16(uint16_t(::rmdir(hostPath(argPtr(0)).c_str()))); return true; }
   if(fn == "filesize")
   {
      struct stat st;
      ret32(stat(hostPath(argPtr(0)).c_str(), &st) ? uint32_t(-1) : uint32_t(st.st_size));
      return true;
   }

   /* ---- handle-level I/O ---- */
   if(fn == "open" || fn == "creat")
   {
      std::string p = hostPath(argPtr(0));
      int m = arg16(4), flags = 0;
      if(fn == "creat") flags = O_CREAT | O_TRUNC | O_RDWR;
      else
      {
         switch(m & 3) { case 0: flags = O_RDONLY; break; case 1: flags = O_WRONLY; break; default: flags = O_RDWR; }
         if(m & 0x0100) flags |= O_CREAT;
         if(m & 0x0200) flags |= O_TRUNC;
         if(m & 0x0400) flags |= O_EXCL;
         if(m & 0x0800) flags |= O_APPEND;
      }
#ifdef O_BINARY
      flags |= O_BINARY;
#endif
      int h = ::open(p.c_str(), flags, 0666);
      if(h < 0) { ret16(uint16_t(-1)); return true; }
      int id = nextFd++;
      fds[id] = h;
      ret16(uint16_t(id));
      return true;
   }
   if(fn == "close")
   {
      auto it = fds.find(int16_t(arg16(0)));
      if(it != fds.end()) { ::close(it->second); fds.erase(it); }
      return true;
   }
   if(fn == "read" || fn == "write")
   {
      auto it = fds.find(int16_t(arg16(0)));
      unsigned n = arg16(6);
      if(it == fds.end()) { ret16(uint16_t(-1)); return true; }
      std::vector<uint8_t> tmp(n);
      int r;
      if(fn == "read") { r = int(::read(it->second, tmp.data(), n)); if(r > 0) writeBytes(argPtr(2), tmp.data(), r); }
      else             { readBytes(argPtr(2), tmp.data(), n); r = int(::write(it->second, tmp.data(), n)); }
      ret16(uint16_t(r));
      return true;
   }
   if(fn == "lseek")
   {
      auto it = fds.find(int16_t(arg16(0)));
      ret32(it == fds.end() ? uint32_t(-1) : uint32_t(::lseek(it->second, int32_t(arg32(2)), int16_t(arg16(6)))));
      return true;
   }
   if(fn == "filelength")
   {
      auto it = fds.find(int16_t(arg16(0)));
      if(it == fds.end()) { ret32(uint32_t(-1)); return true; }
      struct stat st;
      ret32(fstat(it->second, &st) ? uint32_t(-1) : uint32_t(st.st_size));
      return true;
   }
   if(fn == "isatty") { ret16(0); return true; }

   /* ---- ctype ---- */
   if(fn.size() > 2 && fn.compare(0, 2, "is") == 0 && fn != "isatty")
   {
      int c = int16_t(arg16(0));
      bool r = false;
      if(c >= 0 && c < 128)
      {
         if(fn == "isalnum") r = isalnum(c);  else if(fn == "isalpha") r = isalpha(c);
         else if(fn == "iscntrl") r = iscntrl(c); else if(fn == "isdigit") r = isdigit(c);
         else if(fn == "isgraph") r = isgraph(c); else if(fn == "islower") r = islower(c);
         else if(fn == "isprint") r = isprint(c); else if(fn == "ispunct") r = ispunct(c);
         else if(fn == "isspace") r = isspace(c); else if(fn == "isupper") r = isupper(c);
         else if(fn == "isxdigit") r = isxdigit(c);
         else return unimplemented(slot);
      }
      ret16(r ? 1 : 0);
      return true;
   }
   if(fn == "toupper") { int c = int16_t(arg16(0)); ret16(uint16_t(c >= 'a' && c <= 'z' ? c - 32 : c)); return true; }
   if(fn == "tolower") { int c = int16_t(arg16(0)); ret16(uint16_t(c >= 'A' && c <= 'Z' ? c + 32 : c)); return true; }

   /* ---- stdlib ---- */
   if(fn == "atoi") { ret16(uint16_t(atoi(readStr(argPtr(0), 64).c_str()))); return true; }
   if(fn == "atol") { ret32(uint32_t(int32_t(atol(readStr(argPtr(0), 64).c_str())))); return true; }
   if(fn == "strtol")
   {
      FarPtr s = argPtr(0);
      std::string str = readStr(s, 256);
      char *end;
      long v = strtol(str.c_str(), &end, int16_t(arg16(8)));
      FarPtr endp = argPtr(4);
      if(!endp.null())
      {
         FarPtr e = add(s, uint32_t(end - str.c_str()));
         mem.setw(lin(endp), e.off); mem.setw(lin(endp) + 2, e.seg);
      }
      ret32(uint32_t(int32_t(v)));
      return true;
   }
   if(fn == "rand")  { randSeed = randSeed * 22695477u + 1; ret16(uint16_t((randSeed >> 16) & 0x7FFF)); return true; }
   if(fn == "srand") { randSeed = arg16(0); return true; }
   if(fn == "abs")   { int16_t v = int16_t(arg16(0)); ret16(uint16_t(v < 0 ? -v : v)); return true; }
   if(fn == "labs")  { int32_t v = int32_t(arg32(0)); ret32(uint32_t(v < 0 ? -v : v)); return true; }
   if(fn == "malloc") { retPtr(hmalloc(arg16(0))); return true; }
   if(fn == "calloc") { retPtr(hmalloc(uint32_t(arg16(0)) * arg16(2))); return true; }
   if(fn == "free")   { hfree(argPtr(0)); return true; }
   if(fn == "realloc")
   {
      FarPtr old = argPtr(0);
      uint32_t n = arg16(4);
      if(old.null()) { retPtr(hmalloc(n)); return true; }
      auto it = blocks.find(lin(old));
      uint32_t oldSize = it == blocks.end() ? 0 : it->second;
      FarPtr p = hmalloc(n);
      if(!p.null())
      {
         for(uint32_t i = 0; i < oldSize && i < n; i++) mem.setb(lin(p) + i, mem.b(lin(old) + i));
         hfree(old);
      }
      retPtr(p);
      return true;
   }
   if(fn == "MemAvail")
   {
      uint32_t used = 0;
      for(auto& b : blocks) used += b.second;
      ret32(linear(HEAP_END, 0) - linear(HEAP_SEG, 0) - used);
      return true;
   }
   if(fn == "getenv")
   {
      const char *v = getenv(readStr(argPtr(0), 64).c_str());
      if(!v) { retPtr(FarPtr()); return true; }
      FarPtr p{D_ENVSTR, DATA_SEG};
      writeStr(p, std::string(v).substr(0, 300));
      retPtr(p);
      return true;
   }

   /* ---- string.h ---- */
   if(fn == "strlen") { ret16(uint16_t(readStr(argPtr(0)).size())); return true; }
   if(fn == "strcpy" || fn == "stpcpy")
   {
      std::string s = readStr(argPtr(4));
      writeStr(argPtr(0), s);
      retPtr(fn == "strcpy" ? argPtr(0) : add(argPtr(0), uint32_t(s.size())));
      return true;
   }
   if(fn == "strncpy")
   {
      std::string s = readStr(argPtr(4));
      unsigned n = arg16(8);
      uint32_t d = lin(argPtr(0));
      for(unsigned i = 0; i < n; i++) mem.setb(d + i, i < s.size() ? uint8_t(s[i]) : 0);
      retPtr(argPtr(0));
      return true;
   }
   if(fn == "strcat")
   {
      std::string d = readStr(argPtr(0)), s = readStr(argPtr(4));
      writeStr(add(argPtr(0), uint32_t(d.size())), s);
      retPtr(argPtr(0));
      return true;
   }
   if(fn == "strncat")
   {
      std::string d = readStr(argPtr(0)), s = readStr(argPtr(4), arg16(8));
      writeStr(add(argPtr(0), uint32_t(d.size())), s);
      retPtr(argPtr(0));
      return true;
   }
   if(fn == "strcmp" || fn == "strcmpl" || fn == "strncmp" || fn == "strnicmp")
   {
      bool n = fn == "strncmp" || fn == "strnicmp";
      bool ic = fn == "strcmpl" || fn == "strnicmp";
      size_t max = n ? arg16(8) : 65535;
      std::string a = readStr(argPtr(0), max), b = readStr(argPtr(4), max);
      int r = 0;
      for(size_t i = 0; ; i++)
      {
         int ca = i < a.size() ? (unsigned char)a[i] : 0;
         int cb = i < b.size() ? (unsigned char)b[i] : 0;
         if(ic) { ca = toupper(ca); cb = toupper(cb); }
         if(ca != cb) { r = ca - cb; break; }
         if(!ca) break;
      }
      ret16(uint16_t(r));
      return true;
   }
   if(fn == "memcmp" || fn == "memicmp")
   {
      uint32_t a = lin(argPtr(0)), b = lin(argPtr(4));
      unsigned n = arg16(8);
      int r = 0;
      for(unsigned i = 0; i < n && !r; i++)
      {
         int ca = mem.b(a + i), cb = mem.b(b + i);
         if(fn == "memicmp") { ca = toupper(ca); cb = toupper(cb); }
         r = ca - cb;
      }
      ret16(uint16_t(r));
      return true;
   }
   if(fn == "memcpy" || fn == "memmove")
   {
      unsigned n = arg16(8);
      std::vector<uint8_t> tmp(n);
      readBytes(argPtr(4), tmp.data(), n);
      writeBytes(argPtr(0), tmp.data(), n);
      retPtr(argPtr(0));
      return true;
   }
   if(fn == "memset")
   {
      uint32_t d = lin(argPtr(0));
      uint8_t c = uint8_t(arg16(4));
      unsigned n = arg16(6);
      for(unsigned i = 0; i < n; i++) mem.setb(d + i, c);
      retPtr(argPtr(0));
      return true;
   }
   if(fn == "memchr")
   {
      uint32_t d = lin(argPtr(0));
      uint8_t c = uint8_t(arg16(4));
      unsigned n = arg16(6);
      for(unsigned i = 0; i < n; i++)
         if(mem.b(d + i) == c) { retPtr(add(argPtr(0), i)); return true; }
      retPtr(FarPtr());
      return true;
   }
   if(fn == "strchr" || fn == "strrchr")
   {
      std::string s = readStr(argPtr(0));
      char c = char(arg16(4));
      size_t p = (c == 0) ? s.size() : (fn == "strchr" ? s.find(c) : s.rfind(c));
      retPtr(p == std::string::npos ? FarPtr() : add(argPtr(0), uint32_t(p)));
      return true;
   }
   if(fn == "strstr" || fn == "strpbrk")
   {
      std::string s = readStr(argPtr(0)), t = readStr(argPtr(4));
      size_t p = fn == "strstr" ? s.find(t) : s.find_first_of(t);
      retPtr(p == std::string::npos ? FarPtr() : add(argPtr(0), uint32_t(p)));
      return true;
   }
   if(fn == "strspn" || fn == "strcspn")
   {
      std::string s = readStr(argPtr(0)), t = readStr(argPtr(4));
      size_t p = fn == "strspn" ? s.find_first_not_of(t) : s.find_first_of(t);
      ret16(uint16_t(p == std::string::npos ? s.size() : p));
      return true;
   }
   if(fn == "strtok")
   {
      FarPtr s = argPtr(0);
      std::string delim = readStr(argPtr(4));
      uint32_t a = s.null() ? strtokNext : lin(s);
      if(!a) { retPtr(FarPtr()); return true; }
      while(mem.b(a) && delim.find(char(mem.b(a))) != std::string::npos) a++;
      if(!mem.b(a)) { strtokNext = 0; retPtr(FarPtr()); return true; }
      uint32_t start = a;
      while(mem.b(a) && delim.find(char(mem.b(a))) == std::string::npos) a++;
      if(mem.b(a)) { mem.setb(a, 0); strtokNext = a + 1; } else strtokNext = 0;
      /* return with the caller's segment when possible */
      FarPtr base = s.null() ? fromLinear(start) : s;
      retPtr(s.null() ? base : add(s, start - lin(s)));
      return true;
   }
   if(fn == "strdup")
   {
      std::string s = readStr(argPtr(0));
      FarPtr p = hmalloc(uint32_t(s.size() + 1));
      if(!p.null()) writeStr(p, s);
      retPtr(p);
      return true;
   }
   if(fn == "strlwr" || fn == "strupr" || fn == "strrev")
   {
      std::string s = readStr(argPtr(0));
      for(char& c : s)
         c = char(fn == "strlwr" ? tolower((unsigned char)c) : fn == "strupr" ? toupper((unsigned char)c) : c);
      if(fn == "strrev") s = std::string(s.rbegin(), s.rend());
      writeStr(argPtr(0), s);
      retPtr(argPtr(0));
      return true;
   }
   if(fn == "strset" || fn == "strnset")
   {
      std::string s = readStr(argPtr(0));
      size_t n = fn == "strnset" ? arg16(6) : s.size();
      for(size_t i = 0; i < s.size() && i < n; i++) s[i] = char(arg16(4));
      writeStr(argPtr(0), s);
      retPtr(argPtr(0));
      return true;
   }
   if(fn == "swab")
   {
      unsigned n = arg16(8) & ~1u;
      std::vector<uint8_t> t(n);
      readBytes(argPtr(0), t.data(), n);
      for(unsigned i = 0; i < n; i += 2) std::swap(t[i], t[i + 1]);
      writeBytes(argPtr(4), t.data(), n);
      return true;
   }

   /* ---- time ---- */
   if(fn == "time")
   {
      uint32_t t = uint32_t(::time(nullptr));
      FarPtr p = argPtr(0);
      if(!p.null()) { mem.setw(lin(p), uint16_t(t)); mem.setw(lin(p) + 2, uint16_t(t >> 16)); }
      ret32(t);
      return true;
   }
   if(fn == "clock") { ret32(uint32_t(pbx_ticks() * 182 / 10000)); return true; }
   if(fn == "localtime" || fn == "gmtime")
   {
      time_t t = time_t(mem.w(lin(argPtr(0))) | (uint32_t(mem.w(lin(argPtr(0)) + 2)) << 16));
      struct tm *tm = fn == "localtime" ? localtime(&t) : gmtime(&t);
      FarPtr p{D_TM, DATA_SEG};
      if(!tm) { retPtr(FarPtr()); return true; }
      putTm(p, *tm);
      retPtr(p);
      return true;
   }
   if(fn == "mktime")
   {
      struct tm t = getTm(argPtr(0));
      time_t r = mktime(&t);
      putTm(argPtr(0), t);
      ret32(uint32_t(r));
      return true;
   }
   if(fn == "asctime" || fn == "ctime")
   {
      struct tm t;
      if(fn == "ctime")
      {
         time_t tt = time_t(mem.w(lin(argPtr(0))) | (uint32_t(mem.w(lin(argPtr(0)) + 2)) << 16));
         t = *localtime(&tt);
      }
      else t = getTm(argPtr(0));
      char b[64];
      strftime(b, sizeof b, "%a %b %d %H:%M:%S %Y\n", &t);
      FarPtr p{D_TIMESTR, DATA_SEG};
      writeStr(p, b);
      retPtr(p);
      return true;
   }
   if(fn == "strftime")
   {
      /* args: char *a (0), size_t b (4), char *c (6), struct tm *d (10) */
      unsigned max = arg16(4);
      struct tm t = getTm(argPtr(10));
      char b[512];
      size_t n = strftime(b, sizeof b, readStr(argPtr(6), 256).c_str(), &t);
      if(n >= max) n = 0;
      b[n] = 0;
      if(n) writeStr(argPtr(0), b);
      ret16(uint16_t(n));
      return true;
   }
   if(fn == "sleep")  { pbx_delay(arg32(0) * 1000); return true; }
   if(fn == "usleep") { pbx_delay(arg32(0) / 1000); return true; }
   if(fn == "msleep") { pbx_delay(arg32(0)); return true; }

   /* ---- directory search (struct find_t, 43 bytes) ---- */
   if(fn == "dos_findfirst" || fn == "dos_findnext")
   {
      static DOSFileData ff;
      static bool active = false;
      FarPtr ft;
      int r;
      if(fn == "dos_findfirst")
      {
         if(active) FIND_END(&ff);
         ft = argPtr(6);
         r = FIND_FIRST(hostPath(argPtr(0)).c_str(), arg16(4), &ff);
         active = (r == 0);
      }
      else
      {
         ft = argPtr(0);
         r = active ? FIND_NEXT(&ff) : -1;
         if(r) { if(active) FIND_END(&ff); active = false; }
      }
      if(r == 0)
      {
         putFindData(lin(ft), ff);
      }
      ret16(r ? 18 : 0);   /* ENOFILE-style error code as DOS returns */
      return true;
   }

   /* ---- BBS: screen and keyboard ---- */
   if(fn == "SetColor")     { bbs.out(std::string(1, char(arg16(0)))); return true; }
   if(fn == "SetFullColor") { bbs.fullColor(uint8_t(arg16(0))); return true; }
   if(fn == "GotoXY")       { bbs.gotoXY(int16_t(arg16(0)), int16_t(arg16(2))); return true; }
   if(fn == "ClrEol")       { bbs.clrEol(); return true; }
   if(fn == "WaitKey")      { ret16(uint8_t(bbs.waitKey())); return true; }
   if(fn == "WaitKeys")     { ret16(uint8_t(bbs.waitKeys(readStr(argPtr(0), 256)))); return true; }
   if(fn == "PeekChar")     { ret16(uint8_t(bbs.peekChar())); return true; }
   if(fn == "ScanKey")      { ret16(bbs.scanKey()); return true; }
   if(fn == "Ask")          { ret16(bbs.ask(arg16(0) & 0xFF) ? 1 : 0); return true; }
   if(fn == "Input")
   {
      int len = int16_t(arg16(4));
      std::string s = bbs.input(len, int16_t(arg16(6)));
      if(int(s.size()) > len) s.resize(len);
      writeStr(argPtr(0), s);
      return true;
   }
   if(fn == "IO_Carrier")   { ret16(bbs.carrier() ? 1 : 0); return true; }
   if(fn == "IO_ByteReady") { ret16(bbs.byteReady() ? 1 : 0); return true; }
   if(fn == "IO_ReadByte")  { ret16(uint16_t(bbs.readByte())); return true; }
   if(fn == "IO_SendBlock")
   {
      unsigned n = arg16(4);
      std::string t(n, '\0');
      readBytes(argPtr(0), &t[0], n);
      bbs.out(t);
      ret16(uint16_t(n));
      return true;
   }
   if(fn == "IO_ReadBlock")
   {
      unsigned n = arg16(4), got = 0;
      while(got < n && bbs.byteReady())
      {
         int c = bbs.readByte();
         if(c < 0) break;
         mem.setb(lin(argPtr(0)) + got++, uint8_t(c));
      }
      ret16(uint16_t(got));
      return true;
   }
   if(fn == "IO_StartBreak" || fn == "IO_StopBreak" || fn == "IO_DTR") return true;
   if(fn == "IO_SendByte")  { bbs.out(std::string(1, char(arg16(0)))); ret16(1); return true; }
   if(fn == "IO_BufEmpty")  { ret16(1); return true; }
   if(fn == "ExternalInput"){ ret16(0); return true; }
   if(fn == "LocalDisplay" || fn == "RemoteDisplay") { ret16(1); return true; }
   if(fn == "RIP" || fn == "ShowRIPscrip") { ret16(0); return true; }
   if(fn == "EnableStop" || fn == "DisableStop" || fn == "InitLineCounter" ||
      fn == "ResetInactivity" || fn == "AdjustTime" || fn == "SuspendTimer" || fn == "RestartTimer")
      return true;
   if(fn == "Stopped" || fn == "LineCounter") { ret16(fn == "LineCounter" ? 1 : 0); return true; }

   /* ---- BBS: session ---- */
   if(fn == "Log")
   {
      std::string s = format(readStr(argPtr(2)), linear(cpu.s[Cpu::SS], uint16_t(argBase() + 6)));
      bbs.log(int16_t(arg16(0)), s);
      return true;
   }
   if(fn == "HangUp")       { bbs.hangUp(); cpu.stop(); err = "PEX hung up"; return false; }
   if(fn == "MenuFunction") { bbs.menuFunction(int16_t(arg16(0)), readStr(argPtr(2), 256)); return true; }
   if(fn == "TimeLeft")     { ret16(uint16_t(bbs.timeLeft())); return true; }
   if(fn == "TimeOnline")   { ret16(uint16_t(bbs.timeOnline())); return true; }
   if(fn == "AddTime")      { bbs.addTime(int16_t(arg16(0))); return true; }
   if(fn == "TimeUntilEvent") { ret16(0x7FFF); return true; }
   if(fn == "ErrorLevel")   { ret16(0); return true; }
   if(fn == "InstallHandler")
   {
      int h = int16_t(arg16(0));
      if(h >= 0 && h < 8) handlers[h].push_back(argPtr(2));
      ret16(1);
      return true;
   }
   if(fn == "RemoveHandler") return true;
   if(fn == "CheckAccess")
   {
      uint16_t level = arg16(0);
      uint32_t need  = arg32(2);
      uint32_t d = linear(DATA_SEG, D_USER);
      uint16_t ulevel = mem.w(d + offsetof(PB2_USER_REC, level));
      uint32_t have = mem.w(d + offsetof(PB2_USER_REC, aFlags)) |
                      (uint32_t(mem.w(d + offsetof(PB2_USER_REC, aFlags) + 2)) << 16);
      ret16(ulevel >= level && (have & need) == need ? 1 : 0);
      return true;
   }
   if(fn == "ParseStringVars")
   {
      std::string s = readStr(argPtr(0));
      int max = int16_t(arg16(8));
      if(max >= 0 && int(s.size()) > max) s.resize(max);
      writeStr(argPtr(4), s);
      return true;
   }

   /* ---- BBS: users ---- */
   if(fn == "ReadUser" || fn == "SetUser")
   {
      long recno = int32_t(fn == "ReadUser" ? arg32(4) : arg32(0));
      uint8_t rec[1331];
      bool ok = bbs.readUser(recno, rec);
      if(trace) fprintf(stderr, "[pex]    %s(%ld) -> %s \"%.35s\"\n", fn.c_str(), recno, ok ? "ok" : "failed", ok ? (char *)rec + offsetof(PB2_USER_REC, name) : "");
      if(ok)
      {
         int32_t r = int32_t(recno);
         memcpy(rec + offsetof(PB2_USER_REC, record), &r, 4);
         if(fn == "ReadUser") writeBytes(argPtr(0), rec, sizeof rec);
         else
         {
            writeBytes(FarPtr{D_USER, DATA_SEG}, rec, sizeof rec);
            userRecNr = recno;
            mem.setw(pexInfo.dataTable.linear() + 3 * 4, uint16_t(recno));
            mem.setw(pexInfo.dataTable.linear() + 3 * 4 + 2, uint16_t(uint32_t(recno) >> 16));
         }
      }
      ret16(ok ? 1 : 0);
      return true;
   }
   if(fn == "WriteUser")
   {
      uint8_t rec[1331];
      readBytes(argPtr(0), rec, sizeof rec);
      bbs.writeUser(rec);
      return true;
   }

   /* ---- BBS: file areas (raw records from FILECFG.PRO; FileArea isn't
      ported yet) ---- */
   if(fn == "ReadFileArea" || fn == "NumFileAreas")
   {
      FILE *f = fopen(bbs.mapPath(sysPath + "FILECFG.PRO").c_str(), "rb");
      std::vector<uint8_t> rec(sizeof(PB2_FILEAREA));
      int count = 0, high = 0;
      bool found = false;
      int want = fn == "ReadFileArea" ? int16_t(arg16(0)) : -1;
      while(f && fread(rec.data(), rec.size(), 1, f) == 1)
      {
         count++;
         bool used = rec[offsetof(PB2_FILEAREA, name)] != 0;
         if(used) high = count;
         if(count == want && used) { writeBytes(argPtr(2), rec.data(), rec.size()); found = true; break; }
      }
      if(f) fclose(f);
      if(fn == "ReadFileArea") ret16(found ? 0 : uint16_t(-1));
      else                     ret16(uint16_t(high));
      return true;
   }

   /* ---- DOS / BIOS calls ---- */
   if(fn == "int86" || fn == "int86x" || fn == "intdos" || fn == "intdosx")
   {
      if(!callInt86(slot)) return false;
      if(exited) cpu.stop();
      return true;
   }

   /* ---- message bases (ported 2.22 code) ---- */
   if(messageFunction(fn))
      return err.empty();

   /* ---- .INI files ---- */
   if(fn == "GetIniVar")
   {
      int max = int16_t(arg16(12));
      char buf[256] = "";
      bool ok = max > 0 && get_ini_var(readStr(argPtr(0)).c_str(), readStr(argPtr(4)).c_str(), buf, max < 256 ? max : 256);
      if(max > 0) writeStr(argPtr(8), buf);
      ret16(ok ? 1 : 0);
      return true;
   }
   if(fn == "SetIniVar")
   {
      ret16(set_ini_var(readStr(argPtr(0)).c_str(), readStr(argPtr(4)).c_str(), readStr(argPtr(8)).c_str()) ? 1 : 0);
      return true;
   }

   /* ---- not there yet ---- */
   return unimplemented(slot);
}

} // namespace pex
