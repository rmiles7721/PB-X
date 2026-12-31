/*
 * guiwin.cpp - PB-X: TSWIN's screen in a resizable Win32 window (pbxcfg).
 *
 * The 80x25 screen is drawn to fill the window: making the window bigger
 * makes the text bigger (sysop's choice, 2026-12-23).  CP437 characters are
 * drawn with a Unicode monospace font; the block characters are filled
 * rectangles so they join up at any size.  The window runs in its own
 * thread; keys go to a queue that KB.get() reads.
 *
 *   tsw_window_open(title)  - false if the window can't be made
 *   tsw_window_close()
 * Windows only.
 */
#ifdef _WIN32
#include <windows.h>
#include <cstring>
#include <deque>
#include <tswin.hpp>

extern const unsigned short tsw_cp437_unicode[256];      /* console.cpp */

extern void (*tsw_key_log)(const char *where, unsigned key, unsigned shift);   /* tswin.cpp */

namespace {

/* scale mode (pbxcfg): 80x25 scaled to the window.  grow mode (pbxd): the
   letters keep their size and the window shows more rows and columns. */
const int MAXC = 256, MAXR = 100;
CRITICAL_SECTION g_lock;
word   g_cells[MAXR][MAXC];
int    COLS = 80, ROWS = 25;                 /* the screen being shown */
bool   g_grow = false;
int    g_cellW = 9, g_cellH = 18;            /* grow mode: fixed letter cell */
int    g_wantC = 80, g_wantR = 25;           /* grow mode: what the window has room for */
int    g_curX = 1, g_curY = 1;
bool   g_curOn = false;
std::deque<KEY> g_keys;
HANDLE g_keyEvent = NULL, g_ready = NULL;
HWND   g_hwnd = NULL;
HFONT  g_font = NULL;
int    g_fontW = 0, g_fontH = 0;
char   g_title[128] = "pbxcfg";

const COLORREF pal[16] = {
   RGB(0,0,0),       RGB(0,0,170),     RGB(0,170,0),     RGB(0,170,170),
   RGB(170,0,0),     RGB(170,0,170),   RGB(170,85,0),    RGB(170,170,170),
   RGB(85,85,85),    RGB(85,85,255),   RGB(85,255,85),   RGB(85,255,255),
   RGB(255,85,85),   RGB(255,85,255),  RGB(255,255,85),  RGB(255,255,255) };

void push(KEY k)
{
   if(!k) return;
   EnterCriticalSection(&g_lock);
   g_keys.push_back(k);
   LeaveCriticalSection(&g_lock);
   SetEvent(g_keyEvent);
}

KEY fkey(int n, bool shift, bool ctrl, bool alt)
{
   int base = alt ? 0x68 : ctrl ? 0x5E : shift ? 0x54 : 0x3B;
   return KEY((base + n - 1) << 8);
}

/* a key that has no character (arrows, F keys, Alt+letter) */
KEY keydown(WPARAM vk, LPARAM lp)
{
   bool shift = GetKeyState(VK_SHIFT) < 0, ctrl = GetKeyState(VK_CONTROL) < 0, alt = GetKeyState(VK_MENU) < 0;
   if(GetAsyncKeyState(VK_SHIFT) < 0) shift = true;      /* a remote-control program that sends Shift without a message to this window */
   if(vk >= VK_F1 && vk <= VK_F10)
   {
      KEY k = fkey(int(vk - VK_F1 + 1), shift, ctrl, alt);
      if(tsw_key_log) tsw_key_log("window", k, unsigned(shift) | unsigned(ctrl) << 1 | unsigned(alt) << 2);
      return k;
   }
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
      case VK_INSERT: return shift ? KEY(22) : ctrl ? KEY(3) : KEY_INS;    /* paste, copy */
      case VK_DELETE: return KEY_DEL;
      case VK_TAB:    return shift ? KEY_STAB : KEY_TAB;
   }
   if(alt && !ctrl)
   {
      if(vk >= '1' && vk <= '9') return KEY((0x78 + vk - '1') << 8);
      if(vk == '0') return KEY_ALT0;
      int sc = int((lp >> 16) & 0xFF);
      if(sc && ((vk >= 'A' && vk <= 'Z') || vk == VK_OEM_MINUS || vk == VK_OEM_PLUS)) return KEY(sc << 8);
   }
   return 0;
}

void makeFont(int w, int h)
{
   if(g_font && w == g_fontW && h == g_fontH) return;
   if(g_font) DeleteObject(g_font);
   g_fontW = w; g_fontH = h;
   g_font = CreateFontW(-h, w, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                        OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
}

void paint(HDC dc, int cw, int ch)
{
   if(cw < COLS || ch < ROWS) return;
   HDC mem = CreateCompatibleDC(dc);
   HBITMAP bmp = CreateCompatibleBitmap(dc, cw, ch);
   HGDIOBJ oldBmp = SelectObject(mem, bmp);
   int cols, rows;
   EnterCriticalSection(&g_lock);
   cols = COLS; rows = ROWS;
   LeaveCriticalSection(&g_lock);
   int cellW = g_grow ? g_cellW : cw / cols, cellH = g_grow ? g_cellH : ch / rows;
   int gw = g_grow ? cellW * cols : cw, gh = g_grow ? cellH * rows : ch;   /* the grid's size */
   makeFont(cellW, cellH);
   { RECT all = { 0, 0, cw, ch }; HBRUSH b = CreateSolidBrush(RGB(0,0,0)); FillRect(mem, &all, b); DeleteObject(b); }
   HGDIOBJ oldFont = SelectObject(mem, g_font);
   SetBkMode(mem, TRANSPARENT);

   static word cells[MAXR][MAXC];
   int cx, cy; bool con;
   EnterCriticalSection(&g_lock);
   memcpy(cells, g_cells, sizeof cells);
   cx = g_curX; cy = g_curY; con = g_curOn;
   LeaveCriticalSection(&g_lock);

   for(int y = 0; y < rows; y++)
   {
      int y0 = y * gh / rows, y1 = (y + 1) * gh / rows;
      { RECT row = { 0, y0, cw, y1 }; if(!RectVisible(dc, &row)) continue; }   /* nothing new on this row */
      for(int x = 0; x < cols; x++)
      {
         int x0 = x * gw / cols, x1 = (x + 1) * gw / cols;
         unsigned c = cells[y][x] & 0xFF, a = cells[y][x] >> 8;
         COLORREF fg = pal[a & 15], bg = pal[(a >> 4) & (tsw_ice ? 15 : 7)];
         RECT r = { x0, y0, x1, y1 };
         HBRUSH b = CreateSolidBrush(bg);
         FillRect(mem, &r, b);
         DeleteObject(b);
         RECT f = r;
         bool block = true;
         switch(c)
         {
            case 0xDB: break;                                   /* full block */
            case 0xDC: f.top = (y0 + y1) / 2; break;            /* lower half */
            case 0xDF: f.bottom = (y0 + y1) / 2; break;         /* upper half */
            case 0xDD: f.right = (x0 + x1) / 2; break;          /* left half */
            case 0xDE: f.left = (x0 + x1) / 2; break;           /* right half */
            default: block = false;
         }
         if(block)
         {
            HBRUSH fb = CreateSolidBrush(fg);
            FillRect(mem, &f, fb);
            DeleteObject(fb);
         }
         else if(c != ' ' && c != 0 && c != 0xFF)
         {
            WCHAR w = WCHAR(tsw_cp437_unicode[c]);
            SetTextColor(mem, fg);
            ExtTextOutW(mem, x0, y0, ETO_CLIPPED, &r, &w, 1, NULL);
         }
      }
   }
   if(con && cx >= 1 && cx <= cols && cy >= 1 && cy <= rows)
   {
      int x0 = (cx - 1) * gw / cols, x1 = cx * gw / cols, y1 = cy * gh / rows;
      int th = cellH / 6 < 2 ? 2 : cellH / 6;
      RECT r = { x0, y1 - th, x1, y1 };
      unsigned a = cells[cy - 1][cx - 1] >> 8;
      HBRUSH b = CreateSolidBrush(pal[a & 15]);
      FillRect(mem, &r, b);
      DeleteObject(b);
   }
   BitBlt(dc, 0, 0, cw, ch, mem, 0, 0, SRCCOPY);
   SelectObject(mem, oldFont);
   SelectObject(mem, oldBmp);
   DeleteObject(bmp);
   DeleteDC(mem);
}

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
   switch(m)
   {
      case WM_PAINT:
      {
         PAINTSTRUCT ps;
         HDC dc = BeginPaint(h, &ps);
         RECT r; GetClientRect(h, &r);
         paint(dc, r.right, r.bottom);
         EndPaint(h, &ps);
         return 0;
      }
      case WM_ERASEBKGND: return 1;
      case WM_SIZE:
         if(g_grow)
         {
            int c = LOWORD(l) / g_cellW, r = HIWORD(l) / g_cellH;
            if(c < 80) c = 80;
            if(r < 25) r = 25;
            if(c > MAXC) c = MAXC;
            if(r > MAXR) r = MAXR;
            EnterCriticalSection(&g_lock);
            g_wantC = c; g_wantR = r;
            LeaveCriticalSection(&g_lock);
            push(0xFFFF);                                      /* wake a waiting KB.get(): dropped there */
         }
         InvalidateRect(h, NULL, FALSE); return 0;
      case WM_GETMINMAXINFO:
      {
         MINMAXINFO *mi = (MINMAXINFO *)l;
         RECT r = { 0, 0, g_grow ? 80 * g_cellW : 80 * 6, g_grow ? 25 * g_cellH : 25 * 12 };   /* 80x25 at least */
         AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
         mi->ptMinTrackSize.x = r.right - r.left;
         mi->ptMinTrackSize.y = r.bottom - r.top;
         return 0;
      }
      case WM_KEYDOWN:
      case WM_SYSKEYDOWN:
      {
         KEY k = keydown(w, l);
         if(k) { push(k); return 0; }
         if(m == WM_SYSKEYDOWN && w == VK_F4) break;           /* Alt+F4 closes */
         if(m == WM_SYSKEYDOWN) return 0;
         break;
      }
      case WM_RBUTTONDOWN: push(KEY(22)); return 0;            /* paste, as Ctrl-V */
      case WM_SYSCHAR: return 0;                               /* Alt+letter: sent as a scan code */
      case WM_CHAR:
      {
         unsigned c = unsigned(w);
         if(c == '\t') return 0;                               /* sent by WM_KEYDOWN */
         if(c < 128) push(KEY(c));
         else for(int i = 128; i < 256; i++) if(tsw_cp437_unicode[i] == c) { push(KEY(i)); break; }
         return 0;
      }
      case WM_CLOSE:
         ExitProcess(0);                                       /* as closing the console window did */
      case WM_DESTROY: PostQuitMessage(0); return 0;
   }
   return DefWindowProcW(h, m, w, l);
}

DWORD WINAPI thread(LPVOID)
{
   HINSTANCE inst = GetModuleHandleW(NULL);
   WNDCLASSW wc;
   memset(&wc, 0, sizeof wc);
   wc.lpfnWndProc = proc;
   wc.hInstance = inst;
   wc.hCursor = LoadCursor(NULL, IDC_ARROW);
   wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(1));
   if(!wc.hIcon) wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
   wc.lpszClassName = L"PBXTswinWindow";
   RegisterClassW(&wc);

   /* start at about 70% of the screen, 80x25 letters */
   RECT wa; SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
   int cellH = (wa.bottom - wa.top) * 7 / 10 / ROWS;
   if(cellH < 16) cellH = 16;
   int cellW = cellH / 2;
   if(g_grow)
   {
      /* a readable fixed size: about 45 rows fit the screen's height */
      g_cellH = (wa.bottom - wa.top) / 45;
      if(g_cellH < 14) g_cellH = 14;
      g_cellW = g_cellH / 2;
      cellH = g_cellH; cellW = g_cellW;
   }
   RECT r = { 0, 0, cellW * COLS, cellH * ROWS };
   AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
   WCHAR wt[128];
   MultiByteToWideChar(CP_ACP, 0, g_title, -1, wt, 128);
   g_hwnd = CreateWindowW(wc.lpszClassName, wt, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                          r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
   SetEvent(g_ready);
   if(!g_hwnd) return 1;
   ShowWindow(g_hwnd, SW_SHOWNORMAL);
   SetForegroundWindow(g_hwnd);
   MSG msg;
   while(GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
   return 0;
}

/* PB-X: only the rows that changed are painted again.  pbxd comes here four
   times a second (KB.hit()); painting a large window each time took a third
   of an old computer's processor with nobody on. */
void refresh()
{
   static bool ice = false;
   static bool changed[MAXR];
   memset(changed, 0, sizeof changed);
   EnterCriticalSection(&g_lock);
   const int oldCols = COLS, oldRows = ROWS, oldX = g_curX, oldY = g_curY;
   const bool oldOn = g_curOn;
   COLS = tsw_hsize < MAXC ? tsw_hsize : MAXC;
   ROWS = tsw_vsize < MAXR ? tsw_vsize : MAXR;
   for(int y = 1; y <= ROWS; y++)
   {
      const word *row = tsw_cells(y);
      if(memcmp(g_cells[y - 1], row, sizeof(word) * COLS) == 0) continue;
      memcpy(g_cells[y - 1], row, sizeof(word) * COLS);
      changed[y - 1] = true;
   }
   g_curX = tsw_cursor_x; g_curY = tsw_cursor_y; g_curOn = tsw_cursorstate ? true : false;
   if(g_curX != oldX || g_curY != oldY || g_curOn != oldOn)
   {
      if(oldY >= 1 && oldY <= ROWS) changed[oldY - 1] = true;
      if(g_curY >= 1 && g_curY <= ROWS) changed[g_curY - 1] = true;
   }
   const bool all = COLS != oldCols || ROWS != oldRows || ice != bool(tsw_ice);
   ice = bool(tsw_ice);
   LeaveCriticalSection(&g_lock);
   if(!g_hwnd) return;
   if(all) { InvalidateRect(g_hwnd, NULL, FALSE); return; }
   RECT c; GetClientRect(g_hwnd, &c);
   const int gh = g_grow ? g_cellH * ROWS : c.bottom;
   for(int y = 0; y < ROWS; y++)
      if(changed[y]) { RECT r = { 0, y * gh / ROWS, c.right, (y + 1) * gh / ROWS }; InvalidateRect(g_hwnd, &r, FALSE); }
}

bool keyReady()
{
   EnterCriticalSection(&g_lock);
   while(!g_keys.empty() && g_keys.front() == 0xFFFF) g_keys.pop_front();
   bool any = !g_keys.empty();
   LeaveCriticalSection(&g_lock);
   return any;
}

KEY keyGet()
{
   for(;;)
   {
      EnterCriticalSection(&g_lock);
      while(!g_keys.empty() && g_keys.front() == 0xFFFF) g_keys.pop_front();   /* resize wake-ups */
      if(!g_keys.empty())
      {
         KEY k = g_keys.front();
         g_keys.pop_front();
         LeaveCriticalSection(&g_lock);
         return k;
      }
      ResetEvent(g_keyEvent);
      LeaveCriticalSection(&g_lock);
      WaitForSingleObject(g_keyEvent, 200);
   }
}

bool g_open = false;
}  // namespace

bool tsw_window_active = false;

/* grow mode (pbxd): has the window room for another size?  Then the screen
   takes it; true = redraw */
bool
tsw_window_resized()
{
   if(!g_open || !g_grow) return false;
   EnterCriticalSection(&g_lock);
   int c = g_wantC, r = g_wantR;
   LeaveCriticalSection(&g_lock);
   if(c == tsw_hsize && r == tsw_vsize) return false;
   tsw_hsize = c; tsw_vsize = r;
   return true;
}

void tsw_window_grow(bool on) { g_grow = on; }

static void
clipSet(const std::string& s)
{
   if(!OpenClipboard(g_hwnd)) return;
   HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, s.size() + 1);
   if(h)
   {
      memcpy(GlobalLock(h), s.c_str(), s.size() + 1);
      GlobalUnlock(h);
      EmptyClipboard();
      if(!SetClipboardData(CF_OEMTEXT, h)) GlobalFree(h);
   }
   CloseClipboard();
}

static bool
clipGet(std::string& s)
{
   if(!OpenClipboard(NULL)) return false;
   HANDLE h = GetClipboardData(CF_OEMTEXT);
   if(h) if(const char *p = (const char *)GlobalLock(h)) { s = p; GlobalUnlock(h); }
   CloseClipboard();
   return h != NULL;
}

bool
tsw_window_open(const char *title)
{
   tsw_sys_clip_set = clipSet;
   tsw_sys_clip_get = clipGet;
   if(!g_open)
   {
      InitializeCriticalSection(&g_lock);
      g_keyEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
      g_ready = CreateEventW(NULL, TRUE, FALSE, NULL);
      if(title) { strncpy(g_title, title, sizeof g_title - 1); g_title[sizeof g_title - 1] = 0; }
      HANDLE t = CreateThread(NULL, 0, thread, NULL, 0, NULL);
      if(!t) return false;
      CloseHandle(t);
      WaitForSingleObject(g_ready, 10000);
      if(!g_hwnd) return false;
      g_open = true;
   }
   if(g_grow) { tsw_hsize = g_wantC; tsw_vsize = g_wantR; }
   else { tsw_hsize = 80; tsw_vsize = 25; }
   tsw_refresh = refresh;
   pbx_local_key_ready = keyReady;
   pbx_local_key_get = keyGet;
   tsw_keys_block = TRUE;
   tsw_window_active = true;
   refresh();
   return true;
}

void
tsw_window_close()
{
   if(!g_open) return;
   refresh();
}
#endif
