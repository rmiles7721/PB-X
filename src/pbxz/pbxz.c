/*
 * pbxz.c - PB-X: Infocom and other Z-machine games (versions 1-5, 7, 8)
 *
 * A door: reads the caller from stdin, writes ANSI to stdout.  The game
 * machine is Frotz (src/ext/frotz, GPL 2+); this is its screen and keyboard.
 *
 *   pbxz -d<folder> [-u<user name>] [-w<columns>] [-h<rows>] [-t<minutes>] [story]
 *
 * folder: the story files and PBXZ.INI (words, colours, titles); saved games go
 * to SAVES in it, nine for each caller and story.  Without a story the caller
 * gets a list.  A game can write no other files.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "frotz.h"
#include <ctype.h>
#include <dirent.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <direct.h>
#else
#include <sys/select.h>
#include <unistd.h>
#include <strings.h>
#endif

f_setup_t f_setup;
const char frotz_version[] = "2.44", frotz_v_major[] = "2", frotz_v_minor[] = "44", frotz_v_build[] = "pbx";

static char g_dir[512] = ".", g_user[64] = "caller", g_story[600], g_base[64];
static int g_cols = 80, g_rows = 24, g_idle = 15;
static int g_attr = 0, g_fg = DEFAULT_COLOUR, g_bg = DEFAULT_COLOUR;
static long g_start;                                       /* where the story starts in the file (Blorb) */

/* ---------------------------------------------------- PBXZ.INI words */
static struct { const char *key, *def; char *val; } W[] = {
   { "title",    "|CL|15Interactive fiction|CR|08----------------------------------------|CR|CR", 0 },
   { "row",      "|14%2d|08) |07%-32.32s", 0 },
   { "ask",      "|CR|CR|07Which story, or |15Q|07 to leave: |15", 0 },
   { "none",     "|CR|14There are no stories yet.|CR", 0 },
   { "more",     "|08[|07MORE|08]|07", 0 },
   { "save",     "|11Save as number |15(1-9)|11, Enter = 1: |07", 0 },
   { "restore",  "|11Saved games:|15%s|11. Which one: |07", 0 },
   { "nosaves",  "|11You have no saved games of this story.|07", 0 },
   { "nofile",   "|CR|12This story can't be read.|07|CR", 0 },
   { "version6", "|CR|12This story needs pictures (version 6), which can't be played here.|07|CR", 0 },
   { "idle",     "|CR|12Nobody there. Your game has ended.|07|CR", 0 },
   { "end",      "|CR|CR|07Press a key ...", 0 },
   { "colour",   "|07", 0 },
   { 0, 0, 0 } };
static const char *word(const char *k) { int i; for(i = 0; W[i].key; i++) if(!strcmp(W[i].key, k)) return W[i].val ? W[i].val : W[i].def; return ""; }
static struct { char file[64], title[64]; } T[400];
static int nT;

static void
load_ini(void)
{
   char p[600], l[512], sec[32] = "";
   FILE *f;
   snprintf(p, sizeof p, "%s%cPBXZ.INI", g_dir, PATH_SEPARATOR);
   f = fopen(p, "rt");
   while(f && fgets(l, sizeof l, f))
   {
      char *e = l + strlen(l), *v, *k = l;
      while(e > l && strchr(" \t\r\n", e[-1])) *--e = 0;
      while(*k == ' ' || *k == '\t') k++;
      if(!*k || *k == ';') continue;
      if(*k == '[') { snprintf(sec, sizeof sec, "%.30s", k + 1); if((v = strchr(sec, ']'))) *v = 0; continue; }
      if(!(v = strchr(k, '='))) continue;
      e = v; *v++ = 0;
      while(e > k && strchr(" \t", e[-1])) *--e = 0;
      while(*v == ' ' || *v == '\t') v++;
      if(*v == '"' && v[strlen(v) - 1] == '"' && v[1]) { v++; v[strlen(v) - 1] = 0; }
      if(!strcasecmp(sec, "Titles") && nT < 400) { snprintf(T[nT].file, 64, "%.63s", k); snprintf(T[nT++].title, 64, "%.63s", v); }
      if(!strcasecmp(sec, "Text"))
      {
         int i;
         for(i = 0; W[i].key; i++) if(!strcasecmp(W[i].key, k))
         {
            const char *a = v, *b = W[i].def;              /* its % fields must be the ones the program fills in */
            int ok = 1;
            do { a = strchr(a, '%'); b = strchr(b, '%'); if(!a != !b) ok = 0; if(a && b) { a += strcspn(a + 1, "sd%") + 1; b += strcspn(b + 1, "sd%") + 1; if(*a != *b || !*a) { ok = 0; break; } a++; b++; } } while(a && b && ok);
            if(ok) W[i].val = strdup(v);
         }
      }
   }
   if(f) fclose(f);
}

/* ------------------------------------------------------ the terminal */
static void leave(int code) { fputs("\033[r\033[0m\r\n", stdout); fflush(stdout); exit(code); }

/* text with |00-|15 |16-|23 |CR |CL */
static void
say(const char *fmt, ...)
{
   static const char PC[] = "04261537";
   char b[2000], *s;
   va_list a;
   va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
   for(s = b; *s; s++)
   {
      if(*s == '|' && isdigit((unsigned char)s[1]) && isdigit((unsigned char)s[2]))
      {
         int n = (s[1] - '0') * 10 + s[2] - '0';
         if(n < 16) printf("\033[0;%s3%cm", n > 7 ? "1;" : "", PC[n & 7]); else if(n < 24) printf("\033[4%cm", PC[n - 16]);
         s += 2;
      }
      else if(*s == '|' && s[1] == 'C' && s[2] == 'R') { fputs("\r\n", stdout); s += 2; }
      else if(*s == '|' && s[1] == 'C' && s[2] == 'L') { fputs("\033[2J\033[H", stdout); s += 2; }
      else putchar(*s);
   }
   fflush(stdout);
}

/* a byte from the caller; -1 = none in ms; the program ends when the caller has gone */
static int
rawkey(int ms)
{
   unsigned char c;
#ifdef _WIN32
   HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
   DWORD n = 0, t0 = GetTickCount();
   for(;;)
   {
      if(!PeekNamedPipe(h, NULL, 0, NULL, &n, NULL))
      {
         if(GetFileType(h) == FILE_TYPE_CHAR) { n = WaitForSingleObject(h, 20) == WAIT_OBJECT_0; }     /* a console (local test) */
         else leave(0);
      }
      if(n) { if(!ReadFile(h, &c, 1, &n, NULL) || !n) leave(0); return c; }
      if((int)(GetTickCount() - t0) >= ms) return -1;
      Sleep(15);
   }
#else
   fd_set s;
   struct timeval tv;
   FD_ZERO(&s); FD_SET(0, &s);
   tv.tv_sec = ms / 1000; tv.tv_usec = ms % 1000 * 1000;
   if(select(1, &s, 0, 0, &tv) <= 0) return -1;
   if(read(0, &c, 1) != 1) leave(0);
   return c;
#endif
}

/* a key as Frotz knows it; tenths = time limit (0 = none), ZC_TIME_OUT when it is over */
static int
getkey(int tenths)
{
   static int lastCr;
   long idle = g_idle * 60000L, wait = tenths > 0 ? tenths * 100L : idle, step;
   static long quiet;
   fflush(stdout);
   for(;;)
   {
      int c;
      step = wait > 1000 ? 1000 : wait;
      c = rawkey((int)step);
      if(c < 0)
      {
         wait -= step; quiet += step;
         if(quiet >= idle) { say("%s", word("idle")); leave(1); }
         if(wait <= 0) return ZC_TIME_OUT;
         continue;
      }
      quiet = 0;
      if(c == '\n' && lastCr) { lastCr = 0; continue; }
      lastCr = c == '\r';
      if(c == '\r' || c == '\n') return ZC_RETURN;
      if(c == 8 || c == 127) return ZC_BACKSPACE;
      if(c == 27)
      {
         int d = rawkey(150);
         if(d == '[' || d == 'O')
         {
            do d = rawkey(150); while(d >= 0 && (isdigit(d) || d == ';'));
            if(d == 'A') return ZC_ARROW_UP;
            if(d == 'B') return ZC_ARROW_DOWN;
            if(d == 'D') return ZC_ARROW_LEFT;
            if(d == 'C') return ZC_ARROW_RIGHT;
            continue;
         }
         return ZC_ESCAPE;
      }
      if(c >= 32 && c < 127) return c;
      if(c >= 128)                                         /* CP437 letters the games know */
      {
         static const unsigned char cp[] = { 0x84,0xE4, 0x94,0xF6, 0x81,0xFC, 0x8E,0xC4, 0x99,0xD6, 0x9A,0xDC, 0xE1,0xDF, 0x82,0xE9, 0x8A,0xE8, 0x85,0xE0, 0xA0,0xE1, 0xA1,0xED, 0xA2,0xF3, 0xA3,0xFA, 0xA4,0xF1, 0x87,0xE7, 0 };
         int i;
         for(i = 0; cp[i]; i += 2) if(cp[i] == c) return cp[i + 1];
      }
   }
}

/* ------------------------------------------------------ Frotz's side */
static void
put(zchar z)
{
   static const char L1[] =                                /* Latin-1 A0-FF in CP437 */
      " \xAD\x9B\x9C" "o\x9D|\x15\"c\xA6\xAE\xAA-r-" "\xF8\xF1\xFD" "3'\xE6\x14\xFA,1\xA7\xAF\xAC\xAB" "3\xA8"
      "AAAA\x8E\x8F\x92\x80" "E\x90" "EEIIII" "D\xA5" "OOOO\x99xOUUU\x9AYP\xE1"
      "\x85\xA0\x83" "a\x84\x86\x91\x87\x8A\x82\x88\x89\x8D\xA1\x8C\x8B" "d\xA4\x95\xA2\x93" "o\x94\xF6o\x97\xA3\x96\x81yp\x98";
   if(z >= 0xA0) putchar(L1[z - 0xA0]);
   else if(z >= 32 && z < 127) putchar(z);
}
static void
attr(void)
{
   static const char map[] = "0123456777";                 /* Infocom black red green yellow blue magenta cyan white, from 2 */
   int bold = g_attr & (BOLDFACE_STYLE | EMPHASIS_STYLE), fg = g_fg, bg = g_bg;
   const char *base = word("colour");
   if(fg <= 1 && bg <= 1 && !g_attr) { say("%s", base); return; }
   if(g_attr & EMPHASIS_STYLE && fg <= 1) fg = CYAN_COLOUR;
   fputs("\033[0", stdout);
   if(bold) fputs(";1", stdout);
   if(g_attr & REVERSE_STYLE) fputs(";7", stdout);
   printf(";3%c", fg >= 2 && fg <= 9 ? map[fg - 2] : '7');
   if(bg >= 2 && bg <= 9) printf(";4%c", map[bg - 2]);
   putchar('m');
}
void os_set_text_style(int x) { g_attr = x; attr(); }
void os_set_colour(int f, int b) { g_fg = f; g_bg = b; attr(); }
void os_set_font(int x) { (void)x; }
int  os_font_data(int font, int *h, int *w) { if(font != TEXT_FONT && font != FIXED_WIDTH_FONT) return 0; *h = *w = 1; return 1; }
int  os_char_width(zchar z) { (void)z; return 1; }
int  os_string_width(const zchar *s) { int n = 0; for(; *s; s++) if(*s == ZC_NEW_STYLE || *s == ZC_NEW_FONT) s++; else n++; return n; }     /* (style 0 is a style) */
void os_set_cursor(int r, int c) { printf("\033[%d;%dH", r, c); }
void os_display_char(zchar c) { if(c == ZC_INDENT) fputs("   ", stdout); else if(c == ZC_GAP) fputs("  ", stdout); else put(c); }
void os_display_string(const zchar *s)
{
   for(; *s; s++)
      if(*s == ZC_NEW_STYLE) os_set_text_style(*++s);
      else if(*s == ZC_NEW_FONT) s++;
      else os_display_char(*s);
}
void
os_erase_area(int top, int left, int bottom, int right, int win)
{
   int r;
   (void)win;
   fputs("\0337", stdout);
   if(top == 1 && left == 1 && bottom >= g_rows && right >= g_cols) fputs("\033[2J", stdout);
   else for(r = top; r <= bottom; r++)
   {
      printf("\033[%d;%dH", r, left);
      if(right >= g_cols) fputs("\033[K", stdout); else { int c; for(c = left; c <= right; c++) putchar(' '); }
   }
   fputs("\0338", stdout);
}
void
os_scroll_area(int top, int left, int bottom, int right, int units)
{
   (void)left; (void)right;
   if(!units) return;
   printf("\0337\033[%d;%dr\033[%d;1H", top, bottom, units > 0 ? bottom : top);
   if(units > 0) while(units--) putchar('\n'); else while(units++) fputs("\033M", stdout);
   fputs("\033[r\0338", stdout);
}
void os_more_prompt(void)
{
   int n = 0; const char *p;
   say("%s", word("more"));
   for(p = word("more"); *p; p++) if(*p == '|' && isdigit((unsigned char)p[1])) p += 2; else n++;
   getkey(0);
   printf("\033[%dD\033[K", n);
   attr();
}
void os_beep(int n) { (void)n; putchar(7); }
zchar os_read_key(int timeout, int cursor) { int k; (void)cursor; k = getkey(timeout); return (zchar)k; }
zchar
os_read_line(int max, zchar *buf, int timeout, int width, int continued)
{
   int n = 0, k;
   (void)continued;
   while(buf[n]) n++;
   if(max > width - 1 && width > 1) max = width - 1;
   for(;;)
   {
      k = getkey(timeout);
      if(k == ZC_TIME_OUT) break;
      if(k == ZC_RETURN) break;
      if(k == ZC_BACKSPACE) { if(n) { buf[--n] = 0; fputs("\b \b", stdout); } continue; }
      if(k == ZC_ESCAPE) { while(n) { buf[--n] = 0; fputs("\b \b", stdout); } continue; }
      if(k >= ZC_ARROW_MIN && is_terminator((zchar)k)) break;
      if((k >= 32 && k < 127) || k >= ZC_LATIN1_MIN) if(n < max) { buf[n++] = (zchar)k; buf[n] = 0; put((zchar)k); }
   }
   return (zchar)k;
}

static void
save_path(char *p, size_t size, int n)
{
   char u[64];
   int i, j = 0;
   for(i = 0; g_user[i] && j < 40; i++) u[j++] = isalnum((unsigned char)g_user[i]) ? (char)toupper((unsigned char)g_user[i]) : '_';
   u[j] = 0;
   snprintf(p, size, "%s%cSAVES%c%s-%s-%d.QZL", g_dir, PATH_SEPARATOR, PATH_SEPARATOR, u, g_base, n);
}
/* a new line in the game's window: our questions scroll it, not the whole screen */
static void newline(void) { os_scroll_area(2, 1, g_rows, g_cols, 1); os_set_cursor(g_rows, 1); }
int
os_read_file_name(char *name, const char *def, int flag)
{
   char have[40] = "", p[600];
   int i, k;
   struct stat st;
   (void)def;
   if(flag != FILE_SAVE && flag != FILE_RESTORE) return 0;           /* no transcripts, recordings, auxiliary files */
   for(i = 1; i <= 9; i++) { save_path(p, sizeof p, i); if(!stat(p, &st)) sprintf(have + strlen(have), " %d", i); }
   newline();
   if(flag == FILE_RESTORE && !*have) { say("%s", word("nosaves")); newline(); attr(); return 0; }
   if(flag == FILE_SAVE) say("%s", word("save")); else say(word("restore"), have);
   do k = getkey(0); while(k != ZC_RETURN && k != ZC_ESCAPE && (k < '1' || k > '9'));
   if(k == ZC_ESCAPE) { newline(); attr(); return 0; }
   if(k == ZC_RETURN) k = flag == FILE_SAVE ? '1' : have[1];
   printf("%c", k);
   newline();
   attr();
   save_path(p, sizeof p, k - '0');
   if(strlen(p) >= MAX_FILE_NAME) return 0;
   strcpy(name, p);
   return 1;
}
void os_init_screen(void)
{
   if(h_version == V3) { h_config |= CONFIG_SPLITSCREEN; }
   if(h_version >= V4) h_config |= CONFIG_BOLDFACE | CONFIG_EMPHASIS | CONFIG_FIXED | CONFIG_TIMEDINPUT;
   if(h_version >= V5) { h_config |= CONFIG_COLOUR; h_flags &= (zword)~(GRAPHICS_FLAG | SOUND_FLAG | MOUSE_FLAG | MENU_FLAG); }
   if(h_version >= V5 && f_setup.undo_slots == 0) h_flags &= (zword)~UNDO_FLAG;
   h_screen_rows = (zbyte)g_rows; h_screen_cols = (zbyte)g_cols;
   h_screen_width = (zword)g_cols; h_screen_height = (zword)g_rows;
   h_font_width = h_font_height = 1;
   h_default_foreground = WHITE_COLOUR; h_default_background = BLACK_COLOUR;
   h_interpreter_number = INTERP_DEC_20; h_interpreter_version = 'F';
   fputs("\033[0m\033[2J\033[H", stdout);
   attr();
}
void os_reset_screen(void)
{
   g_attr = 0; g_fg = g_bg = DEFAULT_COLOUR;
   say("%s", word("end"));
   getkey(0);
   fputs("\033[r\033[0m\033[2J\033[H", stdout);
   fflush(stdout);
}
void os_restart_game(int s) { (void)s; }
int  os_random_seed(void) { return (int)(time(0) & 0x7fff); }
void os_fatal(const char *s, ...) { printf("\033[r\r\n%s\r\n", s); leave(1); }
void os_warn(const char *s, ...) { (void)s; }
void os_quit(void) { leave(0); }
void os_init_sound(void) {}
void os_prepare_sample(int n) { (void)n; }
void os_finish_with_sample(int n) { (void)n; }
void os_start_sample(int a, int b, int c, zword d) { (void)a; (void)b; (void)c; (void)d; }
void os_stop_sample(int n) { (void)n; }
int  os_peek_colour(void) { return BLACK_COLOUR; }
int  os_picture_data(int n, int *h, int *w) { (void)n; *h = *w = 0; return 0; }
void os_draw_picture(int n, int r, int c) { (void)n; (void)r; (void)c; }
zword os_read_mouse(void) { return 0; }
bool os_repaint_window(int a, int b, int c, int d, int e, int f) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return FALSE; }
void os_tick(void) {}
FILE *os_load_story(void) { FILE *f = fopen(g_story, "rb"); if(f && g_start) fseek(f, g_start, SEEK_SET); return f; }
int  os_storyfile_seek(FILE *f, long o, int w) { return w == SEEK_SET ? fseek(f, g_start + o, SEEK_SET) : fseek(f, o, w); }
int  os_storyfile_tell(FILE *f) { return (int)(ftell(f) - g_start); }
void os_init_setup(void)
{
   memset(&f_setup, 0, sizeof f_setup);
   f_setup.undo_slots = MAX_UNDO_SLOTS;
   f_setup.script_cols = 80;
   f_setup.err_report_mode = ERR_REPORT_NEVER;
}
char *my_strdup(char *s) { return strdup(s); }

/* the version of a story file (and where it starts, in a Blorb); 0 = not one */
static int
story_version(const char *path)
{
   unsigned char b[64];
   long size, at = 12;
   int v = 0;
   FILE *f = fopen(path, "rb");
   g_start = 0;
   if(!f) return 0;
   fseek(f, 0, SEEK_END); size = ftell(f); rewind(f);
   if(fread(b, 1, 64, f) == 64)
   {
      if(!memcmp(b, "FORM", 4) && !memcmp(b + 8, "IFRS", 4))
         while(at + 8 < size && !fseek(f, at, SEEK_SET) && fread(b, 1, 8, f) == 8)
         {
            long n = (long)b[4] << 24 | (long)b[5] << 16 | (long)b[6] << 8 | b[7];
            if(!memcmp(b, "ZCOD", 4)) { v = fgetc(f); g_start = at + 8; break; }
            if(n < 0) break;
            at += 8 + n + (n & 1);
         }
      else if(b[0] >= 1 && b[0] <= 8 && size >= 1024 && isalnum(b[0x12]) ) v = b[0];
      else if(b[0] >= 1 && b[0] <= 8 && size >= 1024) v = b[0];
   }
   fclose(f);
   return v;
}

static struct { char file[64], title[64]; } L[200];
static int byTitle(const void *a, const void *b) { return strcasecmp((const char *)a + 64, (const char *)b + 64); }
static int
choose(void)
{
   int n = 0, i, page = g_rows - 8, first = 0;
   DIR *d = opendir(g_dir);
   struct dirent *e;
   if(g_cols >= 76) page *= 2;
   while(d && n < 200 && (e = readdir(d)))
   {
      const char *x = strrchr(e->d_name, '.');
      if(!x || strlen(e->d_name) > 60) continue;
      if(strcasecmp(x, ".dat") && strcasecmp(x, ".zblorb") && strcasecmp(x, ".zlb") && !(tolower((unsigned char)x[1]) == 'z' && x[2] >= '1' && x[2] <= '8' && !x[3])) continue;
      strcpy(L[n].file, e->d_name);
      snprintf(L[n].title, 64, "%.*s", (int)(x - e->d_name), e->d_name);
      for(i = 0; i < nT; i++) if(!strcasecmp(T[i].file, e->d_name)) strcpy(L[n].title, T[i].title);
      n++;
   }
   if(d) closedir(d);
   if(!n) { say("%s", word("none")); say("%s", word("end")); getkey(0); return 0; }
   qsort(L, (size_t)n, sizeof L[0], byTitle);
   for(;;)
   {
      char in[8] = ""; int k, c = 0;
      say("%s", word("title"));
      for(i = first; i < n && i < first + page; i++) { say(word("row"), i + 1, L[i].title); if(g_cols < 76 || ((i - first) & 1) || i + 1 == n || i + 1 == first + page) say("|CR"); }
      say("%s", word("ask"));
      while((k = getkey(0)) != ZC_RETURN)
      {
         if(k == ZC_BACKSPACE && c) { in[--c] = 0; fputs("\b \b", stdout); }
         if(!c && (k == 'q' || k == 'Q' || k == ZC_ESCAPE)) return 0;
         if(k >= '0' && k <= '9' && c < 3) { in[c++] = (char)k; in[c] = 0; putchar(k); }
      }
      if(c && (k = atoi(in)) >= 1 && k <= n) { snprintf(g_story, sizeof g_story, "%s%c%s", g_dir, PATH_SEPARATOR, L[k - 1].file); return 1; }
      if(!c) { first += page; if(first >= n) { if(first == page && n <= page) return 0; first = 0; } }      /* Enter: the next page */
   }
}

void
os_process_arguments(int argc, char *argv[])
{
   int i, v;
   const char *b;
   char *p;
#ifdef _WIN32
   _setmode(0, _O_BINARY); _setmode(1, _O_BINARY);
#endif
   setvbuf(stdout, NULL, _IOFBF, 8192);
   for(i = 1; i < argc; i++)
   {
      const char *a = argv[i];
      if(a[0] != '-') { snprintf(g_story, sizeof g_story, "%s", a); continue; }
      if(a[1] == 'd') snprintf(g_dir, sizeof g_dir, "%s", a + 2);
      if(a[1] == 'u') { snprintf(g_user, sizeof g_user, "%s", a + 2); for(p = g_user; *p; p++) if(*p == '_') *p = ' '; }
      if(a[1] == 'w' && (v = atoi(a + 2)) >= 40 && v <= 250) g_cols = v;
      if(a[1] == 'h' && (v = atoi(a + 2)) >= 10 && v <= 100) g_rows = v;
      if(a[1] == 't' && (v = atoi(a + 2)) >= 1) g_idle = v;
   }
   i = (int)strlen(g_dir);
   while(i > 1 && (g_dir[i - 1] == '/' || g_dir[i - 1] == '\\')) g_dir[--i] = 0;
   load_ini();
   {
      char s[600];
      snprintf(s, sizeof s, "%s%cSAVES", g_dir, PATH_SEPARATOR);
#ifdef _WIN32
      _mkdir(s);
#else
      mkdir(s, 0755);
#endif
   }
   if(!g_story[0]) { if(!choose()) leave(0); }
   else if(!strpbrk(g_story, "/\\:")) { char s[600]; snprintf(s, sizeof s, "%.400s%c%.180s", g_dir, PATH_SEPARATOR, g_story); strcpy(g_story, s); }
   v = story_version(g_story);
   if(v < 1 || v > 8 || v == 6) { say("%s", word(v == 6 ? "version6" : "nofile")); say("%s", word("end")); getkey(0); leave(1); }
   for(b = g_story + strlen(g_story); b > g_story && b[-1] != '/' && b[-1] != '\\' && b[-1] != ':'; b--) ;
   for(i = 0; b[i] && b[i] != '.' && i < 40; i++) g_base[i] = isalnum((unsigned char)b[i]) ? (char)toupper((unsigned char)b[i]) : '_';
   g_base[i] = 0;
   f_setup.story_file = strdup(g_story); f_setup.story_name = strdup(g_base);
   f_setup.save_name = strdup("save"); f_setup.script_name = strdup("x"); f_setup.command_name = strdup("x"); f_setup.aux_name = strdup("x");
}
