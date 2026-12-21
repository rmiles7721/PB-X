/*
 * pex_loader.cpp - load a PEX file (see pex_loader.h)
 */
#include "pex_loader.h"

#include <stdio.h>
#include <string.h>

namespace pex {

static uint16_t rd16(const std::vector<uint8_t>& f, size_t o)
{
   return o + 1 < f.size() ? uint16_t(f[o] | (f[o + 1] << 8)) : 0;
}

Pex
loadExe(Memory& mem, const std::string& path, uint16_t loadSeg)
{
   Pex p;
   p.name    = path;
   p.loadSeg = loadSeg;

   FILE *fp = fopen(path.c_str(), "rb");
   if(!fp) { p.error = "can't open file"; return p; }

   std::vector<uint8_t> f;
   uint8_t buf[4096];
   size_t n;
   while((n = fread(buf, 1, sizeof buf, fp)) > 0) f.insert(f.end(), buf, buf + n);
   fclose(fp);

   /* --- MZ header (same fields as ExeHeader in LOADPEX.CPP) --- */
   if(f.size() < 28 || rd16(f, 0) != 0x5A4D) { p.error = "not a DOS EXE (no MZ signature)"; return p; }

   uint16_t partPage   = rd16(f,  2);
   uint16_t pageCount  = rd16(f,  4);
   p.numRelocs         = rd16(f,  6);
   uint16_t headerSize = rd16(f,  8);
   p.initSS            = rd16(f, 14);
   p.initSP            = rd16(f, 16);
   p.initIP            = rd16(f, 20);
   p.initCS            = rd16(f, 22);
   uint16_t firstReloc = rd16(f, 24);

   long len = 512L * pageCount - 16L * headerSize + partPage - (partPage ? 512 : 0);
   if(len <= 0 || size_t(16L * headerSize + len) > f.size())
   {
      p.error = "EXE header sizes don't match the file";
      return p;
   }
   p.imageSize = uint32_t(len);
   p.allocSize = (uint32_t(p.initSS) + 2) << 4;     /* as ProBoard: up to the stack segment */

   uint32_t base = linear(loadSeg, 0);
   if(base + p.allocSize > Memory::SIZE || base + p.imageSize > Memory::SIZE)
   {
      p.error = "PEX too big for the load address";
      return p;
   }

   memset(mem.at(base), 0, p.allocSize);
   memcpy(mem.at(base), &f[16u * headerSize], p.imageSize);

   /* --- relocations: add the load segment to each listed word --- */
   for(unsigned i = 0; i < p.numRelocs; i++)
   {
      size_t o = firstReloc + 4u * i;
      if(o + 4 > f.size()) { p.error = "relocation table runs past end of file"; return p; }
      uint16_t off = rd16(f, o), seg = rd16(f, o + 2);
      uint32_t a = linear(uint16_t(loadSeg + seg), off);
      mem.setw(a, uint16_t(mem.w(a) + loadSeg));
   }

   return p;
}

Pex
load(Memory& mem, const std::string& path, uint16_t loadSeg)
{
   Pex p = loadExe(mem, path, loadSeg);
   if(!p.error.empty())
      return p;

   /* --- PEX header: 16 bytes before CS:IP --- */
   p.hdrAddr = linear(uint16_t(p.initCS + loadSeg), p.initIP) - 16;

   if(mem.w(p.hdrAddr) != 0x4250)
   {
      p.error = "no \"PB\" PEX header before the entry point";
      return p;
   }

   p.entry      = mem.farPtr(p.hdrAddr + 2);
   p.funcTable  = mem.farPtr(p.hdrAddr + 6);
   p.dataTable  = mem.farPtr(p.hdrAddr + 10);
   p.sdkVersion = mem.w(p.hdrAddr + 14);

   if(p.sdkVersion >= 129)
   {
      p.constructor = mem.farPtr(p.hdrAddr - 4);
      p.destructor  = mem.farPtr(p.hdrAddr - 8);
   }

   if(p.sdkVersion < 200)
      p.error = "compiled with an SDK older than 2.00 (ProBoard refuses these)";

   return p;
}

} // namespace pex
