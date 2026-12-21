/*
 * thtypes.hpp - PB-X: the pieces of Alain Schellinck's "TheHouse" class
 *               library that PROCFG 2.22 uses
 *
 * That library is not in the 2.22 archive (and was not found in the
 * backups).  These are PB-X's own versions, written from how PROCFG uses
 * them: the type names (ChrT, ShrtT, FlgT ...), the pointer-type macros,
 * MultiRecIO (a file of fixed-size records) and classes for the
 * RemoteAccess user files (USERS.BBS, USERSIDX.BBS, USERSPB.BBS).
 * Sizes are those of the 16-bit original, so on-disk records match.
 */
#ifndef PBX_THTYPES_HPP
#define PBX_THTYPES_HPP

#include <stdint.h>
#include <string.h>
#include <ctype.h>
#include <tslib.hpp>
#include <pb_lib.hpp>

typedef char          ChrT;
typedef uint8_t       BytT;
typedef int16_t       ShrtT;
typedef uint16_t      UShrtT;
typedef int           IntT;         /* Borland int (record fields that must be 16 bits use int16_t) */
typedef uint16_t      WrdT;
typedef int32_t       LngT;
typedef uint32_t      DwdT;
typedef uint8_t       FlgT;         /* a TRUE/FALSE flag byte */

typedef char         *ChrP;
typedef int32_t      *LngP;
typedef void         *AnyP;

/* Access flags with TheHouse's extras: set from a string of flag
   letters ("ABC126"), compared and masked as numbers.  Same 4 bytes as
   AccessFlags, so it can sit in on-disk records. */
class PbFlags : public AccessFlags
{
public:
   PbFlags() {}
   PbFlags(uint32_t v)           { AccessFlags::operator=(v); }
   PbFlags(const char *s)        { *this = s; }
   PbFlags(const AccessFlags& a) { AccessFlags::operator=(dword(const_cast<AccessFlags&>(a))); }
   PbFlags& operator=(const char *s)
   {
      clearall();
      for(; s && *s; s++)
      {
         char c = char(toupper((unsigned char)*s));
         if(c >= 'A' && c <= 'Z') setflag(c - 'A' + 1);
         else if(c >= '1' && c <= '6') setflag(c - '1' + 27);
      }
      return *this;
   }
   PbFlags& operator=(uint32_t v) { AccessFlags::operator=(v); return *this; }
   uint32_t value() const         { return dword(const_cast<PbFlags&>(*this)); }
   FlgT get(int n)                { return getflag(n) ? TRUE : FALSE; }
   void set(int n)                { setflag(n); }
   void reset(int n)              { clearflag(n); }
};

#define LCL           static
#define SIZ(x)        int(sizeof(x))

/* _StructType(x) / _ClassType(x): pointer and reference type names */
#define _StructType(x) struct x; typedef x x##T; typedef x *x##P; typedef x& x##R;
#define _ClassType(x)  class  x; typedef x x##T; typedef x *x##P; typedef x& x##R;

/* TSLIB 2.x's base class for objects kept in lists */
class Object
{
public:
   virtual ~Object() {}
};

/* RemoteAccess name/password CRC: CRC-32 of the upper-case text without
   the final inversion */
inline uint32_t
raCRC(const char *s)
{
   uint32_t crc = 0xFFFFFFFFUL;
   for(; s && *s; s++)
   {
      crc ^= (unsigned char)toupper((unsigned char)*s);
      for(int b = 0; b < 8; b++) crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320UL : crc >> 1;
   }
   return crc;
}

/* Pascal string (length byte first) -> C string, in place */
inline void
pas2c(char *s)
{
   size_t n = (unsigned char)s[0];
   memmove(s, s + 1, n);
   s[n] = '\0';
}

/* ------------------------------------------------------------------ */
/* MultiRecIO: a file of fixed-size records                            */
/* ------------------------------------------------------------------ */

class MultiRecIO : public File
{
   char fname[256];
public:
   MultiRecIO() { fname[0] = '\0'; }
   virtual ~MultiRecIO() {}

   void setFname(const char *path, const char *fn)
   {
      strcpy(fname, path ? path : "");
      size_t n = strlen(fname);
      if(n && fname[n - 1] != '\\' && fname[n - 1] != '/') strcat(fname, "\\");
      strcat(fname, fn);
   }

   FlgT open(int mode = fmode_read)
   {
      return File::open(fname, WORD(mode)) ? TRUE : FALSE;
   }

   ShrtT count()
   {
      int l = recLen();
      return l ? ShrtT(len() / l) : 0;
   }

   FlgT read(long rec)
   {
      seek(rec * recLen());
      return readRec();
   }

   void pos(long rec) { seek(rec * recLen()); }

   FlgT write(long rec)
   {
      seek(rec * recLen());
      return writeRec();
   }

   virtual FlgT  readRec()  = 0;
   virtual FlgT  writeRec() = 0;
   virtual ShrtT recLen()   = 0;
   virtual void  clear()    {}
};

/* ------------------------------------------------------------------ */
/* The RemoteAccess user files, as PROCFG's user editor reads them     */
/* ------------------------------------------------------------------ */

/* RA keeps access flag A in bit 0, ProBoard in bit 31 */
inline uint32_t
th_swap_flags(uint32_t x)
{
   uint32_t y = 0;
   for(int i = 0; i < 32; i++) if(x & (1UL << i)) y |= 1UL << (31 - i);
   return y;
}

_ClassType(PbUsersBbs)
class PbUsersBbs : public MultiRecIO
{
   RA2_UsersBBS rec;
public:
   /* the fields PROCFG uses (Name and Location stay Pascal strings) */
   char        Name[36];
   char        Location[26];
   PbFlags     Flags;
   uint16_t    Security;
   uint32_t    uFlags;           /* UFLAG_DELETED from the RA attribute */

   PbUsersBbs(const char *path, const char *fn = "USERS.BBS") { setFname(path, fn); }

   FlgT readRec()
   {
      if(File::read(&rec, sizeof rec) != sizeof rec) return FALSE;
      memcpy(Name, rec.Name, sizeof Name);
      memcpy(Location, rec.Location, sizeof Location);
      Flags    = th_swap_flags(rec.Flags);
      Security = rec.Security;
      uFlags   = (rec.Attribute & 0x01) ? UFLAG_DELETED : 0;
      return TRUE;
   }
   FlgT  writeRec() { return FALSE; }        /* PROCFG writes users through _User */
   ShrtT recLen()   { return ShrtT(sizeof(RA2_UsersBBS)); }
};

_ClassType(PbUsersIdx)
class PbUsersIdx : public MultiRecIO
{
public:
   uint32_t nameCrc;
   uint32_t handleCrc;

   PbUsersIdx(const char *path, const char *fn = "USERSIDX.BBS") { setFname(path, fn); }

   FlgT readRec()
   {
      RA2_UsersIdxBBS r;
      if(File::read(&r, sizeof r) != sizeof r) return FALSE;
      nameCrc = r.NameCRC; handleCrc = r.HandleCRC;
      return TRUE;
   }
   FlgT  writeRec() { return FALSE; }
   ShrtT recLen()   { return ShrtT(sizeof(RA2_UsersIdxBBS)); }
};

_ClassType(PbUsersPb)
class PbUsersPb : public MultiRecIO
{
public:
   char name[36];

   PbUsersPb(const char *path, const char *fn = "USERSPB.BBS") { setFname(path, fn); }

   FlgT readRec()
   {
      RA2_UsersPbBBS r;
      if(File::read(&r, sizeof r) != sizeof r) return FALSE;
      memcpy(name, r.name, sizeof name);
      name[sizeof name - 1] = '\0';
      return TRUE;
   }
   FlgT  writeRec() { return FALSE; }
   ShrtT recLen()   { return ShrtT(sizeof(RA2_UsersPbBBS)); }
};

#endif
