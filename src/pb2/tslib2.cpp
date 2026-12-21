/*
 * tslib2.cpp - ProBoard 2.x TSLIB functions not in the 3.0 TSLIB
 * (PB-X compatibility layer)
 */
#include <stdio.h>
#include "tslib.hpp"

#ifdef _WIN32
  #include <windows.h>
#else
  #include <sys/statvfs.h>
#endif

int
NormalizeYear(int y)
{
   if(y >= 1900) return y - 1900;
   if(y >= 100)  return y;                       /* already years since 1900 */

   int pivot = Date(TODAY).year() % 100;
   return (y <= pivot) ? y + 100 : y;
}

void sound(unsigned)  {}
void nosound()        {}
void stopsound()      {}
void soundclick()     {}

dword
clockticks()
{
   /* 18.2065 ticks per second, as the PC BIOS counted them */
   return dword((unsigned long long)pbx_ticks() * 182065ULL / 10000000ULL);
}

long
dos_getdiskfreespace(int drive)
{
   unsigned long long bytes = 0;

#ifdef _WIN32
   char root[] = "A:\\";
   ULARGE_INTEGER avail;
   root[0] = char('A' + drive - 1);
   if(GetDiskFreeSpaceExA(drive ? root : NULL, &avail, NULL, NULL))
      bytes = avail.QuadPart;
#else
   struct statvfs sv;
   (void)drive;
   if(statvfs(".", &sv) == 0)
      bytes = (unsigned long long)sv.f_bavail * sv.f_frsize;
#endif

   return bytes > 0x7FFFFFFFULL ? 0x7FFFFFFFL : long(bytes);
}
