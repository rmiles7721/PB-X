/*
 * dirport.h - portable directory search (DOS findfirst/findnext style)
 *
 * PB-X rewrite of the old SNIPPETS DIRPORT.H.  The original supported
 * DOS, OS/2 and Win32 compilers; this version supports Win32/Win64
 * (FindFirstFile) and POSIX (opendir + case-insensitive wildcard match).
 *
 * Attribute filtering follows DOS rules: normal files are always
 * returned; hidden, system and directory entries are returned only when
 * the matching _A_* bit is passed to FIND_FIRST.
 */
#ifndef DIRPORT__H
#define DIRPORT__H

#include "pbx_platform.h"

#if defined(PBX_WINDOWS)
  /* <windows.h> is deliberately not included here: its FindClose() etc.
     clash with names in the old BBS libraries. */
  #include <io.h>
  #ifndef _A_NORMAL
    #define _A_NORMAL 0x00
    #define _A_RDONLY 0x01
    #define _A_HIDDEN 0x02
    #define _A_SYSTEM 0x04
    #define _A_SUBDIR 0x10
    #define _A_ARCH   0x20
  #endif
  #ifndef _A_VOLID
    #define _A_VOLID  0x08
  #endif
#endif

#define _A_ANY (_A_NORMAL | _A_RDONLY | _A_HIDDEN | _A_SYSTEM | _A_SUBDIR | _A_ARCH)

typedef struct pbx_dirent
{
    unsigned  want_attr;      /* attributes requested by FIND_FIRST       */
    char      name[260];      /* current entry: file name                 */
    long      size;           /*                size in bytes             */
    unsigned  attr;           /*                DOS attributes            */
    int       year, month, day, hour, minute, second;

#if defined(PBX_WINDOWS)
    void     *handle;         /* Win32 HANDLE                             */
#else
    void     *dir;            /* DIR *                                    */
    char      path[4096];     /* directory being scanned                  */
    char      pattern[260];   /* wildcard to match                        */
#endif
} DOSFileData;

#define ff_name(x)  ((x)->name)
#define ff_size(x)  ((x)->size)
#define ff_attr(x)  ((x)->attr)
#define ff_yr(x)    ((x)->year)
#define ff_mo(x)    ((x)->month)
#define ff_day(x)   ((x)->day)
#define ff_hr(x)    ((x)->hour)
#define ff_min(x)   ((x)->minute)
#define ff_tsec(x)  ((x)->second / 2)   /* DOS stores seconds / 2 */

#ifdef __cplusplus
extern "C" {
#endif

/* All return 0 on success, non-zero when no (more) entries, like DOS */
int FIND_FIRST(const char *spec, unsigned attr, DOSFileData *ff);
int FIND_NEXT(DOSFileData *ff);
int FIND_END(DOSFileData *ff);

/* Case-insensitive DOS wildcard match ('*' and '?'; "*.*" matches all) */
int pbx_wildmatch(const char *pattern, const char *name);

#ifdef __cplusplus
}
#endif

#endif /* DIRPORT__H */
