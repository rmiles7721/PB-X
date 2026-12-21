/*
 * tswin.cpp - PB-X: the parts of the TSWIN text-window library that the
 *             ported ProBoard 2.22 code uses
 *
 * TSWIN (not in the 2.22 archive; its interface was recovered, see
 * src/pb2/tswin.hpp) drew ProBoard's local sysop screen straight into
 * DOS video memory.  PB-X keeps that screen in memory instead: an 80 x 25
 * grid of character + colour cells that ANSI and Avatar codes are
 * applied to, just as TSWIN's Window did.  ProBoard's I/O code relies on
 * it - io.cpp asks SCREEN whether it is inside an escape sequence and
 * what the current colour is - and a later sysop view can show it.
 *
 * Nothing here touches a real console.  The sysop's keyboard (KB) has no
 * keys unless a host installs pbx_local_keyboard.
 */
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>

#include <tswin.hpp>

/* ------------------------------------------------------------------ */
/* The screen                                                          */
/* ------------------------------------------------------------------ */

const int MAXROWS = 50, MAXCOLS = 80;

int   tsw_vsize = 25;
int   tsw_hsize = 80;
int   tsw_OS    = OS_DOS;
bool  tsw_shutup = FALSE;
bool  tsw_cursorstate = TRUE;
byte  tsw_videocard = 3;      /* VGA */
byte  tsw_scrmode   = 3;      /* 80x25 colour */
char *tsw_videobase = NULL;

static word cells[MAXROWS][MAXCOLS];     /* attr << 8 | char, 0-based */
static bool screenInit = false;

static void
initScreen()
{
   if(screenInit) return;
   for(int y = 0; y < MAXROWS; y++)
      for(int x = 0; x < MAXCOLS; x++)
         cells[y][x] = 0x0720;
   screenInit = true;
}

static inline bool
onScreen(int x, int y)       /* 1-based */
{
   return x >= 1 && x <= tsw_hsize && y >= 1 && y <= tsw_vsize;
}

static inline void
putCell(int x, int y, ATTR a, char c)
{
   initScreen();
   if(onScreen(x, y)) cells[y - 1][x - 1] = word((a << 8) | byte(c));
}

/* PB-X: the local screen as text, one line per row (for a sysop view
   or tests) */
void
pbx_screen_row(int y, char *text, ATTR *attrs)
{
   initScreen();
   for(int x = 0; x < tsw_hsize; x++)
   {
      word w = (y >= 1 && y <= tsw_vsize) ? cells[y - 1][x] : 0x0720;
      if(text)  text[x]  = char(w & 0xFF);
      if(attrs) attrs[x] = ATTR(w >> 8);
   }
   if(text) text[tsw_hsize] = '\0';
}

/* ------------------------------------------------------------------ */
/* Low-level screen functions                                          */
/* ------------------------------------------------------------------ */

const char *DOUBLE_BORDER = "\xC9\xCD\xBB\xBA\xBA\xC8\xCD\xBC";
const char *SINGLE_BORDER = "\xDA\xC4\xBF\xB3\xB3\xC0\xC4\xD9";
const char *BLOCK_BORDER  = "\xDB\xDF\xDB\xDB\xDB\xDB\xDC\xDB";
const char *CHISEL_BORDER = "\xDA\xC4\xBF\xB3\xB3\xC0\xC4\xD9";
const char *RECESS_BORDER = "\xDA\xC4\xBF\xB3\xB3\xC0\xC4\xD9";

extern "C" {

void tsw_mputc(int x, int y, char c)
{
   initScreen();
   if(onScreen(x, y)) cells[y - 1][x - 1] = word((cells[y - 1][x - 1] & 0xFF00) | byte(c));
}

void tsw_maputc(int x, int y, ATTR attr, char c) { putCell(x, y, attr, c); }

void tsw_maputs(int x, int y, ATTR attr, char *s)
{
   for(; s && *s; s++, x++) putCell(x, y, attr, *s);
}

void tsw_mputs(int x, int y, char *s)
{
   for(; s && *s; s++, x++) tsw_mputc(x, y, *s);
}

char tsw_whaton(int x, int y)
{
   initScreen();
   return onScreen(x, y) ? char(cells[y - 1][x - 1] & 0xFF) : ' ';
}

void tsw_changeatt(ATTR attr, int x1, int y1, int x2, int y2)
{
   initScreen();
   for(int y = y1; y <= y2; y++)
      for(int x = x1; x <= x2; x++)
         if(onScreen(x, y)) cells[y - 1][x - 1] = word((attr << 8) | (cells[y - 1][x - 1] & 0xFF));
}

void tsw_fillrect(int x1, int y1, int x2, int y2, char c, ATTR attr)
{
   for(int y = y1; y <= y2; y++)
      for(int x = x1; x <= x2; x++)
         putCell(x, y, attr, c);
}

void tsw_scroll(char mode, char x1, char y1, char x2, char y2, char lines, ATTR attr)
{
   initScreen();
   for(int n = 0; n < lines; n++)
   {
      if(mode == 6)      /* up */
      {
         for(int y = y1; y < y2; y++)
            for(int x = x1; x <= x2; x++)
               if(onScreen(x, y)) cells[y - 1][x - 1] = cells[y][x - 1];
         for(int x = x1; x <= x2; x++) putCell(x, y2, attr, ' ');
      }
      else               /* down */
      {
         for(int y = y2; y > y1; y--)
            for(int x = x1; x <= x2; x++)
               if(onScreen(x, y)) cells[y - 1][x - 1] = cells[y - 2][x - 1];
         for(int x = x1; x <= x2; x++) putCell(x, y1, attr, ' ');
      }
   }
}

void tsw_gettext(word *buf, int x1, int y1, int x2, int y2)
{
   initScreen();
   for(int y = y1; y <= y2; y++)
      for(int x = x1; x <= x2; x++)
         *buf++ = onScreen(x, y) ? cells[y - 1][x - 1] : 0x0720;
}

void tsw_puttext(word *buf, int x1, int y1, int x2, int y2)
{
   initScreen();
   for(int y = y1; y <= y2; y++)
      for(int x = x1; x <= x2; x++, buf++)
         if(onScreen(x, y)) cells[y - 1][x - 1] = *buf;
}

void tsw_gotoxy(int, int)    {}
void tsw_wait20ms()          {}
int  tsw_printerstat(int)    { return 0; }
int  check_key()             { return 0; }

} /* extern "C" */

void tsw_cursoron()  { tsw_cursorstate = TRUE; }
void tsw_cursoroff() { tsw_cursorstate = FALSE; }
void tsw_beep(word, word) {}

void tsw_clearrect(int x1, int y1, int x2, int y2, ATTR attr)
{
   tsw_fillrect(x1, y1, x2, y2, ' ', attr);
}

void tsw_centerline(int line, char *str, ATTR attr)
{
   int x = (tsw_hsize - int(strlen(str))) / 2 + 1;
   if(attr) tsw_maputs(x, line, attr, str);
   else     tsw_mputs(x, line, str);
}

void tsw_selbar(int line, int x1, int x2, ATTR attr, int height)
{
   tsw_changeatt(attr, x1, line, x2, line + height - 1);
}

void tsw_fillscreen(char c, ATTR attr)
{
   tsw_fillrect(1, 1, tsw_hsize, tsw_vsize, c, attr);
}

void tsw_drawbox(int x1, int y1, int x2, int y2, const char *b, ATTR attr)
{
   if(!b || strlen(b) < 8) b = DOUBLE_BORDER;
   putCell(x1, y1, attr, b[0]);
   putCell(x2, y1, attr, b[2]);
   putCell(x1, y2, attr, b[5]);
   putCell(x2, y2, attr, b[7]);
   for(int x = x1 + 1; x < x2; x++) { putCell(x, y1, attr, b[1]); putCell(x, y2, attr, b[6]); }
   for(int y = y1 + 1; y < y2; y++) { putCell(x1, y, attr, b[3]); putCell(x2, y, attr, b[4]); }
}

void tsw_showfooter(char *s, ATTR attr, ATTR)
{
   tsw_fillrect(1, tsw_vsize, tsw_hsize, tsw_vsize, ' ', attr);
   tsw_maputs(1, tsw_vsize, attr, s);
}

void tsw_clearfooter(ATTR attr)
{
   tsw_fillrect(1, tsw_vsize, tsw_hsize, tsw_vsize, ' ', attr);
}

/* ------------------------------------------------------------------ */
/* SaveBuffer                                                          */
/* ------------------------------------------------------------------ */

SaveBuffer::SaveBuffer() : ptr(NULL), xs(0), ys(0) {}
SaveBuffer::~SaveBuffer() { clear(); }

void SaveBuffer::clear()
{
   delete [] ptr;
   ptr = NULL;
   xs = ys = 0;
}

void SaveBuffer::copy(int x, int y, int w, int h)
{
   clear();
   if(w <= 0 || h <= 0) return;
   xs = w; ys = h;
   ptr = new word[size_t(w) * h];
   tsw_gettext(ptr, x, y, x + w - 1, y + h - 1);
}

void SaveBuffer::paste(int x, int y)
{
   if(ptr) tsw_puttext(ptr, x, y, x + xs - 1, y + ys - 1);
}

void SaveBuffer::paste(int xf, int yf, int xt, int yt, int w, int h)
{
   if(!ptr) return;
   for(int y = 0; y < h; y++)
      for(int x = 0; x < w; x++)
         if(xf + x - 1 < xs && yf + y - 1 < ys)
         {
            word v = ptr[(yf + y - 1) * xs + (xf + x - 1)];
            putCell(xt + x, yt + y, ATTR(v >> 8), char(v & 0xFF));
         }
}

/* ------------------------------------------------------------------ */
/* Window                                                              */
/* ------------------------------------------------------------------ */

void
Window::_init()
{
   curX = curY = 1;
   x1 = y1 = 1;
   x2 = tsw_hsize; y2 = tsw_vsize;
   minX = minY = 1;
   maxX = x2; maxY = y2;
   borderType = NULL;
   mode = NOBORDER;
   titleStr[0] = '\0';
   sp = 0;
   noCursorUpdate = FALSE;
   memset(&terminal, 0, sizeof terminal);
   initFunc = NULL;
   scanHotKeys = NULL;
   scanHotKey = 0;
   fieldAttr = 0x70;
   attr = 0x07; t_attr = b_attr = tt_attr = 0x07;
   iShadowColor = 0x08; iOuterColor = 0x07;
}

Window::Window()
{
   _init();
}

Window::Window(int xa, int ya, int xb, int yb, ATTR a, int type, const char *border,
               ATTR battr, char *title, ATTR tattr, ATTR, ATTR ttattr)
{
   _init();
   open(xa, ya, xb, yb, a, type, border, battr, title, tattr, ttattr);
}

void
Window::open(int xa, int ya, int xb, int yb, ATTR a, int type, const char *border,
             ATTR battr, char *title, ATTR tattr, ATTR ttattr)
{
   x1 = xa; y1 = ya; x2 = xb; y2 = yb;
   attr = a; mode = type; borderType = border;
   b_attr = battr ? battr : a;
   t_attr = tattr ? tattr : b_attr;
   tt_attr = ttattr;
   if(title) { strncpy(titleStr, title, sizeof titleStr - 1); titleStr[sizeof titleStr - 1] = '\0'; }
   else titleStr[0] = '\0';
   open();
}

void
Window::open()
{
   /* centred windows: x1/y1 hold the size */
   if(mode & CENTERED_X) { int w = x2 - x1; x1 = (tsw_hsize - w) / 2 + 1; x2 = x1 + w; }
   if(mode & CENTERED_Y) { int h = y2 - y1; y1 = (tsw_vsize - h) / 2 + 1; y2 = y1 + h; }

   if(!(mode & NOSAVE)) buf.copy(x1, y1, x2 - x1 + 1, y2 - y1 + 1);

   if(mode & NOBORDER)
   {
      minX = x1; minY = y1; maxX = x2; maxY = y2;
   }
   else
   {
      tsw_drawbox(x1, y1, x2, y2, borderType, b_attr);
      if(titleStr[0])
         tsw_maputs(x1 + (x2 - x1 + 1 - int(strlen(titleStr))) / 2, y1, t_attr, titleStr);
      minX = x1 + 1; minY = y1 + 1; maxX = x2 - 1; maxY = y2 - 1;
   }
   clear();
   if(initFunc) (*initFunc)();
}

void
Window::close()
{
   buf.paste(x1, y1);
   buf.clear();
}

void
Window::clear()
{
   tsw_fillrect(minX, minY, maxX, maxY, ' ', attr);
   curX = curY = 1;
}

void Window::border(const char *type, ATTR a) { borderType = type; if(a) b_attr = a; if(!(mode & NOBORDER)) tsw_drawbox(x1, y1, x2, y2, borderType, b_attr); }
void Window::border(ATTR a)                   { border(borderType, a); }
void Window::title(char *s, ATTR a)           { strncpy(titleStr, s, sizeof titleStr - 1); if(a) t_attr = a; }
void Window::title(ATTR a)                    { t_attr = a; }

void Window::change(int xa, int ya, int xb, int yb)
{
   x1 = xa; y1 = ya; x2 = xb; y2 = yb;
   if(mode & NOBORDER) { minX = x1; minY = y1; maxX = x2; maxY = y2; }
   else                { minX = x1 + 1; minY = y1 + 1; maxX = x2 - 1; maxY = y2 - 1; }
   if(curX > maxX - minX + 1) curX = maxX - minX + 1;
   if(curY > maxY - minY + 1) curY = maxY - minY + 1;
}

void Window::setPos(int x, int y)
{
   int w = maxX - minX + 1, h = maxY - minY + 1;
   curX = x < 1 ? 1 : x > w ? w : x;
   curY = y < 1 ? 1 : y > h ? h : y;
}

void Window::moveCursor(int dx, int dy) { setPos(curX + dx, curY + dy); }
void Window::cursorUp(int n)    { moveCursor(0, -n); }
void Window::cursorDown(int n)  { moveCursor(0,  n); }
void Window::cursorLeft(int n)  { moveCursor(-n, 0); }
void Window::cursorRight(int n) { moveCursor( n, 0); }

void Window::saveCursor()    { if(sp < 5) { oldX[sp] = curX; oldY[sp] = curY; sp++; } }
void Window::restoreCursor() { if(sp > 0) { sp--; curX = oldX[sp]; curY = oldY[sp]; } }
void Window::updateCursor()  {}
void Window::placeCursor()   {}

void Window::scroll(byte direction, word n)
{
   tsw_scroll(char(direction), char(minX), char(minY), char(maxX), char(maxY), char(n), attr);
}

void Window::direct(int x, int y, ATTR a, char *s) { tsw_maputs(minX + x - 1, minY + y - 1, a, s); }
void Window::direct(int x, int y, char *s)         { direct(x, y, attr, s); }
void Window::direct(int x, int y, char c)          { putCell(minX + x - 1, minY + y - 1, attr, c); }
void Window::direct(int x, int y, ATTR a, char c)  { putCell(minX + x - 1, minY + y - 1, a, c); }

void Window::centerLine(int y, char *s, ATTR a)
{
   int w = maxX - minX + 1;
   direct((w - int(strlen(s))) / 2 + 1, y, a ? a : attr, s);
}

char Window::whaton(int x, int y) { return tsw_whaton(minX + x - 1, minY + y - 1); }

/* ---- the terminal: plain text, ANSI and Avatar --------------------- */

/* ANSI colour number -> PC colour number */
static const byte ansi2pc[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };

/* terminal.status values */
enum { T_NONE = 0, T_ESC, T_CSI, T_AVT, T_AVTARGS, T_REPEAT };

Window&
Window::operator<<(char c)
{
   byte b = byte(c);
   int  w = maxX - minX + 1, h = maxY - minY + 1;

   auto newline = [&]()
   {
      if(curY < h) curY++;
      else         scroll(6, 1);
   };
   auto put = [&](byte ch)
   {
      if(curX > w) { curX = 1; newline(); }
      putCell(minX + curX - 1, minY + curY - 1, attr, char(ch));
      curX++;
   };

   switch(terminal.status)
   {
      case T_ESC:
         if(b == '[') { terminal.status = T_CSI; terminal.par = 0; memset(terminal.p, 0, sizeof terminal.p); terminal.needed = 0; }
         else terminal.status = T_NONE;
         return *this;

      case T_CSI:
         if(b >= '0' && b <= '9')
         {
            if(terminal.par < 5) terminal.p[terminal.par] = terminal.p[terminal.par] * 10 + (b - '0');
            terminal.needed = 1;                 /* a number was given */
            return *this;
         }
         if(b == ';') { if(terminal.par < 4) terminal.par++; return *this; }
         if(b == '?' || b == '=') return *this;
         {
            int n = terminal.par + (terminal.needed || terminal.par ? 1 : 0);
            int p0 = terminal.p[0], p1 = terminal.p[1];
            terminal.status = T_NONE;
            switch(b)
            {
               case 'm':
                  if(n == 0) { attr = 0x07; break; }
                  for(int i = 0; i < n && i < 5; i++)
                  {
                     int v = terminal.p[i];
                     if(v == 0)                 attr = 0x07;
                     else if(v == 1)            attr |= 0x08;
                     else if(v == 5)            attr |= 0x80;
                     else if(v == 7)            attr = ATTR(((attr & 0x07) << 4) | ((attr >> 4) & 0x07) | (attr & 0x88));
                     else if(v >= 30 && v <= 37) attr = ATTR((attr & 0xF8) | ansi2pc[v - 30]);
                     else if(v >= 40 && v <= 47) attr = ATTR((attr & 0x8F) | (ansi2pc[v - 40] << 4));
                  }
                  break;
               case 'H': case 'f': setPos(p1 ? p1 : 1, p0 ? p0 : 1); break;
               case 'A': moveCursor(0, -(p0 ? p0 : 1)); break;
               case 'B': moveCursor(0,  (p0 ? p0 : 1)); break;
               case 'C': moveCursor( (p0 ? p0 : 1), 0); break;
               case 'D': moveCursor(-(p0 ? p0 : 1), 0); break;
               case 'J': if(p0 == 2) clear(); break;
               case 'K': tsw_fillrect(minX + curX - 1, minY + curY - 1, maxX, minY + curY - 1, ' ', attr); break;
               case 's': saveCursor(); break;
               case 'u': restoreCursor(); break;
            }
         }
         return *this;

      case T_AVT:                                 /* ^V <command> */
         terminal.status = T_NONE;
         switch(b)
         {
            case 1: terminal.status = T_AVTARGS; terminal.needed = 1; terminal.par = 0; terminal.p[4] = 1; break;  /* colour */
            case 2: attr |= 0x80; break;
            case 3: moveCursor(0, -1); break;
            case 4: moveCursor(0,  1); break;
            case 5: moveCursor(-1, 0); break;
            case 6: moveCursor( 1, 0); break;
            case 7: tsw_fillrect(minX + curX - 1, minY + curY - 1, maxX, minY + curY - 1, ' ', attr); break;
            case 8: terminal.status = T_AVTARGS; terminal.needed = 2; terminal.par = 0; terminal.p[4] = 8; break;  /* row, col */
         }
         return *this;

      case T_AVTARGS:
         terminal.p[terminal.par++] = b;
         if(terminal.par < terminal.needed) return *this;
         terminal.status = T_NONE;
         if(terminal.p[4] == 1) attr = ATTR(terminal.p[0] & 0x7F);
         else                   setPos(terminal.p[1], terminal.p[0]);
         return *this;

      case T_REPEAT:                              /* ^Y <char> <count> */
         terminal.p[terminal.par++] = b;
         if(terminal.par < 2) return *this;
         terminal.status = T_NONE;
         for(int i = 0; i < terminal.p[1]; i++) put(byte(terminal.p[0]));
         return *this;
   }

   switch(b)
   {
      case 27: terminal.status = T_ESC; break;
      case 22: terminal.status = T_AVT; break;
      case 25: terminal.status = T_REPEAT; terminal.par = 0; break;
      case 12: clear(); break;
      case '\r': curX = 1; break;
      case '\n': newline(); break;
      case '\b': if(curX > 1) curX--; break;
      case '\t': do put(' '); while((curX - 1) % 8); break;
      case 7: break;
      default: put(b);
   }
   return *this;
}

Window&
Window::operator<<(char *s)
{
   for(; s && *s; s++) (*this) << *s;
   return *this;
}

/* ------------------------------------------------------------------ */
/* The sysop's keyboard                                                */
/* ------------------------------------------------------------------ */

/* A host that has a local console can set these */
bool (*pbx_local_key_ready)() = NULL;
KEY  (*pbx_local_key_get)()   = NULL;

KeyBoard::KeyBoard() : last(0), pushed(0), help(NULL) {}

bool KeyBoard::hit()
{
   if(pushed) return TRUE;
   return pbx_local_key_ready ? pbx_local_key_ready() : FALSE;
}

KEY KeyBoard::get()
{
   if(pushed) { last = pushed; pushed = 0; return last; }
   last = (pbx_local_key_get && hit()) ? pbx_local_key_get() : 0;
   return last;
}

KEY KeyBoard::uget()
{
   KEY k = get();
   if(k < 256 && k >= 'a' && k <= 'z') k = KEY(k - 32);
   return k;
}

void KeyBoard::clear() { pushed = 0; while(hit() && get()) {} }

/* ------------------------------------------------------------------ */

Window   SCREEN;
KeyBoard KB;
