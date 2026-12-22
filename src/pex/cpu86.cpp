/*
 * cpu86.cpp - 16-bit x86 CPU, see cpu86.h
 *
 * Implements the 8086 instruction set plus the 80186/80286 real-mode
 * additions (PUSHA/POPA, PUSH imm, IMUL imm, shifts by imm, ENTER/LEAVE,
 * BOUND).  Port I/O and x87 instructions stop the CPU with an error:
 * PEX files don't use them.  FLAGS bits 12-14 keep their value (as a 386
 * in real mode), bit 15 reads 0; PUSH SP pushes the value before the push.
 */
#include "cpu86.h"

#include <stdio.h>

namespace pex {

static inline uint32_t sext8(uint8_t v) { return uint32_t(int32_t(int8_t(v))) & 0xFFFF; }

void
Cpu::fail(const std::string& why)
{
   char where[64];
   snprintf(where, sizeof where, " at %04X:%04X", s[CS], startIP);
   status = ERROR;
   error  = why + where;
}

/* ------------------------------------------------------------------ */
/* x87 with no coprocessor: the instructions that only look at or set  */
/* up the FPU do nothing (true of an 8086/286 with no 8087/287 fitted) */
/* ------------------------------------------------------------------ */

bool
x87Control(int op, int mod, int reg, int rm)
{
   if(op == 0xDB && mod == 3 && rm <= 4 && reg == 4) return true;   /* FNENI FNDISI FNCLEX FNINIT FSETPM */
   if(op == 0xD9 && mod != 3 && reg >= 4) return true;              /* FLDENV FLDCW FNSTENV FNSTCW */
   if(op == 0xDD && mod != 3 && (reg == 6 || reg == 7)) return true; /* FNSAVE FNSTSW m16 */
   if(op == 0xDF && mod == 3 && reg == 4 && rm == 0) return true;   /* FNSTSW AX */
   return false;
}

/* ------------------------------------------------------------------ */
/* ModR/M                                                              */
/* ------------------------------------------------------------------ */

Cpu::ModRM
Cpu::decodeModRM()
{
   uint8_t b = fetchb();
   ModRM m;
   m.mod = b >> 6;
   m.reg = (b >> 3) & 7;
   m.rm  = b & 7;
   m.seg = 0;
   m.off = 0;

   if(m.mod == 3)
      return m;

   int defSeg = DS;
   uint16_t off = 0;

   switch(m.rm)
   {
      case 0: off = uint16_t(r[BX] + r[SI]); break;
      case 1: off = uint16_t(r[BX] + r[DI]); break;
      case 2: off = uint16_t(r[BP] + r[SI]); defSeg = SS; break;
      case 3: off = uint16_t(r[BP] + r[DI]); defSeg = SS; break;
      case 4: off = r[SI]; break;
      case 5: off = r[DI]; break;
      case 6:
         if(m.mod == 0) off = fetchw();
         else         { off = r[BP]; defSeg = SS; }
         break;
      case 7: off = r[BX]; break;
   }

   if(m.mod == 1)      off = uint16_t(off + sext8(fetchb()));
   else if(m.mod == 2) off = uint16_t(off + fetchw());

   m.off = off;
   m.seg = dataSeg(defSeg);
   return m;
}

/* ------------------------------------------------------------------ */
/* Flags and arithmetic                                                */
/* ------------------------------------------------------------------ */

void
Cpu::setSZP(uint32_t v, bool word)
{
   uint32_t mask = word ? 0xFFFF : 0xFF;
   v &= mask;
   setFlag(ZF, v == 0);
   setFlag(SF, (v & (word ? 0x8000 : 0x80)) != 0);
   uint8_t low = uint8_t(v);
   low ^= low >> 4; low ^= low >> 2; low ^= low >> 1;
   setFlag(PF, !(low & 1));
}

/* op: 0 ADD 1 OR 2 ADC 3 SBB 4 AND 5 SUB 6 XOR 7 CMP */
uint32_t
Cpu::alu(int op, uint32_t a, uint32_t b, bool word)
{
   uint32_t mask = word ? 0xFFFF : 0xFF;
   uint32_t sign = word ? 0x8000 : 0x80;
   uint32_t res  = 0;
   uint32_t c;

   a &= mask; b &= mask;

   switch(op)
   {
      case 0: case 2:                                     /* ADD, ADC */
         c   = (op == 2 && flag(CF)) ? 1 : 0;
         res = a + b + c;
         setFlag(CF, res > mask);
         setFlag(OF, ((a ^ res) & (b ^ res) & sign) != 0);
         setFlag(AF, ((a ^ b ^ res) & 0x10) != 0);
         break;

      case 3: case 5: case 7:                             /* SBB, SUB, CMP */
         c   = (op == 3 && flag(CF)) ? 1 : 0;
         res = a - b - c;
         setFlag(CF, a < b + c);
         setFlag(OF, ((a ^ b) & (a ^ res) & sign) != 0);
         setFlag(AF, ((a ^ b ^ res) & 0x10) != 0);
         break;

      case 1: res = a | b; setFlag(CF, false); setFlag(OF, false); setFlag(AF, false); break;
      case 4: res = a & b; setFlag(CF, false); setFlag(OF, false); setFlag(AF, false); break;
      case 6: res = a ^ b; setFlag(CF, false); setFlag(OF, false); setFlag(AF, false); break;
   }

   res &= mask;
   setSZP(res, word);
   return res;
}

/* op: 0 ROL 1 ROR 2 RCL 3 RCR 4 SHL 5 SHR 6 SAL 7 SAR */
uint32_t
Cpu::shift(int op, uint32_t v, unsigned count, bool word)
{
   unsigned bits = word ? 16 : 8;
   uint32_t mask = word ? 0xFFFF : 0xFF;
   uint32_t sign = word ? 0x8000 : 0x80;

   count &= 0x1F;                       /* 80186+ */
   v &= mask;
   if(count == 0)
      return v;

   bool cf = flag(CF);

   for(unsigned i = 0; i < count; i++)
   {
      switch(op)
      {
         case 0: cf = (v & sign) != 0; v = ((v << 1) | (cf ? 1 : 0)) & mask; break;
         case 1: cf = (v & 1) != 0;    v = (v >> 1) | (cf ? sign : 0);        break;
         case 2: { bool o = (v & sign) != 0; v = ((v << 1) | (cf ? 1 : 0)) & mask; cf = o; break; }
         case 3: { bool o = (v & 1) != 0;    v = (v >> 1) | (cf ? sign : 0);        cf = o; break; }
         case 4: case 6: cf = (v & sign) != 0; v = (v << 1) & mask; break;
         case 5:         cf = (v & 1) != 0;    v = v >> 1;          break;
         case 7:         cf = (v & 1) != 0;    v = (v >> 1) | (v & sign); break;
      }
   }

   setFlag(CF, cf);

   switch(op)
   {
      case 0: case 2: setFlag(OF, (((v & sign) != 0) ^ cf));                  break;
      case 1: case 3: setFlag(OF, (((v ^ (v << 1)) & sign) != 0));            break;
      case 4: case 6: setFlag(OF, (((v & sign) != 0) ^ cf)); setSZP(v, word); break;
      case 5:         setFlag(OF, count == 1 ? false : flag(OF));
                      setSZP(v, word);
                      break;
      case 7:         setFlag(OF, false); setSZP(v, word); break;
   }

   if(op == 5 && count == 1)
   {
      /* OF = high bit of the original operand */
      setFlag(OF, ((v << 1) & sign) != 0 || false);
   }
   (void)bits;
   return v;
}

void
Cpu::group3(const ModRM& m, bool word)
{
   uint32_t v = word ? getRM16(m) : getRM8(m);

   switch(m.reg)
   {
      case 0: case 1:                                      /* TEST imm */
         alu(4, v, word ? fetchw() : fetchb(), word);
         break;

      case 2:                                              /* NOT */
         if(word) setRM16(m, uint16_t(~v)); else setRM8(m, uint8_t(~v));
         break;

      case 3:                                              /* NEG */
      {
         uint32_t res = alu(5, 0, v, word);
         setFlag(CF, (v & (word ? 0xFFFF : 0xFF)) != 0);
         if(word) setRM16(m, uint16_t(res)); else setRM8(m, uint8_t(res));
         break;
      }

      case 4:                                              /* MUL */
         if(word)
         {
            uint32_t res = uint32_t(r[AX]) * v;
            r[AX] = uint16_t(res);
            r[DX] = uint16_t(res >> 16);
            setFlag(CF, r[DX] != 0); setFlag(OF, r[DX] != 0);
         }
         else
         {
            uint16_t res = uint16_t(r8(0) * v);
            r[AX] = res;
            setFlag(CF, (res >> 8) != 0); setFlag(OF, (res >> 8) != 0);
         }
         break;

      case 5:                                              /* IMUL */
         if(word)
         {
            int32_t res = int32_t(int16_t(r[AX])) * int32_t(int16_t(v));
            r[AX] = uint16_t(res);
            r[DX] = uint16_t(uint32_t(res) >> 16);
            bool big = res != int32_t(int16_t(res));
            setFlag(CF, big); setFlag(OF, big);
         }
         else
         {
            int16_t res = int16_t(int8_t(r8(0)) * int8_t(v));
            r[AX] = uint16_t(res);
            bool big = res != int16_t(int8_t(res));
            setFlag(CF, big); setFlag(OF, big);
         }
         break;

      case 6:                                              /* DIV */
         if(v == 0) { interrupt(0); return; }
         if(word)
         {
            uint32_t n = (uint32_t(r[DX]) << 16) | r[AX];
            uint32_t q = n / v;
            if(q > 0xFFFF) { interrupt(0); return; }
            r[DX] = uint16_t(n % v);
            r[AX] = uint16_t(q);
         }
         else
         {
            uint16_t n = r[AX];
            uint16_t q = uint16_t(n / v);
            if(q > 0xFF) { interrupt(0); return; }
            r[AX] = uint16_t(((n % v) << 8) | q);
         }
         break;

      case 7:                                              /* IDIV */
         if(word)
         {
            int16_t d = int16_t(v);
            if(d == 0) { interrupt(0); return; }
            int32_t n = int32_t((uint32_t(r[DX]) << 16) | r[AX]);
            int32_t q = n / d;
            if(q > 32767 || q < -32768) { interrupt(0); return; }
            r[DX] = uint16_t(n % d);
            r[AX] = uint16_t(q);
         }
         else
         {
            int8_t d = int8_t(v);
            if(d == 0) { interrupt(0); return; }
            int16_t n = int16_t(r[AX]);
            int16_t q = int16_t(n / d);
            if(q > 127 || q < -128) { interrupt(0); return; }
            r[AX] = uint16_t((uint8_t(n % d) << 8) | uint8_t(q));
         }
         break;
   }
}

/* ------------------------------------------------------------------ */
/* String instructions                                                 */
/* ------------------------------------------------------------------ */

void
Cpu::stringOp(uint8_t op)
{
   bool     word = op & 1;
   int      step = (word ? 2 : 1) * (flag(DF) ? -1 : 1);
   uint16_t srcSeg = dataSeg(DS);

   for(;;)
   {
      if(repPrefix && r[CX] == 0)
         break;

      switch(op)
      {
         case 0xA4: wb(s[ES], r[DI], rb(srcSeg, r[SI])); r[SI] = uint16_t(r[SI] + step); r[DI] = uint16_t(r[DI] + step); break;
         case 0xA5: ww(s[ES], r[DI], rw(srcSeg, r[SI])); r[SI] = uint16_t(r[SI] + step); r[DI] = uint16_t(r[DI] + step); break;
         case 0xA6: alu(7, rb(srcSeg, r[SI]), rb(s[ES], r[DI]), false); r[SI] = uint16_t(r[SI] + step); r[DI] = uint16_t(r[DI] + step); break;
         case 0xA7: alu(7, rw(srcSeg, r[SI]), rw(s[ES], r[DI]), true);  r[SI] = uint16_t(r[SI] + step); r[DI] = uint16_t(r[DI] + step); break;
         case 0xAA: wb(s[ES], r[DI], r8(0));  r[DI] = uint16_t(r[DI] + step); break;
         case 0xAB: ww(s[ES], r[DI], r[AX]);  r[DI] = uint16_t(r[DI] + step); break;
         case 0xAC: setr8(0, rb(srcSeg, r[SI])); r[SI] = uint16_t(r[SI] + step); break;
         case 0xAD: r[AX] = rw(srcSeg, r[SI]);   r[SI] = uint16_t(r[SI] + step); break;
         case 0xAE: alu(7, r8(0),  rb(s[ES], r[DI]), false); r[DI] = uint16_t(r[DI] + step); break;
         case 0xAF: alu(7, r[AX],  rw(s[ES], r[DI]), true);  r[DI] = uint16_t(r[DI] + step); break;
      }

      if(!repPrefix)
         break;

      r[CX]--;

      bool compare = (op >= 0xA6 && op <= 0xA7) || op >= 0xAE;
      if(compare)
      {
         if(repPrefix == 0xF3 && !flag(ZF)) break;    /* REPE  */
         if(repPrefix == 0xF2 &&  flag(ZF)) break;    /* REPNE */
      }
   }
}

/* ------------------------------------------------------------------ */
/* Interrupts and calls into the host                                  */
/* ------------------------------------------------------------------ */

void
Cpu::interrupt(uint8_t n)
{
   if(!onInterrupt || !onInterrupt(*this, n))
   {
      char msg[48];
      snprintf(msg, sizeof msg, "unhandled interrupt %02Xh (AH=%02Xh)", n, r8(4));
      fail(msg);
   }
}

void
Cpu::farCall(FarPtr target, uint16_t retSlot)
{
   push(hostSeg);
   push(retSlot);
   s[CS] = target.seg;
   ip    = target.off;
   status = RUNNING;
}

Cpu::Status
Cpu::run(uint64_t maxInstructions)
{
   uint64_t stopAt = executed + maxInstructions;

   while(status == RUNNING)
   {
      if(executed >= stopAt)
      {
         fail("instruction limit reached");
         break;
      }
      step();
   }
   return status;
}

/* ------------------------------------------------------------------ */
/* One instruction                                                     */
/* ------------------------------------------------------------------ */

void
Cpu::step()
{
   /* Calls into the host segment run host code, then return (RETF) */
   if(s[CS] == hostSeg)
   {
      uint16_t slot = ip;
      startIP = ip;

      if(slot == 0xFFFF)                  /* end of a farCall() */
      {
         status = STOPPED;
         return;
      }
      if(!onHostCall || !onHostCall(*this, slot))
      {
         if(status == RUNNING)
         {
            char msg[48];
            snprintf(msg, sizeof msg, "call to unknown host function %04Xh", slot);
            fail(msg);
         }
         return;
      }
      if(status == RUNNING && s[CS] == hostSeg && ip == slot)
      {
         ip    = pop();
         s[CS] = pop();
      }
      executed++;
      return;
   }

   segOverride = -1;
   repPrefix   = 0;
   startIP     = ip;

   uint8_t op;

   for(;;)                                         /* prefixes */
   {
      op = fetchb();
      if(op == 0x26)      segOverride = ES;
      else if(op == 0x2E) segOverride = CS;
      else if(op == 0x36) segOverride = SS;
      else if(op == 0x3E) segOverride = DS;
      else if(op == 0xF2 || op == 0xF3) repPrefix = op;
      else if(op == 0xF0) { /* LOCK: ignore */ }
      else break;
   }

   executed++;

   /* 00-3F: ALU in six forms (plus segment push/pop and BCD) */
   if(op < 0x40 && (op & 7) < 6)
   {
      int  aop  = op >> 3;
      bool word = op & 1;

      switch(op & 7)
      {
         case 0: case 1:                                    /* r/m, reg */
         {
            ModRM m = decodeModRM();
            uint32_t res = alu(aop, word ? getRM16(m) : getRM8(m), word ? r[m.reg] : r8(m.reg), word);
            if(aop != 7) { if(word) setRM16(m, uint16_t(res)); else setRM8(m, uint8_t(res)); }
            return;
         }
         case 2: case 3:                                    /* reg, r/m */
         {
            ModRM m = decodeModRM();
            uint32_t res = alu(aop, word ? r[m.reg] : r8(m.reg), word ? getRM16(m) : getRM8(m), word);
            if(aop != 7) { if(word) r[m.reg] = uint16_t(res); else setr8(m.reg, uint8_t(res)); }
            return;
         }
         case 4:                                            /* AL, imm8 */
         {
            uint32_t res = alu(aop, r8(0), fetchb(), false);
            if(aop != 7) setr8(0, uint8_t(res));
            return;
         }
         case 5:                                            /* AX, imm16 */
         {
            uint32_t res = alu(aop, r[AX], fetchw(), true);
            if(aop != 7) r[AX] = uint16_t(res);
            return;
         }
      }
   }

   switch(op)
   {
      case 0x06: push(s[ES]); return;
      case 0x07: s[ES] = pop(); return;
      case 0x0E: push(s[CS]); return;
      case 0x16: push(s[SS]); return;
      case 0x17: s[SS] = pop(); return;
      case 0x1E: push(s[DS]); return;
      case 0x1F: s[DS] = pop(); return;

      case 0x27: case 0x2F:                                 /* DAA, DAS */
      {
         uint8_t al = r8(0);
         bool cf = flag(CF), af = flag(AF);
         uint8_t old = al;
         if((al & 0x0F) > 9 || af) { al = uint8_t(op == 0x27 ? al + 6 : al - 6); af = true; }
         else af = false;
         if(old > 0x99 || cf) { al = uint8_t(op == 0x27 ? al + 0x60 : al - 0x60); cf = true; }
         else cf = false;
         setr8(0, al);
         setSZP(al, false);
         setFlag(CF, cf); setFlag(AF, af);
         return;
      }

      case 0x37: case 0x3F:                                 /* AAA, AAS */
         if((r8(0) & 0x0F) > 9 || flag(AF))
         {
            if(op == 0x37) { r[AX] = uint16_t(r[AX] + 0x106); }
            else           { setr8(0, uint8_t(r8(0) - 6)); setr8(4, uint8_t(r8(4) - 1)); }
            setFlag(AF, true); setFlag(CF, true);
         }
         else { setFlag(AF, false); setFlag(CF, false); }
         setr8(0, r8(0) & 0x0F);
         return;

      case 0x40: case 0x41: case 0x42: case 0x43:          /* INC r16 */
      case 0x44: case 0x45: case 0x46: case 0x47:
      {
         bool cf = flag(CF);
         r[op & 7] = uint16_t(alu(0, r[op & 7], 1, true));
         setFlag(CF, cf);
         return;
      }
      case 0x48: case 0x49: case 0x4A: case 0x4B:          /* DEC r16 */
      case 0x4C: case 0x4D: case 0x4E: case 0x4F:
      {
         bool cf = flag(CF);
         r[op & 7] = uint16_t(alu(5, r[op & 7], 1, true));
         setFlag(CF, cf);
         return;
      }

      case 0x50: case 0x51: case 0x52: case 0x53:          /* PUSH r16 */
      case 0x54: case 0x55: case 0x56: case 0x57:
         push(r[op & 7]);                                   /* (SP: value before) */
         return;
      case 0x58: case 0x59: case 0x5A: case 0x5B:          /* POP r16 */
      case 0x5C: case 0x5D: case 0x5E: case 0x5F:
         r[op & 7] = pop();
         return;

      case 0x60:                                           /* PUSHA */
      {
         uint16_t sp = r[SP];
         push(r[AX]); push(r[CX]); push(r[DX]); push(r[BX]);
         push(sp);    push(r[BP]); push(r[SI]); push(r[DI]);
         return;
      }
      case 0x61:                                           /* POPA */
         r[DI] = pop(); r[SI] = pop(); r[BP] = pop(); pop();
         r[BX] = pop(); r[DX] = pop(); r[CX] = pop(); r[AX] = pop();
         return;
      case 0x62:                                           /* BOUND */
      {
         ModRM m = decodeModRM();
         int16_t v  = int16_t(r[m.reg]);
         int16_t lo = int16_t(rw(m.seg, m.off));
         int16_t hi = int16_t(rw(m.seg, uint16_t(m.off + 2)));
         if(v < lo || v > hi) interrupt(5);
         return;
      }
      case 0x68: push(fetchw()); return;                   /* PUSH imm16 */
      case 0x6A: push(uint16_t(sext8(fetchb()))); return;  /* PUSH imm8  */
      case 0x69: case 0x6B:                                /* IMUL r, r/m, imm */
      {
         ModRM m = decodeModRM();
         int32_t a = int16_t(getRM16(m));
         int32_t b = (op == 0x69) ? int16_t(fetchw()) : int16_t(sext8(fetchb()));
         int32_t res = a * b;
         r[m.reg] = uint16_t(res);
         bool big = res != int32_t(int16_t(res));
         setFlag(CF, big); setFlag(OF, big);
         return;
      }

      case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
      case 0x78: case 0x79: case 0x7A: case 0x7B: case 0x7C: case 0x7D: case 0x7E: case 0x7F:
      {
         int8_t rel = int8_t(fetchb());
         bool c = false;
         switch((op >> 1) & 7)
         {
            case 0: c = flag(OF); break;
            case 1: c = flag(CF); break;
            case 2: c = flag(ZF); break;
            case 3: c = flag(CF) || flag(ZF); break;
            case 4: c = flag(SF); break;
            case 5: c = flag(PF); break;
            case 6: c = flag(SF) != flag(OF); break;
            case 7: c = flag(ZF) || (flag(SF) != flag(OF)); break;
         }
         if(op & 1) c = !c;
         if(c) ip = uint16_t(ip + rel);
         return;
      }

      case 0x80: case 0x81: case 0x82: case 0x83:          /* group 1 */
      {
         bool word = op & 1;
         ModRM m = decodeModRM();
         uint32_t imm = (op == 0x81) ? fetchw() : (op == 0x83 ? sext8(fetchb()) : fetchb());
         uint32_t res = alu(m.reg, word ? getRM16(m) : getRM8(m), imm, word);
         if(m.reg != 7) { if(word) setRM16(m, uint16_t(res)); else setRM8(m, uint8_t(res)); }
         return;
      }

      case 0x84: { ModRM m = decodeModRM(); alu(4, getRM8(m),  r8(m.reg), false); return; }
      case 0x85: { ModRM m = decodeModRM(); alu(4, getRM16(m), r[m.reg],  true);  return; }
      case 0x86: { ModRM m = decodeModRM(); uint8_t  t = getRM8(m);  setRM8(m, r8(m.reg));  setr8(m.reg, t); return; }
      case 0x87: { ModRM m = decodeModRM(); uint16_t t = getRM16(m); setRM16(m, r[m.reg]);  r[m.reg] = t;    return; }
      case 0x88: { ModRM m = decodeModRM(); setRM8(m, r8(m.reg));  return; }
      case 0x89: { ModRM m = decodeModRM(); setRM16(m, r[m.reg]);  return; }
      case 0x8A: { ModRM m = decodeModRM(); setr8(m.reg, getRM8(m)); return; }
      case 0x8B: { ModRM m = decodeModRM(); r[m.reg] = getRM16(m);   return; }
      case 0x8C: { ModRM m = decodeModRM(); setRM16(m, s[m.reg & 3]); return; }
      case 0x8D: { ModRM m = decodeModRM(); r[m.reg] = m.off; return; }   /* LEA */
      case 0x8E: { ModRM m = decodeModRM(); s[m.reg & 3] = getRM16(m); return; }
      case 0x8F: { ModRM m = decodeModRM(); uint16_t v = pop(); setRM16(m, v); return; }

      case 0x90: return;                                   /* NOP */
      case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97:
      { uint16_t t = r[AX]; r[AX] = r[op & 7]; r[op & 7] = t; return; }

      case 0x98: r[AX] = uint16_t(sext8(r8(0))); return;    /* CBW */
      case 0x99: r[DX] = (r[AX] & 0x8000) ? 0xFFFF : 0; return; /* CWD */
      case 0x9A:                                           /* CALL far */
      {
         uint16_t off = fetchw(), seg = fetchw();
         push(s[CS]); push(ip);
         s[CS] = seg; ip = off;
         return;
      }
      case 0x9B: return;                                   /* WAIT */
      /* PB-X: FLAGS bits 12-14 (IOPL, NT) keep their value as on a 386 in
         real mode, so programs that test for a 386 find one; their 32-bit
         code then runs in libx86emu (pbxdos).  Bit 15 reads 0 (not an 8086). */
      case 0x9C: push(uint16_t((flags & 0x7FD5) | 0x0002)); return;   /* PUSHF */
      case 0x9D: flags = uint16_t((pop() & 0x7FD5) | 0x0002); return;  /* POPF  */
      case 0x9E: flags = uint16_t((flags & 0xFF00) | (r8(4) & 0xD5) | 0x02); return; /* SAHF */
      case 0x9F: setr8(4, uint8_t(flags & 0xFF)); return;  /* LAHF */

      case 0xA0: setr8(0, rb(dataSeg(DS), fetchw())); return;
      case 0xA1: r[AX] = rw(dataSeg(DS), fetchw()); return;
      case 0xA2: wb(dataSeg(DS), fetchw(), r8(0)); return;
      case 0xA3: ww(dataSeg(DS), fetchw(), r[AX]); return;

      case 0xA4: case 0xA5: case 0xA6: case 0xA7:
      case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF:
         stringOp(op);
         return;

      case 0xA8: alu(4, r8(0), fetchb(), false); return;
      case 0xA9: alu(4, r[AX], fetchw(), true);  return;

      case 0xB0: case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7:
         setr8(op & 7, fetchb()); return;
      case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0xBD: case 0xBE: case 0xBF:
         r[op & 7] = fetchw(); return;

      case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3:   /* group 2 */
      {
         bool word = op & 1;
         ModRM m = decodeModRM();
         unsigned count = (op <= 0xC1) ? fetchb() : (op <= 0xD1 ? 1 : r8(1));
         uint32_t res = shift(m.reg, word ? getRM16(m) : getRM8(m), count, word);
         if(word) setRM16(m, uint16_t(res)); else setRM8(m, uint8_t(res));
         return;
      }

      case 0xC2: { uint16_t n = fetchw(); ip = pop(); r[SP] = uint16_t(r[SP] + n); return; }
      case 0xC3: ip = pop(); return;
      case 0xC4: case 0xC5:                                /* LES, LDS */
      {
         ModRM m = decodeModRM();
         r[m.reg] = rw(m.seg, m.off);
         s[op == 0xC4 ? ES : DS] = rw(m.seg, uint16_t(m.off + 2));
         return;
      }
      case 0xC6: { ModRM m = decodeModRM(); setRM8(m, fetchb());  return; }
      case 0xC7: { ModRM m = decodeModRM(); setRM16(m, fetchw()); return; }
      case 0xC8:                                           /* ENTER */
      {
         uint16_t size  = fetchw();
         uint8_t  level = fetchb() & 0x1F;
         push(r[BP]);
         uint16_t frame = r[SP];
         for(int i = 1; i < level; i++)
         {
            r[BP] = uint16_t(r[BP] - 2);
            push(rw(s[SS], r[BP]));
         }
         if(level) push(frame);
         r[BP] = frame;
         r[SP] = uint16_t(r[SP] - size);
         return;
      }
      case 0xC9: r[SP] = r[BP]; r[BP] = pop(); return;     /* LEAVE */
      case 0xCA: { uint16_t n = fetchw(); ip = pop(); s[CS] = pop(); r[SP] = uint16_t(r[SP] + n); return; }
      case 0xCB: ip = pop(); s[CS] = pop(); return;
      case 0xCC: interrupt(3); return;
      case 0xCD: interrupt(fetchb()); return;
      case 0xCE: if(flag(OF)) interrupt(4); return;
      case 0xCF: ip = pop(); s[CS] = pop(); flags = uint16_t((pop() & 0x7FD5) | 0x02); return;

      case 0xD4:                                           /* AAM */
      {
         uint8_t base = fetchb();
         if(!base) { interrupt(0); return; }
         uint8_t al = r8(0);
         setr8(4, uint8_t(al / base)); setr8(0, uint8_t(al % base));
         setSZP(r8(0), false);
         return;
      }
      case 0xD5:                                           /* AAD */
      {
         uint8_t base = fetchb();
         setr8(0, uint8_t(r8(0) + r8(4) * base)); setr8(4, 0);
         setSZP(r8(0), false);
         return;
      }
      case 0xD6: setr8(0, flag(CF) ? 0xFF : 0x00); return; /* SALC */
      case 0xD7: setr8(0, rb(dataSeg(DS), uint16_t(r[BX] + r8(0)))); return; /* XLAT */

      case 0xE0: case 0xE1: case 0xE2: case 0xE3:          /* LOOPNE/LOOPE/LOOP/JCXZ */
      {
         int8_t rel = int8_t(fetchb());
         bool jump;
         if(op == 0xE3) jump = r[CX] == 0;
         else
         {
            r[CX]--;
            jump = r[CX] != 0;
            if(op == 0xE0) jump = jump && !flag(ZF);
            if(op == 0xE1) jump = jump &&  flag(ZF);
         }
         if(jump) ip = uint16_t(ip + rel);
         return;
      }

      case 0xE8: { int16_t rel = int16_t(fetchw()); push(ip); ip = uint16_t(ip + rel); return; }
      case 0xE9: { int16_t rel = int16_t(fetchw()); ip = uint16_t(ip + rel); return; }
      case 0xEA: { uint16_t off = fetchw(), seg = fetchw(); s[CS] = seg; ip = off; return; }
      case 0xEB: { int8_t  rel = int8_t(fetchb());  ip = uint16_t(ip + rel); return; }

      case 0xF4: status = HALTED; return;                  /* HLT */
      case 0xF5: setFlag(CF, !flag(CF)); return;
      case 0xF6: { ModRM m = decodeModRM(); group3(m, false); return; }
      case 0xF7: { ModRM m = decodeModRM(); group3(m, true);  return; }
      case 0xF8: setFlag(CF, false); return;
      case 0xF9: setFlag(CF, true);  return;
      case 0xFA: setFlag(IF, false); return;
      case 0xFB: setFlag(IF, true);  return;
      case 0xFC: setFlag(DF, false); return;
      case 0xFD: setFlag(DF, true);  return;

      case 0xFE:                                           /* group 4 */
      {
         ModRM m = decodeModRM();
         bool cf = flag(CF);
         if(m.reg == 0)      setRM8(m, uint8_t(alu(0, getRM8(m), 1, false)));
         else if(m.reg == 1) setRM8(m, uint8_t(alu(5, getRM8(m), 1, false)));
         else { fail("invalid FE instruction"); return; }
         setFlag(CF, cf);
         return;
      }
      case 0xFF:                                           /* group 5 */
      {
         ModRM m = decodeModRM();
         switch(m.reg)
         {
            case 0: case 1:
            {
               bool cf = flag(CF);
               setRM16(m, uint16_t(alu(m.reg == 0 ? 0 : 5, getRM16(m), 1, true)));
               setFlag(CF, cf);
               return;
            }
            case 2: { uint16_t t = getRM16(m); push(ip); ip = t; return; }
            case 3:
            {
               if(m.mod == 3) { fail("CALL FAR with register operand"); return; }
               uint16_t off = rw(m.seg, m.off), seg = rw(m.seg, uint16_t(m.off + 2));
               push(s[CS]); push(ip);
               s[CS] = seg; ip = off;
               return;
            }
            case 4: ip = getRM16(m); return;
            case 5:
            {
               if(m.mod == 3) { fail("JMP FAR with register operand"); return; }
               uint16_t off = rw(m.seg, m.off), seg = rw(m.seg, uint16_t(m.off + 2));
               s[CS] = seg; ip = off;
               return;
            }
            case 6: push(getRM16(m)); return;
            default: fail("invalid FF instruction"); return;
         }
      }

      case 0xD8: case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xDD: case 0xDE: case 0xDF:
      {
         /* PB-X: no coprocessor fitted.  The control instructions a program
            uses to look for one (FNINIT, FNSTCW, FNSTSW, FLDCW, FNCLEX ...)
            do nothing, as on an 8086/286 without an 8087/287, so it finds
            none and uses its software emulator (Borland/Microsoft INT 34h-3Dh).
            Real arithmetic still stops the CPU (the door goes to DOSBox-X). */
         uint16_t ipStart = uint16_t(ip - 1);
         ModRM m = decodeModRM();
         if(x87Control(op, m.mod, m.reg, m.rm)) return;
         ip = ipStart;
         fail("floating-point (x87) instruction");
         return;
      }

      /* port I/O: handed to the host (onPortIn / onPortOut) */
      case 0xE4: case 0xE5: case 0xEC: case 0xED:
      {
         uint16_t port = (op & 8) ? r[DX] : fetchb();
         if(!onPortIn) { fail("port I/O instruction"); return; }
         if(op & 1) r[AX] = uint16_t(onPortIn(port) | (onPortIn(uint16_t(port + 1)) << 8));
         else       setr8(0, onPortIn(port));
         return;
      }
      case 0xE6: case 0xE7: case 0xEE: case 0xEF:
      {
         uint16_t port = (op & 8) ? r[DX] : fetchb();
         if(!onPortOut) { fail("port I/O instruction"); return; }
         onPortOut(port, uint8_t(r[AX]));
         if(op & 1) onPortOut(uint16_t(port + 1), uint8_t(r[AX] >> 8));
         return;
      }
      case 0x6C: case 0x6D: case 0x6E: case 0x6F:
         fail("string port I/O instruction (INS/OUTS)");
         return;
   }

   char msg[48];
   snprintf(msg, sizeof msg, "unsupported opcode %02Xh", op);
   fail(msg);
}

} // namespace pex
