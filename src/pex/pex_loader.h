/*
 * pex_loader.h - load a ProBoard PEX file into emulated DOS memory
 *
 * A PEX is a 16-bit DOS EXE (Borland C, large model) with a 16-byte
 * header just before its entry point:
 *
 *   +0  word      "PB" signature (0x4250); ProBoard overwrites it with its DS
 *   +2  far ptr   main(int argc, char *argv[])
 *   +6  far ptr   function table ProBoard fills with its functions
 *   +10 far ptr   data table ProBoard fills with pointers to its globals
 *   +14 word      SDK version (200 = 2.00 ...)
 *
 * SDK 1.29 and later also store far pointers to the static constructor
 * and destructor routines 4 and 8 bytes before the header.
 *
 * See LOADPEX.CPP (ProBoard 2.22) and docs/PEX-HOST.md.
 */
#ifndef PEX_LOADER_H
#define PEX_LOADER_H

#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>

namespace pex {

/* Real-mode address helpers */
inline uint32_t linear(uint16_t seg, uint16_t off) { return (uint32_t(seg) << 4) + off; }

struct FarPtr
{
   uint16_t off = 0, seg = 0;
   uint32_t linear() const { return pex::linear(seg, off); }
   bool     null()   const { return !off && !seg; }
};

/* 1 MB of real-mode memory (plus the 64 KB above it that segment
   arithmetic can reach) */
class Memory
{
public:
   static const uint32_t SIZE = 0x110000;

   Memory() : m(SIZE, 0) {}

   uint8_t  *at(uint32_t a)              { return &m[a % SIZE]; }
   uint8_t   b(uint32_t a) const         { return m[a % SIZE]; }
   uint16_t  w(uint32_t a) const         { return uint16_t(b(a) | (b(a + 1) << 8)); }
   uint32_t  d(uint32_t a) const         { return w(a) | (uint32_t(w(a + 2)) << 16); }
   FarPtr    farPtr(uint32_t a) const       { FarPtr p; p.off = w(a); p.seg = w(a + 2); return p; }
   void      setb(uint32_t a, uint8_t v) { m[a % SIZE] = v; }
   void      setw(uint32_t a, uint16_t v){ setb(a, uint8_t(v)); setb(a + 1, uint8_t(v >> 8)); }

private:
   std::vector<uint8_t> m;
};

struct Pex
{
   std::string name;
   std::string error;            /* set if loading failed */

   /* EXE layout */
   uint16_t loadSeg     = 0;     /* segment the image was loaded at   */
   uint32_t imageSize   = 0;     /* bytes of code+data in the file    */
   uint32_t allocSize   = 0;     /* bytes ProBoard reserves for it    */
   uint16_t numRelocs   = 0;
   uint16_t initCS = 0, initIP = 0, initSS = 0, initSP = 0;

   /* PEX header */
   uint32_t hdrAddr     = 0;     /* linear address of the 16-byte header */
   uint16_t sdkVersion  = 0;
   FarPtr   entry, funcTable, dataTable, constructor, destructor;
};

/* Load a plain DOS EXE into 'mem' at segment 'loadSeg' and apply its
   relocations (the PEX header fields are left empty). */
Pex loadExe(Memory& mem, const std::string& path, uint16_t loadSeg);

/* Load a PEX: loadExe() plus reading the PEX header.
   On failure Pex::error says why. */
Pex load(Memory& mem, const std::string& path, uint16_t loadSeg);

} // namespace pex

#endif
