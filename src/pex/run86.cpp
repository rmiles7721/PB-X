/*
 * run86 - run a small 16-bit DOS program on PB-X's CPU core (for tests)
 *
 * Provides only: INT 21h AH=02h (print DL), AH=09h (print $-string),
 * AH=4Ch (exit).  Usage: run86 PROGRAM.EXE
 */
#include <stdio.h>
#include "cpu86.h"

int main(int argc, char **argv)
{
   if(argc < 2) { printf("usage: run86 PROGRAM.EXE\n"); return 2; }

   const uint16_t psp = 0x0FF0, seg = 0x1000;

   pex::Memory mem;
   pex::Pex p = pex::loadExe(mem, argv[1], seg);
   if(!p.error.empty()) { fprintf(stderr, "%s: %s\n", argv[1], p.error.c_str()); return 2; }

   pex::Cpu cpu(mem);
   cpu.s[pex::Cpu::CS] = uint16_t(p.initCS + seg);
   cpu.ip              = p.initIP;
   cpu.s[pex::Cpu::SS] = uint16_t(p.initSS + seg);
   cpu.r[pex::Cpu::SP] = p.initSP;
   cpu.s[pex::Cpu::DS] = cpu.s[pex::Cpu::ES] = psp;

   int exitCode = 0;

   cpu.onInterrupt = [&](pex::Cpu& c, uint8_t n) -> bool
   {
      if(n != 0x21) return false;
      switch(c.r8(4))
      {
         case 0x02: putchar(c.r8(2)); return true;
         case 0x09:
            for(uint16_t o = c.r[pex::Cpu::DX]; c.rb(c.s[pex::Cpu::DS], o) != '$'; o++)
               putchar(c.rb(c.s[pex::Cpu::DS], o));
            return true;
         case 0x4C: exitCode = c.r8(0); c.stop(); return true;
      }
      return false;
   };

   pex::Cpu::Status st = cpu.run();
   fflush(stdout);

   if(st == pex::Cpu::ERROR)
   {
      fprintf(stderr, "run86: %s (after %llu instructions)\n", cpu.error.c_str(), (unsigned long long)cpu.executed);
      return 3;
   }
   fprintf(stderr, "run86: %llu instructions\n", (unsigned long long)cpu.executed);
   return exitCode;
}
