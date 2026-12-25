/*
 * tswin.cpp - PB-X: TSWIN text-window library, screen and Window core
 *             (widgets.cpp has forms, lists and menus; console.cpp shows
 *             the screen on a real console for PROCFG)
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

const int MAXROWS = 100, MAXCOLS = 256;     /* PB-X: pbxd uses a bigger console */

int   tsw_vsize = 25;
int   tsw_hsize = 80;
int   tsw_OS    = OS_DOS;
bool  tsw_shutup = FALSE;
bool  tsw_cursorstate = TRUE;
byte  tsw_videocard = 3;      /* VGA */
byte  tsw_scrmode   = 3;      /* 80x25 colour */
char *tsw_videobase = NULL;
int   tsw_cursor_x = 1, tsw_cursor_y = 1;   /* PB-X: where a console shows the cursor */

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

/* PB-X: a row of cells for a console to draw */
const word *
tsw_cells(int y)
{
   initScreen();
   return cells[(y >= 1 && y <= tsw_vsize) ? y - 1 : 0];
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

void tsw_maputs(int x, int y, ATTR attr, const char *s)
{
   for(; s && *s; s++, x++) putCell(x, y, attr, *s);
}

void tsw_mputs(int x, int y, const char *s)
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

void tsw_scroll(char mode, int x1, int y1, int x2, int y2, int lines, ATTR attr)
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

void tsw_gotoxy(int x, int y) { tsw_cursor_x = x; tsw_cursor_y = y; }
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

void tsw_centerline(int line, const char *str, ATTR attr)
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

/* two-tone box: top and left in a1, bottom and right in a2 */
void tsw_chiselbox(int x1, int y1, int x2, int y2, const char *b, ATTR a1, ATTR a2)
{
   if(!b || strlen(b) < 8) b = SINGLE_BORDER;
   putCell(x1, y1, a1, b[0]);
   putCell(x2, y1, a2, b[2]);
   putCell(x1, y2, a1, b[5]);
   putCell(x2, y2, a2, b[7]);
   for(int x = x1 + 1; x < x2; x++) { putCell(x, y1, a1, b[1]); putCell(x, y2, a2, b[6]); }
   for(int y = y1 + 1; y < y2; y++) { putCell(x1, y, a1, b[3]); putCell(x2, y, a2, b[4]); }
}

void tsw_recessbox(int x1, int y1, int x2, int y2, const char *b, ATTR a1, ATTR a2, ATTR fill, ATTR)
{
   tsw_chiselbox(x1, y1, x2, y2, b, a2, a1);
   if(fill) tsw_fillrect(x1 + 1, y1 + 1, x2 - 1, y2 - 1, ' ', fill);
}

/* the bottom line; \x01 switches between attr and the highlight colour */
void tsw_showfooter(const char *s, ATTR attr, ATTR high)
{
   if(!high) high = ATTR((attr & 0xF0) | 0x0F);
   tsw_fillrect(1, tsw_vsize, tsw_hsize, tsw_vsize, ' ', attr);
   int n = 0;
   for(const char *p = s; *p; p++) if(*p != 1) n++;
   int x = (tsw_hsize - n) / 2 + 1;
   if(x < 1) x = 1;                       /* PB-X: too long: keep the start of it */
   ATTR a = attr;
   for(; *s; s++)
   {
      if(*s == 1) { a = (a == attr) ? high : attr; continue; }
      putCell(x++, tsw_vsize, a, *s);
   }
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
               ATTR battr, const char *title, ATTR tattr, ATTR, ATTR ttattr)
{
   _init();
   /* TSWIN's constructors only set the window up; open() shows it */
   x1 = xa; y1 = ya; x2 = xb; y2 = yb;
   attr = a; mode = type; borderType = border;
   b_attr = battr ? battr : a;
   t_attr = tattr ? tattr : b_attr;
   tt_attr = ttattr;
   if(title) { strncpy(titleStr, title, sizeof titleStr - 1); titleStr[sizeof titleStr - 1] = '\0'; }
}

void
Window::open(int xa, int ya, int xb, int yb, ATTR a, int type, const char *border,
             ATTR battr, const char *title, ATTR tattr, ATTR ttattr)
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

   /* the shadow falls 2 columns right and 1 row down */
   int sx = (mode & SHADOW) ? 2 : 0, sy = (mode & SHADOW) ? 1 : 0;
   if(!(mode & NOSAVE)) buf.copy(x1, y1, x2 - x1 + 1 + sx, y2 - y1 + 1 + sy);

   if(mode & NOBORDER)
   {
      minX = x1; minY = y1; maxX = x2; maxY = y2;
   }
   else
   {
      minX = x1 + 1; minY = y1 + 1; maxX = x2 - 1; maxY = y2 - 1;
   }
   clear();
   frame();
   if(mode & SHADOW) putShadow(x1, y1, x2, y2);
   if(initFunc) (*initFunc)();
}

/* border and title */
void
Window::frame()
{
   if(mode & NOBORDER) return;
   if(borderType == CHISEL_BORDER || borderType == RECESS_BORDER)
      tsw_chiselbox(x1, y1, x2, y2, borderType, b_attr, t_attr ? t_attr : b_attr);
   else
      tsw_drawbox(x1, y1, x2, y2, borderType, b_attr);
   if(titleStr[0])
   {
      char t[90];
      if(mode & BRACKETS) snprintf(t, sizeof t, "\xB4 %s \xC3", titleStr);
      else                snprintf(t, sizeof t, " %s ", titleStr);
      int x = x1 + (x2 - x1 + 1 - int(strlen(t))) / 2;
      ATTR a = tt_attr ? tt_attr : (t_attr ? t_attr : b_attr);
      if(mode & BRACKETS)
      {
         size_t n = strlen(t);
         putCell(x, y1, b_attr, t[0]);
         for(size_t i = 1; i + 1 < n; i++) putCell(x + int(i), y1, a, t[i]);
         putCell(x + int(n) - 1, y1, b_attr, t[n - 1]);
      }
      else tsw_maputs(x, y1, a, t);
   }
}

void
Window::putShadow(int xa, int ya, int xb, int yb)
{
   initScreen();
   for(int y = ya + 1; y <= yb + 1; y++)
      for(int x = xb + 1; x <= xb + 2; x++)
         if(onScreen(x, y)) cells[y - 1][x - 1] = word((iShadowColor << 8) | (cells[y - 1][x - 1] & 0xFF));
   for(int x = xa + 2; x <= xb; x++)
      if(onScreen(x, yb + 1)) cells[yb][x - 1] = word((iShadowColor << 8) | (cells[yb][x - 1] & 0xFF));
}

void
Window::close()
{
   buf.paste(x1, y1);
   buf.clear();
}

void
Window::RecessBox(int xa, int ya, int xb, int yb, const char *b, ATTR a1, ATTR a2, ATTR a3, ATTR a4)
{
   tsw_recessbox(minX + xa - 1, minY + ya - 1, minX + xb - 1, minY + yb - 1, b, a1, a2, a3, a4);
}

void
Window::clear()
{
   tsw_fillrect(minX, minY, maxX, maxY, ' ', attr);
   curX = curY = 1;
}

void Window::border(const char *type, ATTR a) { borderType = type; if(a) b_attr = a; frame(); }
void Window::border(ATTR a)                   { border(borderType, a); }
void Window::title(const char *s, ATTR a)           { strncpy(titleStr, s ? s : "", sizeof titleStr - 1); titleStr[sizeof titleStr - 1] = '\0'; if(a) tt_attr = a; frame(); }
void Window::title(ATTR a)                    { tt_attr = a; frame(); }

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
void Window::updateCursor()  { if(!noCursorUpdate) tsw_gotoxy(minX + curX - 1, minY + curY - 1); }
void Window::placeCursor()   { tsw_gotoxy(minX + curX - 1, minY + curY - 1); }

void Window::scroll(byte direction, word n)
{
   tsw_scroll(char(direction), minX, minY, maxX, maxY, int(n), attr);
}

void Window::direct(int x, int y, ATTR a, const char *s) { tsw_maputs(minX + x - 1, minY + y - 1, a, s); }
void Window::direct(int x, int y, const char *s)         { direct(x, y, attr, s); }
void Window::direct(int x, int y, char c)          { putCell(minX + x - 1, minY + y - 1, attr, c); }
void Window::direct(int x, int y, ATTR a, char c)  { putCell(minX + x - 1, minY + y - 1, a, c); }

void Window::centerLine(int y, const char *s, ATTR a)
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
               case 'G': setPos(p0 ? p0 : 1, curY); break;       /* PB-X: column / row alone (|[X##, |[Y##) */
               case 'd': setPos(curX > w ? w : curX, p0 ? p0 : 1); break;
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
      case '\n': curX = 1; newline(); break;   /* TSWIN: a line feed also returns */
      case '\b': if(curX > 1) curX--; break;
      case '\t': do put(' '); while((curX - 1) % 8); break;
      case 7: break;
      default: put(b);
   }
   return *this;
}

Window&
Window::operator<<(const char *s)
{
   for(; s && *s; s++) (*this) << *s;
   return *this;
}

/* ------------------------------------------------------------------ */
/* The sysop's keyboard                                                */
/* ------------------------------------------------------------------ */

/* A host that has a local console can set these.  With
   tsw_keys_block set (PROCFG), KB.get() waits for a key and calls
   tsw_refresh first so the console shows the screen. */
bool (*pbx_local_key_ready)() = NULL;
KEY  (*pbx_local_key_get)()   = NULL;
void (*tsw_refresh)()         = NULL;
bool tsw_keys_block           = FALSE;
TswWalk tsw_walk;
void tsw_walk_tick() { if(++tsw_walk.calls > 60) throw TswWalkStop(); }
bool tsw_ice                  = false;

KeyBoard::KeyBoard() : last(0), pushed(0), help(NULL) {}

bool KeyBoard::hit()
{
   if(pushed) return TRUE;
   if(tsw_refresh) tsw_refresh();
   return pbx_local_key_ready ? pbx_local_key_ready() : FALSE;
}

/* debugging: told about every function key, as the window saw it and as a menu got it */
void (*tsw_key_log)(const char *where, unsigned key, unsigned shift) = nullptr;

KEY KeyBoard::get()
{
   if(tsw_walk.mode == 1) { tsw_walk_tick(); pushed = 0; return last = KEY_ESC; }
   if(pushed) { last = pushed; pushed = 0; return last; }
   if(tsw_refresh) tsw_refresh();
   if(tsw_keys_block && pbx_local_key_get)
   {
      for(;;)
      {
         last = pbx_local_key_get();
         if(tsw_key_log && last >= 0x3B00 && last <= 0x7100) tsw_key_log("read", last, 0);
         if(last == KEY_F1 && help) { help(); if(tsw_refresh) tsw_refresh(); continue; }
         return last;
      }
   }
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
