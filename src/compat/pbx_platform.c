/*
 * pbx_platform.c - PB-X portability layer implementation
 */
#define PBX_NO_UNLINK_MAP
#include "pbx_platform.h"
#if defined(PBX_WINDOWS)
  #include <windows.h>
#endif

#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <utime.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- drive mapping ------------------------------------------------ */

static char *drive_map[26];

/* directory maps: a DOS directory (C:\PB) to a host directory */
#define PBX_MAX_DIRMAPS 16
static struct { char *dos; size_t len; char *host; } dir_map[PBX_MAX_DIRMAPS];
static int dir_maps;

void pbx_map_dir(const char *dosDir, const char *hostDir)
{
    size_t l;
    char *d, *h;
    if (!dosDir || !hostDir || dir_maps >= PBX_MAX_DIRMAPS)
        return;
    d = strdup(dosDir);
    h = strdup(hostDir);
    if (!d || !h) { free(d); free(h); return; }
    for (l = strlen(d); l > 3 && (d[l-1] == '\\' || d[l-1] == '/'); )
        d[--l] = '\0';
    for (l = strlen(h); l > 1 && (h[l-1] == '\\' || h[l-1] == '/'); )
        h[--l] = '\0';
    dir_map[dir_maps].dos  = d;
    dir_map[dir_maps].len  = strlen(d);
    dir_map[dir_maps].host = h;
    dir_maps++;
}

/* PBX_MAP = C:\\BBS\\FILES=Q:\\files|... : pbxd's -M options, for the programs it starts */
static void maps_from_env(void)
{
    static int done;
    const char *e;
    char *b, *p, *q;
    if (done)
        return;
    done = 1;
    e = getenv("PBX_MAP");
    if (!e || !*e || !(b = strdup(e)))
        return;
    for (p = b; p && *p; p = q) {
        char *eq;
        q = strchr(p, '|');
        if (q) *q++ = '\0';
        eq = strchr(p, '=');
        if (!eq) continue;
        *eq++ = '\0';
        if (strlen(p) > 2)
            pbx_map_dir(p, eq);
        else if (*p)
            pbx_map_drive(*p, eq);
    }
    free(b);
}

/* the longest directory map that 'in' starts with (whole path parts) */
static int find_dir_map(const char *in)
{
    int i, best = -1;
    for (i = 0; i < dir_maps; i++) {
        size_t n = dir_map[i].len, k;
        for (k = 0; k < n; k++) {
            char a = in[k], b = dir_map[i].dos[k];
            if (a == '/') a = '\\';
            if (b == '/') b = '\\';
            if (toupper((unsigned char)a) != toupper((unsigned char)b))
                break;
        }
        if (k < n)
            continue;
        if (in[n] != '\0' && in[n] != '\\' && in[n] != '/')
            continue;                       /* C:\PB must not match C:\PBX */
        if (best < 0 || n > dir_map[best].len)
            best = i;
    }
    return best;
}

void pbx_map_drive(char drive, const char *hostDir)
{
    int i = toupper((unsigned char)drive) - 'A';
    if (i < 0 || i >= 26)
        return;
    free(drive_map[i]);
    drive_map[i] = NULL;
    if (hostDir && *hostDir) {
        size_t l = strlen(hostDir);
        drive_map[i] = (char *)malloc(l + 1);
        if (!drive_map[i])
            return;
        strcpy(drive_map[i], hostDir);
        /* no trailing separator: the rest of the path brings its own */
        while (l > 1 && (drive_map[i][l-1] == '/' || drive_map[i][l-1] == '\\'))
            drive_map[i][--l] = '\0';
    }
}

/* ------------------------------------------------------------------ */
/* PB-X data directory: when <system dir>\DATA\ exists, the data files  */
/* (CONFIG.PRO, *.PB, ...) live there.  A path to such a file in the    */
/* system directory goes to DATA\ - unless only the old place has it,   */
/* so an install that hasn't moved its files keeps working.  PEX files  */
/* and everything else see the same files, whatever path they use.      */
/* ------------------------------------------------------------------ */
#if defined(PBX_WINDOWS)
  #define PBX_PATHSEP '\\'
  #include <direct.h>
#else
  #define PBX_PATHSEP '/'
  #include <strings.h>
#endif
static char data_sys[1024];     /* host system dir, with separator */
static char data_dir[1024];     /* host DATA dir, with separator   */
static int  data_on = 0;

static int path_exists(const char *p)
{
    struct stat st;
#if !defined(PBX_WINDOWS)
    char buf[4096];
    snprintf(buf, sizeof buf, "%s", p);
    pbx_resolve_case(buf, sizeof buf);
    return stat(buf, &st) == 0;
#else
    return stat(p, &st) == 0;
#endif
}

static int is_data_name(const char *name)
{
    static const char *ext[] = { "PRO", "PB", "PBX", "BAK", "DAT", "INI", NULL };
    const char *dot = strrchr(name, '.');
    int i;
    if (!dot || strchr(name, '\\') || strchr(name, '/'))
        return 0;
    for (i = 0; ext[i]; i++)
        if (!strcasecmp(dot + 1, ext[i]))
            return 1;
    return 0;
}

/* PB-X: with a DATA directory the logs of the system directory (*.LOG) are in
   LOGS\, by the same rule: a log that is only in the old place stays there */
static int is_log_name(const char *name)
{
    const char *dot = strrchr(name, '.');
    return dot && !strchr(name, '\\') && !strchr(name, '/') && !strcasecmp(dot + 1, "LOG");
}

int pbx_set_data_dir(const char *sysPath)
{
    char host[1024], probe[1100];
    size_t l;
    data_on = 0;
    pbx_host_path(sysPath, host, sizeof host);
    l = strlen(host);
    if (l && host[l - 1] != '\\' && host[l - 1] != '/')
        snprintf(host + l, sizeof host - l, "%c", PBX_PATHSEP);
    snprintf(probe, sizeof probe, "%sDATA", host);
    if (!path_exists(probe))
        return 0;
    snprintf(data_sys, sizeof data_sys, "%s", host);
    snprintf(data_dir, sizeof data_dir, "%sDATA%c", host, PBX_PATHSEP);
    data_on = 1;
    snprintf(probe, sizeof probe, "%sLOGS", host);
    if (!path_exists(probe))
#if defined(PBX_WINDOWS)
        _mkdir(probe);
#else
        mkdir(probe, 0755);
#endif
    return 1;
}

char *pbx_log_path(const char *name, char *out, size_t size)
{
    char p[2048];
    snprintf(p, sizeof p, "%s%s", data_sys, name);
    snprintf(out, size, "%s", p);
    if (data_on) {
        snprintf(p, sizeof p, "%sLOGS%c%s", data_sys, PBX_PATHSEP, name);
        if (path_exists(p) || !path_exists(out))
            snprintf(out, size, "%s", p);
    }
#if !defined(PBX_WINDOWS)
    pbx_resolve_case(out, size);
#endif
    return out;
}

void pbx_move_logs(void)
{
    static const char *const log[] = { "PROBOARD.LOG", "DOWNLOAD.LOG", "UPLOAD.LOG", "ECHOTOSS.LOG", NULL };
    char from[2048], to[2048];
    int i;
    if (!data_on)
        return;
    for (i = 0; log[i]; i++) {
        snprintf(from, sizeof from, "%s%s", data_sys, log[i]);
        snprintf(to, sizeof to, "%sLOGS%c%s", data_sys, PBX_PATHSEP, log[i]);
        if (path_exists(to) || !path_exists(from))
            continue;
#if !defined(PBX_WINDOWS)
        pbx_resolve_case(from, sizeof from);
#endif
        (void)!rename(from, to);        /* open in another program: it stays, and is used there */
    }
}

const char *pbx_data_dir(void) { return data_on ? data_dir : NULL; }

static const char *const user_file[] = { "USERS.BBS", "USERSIDX.BBS", "USERSPB.BBS", "USERSXI.BBS", NULL };
static char old_user_dir[1024];                 /* host path, with separator */

void pbx_set_old_user_dir(const char *msgPath)
{
    char h[1000];
    size_t l;
    old_user_dir[0] = 0;
    if (!data_on || !msgPath || !*msgPath)
        return;
    pbx_host_path(msgPath, h, sizeof h);
    l = strlen(h);
    if (!l)
        return;
    snprintf(old_user_dir, sizeof old_user_dir, "%s%s", h, (h[l - 1] == '/' || h[l - 1] == '\\') ? "" : (PBX_PATHSEP == '/' ? "/" : "\\"));
}

/* 1: out is a user file, and is now the one in DATA (when that is the one to use) */
static int user_redirect(char *out, size_t size)
{
    char cand[4096], *base = out, *p;
    size_t l;
    int i;
    for (p = out; *p; p++)
        if (*p == '/' || *p == '\\')
            base = p + 1;
    for (i = 0; user_file[i] && strcasecmp(base, user_file[i]); i++)
        ;
    if (!user_file[i])
        return 0;
    l = (size_t)(base - out);
    if (!((l == strlen(data_sys) && !strncasecmp(out, data_sys, l)) ||
          (old_user_dir[0] && l == strlen(old_user_dir) && !strncasecmp(out, old_user_dir, l))))
        return 1;
    /* all four live where USERS.BBS is */
    snprintf(cand, sizeof cand, "%s%s", data_dir, user_file[0]);
    if (!path_exists(cand)) {
        char old[4096];
        snprintf(old, sizeof old, "%.*s%s", (int)l, out, user_file[0]);
        if (path_exists(old))
            return 1;
        if (old_user_dir[0]) {
            snprintf(old, sizeof old, "%s%s", old_user_dir, user_file[0]);
            if (path_exists(old))
                return 1;
        }
    }
    snprintf(cand, sizeof cand, "%s%s", data_dir, user_file[i]);
    snprintf(out, size, "%s", cand);
    return 1;
}

int pbx_move_user_files(const char *msgPath)
{
    char from[4][4096], to[4][4096];
    int have[4], i, done;
    pbx_set_old_user_dir(msgPath);
    if (!data_on || !old_user_dir[0] || !strcasecmp(old_user_dir, data_dir))
        return 0;
    for (i = 0; i < 4; i++) {
        snprintf(from[i], sizeof from[i], "%s%s", old_user_dir, user_file[i]);
        snprintf(to[i], sizeof to[i], "%s%s", data_dir, user_file[i]);
        if (path_exists(to[i]))
            return i ? -1 : 0;          /* moved before; half a set in DATA: leave it to the sysop */
#if !defined(PBX_WINDOWS)
        pbx_resolve_case(from[i], sizeof from[i]);
#endif
        have[i] = path_exists(from[i]);
        if (!i && !have[0])
            return 0;
    }
    /* USERS.BBS last: until it is in DATA everybody uses the old ones */
    for (done = 3; done >= 0; done--)
        if (have[done] && rename(from[done], to[done]) != 0)
            break;
    if (done < 0)
        return 1;
    for (i = done + 1; i < 4; i++)
        if (have[i])
            (void)!rename(to[i], from[i]);
    return -1;
}

static void data_redirect(char *out, size_t size)
{
    if (data_on && user_redirect(out, size))
        return;
    size_t l = strlen(data_sys);
    char cand[4096];
    if (!data_on || strncasecmp(out, data_sys, l))
        return;
    if (is_log_name(out + l))
        snprintf(cand, sizeof cand, "%sLOGS%c%s", data_sys, PBX_PATHSEP, out + l);
    else if (is_data_name(out + l))
        snprintf(cand, sizeof cand, "%s%s", data_dir, out + l);
    else
        return;
    if (path_exists(cand) || !path_exists(out))
        snprintf(out, size, "%s", cand);
}

char *pbx_host_path(const char *in, char *out, size_t size)
{
    const char *rest = in;
    const char *root = NULL;

    if (!size)
        return out;

    maps_from_env();
    if (in && dir_maps) {
        int m = find_dir_map(in);
        if (m >= 0) {
            snprintf(out, size, "%s%s", dir_map[m].host, in + dir_map[m].len);
            goto native;
        }
    }

    if (in && isalpha((unsigned char)in[0]) && in[1] == ':') {
        root = drive_map[toupper((unsigned char)in[0]) - 'A'];
        if (root)
            rest = in + 2;
    }

    if (root) {
        /* "C:FOO" (drive-relative) is treated like "C:\FOO" */
        int sep = (rest[0] == '\\' || rest[0] == '/');
        snprintf(out, size, "%s%s%s", root, sep ? "" : "/", rest);
    } else
        snprintf(out, size, "%s", in ? in : "");

native:
#if !defined(PBX_WINDOWS)
    pbx_native_path(out);
#else
    {
        char *p;
        for (p = out; *p; p++)
            if (*p == '/')
                *p = '\\';
    }
#endif
    data_redirect(out, size);
    return out;
}

int pbx_chdir(const char *path)
{
    char native[4096];
    pbx_host_path(path, native, sizeof native);
#if defined(PBX_WINDOWS)
    return SetCurrentDirectoryA(native) ? 0 : -1;
#else
    pbx_resolve_case(native, sizeof native);
    return chdir(native);
#endif
}

int pbx_copy_file_time(const char *src, const char *dst)
{
    char s[4096], d[4096];
    struct stat st;
    struct utimbuf ut;

    pbx_host_path(src, s, sizeof s);
    pbx_host_path(dst, d, sizeof d);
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
    char native[4096];
    pbx_host_path(path, native, sizeof native);
#if defined(PBX_WINDOWS)
    return _mkdir(native);
#else
    return mkdir(native, 0777);
#endif
}

#if defined(PBX_WINDOWS)

#include <windows.h>
#include <io.h>

void pbx_delay(unsigned ms) { Sleep(ms); }

unsigned sleep(unsigned seconds) { Sleep(seconds * 1000); return 0; }

/* sopen() with the drive mapping applied (pbx_platform.h maps sopen here) */
#undef sopen
#undef _sopen
int pbx_sopen(const char *path, int oflag, int shflag, ...)
{
    char native[4096];
    int  mode = _S_IREAD | _S_IWRITE;

    if (oflag & _O_CREAT) {
        va_list ap;
        va_start(ap, shflag);
        mode = va_arg(ap, int);
        va_end(ap);
    }
    pbx_host_path(path, native, sizeof native);
    return _sopen(native, oflag, shflag, mode);
}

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

    pbx_host_path(path, native, sizeof native);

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

int pbx_unlink(const char *path)
{
    char native[4096];
    pbx_host_path(path, native, sizeof native);
    pbx_resolve_case(native, sizeof native);
    return remove(native);
}

#endif /* POSIX */
