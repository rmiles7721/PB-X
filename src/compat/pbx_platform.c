/*
 * pbx_platform.c - PB-X portability layer implementation
 */
#include "pbx_platform.h"

#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <utime.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

int pbx_copy_file_time(const char *src, const char *dst)
{
    char s[4096], d[4096];
    struct stat st;
    struct utimbuf ut;

    snprintf(s, sizeof s, "%s", src);
    snprintf(d, sizeof d, "%s", dst);
#if !defined(_WIN32)
    pbx_native_path(s);
    pbx_native_path(d);
#endif
    if (stat(s, &st) < 0)
        return 0;
    ut.actime  = st.st_atime;
    ut.modtime = st.st_mtime;
    return utime(d, &ut) == 0;
}

#if defined(PBX_WINDOWS)
  #include <direct.h>
#endif

int pbx_mkdir(const char *path)
{
#if defined(PBX_WINDOWS)
    return _mkdir(path);
#else
    char native[4096];
    snprintf(native, sizeof native, "%s", path);
    pbx_native_path(native);
    return mkdir(native, 0777);
#endif
}

#if defined(PBX_WINDOWS)

#include <windows.h>
#include <io.h>

void pbx_delay(unsigned ms) { Sleep(ms); }

int pbx_lock(int fd, long offset, long length)
{
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    if (h == INVALID_HANDLE_VALUE)
        return -1;
    return LockFile(h, (DWORD)offset, 0, (DWORD)length, 0) ? 0 : -1;
}

int pbx_unlock(int fd, long offset, long length)
{
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    if (h == INVALID_HANDLE_VALUE)
        return -1;
    return UnlockFile(h, (DWORD)offset, 0, (DWORD)length, 0) ? 0 : -1;
}
void delay(unsigned ms)     { Sleep(ms); }

uint32_t pbx_ticks(void)    { return (uint32_t)GetTickCount(); }

#else /* POSIX */

#include <sys/file.h>
#include <dirent.h>
#include <time.h>

void pbx_delay(unsigned ms)
{
    struct timespec ts;
    ts.tv_sec  = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) < 0 && errno == EINTR)
        ;
}

void delay(unsigned ms) { pbx_delay(ms); }

uint32_t pbx_ticks(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000);
}

int pbx_resolve_case(char *path, size_t size)
{
    char        out[4096];
    const char *p;
    size_t      olen = 0;
    struct stat st;

    if (stat(path, &st) == 0)
        return 1;
    if (strlen(path) >= sizeof out)
        return 0;

    p = path;
    if (*p == '/') {
        out[olen++] = '/';
        while (*p == '/')
            p++;
    }
    out[olen] = '\0';

    while (*p) {
        char        part[1024];
        size_t      n = 0;
        const char *dir = olen ? out : ".";
        DIR        *d;
        struct dirent *de;
        int         found = 0;

        while (*p && *p != '/' && n < sizeof part - 1)
            part[n++] = *p++;
        part[n] = '\0';
        while (*p == '/')
            p++;

        if (strcmp(part, ".") && strcmp(part, "..") && (d = opendir(dir)) != NULL) {
            char exact[4096 + 1024 + 2];
            snprintf(exact, sizeof exact, "%s%s", out, part);
            if (stat(exact, &st) != 0) {
                while ((de = readdir(d)) != NULL)
                    if (strcasecmp(de->d_name, part) == 0) {
                        snprintf(part, sizeof part, "%s", de->d_name);
                        found = 1;
                        break;
                    }
            }
            closedir(d);
        }
        (void)found;

        if (olen + strlen(part) + 2 >= sizeof out)
            return 0;
        strcpy(out + olen, part);
        olen += strlen(part);
        if (*p) {
            out[olen++] = '/';
            out[olen] = '\0';
        }
    }

    if (strlen(out) < size)
        strcpy(path, out);
    return stat(path, &st) == 0;
}

char *pbx_native_path(char *path)
{
    char *p;
    if (path)
        for (p = path; *p; p++)
            if (*p == '\\')
                *p = '/';
    return path;
}

/*
 * sopen(): open with DOS sharing modes.
 * POSIX has no mandatory share modes, so they are approximated with
 * advisory flock() locks, which every PB-X process honours:
 *   SH_DENYRW          -> exclusive lock
 *   SH_DENYWR/SH_DENYRD -> shared lock
 *   SH_DENYNO/COMPAT   -> no lock
 * If the lock cannot be taken the open fails with EACCES, as on DOS.
 */
int sopen(const char *path, int oflag, int shflag, ...)
{
    char native[4096];
    int  mode = 0666;
    int  fd;

    if (oflag & O_CREAT) {
        va_list ap;
        va_start(ap, shflag);
        mode = va_arg(ap, int);
        va_end(ap);
        /* DOS S_IREAD|S_IWRITE means "normal file"; give group/other read too */
        mode |= S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH;
    }

    snprintf(native, sizeof native, "%s", path);
    pbx_native_path(native);

    fd = open(native, oflag, mode);
    if (fd < 0 && errno == ENOENT) {
        /* Try the same name ignoring case (DOS semantics).  For a new
           file this still fixes the case of the directories leading to it. */
        char resolved[4096];
        snprintf(resolved, sizeof resolved, "%s", native);
        pbx_resolve_case(resolved, sizeof resolved);
        if (strcmp(resolved, native) != 0)
            fd = open(resolved, oflag, mode);
        else
            errno = ENOENT;
    }
    if (fd < 0)
        return -1;

    if (shflag == SH_DENYRW || shflag == SH_DENYWR || shflag == SH_DENYRD) {
        int op = (shflag == SH_DENYRW) ? LOCK_EX : LOCK_SH;
        if (flock(fd, op | LOCK_NB) < 0) {
            close(fd);
            errno = EACCES;
            return -1;
        }
    }

    return fd;
}

static int region_lock(int fd, int type, long offset, long length)
{
    struct flock fl;
    memset(&fl, 0, sizeof fl);
    fl.l_type   = (short)type;
    fl.l_whence = SEEK_SET;
    fl.l_start  = (off_t)offset;
    fl.l_len    = (off_t)length;
    return fcntl(fd, F_SETLK, &fl) == 0 ? 0 : -1;
}

int pbx_lock(int fd, long offset, long length)   { return region_lock(fd, F_WRLCK, offset, length); }
int pbx_unlock(int fd, long offset, long length) { return region_lock(fd, F_UNLCK, offset, length); }

long filelength(int fd)
{
    struct stat st;
    if (fstat(fd, &st) < 0)
        return -1L;
    return (long)st.st_size;
}

int chsize(int fd, long size)
{
    return ftruncate(fd, (off_t)size);
}

long tell(int fd)
{
    return (long)lseek(fd, 0, SEEK_CUR);
}

int eof(int fd)
{
    long pos = tell(fd);
    long len = filelength(fd);
    if (pos < 0 || len < 0)
        return -1;
    return pos >= len;
}

/*
 * locking(): MSVC record locking of nbytes from the current position.
 * LK_LOCK / LK_RLCK retry 10 times, one second apart, like MSVC.
 */
int locking(int fd, int mode, long nbytes)
{
    struct flock fl;
    int tries = 1;
    int i;

    memset(&fl, 0, sizeof fl);
    fl.l_whence = SEEK_CUR;
    fl.l_start  = 0;
    fl.l_len    = (off_t)nbytes;

    switch (mode) {
        case LK_UNLCK:  fl.l_type = F_UNLCK; break;
        case LK_LOCK:   fl.l_type = F_WRLCK; tries = 10; break;
        case LK_NBLCK:  fl.l_type = F_WRLCK; break;
        case LK_RLCK:   fl.l_type = F_RDLCK; tries = 10; break;
        case LK_NBRLCK: fl.l_type = F_RDLCK; break;
        default: errno = EINVAL; return -1;
    }

    for (i = 0; i < tries; i++) {
        if (fcntl(fd, F_SETLK, &fl) == 0)
            return 0;
        if (errno != EACCES && errno != EAGAIN)
            return -1;
        if (i + 1 < tries)
            pbx_delay(1000);
    }
    errno = EACCES;
    return -1;
}

int memicmp(const void *a, const void *b, size_t n)
{
    const unsigned char *p = (const unsigned char *)a;
    const unsigned char *q = (const unsigned char *)b;
    size_t i;
    for (i = 0; i < n; i++) {
        int d = tolower(p[i]) - tolower(q[i]);
        if (d)
            return d;
    }
    return 0;
}

int stricmp(const char *a, const char *b)            { return strcasecmp(a, b); }
int strcmpi(const char *a, const char *b)            { return strcasecmp(a, b); }
int strnicmp(const char *a, const char *b, size_t n) { return strncasecmp(a, b, n); }

char *strupr(char *s)
{
    char *p;
    for (p = s; *p; p++)
        *p = (char)toupper((unsigned char)*p);
    return s;
}

char *strlwr(char *s)
{
    char *p;
    for (p = s; *p; p++)
        *p = (char)tolower((unsigned char)*p);
    return s;
}

char *strrev(char *s)
{
    size_t i, j;
    if (!*s)
        return s;
    for (i = 0, j = strlen(s) - 1; i < j; i++, j--) {
        char t = s[i]; s[i] = s[j]; s[j] = t;
    }
    return s;
}

char *ultoa(unsigned long value, char *buf, int radix)
{
    char tmp[sizeof(unsigned long) * 8 + 1];
    int  i = 0, j = 0;

    if (radix < 2 || radix > 36) { buf[0] = '\0'; return buf; }
    do {
        int d = (int)(value % (unsigned)radix);
        tmp[i++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        value /= (unsigned)radix;
    } while (value);
    while (i)
        buf[j++] = tmp[--i];
    buf[j] = '\0';
    return buf;
}

char *ltoa(long value, char *buf, int radix)
{
    if (radix == 10 && value < 0) {
        buf[0] = '-';
        ultoa((unsigned long)(-(value + 1)) + 1u, buf + 1, radix);
        return buf;
    }
    return ultoa((unsigned long)value, buf, radix);
}

char *itoa(int value, char *buf, int radix)
{
    if (radix != 10)
        return ultoa((unsigned long)(unsigned int)value, buf, radix);
    return ltoa((long)value, buf, radix);
}

/* There are no drive letters on POSIX; report C: (drive 3) */
int _getdrive(void) { return 3; }

char *_getdcwd(int drive, char *buf, int maxlen)
{
    (void)drive;
    return getcwd(buf, (size_t)maxlen);
}

#endif /* POSIX */
