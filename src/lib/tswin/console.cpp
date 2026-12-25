/*
 * console.cpp - PB-X: shows TSWIN's screen on a real console and reads
 *               its keyboard (PROCFG and other local tools)
 *
 * Windows: the console API, 80x25, CP437 characters drawn as Unicode.
 * Linux:   the terminal in raw mode, ANSI colours, UTF-8.
 *
 * tsw_console_open() installs the hooks TSWIN calls (tsw_refresh, the
 * key functions); only cells that changed since the last refresh are
 * redrawn.
 */
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>

#include <tswin.hpp>

#ifdef _WIN32
#  include <windows.h>
#else
#  include <termios.h>
#  include <unistd.h>
#  include <poll.h>
#  include <sys/stat.h>
#  include <sys/ioctl.h>
#endif

/* CP437 -> Unicode */
extern const unsigned short tsw_cp437_unicode[256];
const unsigned short tsw_cp437_unicode[256] = {
   0x0020,0x263A,0x263B,0x2665,0x2666,0x2663,0x2660,0x2022,0x25D8,0x25CB,0x25D9,0x2642,0x2640,0x266A,0x266B,0x263C,
   0x25BA,0x25C4,0x2195,0x203C,0x00B6,0x00A7,0x25AC,0x21A8,0x2191,0x2193,0x2192,0x2190,0x221F,0x2194,0x25B2,0x25BC,
   0x0020,0x0021,0x0022,0x0023,0x0024,0x0025,0x0026,0x0027,0x0028,0x0029,0x002A,0x002B,0x002C,0x002D,0x002E,0x002F,
   0x0030,0x0031,0x0032,0x0033,0x0034,0x0035,0x0036,0x0037,0x0038,0x0039,0x003A,0x003B,0x003C,0x003D,0x003E,0x003F,
   0x0040,0x0041,0x0042,0x0043,0x0044,0x0045,0x0046,0x0047,0x0048,0x0049,0x004A,0x004B,0x004C,0x004D,0x004E,0x004F,
   0x0050,0x0051,0x0052,0x0053,0x0054,0x0055,0x0056,0x0057,0x0058,0x0059,0x005A,0x005B,0x005C,0x005D,0x005E,0x005F,
   0x0060,0x0061,0x0062,0x0063,0x0064,0x0065,0x0066,0x0067,0x0068,0x0069,0x006A,0x006B,0x006C,0x006D,0x006E,0x006F,
   0x0070,0x0071,0x0072,0x0073,0x0074,0x0075,0x0076,0x0077,0x0078,0x0079,0x007A,0x007B,0x007C,0x007D,0x007E,0x2302,
   0x00C7,0x00FC,0x00E9,0x00E2,0x00E4,0x00E0,0x00E5,0x00E7,0x00EA,0x00EB,0x00E8,0x00EF,0x00EE,0x00EC,0x00C4,0x00C5,
   0x00C9,0x00E6,0x00C6,0x00F4,0x00F6,0x00F2,0x00FB,0x00F9,0x00FF,0x00D6,0x00DC,0x00A2,0x00A3,0x00A5,0x20A7,0x0192,
   0x00E1,0x00ED,0x00F3,0x00FA,0x00F1,0x00D1,0x00AA,0x00BA,0x00BF,0x2310,0x00AC,0x00BD,0x00BC,0x00A1,0x00AB,0x00BB,
   0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,0x2555,0x2563,0x2551,0x2557,0x255D,0x255C,0x255B,0x2510,
   0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0x255E,0x255F,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0x2567,
   0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256B,0x256A,0x2518,0x250C,0x2588,0x2584,0x258C,0x2590,0x2580,
   0x03B1,0x00DF,0x0393,0x03C0,0x03A3,0x03C3,0x00B5,0x03C4,0x03A6,0x0398,0x03A9,0x03B4,0x221E,0x03C6,0x03B5,0x2229,
   0x2261,0x00B1,0x2265,0x2264,0x2320,0x2321,0x00F7,0x2248,0x00B0,0x2219,0x00B7,0x221A,0x207F,0x00B2,0x25A0,0x00A0 };
#define cp437 tsw_cp437_unicode

static const int MAXC = 256, MAXR = 100;   /* PB-X: tswin.cpp MAXCOLS / MAXROWS */
bool tsw_console_resizable = false;      /* pbxd: follow the window size */
static word shown[MAXR][MAXC];          /* what the console shows now */
static bool shownValid = false;

/* BIOS scan code for a function key with shift / ctrl / alt */
static KEY fkey(int n, bool shift, bool ctrl, bool alt)     /* n = 1..10 */
{
   int base = alt ? 0x68 : ctrl ? 0x5E : shift ? 0x54 : 0x3B;
   return KEY((base + n - 1) << 8);
}

/* ================================================================== */
/* A terminal: the Linux one, or a caller's (pbxcfg started from a menu) */
/* ================================================================== */

namespace tswterm
{
static bool bbs = false;               /* a caller: code page 437 as it is, no scrolling */

static void out(const std::string& o)
{
#ifdef _WIN32
   DWORD n; size_t at = 0;
   while(at < o.size() && WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), o.data() + at, DWORD(o.size() - at), &n, NULL) && n) at += n;
#else
   size_t at = 0;
   while(at < o.size()) { ssize_t n = write(1, o.data() + at, o.size() - at); if(n <= 0) break; at += size_t(n); }
#endif
}

/* control characters have a shape on the PC screen, but not in a terminal */
static char plain(int c)
{
   static const char low[33] = "\x20\x01\x02***\x05\xF9\xFEo\xFE*+\x0E*\x0F" "><|!PS_|^v><L-^v";
   if(c >= 32) return c == 127 ? '^' : char(c);
   char r = low[c];
   return (unsigned char)r < 32 ? '*' : r;
}

static std::string inbuf;

static void
put(std::string& o, unsigned short u)
{
   if(u < 0x80) o += char(u);
   else if(u < 0x800) { o += char(0xC0 | (u >> 6)); o += char(0x80 | (u & 0x3F)); }
   else { o += char(0xE0 | (u >> 12)); o += char(0x80 | ((u >> 6) & 0x3F)); o += char(0x80 | (u & 0x3F)); }
}

static void
refresh()
{
   static const int pc2ansi[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };
   std::string o;
   int lastA = -1;
   for(int y = 1; y <= tsw_vsize; y++)
   {
      const word *row = tsw_cells(y);
      int at = -1;                     /* column the terminal cursor is at */
      for(int x = 0; x < tsw_hsize; x++)
      {
         if(shownValid && shown[y - 1][x] == row[x]) continue;
         if(bbs && y == tsw_vsize && x == tsw_hsize - 1) continue;   /* many terminals would scroll */
         shown[y - 1][x] = row[x];
         if(at != x) { o += "\x1b[" + std::to_string(y) + ";" + std::to_string(x + 1) + "H"; }
         int a = row[x] >> 8;
         if(a != lastA)
         {
            o += "\x1b[0;";
            if(a & 0x08) o += "1;";
            if(tsw_ice && (a & 0x80)) o += "5;";
            o += "3" + std::to_string(pc2ansi[a & 7]) + ";4" + std::to_string(pc2ansi[(a >> 4) & 7]) + "m";
            lastA = a;
         }
         if(bbs) o += plain(row[x] & 0xFF); else put(o, cp437[row[x] & 0xFF]);
         at = x + 1;
      }
   }
   shownValid = true;
   o += tsw_cursorstate ? "\x1b[?25h" : "\x1b[?25l";
   o += "\x1b[" + std::to_string(tsw_cursor_y) + ";" + std::to_string(tsw_cursor_x) + "H";
   out(o);
}

static bool
fill(int ms)
{
   char b[64];
#ifdef _WIN32
   HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
   DWORD have = 0, n = 0;
   for(int t = 0; ; t += 10)
   {
      if(!PeekNamedPipe(h, NULL, 0, NULL, &have, NULL)) exit(0);      /* the caller is gone */
      if(have) break;
      if(ms >= 0 && t >= ms) return false;
      Sleep(10);
   }
   if(!ReadFile(h, b, have < sizeof b ? have : DWORD(sizeof b), &n, NULL) || !n) exit(0);
#else
   struct pollfd p = { 0, POLLIN, 0 };
   if(poll(&p, 1, ms) <= 0) return false;
   ssize_t n = read(0, b, sizeof b);
   if(n <= 0) exit(0);
#endif
   inbuf.append(b, size_t(n));
   return true;
}

static KEY
parse()
{
   if(inbuf.empty()) return 0;
   unsigned char c = (unsigned char)inbuf[0];
   if(c != 27)
   {
      inbuf.erase(0, 1);
      if(c == 127) return 8;
      if(c == '\n') return bbs ? 0 : KEY_ENT;
      if(c >= 0xC0 && !bbs)                    /* UTF-8 -> CP437 */
      {
         size_t n = c >= 0xE0 ? 2 : 1;
         while(inbuf.size() < n && fill(50)) {}
         unsigned u = n == 1 ? ((c & 0x1F) << 6) | (inbuf[0] & 0x3F)
                             : ((c & 0x0F) << 12) | ((inbuf[0] & 0x3F) << 6) | (inbuf[1] & 0x3F);
         inbuf.erase(0, std::min(n, inbuf.size()));
         for(int i = 128; i < 256; i++) if(cp437[i] == u) return KEY(i);
         return 0;
      }
      return KEY(c);
   }
   if(inbuf.size() == 1) fill(50);
   if(inbuf.size() == 1) { inbuf.clear(); return KEY_ESC; }
   if(inbuf[1] != '[' && inbuf[1] != 'O')            /* Alt+key */
   {
      static const char row1[] = "qwertyuiop", row2[] = "asdfghjkl", row3[] = "zxcvbnm";
      char k = char(tolower(inbuf[1]));
      inbuf.erase(0, 2);
      if(const char *p = strchr(row1, k)) return KEY((0x10 + (p - row1)) << 8);
      if(const char *p = strchr(row2, k)) return KEY((0x1E + (p - row2)) << 8);
      if(const char *p = strchr(row3, k)) return KEY((0x2C + (p - row3)) << 8);
      if(k >= '1' && k <= '9') return KEY((0x78 + k - '1') << 8);
      if(k == '0') return KEY_ALT0;
      return KEY_ESC;
   }
   /* CSI / SS3: wait for the final byte */
   size_t i = 2;
   for(;;)
   {
      while(i < inbuf.size() && (inbuf[i] < 0x40 || inbuf[i] > 0x7E)) i++;
      if(i < inbuf.size()) break;
      if(!fill(50)) { inbuf.clear(); return KEY_ESC; }
   }
   std::string seq = inbuf.substr(0, i + 1);
   inbuf.erase(0, i + 1);
   char fin = seq.back();
   int p1 = 0, mod = 1;
   sscanf(seq.c_str() + 2, "%d;%d", &p1, &mod);
   bool shift = (mod - 1) & 1, alt = (mod - 1) & 2, ctrl = (mod - 1) & 4;
   switch(fin)
   {
      case 'A': return KEY_UP;
      case 'B': return KEY_DN;
      case 'C': return ctrl ? KEY_CTL_RT : KEY_RT;
      case 'D': return ctrl ? KEY_CTL_LT : KEY_LT;
      case 'H': return KEY_HOME;
      case 'F': return KEY_END;
      case 'Z': return KEY_STAB;
      case 'P': return fkey(1, shift, ctrl, alt);
      case 'Q': return fkey(2, shift, ctrl, alt);
      case 'R': return fkey(3, shift, ctrl, alt);
      case 'S': return fkey(4, shift, ctrl, alt);
      case '~':
         switch(p1)
         {
            case 1: case 7: return KEY_HOME;
            case 4: case 8: return KEY_END;
            case 2: return shift ? KEY(22) : ctrl ? KEY(3) : KEY_INS;   /* paste, copy */
            case 3: return KEY_DEL;
            case 5: return ctrl ? KEY_CPGUP : KEY_PGUP;
            case 6: return ctrl ? KEY_CPGDN : KEY_PGDN;
            case 11: case 12: case 13: case 14: return fkey(p1 - 10, shift, ctrl, alt);
            case 15: return fkey(5, shift, ctrl, alt);
            case 17: case 18: case 19: case 20: case 21: return fkey(p1 - 11, shift, ctrl, alt);
            /* Shift-F1 to Shift-F8 as the Linux console, rxvt and VT220 send them */
            case 25: case 26: return fkey(p1 - 24, true, false, false);
            case 28: case 29: return fkey(p1 - 25, true, false, false);
            case 31: case 32: case 33: case 34: return fkey(p1 - 26, true, false, false);
            case 23: case 24: return fkey(p1 - 12, shift, ctrl, alt);   /* F11/F12 -> F11/F12 slots unused */
         }
   }
   return 0;
}

static bool keyReady() { while(fill(0)) {} return !inbuf.empty(); }

static KEY keyGet()
{
   for(;;)
   {
      while(inbuf.empty()) fill(-1);
      KEY k = parse();
      if(k) return k;
   }
}
}

/* the program's input and output are a caller's line (pbx, function 7) */
bool
tsw_remote_open()
{
#ifdef _WIN32
   if(GetFileType(GetStdHandle(STD_INPUT_HANDLE)) != FILE_TYPE_PIPE || GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_PIPE) return false;
#else
   struct stat a, b;
   if(fstat(0, &a) || fstat(1, &b) || !S_ISFIFO(a.st_mode) || !S_ISFIFO(b.st_mode)) return false;
#endif
   tswterm::bbs = true;
   tsw_hsize = 80; tsw_vsize = 25;
   shownValid = false;
   tswterm::out("\x1b[0m\x1b[2J\x1b[H");
   tsw_refresh = tswterm::refresh;
   pbx_local_key_ready = tswterm::keyReady;
   pbx_local_key_get = tswterm::keyGet;
   tsw_keys_block = TRUE;
   return true;
}

void
tsw_remote_close()
{
   tswterm::out("\x1b[0m\x1b[?25h\x1b[2J\x1b[H");
   tsw_refresh = NULL; pbx_local_key_ready = NULL; pbx_local_key_get = NULL;
}

#ifdef _WIN32
/* ================================================================== */
/* Windows console                                                     */
/* ================================================================== */

static HANDLE hOut, hIn;
static DWORD  oldInMode, oldOutMode;
static CONSOLE_SCREEN_BUFFER_INFO oldInfo;
static KEY    pending = 0;

static void
refresh()
{
   static CHAR_INFO buf[MAXR * MAXC];
   bool any = false;
   for(int y = 1; y <= tsw_vsize; y++)
   {
      const word *row = tsw_cells(y);
      for(int x = 0; x < tsw_hsize; x++)
      {
         CHAR_INFO& c = buf[(y - 1) * tsw_hsize + x];
         c.Char.UnicodeChar = WCHAR(cp437[row[x] & 0xFF]);
         c.Attributes = WORD(row[x] >> 8);
         if(!shownValid || shown[y - 1][x] != row[x]) any = true;
         shown[y - 1][x] = row[x];
      }
   }
   if(any)
   {
      COORD size = { SHORT(tsw_hsize), SHORT(tsw_vsize) }, from = { 0, 0 };
      SMALL_RECT r = { 0, 0, SHORT(tsw_hsize - 1), SHORT(tsw_vsize - 1) };
      WriteConsoleOutputW(hOut, buf, size, from, &r);
   }
   shownValid = true;

   CONSOLE_CURSOR_INFO ci;
   GetConsoleCursorInfo(hOut, &ci);
   ci.bVisible = tsw_cursorstate ? TRUE : FALSE;
   SetConsoleCursorInfo(hOut, &ci);
   COORD p = { SHORT(tsw_cursor_x - 1), SHORT(tsw_cursor_y - 1) };
   SetConsoleCursorPosition(hOut, p);
}

/* one key event -> TSWIN KEY (0 = not a key we use) */
static KEY
translate(const KEY_EVENT_RECORD& k)
{
   if(!k.bKeyDown) return 0;
   DWORD st = k.dwControlKeyState;
   bool shift = st & SHIFT_PRESSED;
   bool ctrl  = st & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED);
   bool alt   = st & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED);
   WORD vk = k.wVirtualKeyCode, sc = k.wVirtualScanCode;
   WCHAR ch = k.uChar.UnicodeChar;

   if(vk >= VK_F1 && vk <= VK_F10) return fkey(vk - VK_F1 + 1, shift, ctrl, alt);
   switch(vk)
   {
      case VK_UP:     return KEY_UP;
      case VK_DOWN:   return KEY_DN;
      case VK_LEFT:   return ctrl ? KEY_CTL_LT : KEY_LT;
      case VK_RIGHT:  return ctrl ? KEY_CTL_RT : KEY_RT;
      case VK_HOME:   return KEY_HOME;
      case VK_END:    return KEY_END;
      case VK_PRIOR:  return ctrl ? KEY_CPGUP : KEY_PGUP;
      case VK_NEXT:   return ctrl ? KEY_CPGDN : KEY_PGDN;
      case VK_INSERT: return KEY_INS;
      case VK_DELETE: return KEY_DEL;
      case VK_TAB:    return shift ? KEY_STAB : KEY_TAB;
      case VK_SHIFT: case VK_CONTROL: case VK_MENU: case VK_CAPITAL: return 0;
   }
   if(alt && !ctrl)                    /* Alt+letter / Alt+digit: scan code */
   {
      if(vk >= '1' && vk <= '9') return KEY((0x78 + vk - '1') << 8);
      if(vk == '0')              return KEY_ALT0;
      if(sc) return KEY(sc << 8);
   }
   if(ch == 0) return 0;
   if(ch < 128) return KEY(ch);
   /* other characters: back to CP437 if there is one */
   for(int i = 128; i < 256; i++) if(cp437[i] == ch) return KEY(i);
   return 0;
}

static bool
keyReady()
{
   if(pending) return true;
   DWORD n = 0;
   while(GetNumberOfConsoleInputEvents(hIn, &n) && n)
   {
      INPUT_RECORD ir; DWORD got;
      if(!ReadConsoleInputW(hIn, &ir, 1, &got) || !got) return false;
      if(ir.EventType == KEY_EVENT && (pending = translate(ir.Event.KeyEvent)) != 0) return true;
   }
   return false;
}

static KEY
keyGet()
{
   for(;;)
   {
      if(pending) { KEY k = pending; pending = 0; return k; }
      INPUT_RECORD ir; DWORD got;
      if(!ReadConsoleInputW(hIn, &ir, 1, &got)) exit(1);
      if(got && ir.EventType == KEY_EVENT) pending = translate(ir.Event.KeyEvent);
   }
}

/* PB-X: the window was made bigger or smaller: the screen follows it (same
   letter size, more or fewer rows and columns).  true = the size changed */
bool tsw_window_resized();

bool
tsw_console_resized()
{
   if(tsw_window_active) return tsw_window_resized();     /* pbxd's own window */
   CONSOLE_SCREEN_BUFFER_INFO bi;
   if(!GetConsoleScreenBufferInfo(hOut, &bi)) return false;
   int w = bi.srWindow.Right - bi.srWindow.Left + 1, h = bi.srWindow.Bottom - bi.srWindow.Top + 1;
   if(w < 80) w = 80;
   if(h < 25) h = 25;
   if(w > MAXC) w = MAXC;
   if(h > MAXR) h = MAXR;
   bool bufOk = bi.dwSize.X == w && bi.dwSize.Y == h && bi.srWindow.Left == 0 && bi.srWindow.Top == 0;
   if(w == tsw_hsize && h == tsw_vsize && bufOk) return false;
   /* buffer = window (no scroll bars) */
   SMALL_RECT win = { 0, 0, SHORT(w - 1), SHORT(h - 1) };
   COORD size = { SHORT(w), SHORT(h) };
   if(bi.dwSize.X > w || bi.dwSize.Y > h)
   {
      SetConsoleWindowInfo(hOut, TRUE, &win);
      SetConsoleScreenBufferSize(hOut, size);
   }
   else
   {
      SetConsoleScreenBufferSize(hOut, size);
      SetConsoleWindowInfo(hOut, TRUE, &win);
   }
   tsw_hsize = w; tsw_vsize = h;
   shownValid = false;
   return true;
}

extern bool tsw_window_active;
bool tsw_window_open(const char *title);
void tsw_window_close();

bool
tsw_console_open()
{
   if(tsw_window_active) return tsw_window_open(NULL);     /* pbxcfg's window (guiwin.cpp) */
   hOut = GetStdHandle(STD_OUTPUT_HANDLE);
   hIn  = GetStdHandle(STD_INPUT_HANDLE);
   if(hOut == INVALID_HANDLE_VALUE || hIn == INVALID_HANDLE_VALUE) return false;
   GetConsoleScreenBufferInfo(hOut, &oldInfo);
   GetConsoleMode(hIn, &oldInMode);
   GetConsoleMode(hOut, &oldOutMode);
   SetConsoleMode(hIn, ENABLE_EXTENDED_FLAGS);      /* no mouse, no quick-edit, raw keys */

   if(tsw_console_resizable)
   {
      /* PB-X (pbxd): use the window as it is, at least 80x25; the buffer
         is made the window's size, and tsw_console_resized() follows it */
      tsw_hsize = 0;
      tsw_console_resized();
   }
   else
   {
   /* an 80x25 window and buffer */
   SMALL_RECT tiny = { 0, 0, 0, 0 };
   SetConsoleWindowInfo(hOut, TRUE, &tiny);
   COORD size = { 80, 25 };
   SetConsoleScreenBufferSize(hOut, size);
   SMALL_RECT win = { 0, 0, 79, 24 };
   SetConsoleWindowInfo(hOut, TRUE, &win);
   tsw_hsize = 80; tsw_vsize = 25;
   }
   if(!tsw_console_resizable) SetConsoleTitleA("PB-X pbxcfg");

   tsw_refresh = refresh;
   pbx_local_key_ready = keyReady;
   pbx_local_key_get = keyGet;
   tsw_keys_block = TRUE;
   shownValid = false;
   return true;
}

void
tsw_console_close()
{
   if(tsw_window_active) { tsw_window_close(); return; }
   refresh();
   SetConsoleMode(hIn, oldInMode);
   SetConsoleMode(hOut, oldOutMode);
   CONSOLE_CURSOR_INFO ci; GetConsoleCursorInfo(hOut, &ci); ci.bVisible = TRUE; SetConsoleCursorInfo(hOut, &ci);
   COORD p = { 0, SHORT(tsw_vsize - 1) };
   SetConsoleCursorPosition(hOut, p);
   tsw_refresh = NULL; pbx_local_key_ready = NULL; pbx_local_key_get = NULL;
}

#else
/* ================================================================== */
/* POSIX terminal                                                      */
/* ================================================================== */

static struct termios oldTio;
static bool rawOn = false;
static void refresh() { tswterm::refresh(); }
static bool keyReady() { return tswterm::keyReady(); }

/* PB-X: the terminal's size changed: the screen follows it */
bool
tsw_console_resized()
{
   struct winsize ws;
   if(ioctl(1, TIOCGWINSZ, &ws) != 0 || !ws.ws_col || !ws.ws_row) return false;
   int w = ws.ws_col, h = ws.ws_row;
   if(w < 80) w = 80;
   if(h < 25) h = 25;
   if(w > MAXC) w = MAXC;
   if(h > MAXR) h = MAXR;
   if(w == tsw_hsize && h == tsw_vsize) return false;
   tsw_hsize = w; tsw_vsize = h;
   shownValid = false;
   if(write(1, "\x1b[2J", 4) < 0) {}
   return true;
}

static KEY keyGet() { return tswterm::keyGet(); }

bool
tsw_console_open()
{
   if(!isatty(0)) return false;
   tcgetattr(0, &oldTio);
   struct termios t = oldTio;
   cfmakeraw(&t);
   tcsetattr(0, TCSANOW, &t);
   rawOn = true;
   tsw_hsize = 80; tsw_vsize = 25;
   if(tsw_console_resizable) tsw_console_resized();
   if(write(1, "\x1b[?1049h\x1b[2J", 12) < 0) {}
   tsw_refresh = refresh;
   pbx_local_key_ready = keyReady;
   pbx_local_key_get = keyGet;
   tsw_keys_block = TRUE;
   shownValid = false;
   return true;
}

void
tsw_console_close()
{
   if(!rawOn) return;
   if(write(1, "\x1b[0m\x1b[?25h\x1b[?1049l", 19) < 0) {}
   tcsetattr(0, TCSANOW, &oldTio);
   rawOn = false;
   tsw_refresh = NULL; pbx_local_key_ready = NULL; pbx_local_key_get = NULL;
}
#endif
