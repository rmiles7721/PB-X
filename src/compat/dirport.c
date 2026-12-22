/*
 * dirport.c - portable directory search, see dirport.h
 */
#include "dirport.h"

#if defined(PBX_WINDOWS)
  #include <windows.h>
#endif

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Wildcard matching (DOS semantics, case-insensitive)                 */
/* ------------------------------------------------------------------ */

static int match(const char *p, const char *n)
{
    for (;;) {
        if (*p == '\0')
            return *n == '\0';
        if (*p == '*') {
            while (*p == '*')
                p++;
            if (*p == '\0')
                return 1;
            for (; *n; n++)
                if (match(p, n))
                    return 1;
            return match(p, n);
        }
        if (*n == '\0')
            return 0;
        if (*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*n))
            return 0;
        p++;
        n++;
    }
}

int pbx_wildmatch(const char *pattern, const char *name)
{
    size_t len;

    if (match(pattern, name))
        return 1;

    /* DOS: "NAME.*" and "*.*" also match names without an extension */
    len = strlen(pattern);
    if (len >= 2 && strcmp(pattern + len - 2, ".*") == 0 && strchr(name, '.') == NULL) {
        char tmp[260];
        if (len - 2 >= sizeof tmp)
            return 0;
        memcpy(tmp, pattern, len - 2);
        tmp[len - 2] = '\0';
        return match(tmp, name);
    }
    return 0;
}

/* Should an entry with these attributes be returned for this request? */
static int attr_wanted(unsigned have, unsigned want)
{
    unsigned special = have & (_A_HIDDEN | _A_SYSTEM | _A_SUBDIR);
    return (special & ~want) == 0;
}

#if defined(PBX_WINDOWS)

/* ------------------------------------------------------------------ */
/* Windows                                                             */
/* ------------------------------------------------------------------ */

static void fill_from_win32(DOSFileData *ff, const WIN32_FIND_DATAA *fd)
{
    FILETIME   local;
    SYSTEMTIME st;

    snprintf(ff->name, sizeof ff->name, "%s", fd->cFileName);
    /* PB-X: ProBoard keeps sizes in a 32-bit long; a file of 2 GB or more
       shows as 2 GB - 1 instead of a wrapped (negative/small) number */
    ff->size = (fd->nFileSizeHigh || fd->nFileSizeLow > 0x7FFFFFFFUL) ? 0x7FFFFFFFL : (long)fd->nFileSizeLow;
    ff->attr = (unsigned)(fd->dwFileAttributes & 0x3F);

    FileTimeToLocalFileTime(&fd->ftLastWriteTime, &local);
    FileTimeToSystemTime(&local, &st);
    ff->year   = st.wYear;
    ff->month  = st.wMonth;
    ff->day    = st.wDay;
    ff->hour   = st.wHour;
    ff->minute = st.wMinute;
    ff->second = st.wSecond;
}

int FIND_FIRST(const char *spec, unsigned attr, DOSFileData *ff)
{
    WIN32_FIND_DATAA fd;

    ff->want_attr = attr;
    {
        char mapped[4096];   /* PB-X drive mapping */
        pbx_host_path(spec, mapped, sizeof mapped);
        ff->handle    = FindFirstFileA(mapped, &fd);
    }

    if (ff->handle == INVALID_HANDLE_VALUE)
        return 1;

    for (;;) {
        if (attr_wanted(fd.dwFileAttributes & 0x3F, attr)) {
            fill_from_win32(ff, &fd);
            return 0;
        }
        if (!FindNextFileA(ff->handle, &fd)) {
            FindClose(ff->handle);
            ff->handle = INVALID_HANDLE_VALUE;
            return 1;
        }
    }
}

int FIND_NEXT(DOSFileData *ff)
{
    WIN32_FIND_DATAA fd;

    if (ff->handle == INVALID_HANDLE_VALUE)
        return 1;

    while (FindNextFileA(ff->handle, &fd)) {
        if (attr_wanted(fd.dwFileAttributes & 0x3F, ff->want_attr)) {
            fill_from_win32(ff, &fd);
            return 0;
        }
    }
    return 1;
}

int FIND_END(DOSFileData *ff)
{
    if (ff->handle != INVALID_HANDLE_VALUE) {
        FindClose(ff->handle);
        ff->handle = INVALID_HANDLE_VALUE;
    }
    return 0;
}

#else

/* ------------------------------------------------------------------ */
/* POSIX                                                               */
/* ------------------------------------------------------------------ */

#include <dirent.h>
#include <sys/stat.h>
#include <time.h>

/* Fill ff for entry 'name'; return 0 if it should be skipped */
static int fill_from_posix(DOSFileData *ff, const char *name)
{
    char        full[4096 + 260 + 2];
    struct stat st;
    struct tm   tm;
    unsigned    attr = 0;

    snprintf(full, sizeof full, "%s/%s", ff->path, name);
    if (stat(full, &st) < 0)
        return 0;

    if (S_ISDIR(st.st_mode))
        attr |= _A_SUBDIR;
    else if (!S_ISREG(st.st_mode))
        attr |= _A_SYSTEM;                 /* devices, sockets, fifos */
    if (name[0] == '.' && strcmp(name, ".") && strcmp(name, ".."))
        attr |= _A_HIDDEN;
    if (access(full, W_OK) != 0)
        attr |= _A_RDONLY;
    if (!(attr & (_A_SUBDIR | _A_SYSTEM)))
        attr |= _A_ARCH;

    if (!attr_wanted(attr, ff->want_attr))
        return 0;

    snprintf(ff->name, sizeof ff->name, "%s", name);
    ff->size = (st.st_size > 0x7FFFFFFFLL) ? 0x7FFFFFFFL : (long)st.st_size;   /* PB-X: see above */
    ff->attr = attr;

    localtime_r(&st.st_mtime, &tm);
    ff->year   = tm.tm_year + 1900;
    ff->month  = tm.tm_mon + 1;
    ff->day    = tm.tm_mday;
    ff->hour   = tm.tm_hour;
    ff->minute = tm.tm_min;
    ff->second = tm.tm_sec;
    return 1;
}

int FIND_FIRST(const char *spec, unsigned attr, DOSFileData *ff)
{
    char  buf[4096];
    char *slash;

    ff->dir       = NULL;
    ff->want_attr = attr;

    pbx_host_path(spec, buf, sizeof buf);

    slash = strrchr(buf, '/');
    if (slash) {
        *slash = '\0';
        snprintf(ff->path, sizeof ff->path, "%s", slash == buf ? "/" : buf);
        snprintf(ff->pattern, sizeof ff->pattern, "%.259s", slash + 1);
    } else {
        snprintf(ff->path, sizeof ff->path, ".");
        snprintf(ff->pattern, sizeof ff->pattern, "%.259s", buf);
    }

    pbx_resolve_case(ff->path, sizeof ff->path);   /* DOS: case-insensitive */
    ff->dir = opendir(ff->path);
    if (!ff->dir)
        return 1;

    return FIND_NEXT(ff);
}

int FIND_NEXT(DOSFileData *ff)
{
    struct dirent *de;

    if (!ff->dir)
        return 1;

    while ((de = readdir((DIR *)ff->dir)) != NULL) {
        if (!pbx_wildmatch(ff->pattern, de->d_name))
            continue;
        if (fill_from_posix(ff, de->d_name))
            return 0;
    }
    return 1;
}

int FIND_END(DOSFileData *ff)
{
    if (ff->dir) {
        closedir((DIR *)ff->dir);
        ff->dir = NULL;
    }
    return 0;
}

#endif
