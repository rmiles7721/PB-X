/*
 * pexinfo - show what is inside PEX files
 * Usage: pexinfo FILE.PEX [...]
 */
#include <stdio.h>
#include "pex_loader.h"

int main(int argc, char **argv)
{
   if(argc < 2) { printf("usage: pexinfo FILE.PEX [...]\n"); return 2; }

   int bad = 0;

   for(int i = 1; i < argc; i++)
   {
      pex::Memory mem;
      pex::Pex p = pex::load(mem, argv[i], 0x1000);

      printf("%s\n", argv[i]);
      if(!p.error.empty())
      {
         printf("   ERROR: %s\n", p.error.c_str());
         bad++;
         if(!p.hdrAddr) continue;
      }

      printf("   SDK version   %u.%02u\n", p.sdkVersion / 100, p.sdkVersion % 100);
      printf("   image         %u bytes, %u relocations, %u bytes reserved\n",
             p.imageSize, p.numRelocs, p.allocSize);
      printf("   entry (CS:IP) %04X:%04X   header at %05X\n",
             p.initCS + p.loadSeg, p.initIP, p.hdrAddr);
      printf("   main()        %04X:%04X\n", p.entry.seg, p.entry.off);
      printf("   function tbl  %04X:%04X\n", p.funcTable.seg, p.funcTable.off);
      printf("   data table    %04X:%04X\n", p.dataTable.seg, p.dataTable.off);
      printf("   constructors  %04X:%04X   destructors %04X:%04X\n",
             p.constructor.seg, p.constructor.off, p.destructor.seg, p.destructor.off);
   }

   return bad ? 1 : 0;
}
