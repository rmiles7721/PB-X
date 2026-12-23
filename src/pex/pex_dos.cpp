/*
 * pex_dos.cpp - the BIOS and DOS services a PEX may ask for directly,
 *               through int86()/intdos() or a raw INT instruction
 *
 * Under ProBoard a PEX ran on real DOS, so it could call anything.  PB-X
 * emulates the services PEX files actually use; anything else stops the
 * PEX with a message naming the service, so missing pieces are obvious.
 *
 * Screen output through the BIOS or DOS (INT 10h, INT 29h, INT 21h to
 * the console) only ever reached the sysop's local screen under
 * ProBoard - callers never saw it - so PB-X accepts it and drops it.
 */
#include "pex_host.h"

#include <cctype>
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

namespace pex {

static std::string
hex(unsigned v, int digits = 2)
{
   char b[16];
   snprintf(b, sizeof b, "%0*X", digits, v);
   return b;
}

/* ------------------------------------------------------------------ */
/* int86 / int86x / intdos / intdosx                                   */
/* ------------------------------------------------------------------ */

/* Borland: union REGS = { ax,bx,cx,dx,si,di,cflag,flags } (16 bytes),
            struct SREGS = { es,cs,ss,ds } */
bool
PexHost::callInt86(int slot)
{
   std::string fn = functionName(slot);
   bool isDos = fn.compare(0, 6, "intdos") == 0;
   bool withSregs = fn.back() == 'x';

   int o = 0;
   uint8_t n = 0x21;
   if(!isDos) { n = uint8_t(arg16(0)); o = 2; }

   FarPtr in = argPtr(o), out = argPtr(o + 4);
   FarPtr sr = withSregs ? argPtr(o + 8) : FarPtr();

   DosRegs r;
   uint32_t a = lin(in);
   r.ax = mem.w(a);      r.bx = mem.w(a + 2);  r.cx = mem.w(a + 4);
   r.dx = mem.w(a + 6);  r.si = mem.w(a + 8);  r.di = mem.w(a + 10);
   /* without SREGS, DOS pointers were relative to ProBoard's own DS -
      PEX code can only have meant its own data, so use the caller's DS */
   r.ds = r.es = cpu.s[Cpu::DS];
   if(withSregs) { r.es = mem.w(lin(sr)); r.ds = mem.w(lin(sr) + 6); }

   if(!interrupt(n, r)) return false;

   a = lin(out);
   mem.setw(a, r.ax);      mem.setw(a + 2, r.bx);  mem.setw(a + 4, r.cx);
   mem.setw(a + 6, r.dx);  mem.setw(a + 8, r.si);  mem.setw(a + 10, r.di);
   mem.setw(a + 12, r.cf ? 1 : 0);
   mem.setw(a + 14, uint16_t(0x0002 | (r.cf ? Cpu::CF : 0) | (r.zf ? Cpu::ZF : 0)));
   if(withSregs) { mem.setw(lin(sr), r.es); mem.setw(lin(sr) + 6, r.ds); }

   ret16(r.ax);
   return true;
}

/* ------------------------------------------------------------------ */
/* INT n                                                               */
/* ------------------------------------------------------------------ */

bool
PexHost::interrupt(uint8_t n, DosRegs& r)
{
   if(trace)
      fprintf(stderr, "[pex] INT %02Xh AX=%04X BX=%04X CX=%04X DX=%04X\n", n, r.ax, r.bx, r.cx, r.dx);

   switch(n)
   {
      case 0x10:   /* video BIOS: local screen only */
         switch(r.ah())
         {
            case 0x00: case 0x01: case 0x05: case 0x06: case 0x07:
            case 0x09: case 0x0A: case 0x0B: case 0x0E: case 0x10:
               return true;
            case 0x02: curX = r.dl() + 1; curY = r.dh() + 1; return true;
            case 0x03:
            {
               /* the real cursor of the screen the caller sees, so programs that
                  compare it with where they want it (_FSED) move it when needed */
               int x, y;
               if(bbs.cursorPos(x, y)) { curX = x; curY = y; }
               r.dx = uint16_t(((curY - 1) << 8) | (curX - 1)); r.cx = 0x0607;
               return true;
            }
            case 0x08: r.ax = 0x0720; return true;                    /* space, grey */
            case 0x0F: r.ax = 0x5003; r.bx &= 0x00FF; return true;    /* 80x25 colour */
            case 0x11: if(r.al() == 0x30) { r.cx = 16; r.dx = 24; } return true;
            case 0x12: return true;                                    /* EGA info: leave BL */
            case 0x1A: if(r.al() == 0) { r.setAL(0x1A); r.bx = 0x0008; } return true;
            case 0xFE: case 0xFF: return true;   /* TopView/DESQview video buffer: not present */
         }
         break;

      case 0x16:   /* keyboard BIOS: the sysop's local keyboard */
         switch(r.ah())
         {
            case 0x00: case 0x10: r.ax = bbs.localKey(); return true;
            case 0x01: case 0x11:
               if(bbs.localKeyReady()) { r.zf = false; r.ax = bbs.localKey(); }
               else                    { r.zf = true; }
               return true;
            case 0x02: case 0x12: r.ax &= 0xFF00; return true;        /* no shift keys */
            case 0x05: r.setAL(0); return true;                       /* stuff key: accepted */
         }
         break;

      case 0x1A:   /* clock: ticks since midnight */
         if(r.ah() == 0x00)
         {
            time_t now = time(nullptr);
            struct tm t = *localtime(&now);
            uint32_t secs = uint32_t(t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec);
            uint32_t ticks = uint32_t(secs * 18.2065);
            r.cx = uint16_t(ticks >> 16); r.dx = uint16_t(ticks); r.setAL(0);
            return true;
         }
         break;

      case 0x15:   /* DESQview / OS/2 / Windows time slicing */
         if(r.ax == 0x1000) return true;                               /* give up time slice */
         if(r.ax == 0x2B01) return true;                               /* DESQview check: absent */
         r.cf = true; r.setAH(0x86);
         return true;

      case 0x28: return true;                                          /* DOS idle */
      case 0x29: return true;                                          /* fast console output */
      case 0x2F:                                                       /* multiplex */
         if(r.ax == 0x1680) { r.setAL(0x80); return true; }           /* release time slice: no */
         r.setAL(0);
         return true;
      case 0x33: r.ax = 0; return true;                                /* no mouse */
      case 0x21: return int21(r);
   }

   err = "PEX called INT " + hex(n) + "h function AX=" + hex(r.ax, 4) +
         "h, which PB-X does not emulate yet";
   return false;
}

/* ------------------------------------------------------------------ */
/* INT 21h                                                             */
/* ------------------------------------------------------------------ */

bool
PexHost::int21(DosRegs& r)
{
   FarPtr dsdx{r.dx, r.ds};
   auto fail = [&](uint16_t code) { r.cf = true; r.ax = code; return true; };

   switch(r.ah())
   {
      case 0x02: case 0x09: return true;                               /* console output: local */
      case 0x06: if(r.dl() == 0xFF) { r.zf = true; r.setAL(0); } return true;
      case 0x0B: r.setAL(0); return true;                              /* no key at stdin */
      case 0x0E: r.setAL(26); return true;                             /* select drive */
      case 0x19: r.setAL(2); return true;                              /* current drive = C: */
      case 0x1A: dta = dsdx; return true;
      case 0x2F: r.es = dta.seg; r.bx = dta.off; return true;
      case 0x25: vectors[r.al()] = (uint32_t(r.ds) << 16) | r.dx; return true;
      case 0x35: r.es = uint16_t(vectors[r.al()] >> 16); r.bx = uint16_t(vectors[r.al()]); return true;
      case 0x2A:
      {
         time_t now = time(nullptr); struct tm t = *localtime(&now);
         r.cx = uint16_t(t.tm_year + 1900); r.dx = uint16_t(((t.tm_mon + 1) << 8) | t.tm_mday);
         r.setAL(uint8_t(t.tm_wday));
         return true;
      }
      case 0x2C:
      {
         time_t now = time(nullptr); struct tm t = *localtime(&now);
         r.cx = uint16_t((t.tm_hour << 8) | t.tm_min); r.dx = uint16_t(t.tm_sec << 8);
         return true;
      }
      case 0x2B: case 0x2D: r.setAL(0); return true;                  /* set date/time: ignore */
      case 0x30: r.ax = 0x0005; r.bx = 0; r.cx = 0; return true;       /* DOS 5.0 */
      case 0x33: if(r.al() == 0) r.dx &= 0xFF00; return true;          /* Ctrl-Break off */
      case 0x36: r.ax = 64; r.bx = 0xFFFF; r.cx = 512; r.dx = 0xFFFF; return true;  /* plenty free */
      case 0x62: r.bx = LOAD_SEG - 0x10; return true;                  /* PSP */
      case 0x44:                                                       /* IOCTL */
         if(r.al() == 0x00) { r.dx = (r.bx <= 4) ? 0x80D3 : 0x0000; r.cf = false; return true; }
         if(r.al() == 0x01 || r.al() == 0x08) { r.ax = 0; r.cf = false; return true; }
         break;

      case 0x47:                                                       /* get current directory */
      {
         std::string d = myPath.empty() ? sysPath : myPath;   /* "C:\PB\NODE1\" -> "PB\NODE1" */
         if(d.size() > 3 && d[1] == ':') d = d.substr(3);
         while(!d.empty() && d.back() == '\\') d.pop_back();
         writeStr(FarPtr{r.si, r.ds}, d);
         r.cf = false;
         return true;
      }
      case 0x3B: r.cf = false; return true;                            /* chdir: stay put */

      case 0x39: r.cf = pbx_mkdir(hostPathStr(readStr(dsdx)).c_str()) != 0; if(r.cf) r.ax = 5; return true;
      case 0x3A: r.cf = ::rmdir(hostPathStr(readStr(dsdx)).c_str()) != 0; if(r.cf) r.ax = 5; return true;
      case 0x41: r.cf = ::remove(hostPathStr(readStr(dsdx)).c_str()) != 0; if(r.cf) r.ax = 2; return true;
      case 0x56:
         r.cf = ::rename(hostPathStr(readStr(dsdx)).c_str(),
                         hostPathStr(readStr(FarPtr{r.di, r.es})).c_str()) != 0;
         if(r.cf) r.ax = 5;
         return true;
      case 0x43:
      {
         struct stat st;
         if(stat(hostPathStr(readStr(dsdx)).c_str(), &st)) return fail(2);
         if(r.al() == 0) r.cx = (st.st_mode & S_IFDIR) ? 0x10 : 0x20;
         r.cf = false;
         return true;
      }

      case 0x3C: case 0x3D: case 0x5B:                                 /* create / open */
      {
         std::string p = hostPathStr(readStr(dsdx));
         int flags;
         if(r.ah() == 0x3D)
            flags = (r.al() & 3) == 0 ? O_RDONLY : (r.al() & 3) == 1 ? O_WRONLY : O_RDWR;
         else
            flags = O_RDWR | O_CREAT | (r.ah() == 0x5B ? O_EXCL : O_TRUNC);
#ifdef O_BINARY
         flags |= O_BINARY;
#endif
         int h = ::open(p.c_str(), flags, 0666);
         if(h < 0) return fail(r.ah() == 0x3D ? 2 : 5);
         int id = nextFd++;
         fds[id] = h;
         r.ax = uint16_t(id); r.cf = false;
         return true;
      }
      case 0x3E:
      {
         auto it = fds.find(r.bx);
         if(it == fds.end()) { r.cf = r.bx > 4; return true; }
         ::close(it->second); fds.erase(it); r.cf = false;
         return true;
      }
      case 0x3F: case 0x40:
      {
         if(r.bx <= 4 && fds.find(r.bx) == fds.end())                 /* std devices */
         {
            if(r.ah() == 0x3F) r.ax = 0; /* nothing typed at the local console */
            r.cf = false;
            return true;
         }
         auto it = fds.find(r.bx);
         if(it == fds.end()) return fail(6);
         std::vector<uint8_t> t(r.cx);
         int k;
         if(r.ah() == 0x3F) { k = int(::read(it->second, t.data(), r.cx)); if(k > 0) writeBytes(dsdx, t.data(), k); }
         else               { readBytes(dsdx, t.data(), r.cx); k = int(::write(it->second, t.data(), r.cx)); }
         if(k < 0) return fail(5);
         r.ax = uint16_t(k); r.cf = false;
         return true;
      }
      case 0x42:
      {
         auto it = fds.find(r.bx);
         if(it == fds.end()) return fail(6);
         long pos = ::lseek(it->second, int32_t((uint32_t(r.cx) << 16) | r.dx), r.al());
         if(pos < 0) return fail(25);
         r.dx = uint16_t(uint32_t(pos) >> 16); r.ax = uint16_t(pos); r.cf = false;
         return true;
      }

      case 0x4E: return dosFind(r, true);
      case 0x4F: return dosFind(r, false);

      case 0x48:                                                       /* allocate memory */
      {
         FarPtr p = hmalloc(uint32_t(r.bx) * 16);
         if(p.null()) { r.bx = 0; return fail(8); }
         r.ax = p.seg; r.cf = false;
         return true;
      }
      case 0x49: hfree(FarPtr{0, r.es}); r.cf = false; return true;

      case 0x4C:                                                       /* exit */
         exitCode = r.al();
         exited = true;
         return true;
   }

   err = "PEX called DOS (INT 21h) function " + hex(r.ah()) + "h (AX=" + hex(r.ax, 4) +
         "h), which PB-X does not emulate yet";
   return false;
}

/* INT 21h/4Eh, 4Fh: find first/next into the DTA */
bool
PexHost::dosFind(DosRegs& r, bool first)
{
   static DOSFileData ff;
   static bool active = false;
   int res;

   if(first)
   {
      if(active) FIND_END(&ff);
      res = FIND_FIRST(hostPathStr(readStr(FarPtr{r.dx, r.ds})).c_str(), r.cx, &ff);
      active = (res == 0);
   }
   else
   {
      res = active ? FIND_NEXT(&ff) : -1;
      if(res) { if(active) FIND_END(&ff); active = false; }
   }

   if(res) { r.cf = true; r.ax = 18; return true; }   /* no more files */

   putFindData(lin(dta), ff);
   r.cf = false;
   return true;
}

/* ------------------------------------------------------------------ */
/* Port I/O                                                            */
/* ------------------------------------------------------------------ */

/* Old DOS programs probe the video hardware directly to find out which
   adapter is fitted.  PB-X answers like a colour VGA: the colour CRTC
   (3D4h/3D5h) keeps what is written to it, the monochrome one (3B4h/
   3B5h) is absent, and the status port (3DAh) toggles the retrace bits.
   Anything else reads as FFh (nothing there) and writes are ignored -
   under ProBoard none of this ever reached the caller anyway. */
uint8_t
PexHost::portIn(uint16_t port)
{
   switch(port)
   {
      case 0x3D4: return crtcIndex;
      case 0x3D5: return crtc[crtcIndex & 31];
      case 0x3DA: attrToggle ^= 0x09; return attrToggle;
      case 0x3CC: return 0x67;                     /* misc output: colour */
   }
   if(trace) fprintf(stderr, "[pex] IN %04Xh\n", port);
   return 0xFF;
}

void
PexHost::portOut(uint16_t port, uint8_t v)
{
   switch(port)
   {
      case 0x3D4: crtcIndex = v; return;
      case 0x3D5: crtc[crtcIndex & 31] = v; return;
   }
   if(trace) fprintf(stderr, "[pex] OUT %04Xh,%02Xh\n", port, v);
}

} // namespace pex
