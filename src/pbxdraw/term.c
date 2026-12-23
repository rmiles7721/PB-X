/*
 * term.c - PB-X pbxdraw: terminal input/output without curses
 *
 * Output: a back buffer of cells and a copy of what the terminal shows;
 * term_flush() sends only the cells that changed (cursor moves, colour
 * changes, characters), which matters over a 9600 or telnet line.
 * Characters are CP437; with UTF-8 on (Linux terminals) they are turned
 * into Unicode.
 *
 * Input: bytes from standard input.  ESC [ ... and ESC O ... sequences
 * become arrow/function keys, ESC followed by a key is Alt+key, and an
 * ESC with nothing after it (within a short wait) is the Esc key.
 *
 * Copyright (C) 2026 PB-X contributors.  GNU GPL version 2 or later.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "term.h"
#include "cp437.h"

#ifdef _WIN32
#  include <windows.h>
#  include <io.h>
#  include <fcntl.h>
#else
#  include <unistd.h>
#  include <termios.h>
#  include <poll.h>
#  include <sys/ioctl.h>
#endif

#define MAXR 100
#define MAXC 200

static int  g_rows = 24, g_cols = 80;
static bool g_utf8 = false;
static int  back[MAXR][MAXC], shown[MAXR][MAXC];
static int  cur_y = 0, cur_x = 0;
static int  out_attr = -1;
static char obuf[16384];
static int  olen = 0;
static int  pend = -1;               /* a byte read ahead */

#ifdef _WIN32
static HANDLE hin, hout;
static DWORD  oldin, oldout;
static bool   incon = false, outcon = false;
static UINT   oldcp = 0;
#else
static struct termios oldtio;
static bool   intty = false;
#endif

static void
out_flush(void)
{
   if(!olen) return;
#ifdef _WIN32
   DWORD w;
   WriteFile(hout, obuf, olen, &w, NULL);
#else
   ssize_t r = write(1, obuf, olen);
   (void)r;
#endif
   olen = 0;
}

static void
out(const char *s, int n)
{
   if(olen + n > (int)sizeof obuf) out_flush();
   memcpy(obuf + olen, s, n);
   olen += n;
}

static void outs(const char *s) { out(s, (int)strlen(s)); }

static void
outch(int ch)
{
   ch &= 0xFF;
   if(!g_utf8)
   {
      char c = (char)ch;
      /* control characters would move the cursor: show a space */
      if(ch < 32 || ch == 127) c = ' ';
      out(&c, 1);
      return;
   }
   unsigned u = cp437_uni[ch];
   char b[4];
   if(u < 0x80)      { b[0] = (char)u; out(b, 1); }
   else if(u < 0x800){ b[0] = (char)(0xC0 | (u >> 6)); b[1] = (char)(0x80 | (u & 0x3F)); out(b, 2); }
   else              { b[0] = (char)(0xE0 | (u >> 12)); b[1] = (char)(0x80 | ((u >> 6) & 0x3F));
                       b[2] = (char)(0x80 | (u & 0x3F)); out(b, 3); }
}

static void
setattr(int a)
{
   if(a == out_attr) return;
   static const int ansi[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };   /* DOS -> ANSI order */
   char s[32];
   snprintf(s, sizeof s, "\x1b[0;%s%s3%d;4%dm",
            (a & 0x08) ? "1;" : "", (a & 0x80) ? "5;" : "",
            ansi[a & 7], ansi[(a >> 4) & 7]);
   outs(s);
   out_attr = a;
}

static void
gotoyx(int y, int x)
{
   char s[24];
   snprintf(s, sizeof s, "\x1b[%d;%dH", y + 1, x + 1);
   outs(s);
}

void
term_init(bool utf8, int rows, int cols)
{
   g_utf8 = utf8;
#ifdef _WIN32
   hin  = GetStdHandle(STD_INPUT_HANDLE);
   hout = GetStdHandle(STD_OUTPUT_HANDLE);
   incon  = GetConsoleMode(hin,  &oldin)  != 0;
   outcon = GetConsoleMode(hout, &oldout) != 0;
   if(incon)
      SetConsoleMode(hin, ENABLE_VIRTUAL_TERMINAL_INPUT);   /* keys as VT sequences, no echo */
   if(outcon)
   {
      SetConsoleMode(hout, oldout | ENABLE_PROCESSED_OUTPUT | 0x0004 /* VT processing */);
      oldcp = GetConsoleOutputCP();
      if(!utf8) SetConsoleOutputCP(437);
      else      SetConsoleOutputCP(65001);
      CONSOLE_SCREEN_BUFFER_INFO bi;
      if(GetConsoleScreenBufferInfo(hout, &bi))
      {
         if(!rows) rows = bi.srWindow.Bottom - bi.srWindow.Top + 1;
         if(!cols) cols = bi.srWindow.Right - bi.srWindow.Left + 1;
      }
   }
#else
   intty = isatty(0);
   if(intty)
   {
      struct termios t;
      tcgetattr(0, &oldtio);
      t = oldtio;
      t.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
      t.c_iflag &= ~(IXON | ICRNL | INLCR);
      t.c_cc[VMIN] = 1; t.c_cc[VTIME] = 0;
      tcsetattr(0, TCSANOW, &t);
   }
   if(isatty(1))
   {
      struct winsize ws;
      if(!ioctl(1, TIOCGWINSZ, &ws))
      {
         if(!rows && ws.ws_row) rows = ws.ws_row;
         if(!cols && ws.ws_col) cols = ws.ws_col;
      }
   }
#endif
   if(rows > 0) g_rows = rows;
   if(cols > 0) g_cols = cols;
   if(g_rows > MAXR) g_rows = MAXR;
   if(g_cols > MAXC) g_cols = MAXC;
   if(g_rows < 5) g_rows = 5;
   if(g_cols < 40) g_cols = 40;
   for(int y = 0; y < MAXR; y++)
      for(int x = 0; x < MAXC; x++) back[y][x] = 0x0720;
   outs("\x1b[0m\x1b[2J\x1b[H");
   term_invalidate();
}

void
term_restore(void)
{
   outs("\x1b[0m\x1b[2J\x1b[H");
   out_flush();
#ifdef _WIN32
   if(incon)  SetConsoleMode(hin, oldin);
   if(outcon) { SetConsoleMode(hout, oldout); if(oldcp) SetConsoleOutputCP(oldcp); }
#else
   if(intty) tcsetattr(0, TCSANOW, &oldtio);
#endif
}

int  term_rows(void) { return g_rows; }
int  term_cols(void) { return g_cols; }
bool term_utf8(void) { return g_utf8; }

void
term_put(int y, int x, int cell)
{
   if(y >= 0 && y < g_rows && x >= 0 && x < g_cols) back[y][x] = cell & 0xFFFF;
}

void
term_puts(int y, int x, int attr, const char *s)
{
   for(; *s && x < g_cols; s++, x++) term_put(y, x, (attr << 8) | (unsigned char)*s);
}

void
term_fill(int y, int x, int n, int cell)
{
   while(n-- > 0) term_put(y, x++, cell);
}

void term_cursor(int y, int x) { cur_y = y; cur_x = x; }

void
term_invalidate(void)
{
   for(int y = 0; y < MAXR; y++)
      for(int x = 0; x < MAXC; x++) shown[y][x] = -1;
   out_attr = -1;
}

void
term_flush(void)
{
   int py = -1, px = -1;
   for(int y = 0; y < g_rows; y++)
      for(int x = 0; x < g_cols; x++)
      {
         if(back[y][x] == shown[y][x]) continue;
         /* never write the bottom-right cell: many terminals scroll */
         if(y == g_rows - 1 && x == g_cols - 1) { shown[y][x] = back[y][x]; continue; }
         if(py != y || px != x) gotoyx(y, x);
         setattr((back[y][x] >> 8) & 0xFF);
         outch(back[y][x] & 0xFF);
         shown[y][x] = back[y][x];
         py = y; px = x + 1;
      }
   gotoyx(cur_y, cur_x);
   out_flush();
}

/* ---- input ---- */

/* one byte; wait_ms < 0 waits for ever, else returns -2 on timeout */
static int
rawbyte(int wait_ms)
{
   if(pend >= 0) { int c = pend; pend = -1; return c; }
#ifdef _WIN32
   if(incon)
   {
      if(wait_ms >= 0 && WaitForSingleObject(hin, wait_ms) != WAIT_OBJECT_0) return -2;
      for(;;)
      {
         /* ReadFile in VT input mode gives the bytes the keys make */
         char c; DWORD n = 0;
         if(!ReadFile(hin, &c, 1, &n, NULL)) return -1;
         if(n == 1) return (unsigned char)c;
      }
   }
   if(wait_ms >= 0)
   {
      DWORD avail = 0, waited = 0;
      while(PeekNamedPipe(hin, NULL, 0, NULL, &avail, NULL) && !avail)
      {
         if((int)waited >= wait_ms) return -2;
         Sleep(10); waited += 10;
      }
   }
   char c; DWORD n = 0;
   if(!ReadFile(hin, &c, 1, &n, NULL) || n != 1) return -1;
   return (unsigned char)c;
#else
   if(wait_ms >= 0)
   {
      struct pollfd p = { 0, POLLIN, 0 };
      if(poll(&p, 1, wait_ms) <= 0) return -2;
   }
   unsigned char c;
   if(read(0, &c, 1) != 1) return -1;
   return c;
#endif
}

/* the rest of ESC [ ... or ESC O ...; returns a key code */
static int
csi(int intro)
{
   char p[16]; int n = 0, c;
   for(;;)
   {
      c = rawbyte(300);
      if(c < 0) return KEY_ESC;
      if((c >= '0' && c <= '9') || c == ';') { if(n < 15) p[n++] = (char)c; continue; }
      break;
   }
   p[n] = 0;
   int a = atoi(p), mod = 0;
   char *semi = strchr(p, ';');
   if(semi) mod = atoi(semi + 1);          /* xterm: 3 = Alt, 5 = Ctrl */
   int k = 0;
   switch(c)
   {
      case 'A': k = KEY_UP; break;
      case 'B': k = KEY_DOWN; break;
      case 'C': k = KEY_RIGHT; break;
      case 'D': k = KEY_LEFT; break;
      case 'H': k = KEY_HOME; break;
      case 'F': case 'K': k = KEY_END; break;
      case 'P': k = KEY_F(1); break;
      case 'Q': k = KEY_F(2); break;
      case 'R': k = KEY_F(3); break;
      case 'S': k = KEY_F(4); break;
      case 'w': k = KEY_F(4); break;
      case '~':
         switch(a)
         {
            case 1: case 7: k = KEY_HOME; break;
            case 2: k = KEY_IC; break;
            case 3: k = KEY_DC; break;
            case 4: case 8: k = KEY_END; break;
            case 5: k = KEY_PPAGE; break;
            case 6: k = KEY_NPAGE; break;
            case 11: k = KEY_F(1); break;  case 12: k = KEY_F(2); break;
            case 13: k = KEY_F(3); break;  case 14: k = KEY_F(4); break;
            case 15: k = KEY_F(5); break;  case 17: k = KEY_F(6); break;
            case 18: k = KEY_F(7); break;  case 19: k = KEY_F(8); break;
            case 20: k = KEY_F(9); break;  case 21: k = KEY_F(10); break;
            default: return 0;
         }
         break;
      default:
         (void)intro;
         return 0;                       /* unknown: ignore */
   }
   if(mod == 3 || mod == 4) k = KEY_META(k);
   return k;
}

int
term_getkey(void)
{
   for(;;)
   {
      int c = rawbyte(-1);
      if(c < 0) return KEY_HANGUP;
      if(c == 13)
      {
         int d = rawbyte(30);            /* telnet CR LF / CR NUL */
         if(d >= 0 && d != 10 && d != 0) pend = d;
         return 13;
      }
      if(c == 0) continue;
      if(c == 8 || c == 127) return KEY_BACKSPACE;
      if(c != 27) return c;

      int d = rawbyte(150);
      if(d == -2) return KEY_ESC;
      if(d < 0) return KEY_HANGUP;
      if(d == '[' || d == 'O') { int k = csi(d); if(k) return k; continue; }
      if(d == 27)
      {
         /* ESC ESC [ A ... = Alt + arrow/function key */
         int e = rawbyte(150);
         if(e == '[' || e == 'O') { int k = csi(e); if(k) return k < 0x1000 ? KEY_META(k) : k; continue; }
         if(e >= 0) pend = e;
         return KEY_ESC;
      }
      if(d == 8 || d == 127) return KEY_META(KEY_BACKSPACE);
      return KEY_META(d);
   }
}
