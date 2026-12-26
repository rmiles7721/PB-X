/*
 * pbx_platform.h - PB-X portability layer
 *
 * One place for everything the old Borland / Visual C++ 6 code expected
 * from DOS and Windows compilers: fixed-size integer types, the DOS
 * "io.h" style file API, file sharing and record locking, and the
 * non-standard string helpers (stricmp, strupr ...).
 *
 * On Windows (MinGW-w64, MSVC) the C runtime already provides most of
 * this, so this header only fills the gaps.  On POSIX systems (Linux,
 * BSD, macOS) the functions are implemented in pbx_platform.c and the
 * stand-in headers in compat/posix/ (io.h, dos.h, share.h ...) route the
 * old #include lines here.
 */
#ifndef PBX_PLATFORM_H
#define PBX_PLATFORM_H

#include <stdint.h>
#include <stddef.h>

/* ------------------------------------------------------------------ */
/* Platform detection                                                  */
/* ------------------------------------------------------------------ */

#if defined(_WIN32) || defined(WIN32)
  #define PBX_WINDOWS 1
#else
  #define PBX_POSIX 1
#endif

/* ------------------------------------------------------------------ */
/* Fixed-size types.  ProBoard's data files were written by 16/32-bit  */
/* compilers where WORD = 16 bits and DWORD = 32 bits.  On 64-bit      */
/* Linux "unsigned long" is 64 bits, so DWORD must not be defined as   */
/* unsigned long there.  On Windows it stays unsigned long (32-bit)    */
/* so it matches <windows.h> exactly.                                  */
/* ------------------------------------------------------------------ */

#ifndef PBX_TYPES_DEFINED
#define PBX_TYPES_DEFINED
  #if defined(PBX_WINDOWS)
    typedef unsigned char  BYTE;
    typedef unsigned short WORD;
    typedef unsigned long  DWORD;
  #else
    typedef uint8_t  BYTE;
    typedef uint16_t WORD;
    typedef uint32_t DWORD;
  #endif
#endif

#ifndef TRUE
  #define TRUE  1
#endif
#ifndef FALSE
  #define FALSE 0
#endif

/* 16-bit memory-model keywords: meaningless on 32/64-bit targets */
#ifndef far
  #define far
#endif
#ifndef near
  #define near
#endif
#ifndef huge
  #define huge
#endif
#ifndef _far
  #define _far
#endif
#ifndef _near
  #define _near
#endif
#ifndef __far
  #define __far
#endif
#ifndef pascal
  #define pascal
#endif
#ifndef _pascal
  #define _pascal
#endif
#ifndef cdecl
  #define cdecl
#endif
#ifndef _cdecl
  #define _cdecl
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Sleep for a number of milliseconds (Borland's delay()) */
void pbx_delay(unsigned ms);

/* Borland region locking: lock/unlock 'length' bytes at absolute
   'offset'.  0 on success, -1 if the region is locked by someone else. */
int pbx_lock(int fd, long offset, long length);
int pbx_unlock(int fd, long offset, long length);

/* Create a directory (DOS-style path accepted). 0 on success, -1 on error */
int pbx_mkdir(const char *path);

/* Change the current directory - and on Windows the current drive -
   to a DOS-style path (drive mapping applied). 0 on success */
int pbx_chdir(const char *path);

/* Copy the modification time of file 'src' to file 'dst'.
   Returns non-zero on success. */
int pbx_copy_file_time(const char *src, const char *dst);

/* Milliseconds since an arbitrary fixed point (monotonic) */
uint32_t pbx_ticks(void);

/* Drive mapping.  ProBoard's data files hold DOS paths ("C:\PB\MSGBASE\").
   pbx_map_drive('C', "/srv/bbs") makes every file PB-X opens through the
   compatibility layer (sopen, mkdir, directory searches) use
   /srv/bbs\PB\MSGBASE\ instead.  Works on Windows too (C: -> E:\DOSBOX).
   hostDir NULL removes the mapping.  No mappings = paths unchanged. */
void pbx_map_drive(char drive, const char *hostDir);

/* Map one DOS directory (and everything under it) to a host directory:
   pbx_map_dir("C:\\PB", "C:\\PBX") puts C:\PB\MSGBASE\ in C:\PBX\MSGBASE\
   and leaves the rest of C: alone.  Checked before drive maps; the
   longest matching directory wins. */
void pbx_map_dir(const char *dosDir, const char *hostDir);

/* Apply the drive mapping and (on POSIX) turn '\' into '/'.
   Writes at most 'size' bytes to 'out'; returns out. */
char *pbx_host_path(const char *in, char *out, size_t size);
/* PB-X: if <sysPath>DATA exists, data files (*.PRO *.PB *.PBX *.BAK *.DAT
   *.INI) named in sysPath are found in / created in DATA (returns 1).
   pbx_data_dir() is that directory (host path) or NULL. */
int         pbx_set_data_dir(const char *sysPath);
const char *pbx_data_dir(void);

/* a log of the system directory: in LOGS\ when there is a DATA directory (host path) */
char *pbx_log_path(const char *name, char *out, size_t size);
/* PROBOARD.LOG, DOWNLOAD.LOG, UPLOAD.LOG, ECHOTOSS.LOG: from the system directory to LOGS\ */
void  pbx_move_logs(void);

/* The user files (USERS.BBS, USERSIDX.BBS, USERSPB.BBS, USERSXI.BBS) belong
   in DATA too.  ProBoard kept them in the message folder: after
   pbx_set_old_user_dir(<message path>) these four names there, or in the
   system folder, mean the ones in DATA, once those exist (or when there are
   none anywhere: a new board).  PEX files and code that builds the old path
   so keep working. */
void        pbx_set_old_user_dir(const char *msgPath);
/* moves them from the message folder to DATA (pbxd, at its start): 1 moved,
   0 nothing to do, -1 not possible (nothing changed) */
int         pbx_move_user_files(const char *msgPath);

#ifdef __cplusplus
}
#endif

/* ================================================================== */
/* POSIX: provide the DOS / MSVCRT runtime functions                  */
/* ================================================================== */

#if defined(PBX_POSIX)

#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <strings.h>

#ifndef O_BINARY
  #define O_BINARY 0
#endif
#ifndef O_TEXT
  #define O_TEXT   0
#endif
#ifndef _O_BINARY
  #define _O_BINARY O_BINARY
#endif

#ifndef S_IREAD
  #define S_IREAD  S_IRUSR
#endif
#ifndef S_IWRITE
  #define S_IWRITE S_IWUSR
#endif

/* share.h */
#define SH_COMPAT 0x00
#define SH_DENYRW 0x10
#define SH_DENYWR 0x20
#define SH_DENYRD 0x30
#define SH_DENYNO 0x40
#define _SH_DENYRW SH_DENYRW
#define _SH_DENYWR SH_DENYWR
#define _SH_DENYRD SH_DENYRD
#define _SH_DENYNO SH_DENYNO

/* sys/locking.h */
#define LK_UNLCK  0
#define LK_LOCK   1
#define LK_NBLCK  2
#define LK_RLCK   3
#define LK_NBRLCK 4
#define _LK_UNLCK  LK_UNLCK
#define _LK_LOCK   LK_LOCK
#define _LK_NBLCK  LK_NBLCK
#define _LK_RLCK   LK_RLCK
#define _LK_NBRLCK LK_NBRLCK

/* DOS file attributes */
#define _A_NORMAL 0x00
#define _A_RDONLY 0x01
#define _A_HIDDEN 0x02
#define _A_SYSTEM 0x04
#define _A_VOLID  0x08
#define _A_SUBDIR 0x10
#define _A_ARCH   0x20

#ifdef __cplusplus
extern "C" {
#endif

/* Convert a DOS style path (backslashes) to a native one, in place. */
char *pbx_native_path(char *path);

/* DOS and Windows file names are case-insensitive, POSIX ones are not.
   If 'path' does not exist exactly, look for each part of it ignoring
   case and, if found, rewrite 'path' (in place) with the real spelling.
   Returns 1 if the resulting path exists. */
int pbx_resolve_case(char *path, size_t size);

/* unlink() that takes DOS paths and ignores case, as DOS and Windows do.
   (On Linux the plain one left refused uploads on the disk.) */
int pbx_unlink(const char *path);
#ifndef PBX_NO_UNLINK_MAP
  #define unlink(path) pbx_unlink(path)
#endif

int  sopen(const char *path, int oflag, int shflag, ...);
long filelength(int fd);
int  chsize(int fd, long size);
int  locking(int fd, int mode, long nbytes);
int  eof(int fd);
long tell(int fd);

int  stricmp(const char *a, const char *b);
int  strnicmp(const char *a, const char *b, size_t n);
int  strcmpi(const char *a, const char *b);
int  memicmp(const void *a, const void *b, size_t n);
char *strupr(char *s);
char *strlwr(char *s);
char *strrev(char *s);

char *itoa(int value, char *buf, int radix);
char *ltoa(long value, char *buf, int radix);
char *ultoa(unsigned long value, char *buf, int radix);

int   _getdrive(void);
char *_getdcwd(int drive, char *buf, int maxlen);

void  delay(unsigned ms);

#ifdef __cplusplus
}
#endif

#define _sopen      sopen
#define _filelength filelength
#define _chsize     chsize
#define _locking    locking
#define _stricmp    stricmp
#define _strnicmp   strnicmp
#define _memicmp    memicmp
#define _strupr     strupr
#define _strlwr     strlwr
#define _itoa       itoa
#define _ltoa       ltoa
#define _ultoa      ultoa
#define _tell       tell
#define _eof        eof

#ifdef __cplusplus
/* DOS/Windows mkdir() takes only a path */
#include <sys/stat.h>
inline int mkdir(const char *path) { return ::mkdir(path, 0777); }
inline int _mkdir(const char *path) { return ::mkdir(path, 0777); }
#endif

#endif /* PBX_POSIX */

/* ================================================================== */
/* Windows: small gaps in MinGW / MSVC runtimes                        */
/* ================================================================== */

#if defined(PBX_WINDOWS)
  #include <io.h>
  #include <share.h>
  #include <fcntl.h>
  #ifdef __cplusplus
  extern "C" {
  #endif
  /* sopen() that honours pbx_map_drive() */
  int pbx_sopen(const char *path, int oflag, int shflag, ...);
  #ifndef PBX_NO_SOPEN_MAP
    #define sopen  pbx_sopen
    #define _sopen pbx_sopen
  #endif
  void delay(unsigned ms);
  /* Borland/POSIX sleep(seconds); MinGW has no sleep() */
  unsigned sleep(unsigned seconds);
  #ifdef __cplusplus
  }
  #endif
#endif

#endif /* PBX_PLATFORM_H */
