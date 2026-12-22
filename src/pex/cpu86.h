/*
 * cpu86.h - 16-bit x86 CPU (8086 + 80186/80286 real-mode instructions)
 *
 * Enough of an x86 to run PEX files: they are plain 16-bit real-mode
 * code (Turbo C / Borland C, large model) and never touch hardware, so
 * there is no video, BIOS, timer or I/O port emulation here.
 *
 *   - INT n calls the host's interrupt handler (onInterrupt).
 *   - A far CALL into the "host segment" calls the host (onHostCall)
 *     instead of running code: this is how a PEX's calls through its
 *     function table reach PB-X.  The host function then returns as if
 *     the PEX had executed RETF.
 */
#ifndef PEX_CPU86_H
#define PEX_CPU86_H

#include <stdint.h>
#include <functional>
#include <string>
#include "pex_loader.h"

namespace pex {

class Cpu
{
public:
   explicit Cpu(Memory& m) : mem(m) {}

   /* --- registers ----------------------------------------------- */
   enum { AX, CX, DX, BX, SP, BP, SI, DI };     /* order used by the encoding */
   enum { ES, CS, SS, DS };

   uint16_t r[8] = {0};       /* general registers               */
   uint16_t s[4] = {0};       /* segment registers               */
   uint16_t ip   = 0;
   uint16_t flags = 0x0002;

   enum Flag : uint16_t { CF = 0x0001, PF = 0x0004, AF = 0x0010, ZF = 0x0040,
                          SF = 0x0080, TF = 0x0100, IF = 0x0200, DF = 0x0400, OF = 0x0800 };

   uint8_t  r8(int i) const     { return (i < 4) ? uint8_t(r[i]) : uint8_t(r[i - 4] >> 8); }
   void     setr8(int i, uint8_t v)
   {
      if(i < 4) r[i] = uint16_t((r[i] & 0xFF00) | v);
      else      r[i - 4] = uint16_t((r[i - 4] & 0x00FF) | (v << 8));
   }

   bool  flag(uint16_t f) const   { return (flags & f) != 0; }
   void  setFlag(uint16_t f, bool on) { if(on) flags |= f; else flags &= uint16_t(~f); }

   /* --- memory helpers (segment:offset) ------------------------- */
   uint8_t  rb(uint16_t seg, uint16_t off) const { return mem.b(linear(seg, off)); }
   uint16_t rw(uint16_t seg, uint16_t off) const { return uint16_t(rb(seg, off) | (rb(seg, uint16_t(off + 1)) << 8)); }
   void     wb(uint16_t seg, uint16_t off, uint8_t v)  { mem.setb(linear(seg, off), v); }
   void     ww(uint16_t seg, uint16_t off, uint16_t v) { wb(seg, off, uint8_t(v)); wb(seg, uint16_t(off + 1), uint8_t(v >> 8)); }

   void     push(uint16_t v) { r[SP] = uint16_t(r[SP] - 2); ww(s[SS], r[SP], v); }
   uint16_t pop()            { uint16_t v = rw(s[SS], r[SP]); r[SP] = uint16_t(r[SP] + 2); return v; }

   /* --- host interface ------------------------------------------ */

   /* Segment whose far calls go to the host; slot = offset */
   uint16_t hostSeg = 0xF000;

   /* Called for INT n.  Return false to stop with an error. */
   std::function<bool(Cpu&, uint8_t n)>        onInterrupt;
   /* Called for a far call to hostSeg:offset.  Return false to stop. */
   std::function<bool(Cpu&, uint16_t offset)>  onHostCall;
   /* IN / OUT.  Without them, port I/O stops the CPU with an error. */
   std::function<uint8_t(uint16_t port)>              onPortIn;
   std::function<void(uint16_t port, uint8_t value)>  onPortOut;

   /* --- running ------------------------------------------------- */
   enum Status { RUNNING, HALTED, STOPPED, ERROR };

   Status      status = RUNNING;
   std::string error;              /* why it stopped with ERROR      */
   uint64_t    executed = 0;       /* instructions executed          */

   /* Where the last instruction started (its first prefix byte) */
   uint16_t instrStart() const { return startIP; }

   /* Execute one instruction. */
   void step();

   /* Run until halted/stopped/error, or 'maxInstructions' executed. */
   Status run(uint64_t maxInstructions = 100000000ULL);

   /* Make the CPU stop running (from inside a host callback). */
   void stop() { status = STOPPED; }

   /* Far call into PEX code: pushes a return address into hostSeg at
      'retSlot' and jumps.  When the code returns there, run() stops
      with STOPPED. */
   void farCall(FarPtr target, uint16_t retSlot = 0xFFFF);

private:
   Memory& mem;

   /* instruction decoding state */
   int      segOverride;       /* -1 = none */
   int      repPrefix;         /* 0, 0xF2, 0xF3 */
   uint16_t startIP;

   uint8_t  fetchb()  { return rb(s[CS], ip++); }
   uint16_t fetchw()  { uint16_t v = rw(s[CS], ip); ip = uint16_t(ip + 2); return v; }

   /* ModR/M */
   struct ModRM { int mod, reg, rm; uint16_t seg, off; };
   ModRM decodeModRM();
   uint8_t  getRM8 (const ModRM& m)             { return m.mod == 3 ? r8(m.rm) : rb(m.seg, m.off); }
   uint16_t getRM16(const ModRM& m)             { return m.mod == 3 ? r[m.rm] : rw(m.seg, m.off); }
   void     setRM8 (const ModRM& m, uint8_t v)  { if(m.mod == 3) setr8(m.rm, v); else wb(m.seg, m.off, v); }
   void     setRM16(const ModRM& m, uint16_t v) { if(m.mod == 3) r[m.rm] = v; else ww(m.seg, m.off, v); }
   uint16_t dataSeg(int def) const { return s[segOverride >= 0 ? segOverride : def]; }

   /* arithmetic with flags */
   uint32_t alu(int op, uint32_t a, uint32_t b, bool word);
   void     setSZP(uint32_t v, bool word);
   uint32_t shift(int op, uint32_t v, unsigned count, bool word);
   void     group3(const ModRM& m, bool word);
   void     stringOp(uint8_t op);
   void     interrupt(uint8_t n);
   void     fail(const std::string& why);
};

/* an x87 instruction that does nothing when no coprocessor is fitted */
bool x87Control(int op, int mod, int reg, int rm);

} // namespace pex

#endif
