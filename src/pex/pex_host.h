/*
 * pex_host.h - runs ProBoard 2.x PEX files on the built-in x86 CPU
 *
 * PexHost loads a PEX, fills its function table (the 229 ProBoard
 * functions) and data table (CurUser, Config, NodeNumber, ...), and runs
 * its main().  Every function call from the PEX lands in PexHost, which
 * does the C-library work itself and passes BBS work (output, input,
 * logging, user records) to a PexBBS object supplied by the caller.
 *
 * Memory map of the emulated 1 MB:
 *   1000:0000  the PEX image
 *   6000:0000  host data: user record, config, strings, FILE blocks
 *   7000:0000  stack used while the PEX runs
 *   8000-EFFF  heap for malloc()
 *   F000:xxxx  "host" segment: a far call to F000:n is function slot n
 */
#ifndef PEX_HOST__H
#define PEX_HOST__H

#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "cpu86.h"

namespace pex {

/* What the BBS provides to a running PEX.  Defaults do the least
   surprising thing so a test harness only overrides what it needs. */
class PexBBS
{
public:
   virtual ~PexBBS() {}

   /* --- screen / keyboard ------------------------------------------ */
   virtual void        out(const std::string& text) = 0;  /* raw PB text */
   virtual void        fullColor(uint8_t attr)      { (void)attr; }
   virtual void        gotoXY(int x, int y)         { (void)x; (void)y; }
   virtual void        clrEol()                     {}
   virtual char        waitKey()                    = 0;
   virtual char        waitKeys(const std::string& allowed);
   virtual char        peekChar()                   { return 0; }
   virtual uint16_t    scanKey()                    { return 0; }
   virtual std::string input(int maxLen, int method) = 0;
   virtual bool        ask(bool def)                { return def; }
   virtual bool        carrier()                    { return true; }

   /* --- session ----------------------------------------------------- */
   virtual void        log(int level, const std::string& text) { (void)level; (void)text; }
   virtual void        hangUp()                     {}
   virtual void        menuFunction(int func, const std::string& data);
   virtual int         timeLeft()                   { return 60; }
   virtual int         timeOnline()                 { return 0; }
   virtual void        addTime(int minutes)         { (void)minutes; }

   /* --- files: map a DOS path ("C:\PB\USERS.BBS") to a host path ---- */
   virtual std::string mapPath(const std::string& dosPath) = 0;

   /* --- user file: 1331-byte ProBoard user records ------------------ */
   virtual bool        readUser(long recno, uint8_t *rec1331)  { (void)recno; (void)rec1331; return false; }
   virtual void        writeUser(const uint8_t *rec1331)       { (void)rec1331; }
};

class PexHost
{
public:
   /* Segment layout (see top of file) */
   enum : uint16_t { LOAD_SEG = 0x1000, DATA_SEG = 0x6000, STACK_SEG = 0x7000,
                     HEAP_SEG = 0x8000, HEAP_END = 0xF000, HOST_SEG = 0xF000 };

   /* Offsets of the host data inside DATA_SEG */
   enum : uint16_t { D_USER = 0x0000, D_CONFIG = 0x0600, D_LOGIN_DATE = 0x0E00,
                     D_LOGIN_TIME = 0x0E04, D_LIMITS = 0x0E10, D_CURMENU = 0x1300,
                     D_FIRSTNAME = 0x1310, D_LASTUSER = 0x1340, D_MYPATH = 0x1370,
                     D_SYSPATH = 0x13C0, D_PAGEREASON = 0x1410, D_NUMYELLS = 0x1460,
                     D_TM = 0x1480, D_TIMESTR = 0x14A0, D_ENVSTR = 0x14C0,
                     D_FILES = 0x1600, D_FORM = 0x2000, D_ARGV = 0x3000 };
   enum { MAX_FILES = 40, FILE_SIZE = 20, NUM_FUNCTIONS = 229 };

   explicit PexHost(PexBBS& bbs);
   ~PexHost();

   /* --- data the PEX sees (fill these before run()) ----------------- */
   uint8_t      user[1331]   = {0};    /* CurUser                       */
   uint8_t      config[2000] = {0};    /* Config (CONFIG.PRO)           */
   std::vector<uint8_t> limits;        /* LIMITS.PRO records (28 bytes) */
   long         userRecNr    = 0;
   long         numUsers     = 0;
   int          nodeNumber   = 1;
   int          baud         = 0;      /* 0 = local                     */
   std::string  curMenu      = "TOP";
   std::string  firstName, lastCaller;
   std::string  myPath;               /* DOS path of the PEX, "C:\PB\PEX\" */
   std::string  sysPath;              /* DOS path of ProBoard, "C:\PB\"     */
   std::string  pageReason;
   uint16_t     version      = 0x0222;
   bool         trace        = false;  /* print every call to stderr    */

   /* Load the PEX; false + error() on failure. */
   bool         load(const std::string& path);

   /* Run main(argc, argv) with argv[0] = PEX name.  Returns main()'s
      result, or -1 with error() set. */
   int          run(const std::vector<std::string>& args);

   /* Run the static destructors (call once, before unloading) */
   void         unload();

   const std::string& error() const { return err; }
   const Pex&         info()  const { return pexInfo; }
   uint64_t           instructions() const { return cpu.executed; }

   /* Slot -> function name (for messages) */
   static const char* functionName(int slot);

private:
   PexBBS&  bbs;
   Memory   mem;
   Cpu      cpu;
   Pex      pexInfo;
   std::string err;
   bool     loaded = false;

   /* stdio emulation */
   std::vector<FILE*> files;           /* index = FILE block number     */
   std::map<int, int> fds;             /* PEX handle -> host fd         */
   int      nextFd = 5;

   /* heap */
   std::map<uint32_t, uint32_t> blocks; /* linear address -> size        */
   uint32_t heapTop;

   /* misc state */
   uint32_t strtokNext = 0;
   int      formIndex  = 0;
   uint32_t randSeed   = 1;
   std::vector<FarPtr> handlers[8];

   bool     callFar(FarPtr target, uint64_t limit = 2000000000ULL);
   void     syncIn();                  /* host data -> emulated memory  */
   void     syncOut();                 /* emulated memory -> host data  */

   bool     hostCall(uint16_t slot);
   bool     dispatch(int slot);
   bool     unimplemented(int slot);

   /* argument access: args start after the stub return (4 bytes) and
      the dummy 'long' ProBoard puts first (4 bytes) */
   uint16_t argBase() const { return uint16_t(cpu.r[Cpu::SP] + 8); }
   uint16_t arg16(int byteOffset) const;
   uint32_t arg32(int byteOffset) const;
   FarPtr   argPtr(int byteOffset) const;

   void     ret16(uint16_t v)  { cpu.r[Cpu::AX] = v; }
   void     ret32(uint32_t v)  { cpu.r[Cpu::AX] = uint16_t(v); cpu.r[Cpu::DX] = uint16_t(v >> 16); }
   void     retPtr(FarPtr p)   { cpu.r[Cpu::AX] = p.off; cpu.r[Cpu::DX] = p.seg; }

   /* memory helpers */
   static uint32_t lin(FarPtr p) { return linear(p.seg, p.off); }
   std::string readStr(FarPtr p, size_t max = 65535) const;
   void        writeStr(FarPtr p, const std::string& s);   /* with NUL */
   void        readBytes(FarPtr p, void *dst, size_t n) const;
   void        writeBytes(FarPtr p, const void *src, size_t n);
   static FarPtr add(FarPtr p, uint32_t n);  /* normalised p + n   */
   static FarPtr fromLinear(uint32_t a);

   /* printf family: format 'fmt' with arguments at linear 'args' */
   std::string format(const std::string& fmt, uint32_t args);

   /* heap */
   FarPtr   hmalloc(uint32_t n);
   void     hfree(FarPtr p);

   /* FILE* emulation */
   FarPtr   newFile(FILE *f);
   FILE    *getFile(FarPtr p) const;
   int      fileIndex(FarPtr p) const;
   std::string hostPath(FarPtr dosPath);

   /* struct tm */
   void     putTm(FarPtr dst, const struct tm& t);
   struct tm getTm(FarPtr src) const;
};

} // namespace pex

#endif
