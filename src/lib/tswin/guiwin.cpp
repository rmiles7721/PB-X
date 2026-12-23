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

namespace {

const int COLS = 80, ROWS = 25;
CRITICAL_SECTION g_lock;
word   g_cells[ROWS][COLS];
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
   if(vk >= VK_F1 && vk <= VK_F10) return fkey(int(vk - VK_F1 + 1), shift, ctrl, alt);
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
   int cellW = cw / COLS, cellH = ch / ROWS;
   makeFont(cellW, cellH);
   HGDIOBJ oldFont = SelectObject(mem, g_font);
   SetBkMode(mem, TRANSPARENT);

   word cells[ROWS][COLS];
   int cx, cy; bool con;
   EnterCriticalSection(&g_lock);
   memcpy(cells, g_cells, sizeof cells);
   cx = g_curX; cy = g_curY; con = g_curOn;
   LeaveCriticalSection(&g_lock);

   for(int y = 0; y < ROWS; y++)
   {
      int y0 = y * ch / ROWS, y1 = (y + 1) * ch / ROWS;
      for(int x = 0; x < COLS; x++)
      {
         int x0 = x * cw / COLS, x1 = (x + 1) * cw / COLS;
         unsigned c = cells[y][x] & 0xFF, a = cells[y][x] >> 8;
         COLORREF fg = pal[a & 15], bg = pal[(a >> 4) & 7];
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
   if(con && cx >= 1 && cx <= COLS && cy >= 1 && cy <= ROWS)
   {
      int x0 = (cx - 1) * cw / COLS, x1 = cx * cw / COLS, y1 = cy * ch / ROWS;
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
      case WM_SIZE: InvalidateRect(h, NULL, FALSE); return 0;
      case WM_GETMINMAXINFO:
      {
         MINMAXINFO *mi = (MINMAXINFO *)l;
         RECT r = { 0, 0, COLS * 6, ROWS * 12 };              /* not smaller than 6x12 letters */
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

void refresh()
{
   EnterCriticalSection(&g_lock);
   for(int y = 1; y <= ROWS && y <= tsw_vsize; y++)
   {
      const word *row = tsw_cells(y);
      for(int x = 0; x < COLS && x < tsw_hsize; x++) g_cells[y - 1][x] = row[x];
   }
   g_curX = tsw_cursor_x; g_curY = tsw_cursor_y; g_curOn = tsw_cursorstate ? true : false;
   LeaveCriticalSection(&g_lock);
   if(g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

bool keyReady()
{
   EnterCriticalSection(&g_lock);
   bool any = !g_keys.empty();
   LeaveCriticalSection(&g_lock);
   return any;
}

KEY keyGet()
{
   for(;;)
   {
      EnterCriticalSection(&g_lock);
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

bool
tsw_window_open(const char *title)
{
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
   tsw_hsize = COLS; tsw_vsize = ROWS;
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
