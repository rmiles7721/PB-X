/*
 * widgets.cpp - PB-X: TSWIN's input fields, forms, lists, menus and
 *               message boxes (used by PROCFG)
 *
 * TSWIN's own source is lost; only its interface was recovered
 * (src/pb2/tswin.hpp).  These follow how PROCFG uses each call:
 *
 *   Window::scan()           edit a value at the window's cursor
 *   FormWindow::process()    a form of Field records; returns ED_ESC or
 *                            ED_HOT (scanHotKey = the key)
 *   SelectWindow::process()  a scrolling list drawn by a callback;
 *                            returns the 0-based entry, SL_ESC or
 *                            SL_HOTKEY (hotkey = the key)
 *   PopMenu::process()       a menu of menu_item; returns the 1-based
 *                            item, 0 for Esc, SL_HOTKEY for another key
 */
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <string>
#include <vector>
#include <map>

#include <tswin.hpp>

static inline bool isHot(KEY *hot, KEY k)
{
   for(; hot && *hot; hot++) if(*hot == k) return true;
   return false;
}

/* ------------------------------------------------------------------ */
/* Line editor shared by Window::scan and FormWindow                   */
/* ------------------------------------------------------------------ */

/* Copy and paste (Ctrl-C, Ctrl-X, Ctrl-V; right click in the window).  In
   Windows' own clipboard (guiwin.cpp), but for a caller in our own: Windows'
   is the server's. */
static std::string g_clip;
void (*tsw_sys_clip_set)(const std::string&) = NULL;
bool (*tsw_sys_clip_get)(std::string&) = NULL;

void
tsw_clip_set(const std::string& s)
{
   g_clip = s;
   if(tsw_sys_clip_set) tsw_sys_clip_set(s);
}

std::string
tsw_clip_get()
{
   std::string s;
   return tsw_sys_clip_get && tsw_sys_clip_get(s) ? s : g_clip;
}

/* Edits s (at most len chars) shown at screen x,y in w columns.
   Returns the key that ended it: KEY_ENT, KEY_ESC, KEY_UP, KEY_DN,
   KEY_TAB, KEY_STAB, KEY_PGUP, KEY_PGDN or a key from hot. */
static KEY
editLine(std::string& s, int len, int x, int y, int w, ATTR a, bool upper,
         bool digits, KEY *hot, bool formKeys, bool mask = false)
{
   if(w <= 0) w = len;
   int pos = int(s.size()), first = 0;
   bool insert = true, fresh = true;

   for(;;)
   {
      if(pos < first) first = pos;
      if(pos >= first + w) first = pos - w + 1;
      for(int i = 0; i < w; i++)
      {
         size_t j = size_t(first + i);
         tsw_maputc(x + i, y, a, j < s.size() ? (mask ? '*' : s[j]) : ' ');
      }
      tsw_gotoxy(x + pos - first, y);

      KEY k = KB.get();

      if(hot && isHot(hot, k)) return k;

      switch(k)
      {
         case KEY_ENT: case KEY_ESC: return k;
         case KEY_UP: case KEY_DN: case KEY_TAB: case KEY_STAB:
         case KEY_PGUP: case KEY_PGDN:
            if(formKeys) return k;
            if(k == KEY_TAB) return KEY_ENT;
            break;
         case KEY_LT:   if(pos > 0) pos--; break;
         case KEY_RT:   if(pos < int(s.size())) pos++; break;
         case KEY_HOME: pos = 0; break;
         case KEY_END:  pos = int(s.size()); break;
         case KEY_INS:  insert = !insert; break;
         case KEY_DEL:  if(pos < int(s.size())) s.erase(size_t(pos), 1); break;
         case KEY_CTLY: s.clear(); pos = 0; break;
         case 3:                                  /* Ctrl-C, Ctrl-X: the whole field */
         case 24:
            if(mask) break;                       /* never a password */
            tsw_clip_set(s);
            if(k == 24) { s.clear(); pos = 0; }
            break;
         case 22:                                 /* Ctrl-V: the first line */
         {
            std::string t = tsw_clip_get();
            size_t b = t.find_first_not_of("\r\n \t");
            t = b == std::string::npos ? "" : t.substr(b, t.find_first_of("\r\n", b) - b);
            while(!t.empty() && t.back() == ' ') t.pop_back();
            if(t.empty()) break;
            if(fresh) { s.clear(); pos = 0; }
            for(char c : t)
            {
               if(byte(c) < 32 || int(s.size()) >= len) continue;
               if(upper) c = char(toupper(byte(c)));
               if(digits && !isdigit(byte(c)) && !(c == '-' && pos == 0)) continue;
               s.insert(size_t(pos++), 1, c);
            }
            break;
         }
         case 8:        if(pos > 0) { s.erase(size_t(--pos), 1); } break;
         default:
            if(k >= 32 && k < 256)
            {
               char c = char(k);
               if(upper) c = char(toupper(byte(c)));
               if(digits && !isdigit(byte(c)) && !(c == '-' && pos == 0)) break;
               if(fresh) { s.clear(); pos = 0; }     /* typing over a new field replaces it */
               if(insert || pos >= int(s.size()))
               {
                  if(int(s.size()) < len) { s.insert(size_t(pos), 1, c); pos++; }
               }
               else { s[size_t(pos)] = c; pos++; }
            }
            break;
      }
      fresh = false;
   }
}

/* ------------------------------------------------------------------ */
/* Window extras                                                       */
/* ------------------------------------------------------------------ */

int
Window::lowlevel_scanstring(char *str, unsigned len, byte smode, unsigned w)
{
   std::string s(str);
   if(s.size() > len) s.resize(len);
   KEY k = editLine(s, int(len), minX + curX - 1, minY + curY - 1, int(w ? w : len),
                    fieldAttr, (smode & SCAN_UPPER) != 0, false, scanHotKeys, false);
   if(k == KEY_ESC) return SF_ESC;
   if(k != KEY_ENT) { scanHotKey = k; return SF_HOT; }
   strcpy(str, s.c_str());
   return 0;
}

int Window::scan(char *s, unsigned len, unsigned w, byte m) { return lowlevel_scanstring(s, len, m, w); }

int Window::scan(int& v, unsigned len, unsigned w, byte m)
{
   char b[20]; snprintf(b, sizeof b, "%d", v);
   int r = lowlevel_scanstring(b, len, m, w);
   if(!r) v = atoi(b);
   return r;
}

int Window::scan(unsigned& v, unsigned len, unsigned w, byte m)
{
   char b[20]; snprintf(b, sizeof b, "%u", v);
   int r = lowlevel_scanstring(b, len, m, w);
   if(!r) v = unsigned(strtoul(b, NULL, 10));
   return r;
}

int Window::scan(long& v, unsigned len, unsigned w, byte m)
{
   char b[24]; snprintf(b, sizeof b, "%ld", v);
   int r = lowlevel_scanstring(b, len, m, w);
   if(!r) v = atol(b);
   return r;
}

int Window::scan(Date& d, const char *)
{
   char b[16];
   if(d[0]) snprintf(b, sizeof b, "%02d/%02d/%04d", d.month(), d.day(), d.year());
   else     b[0] = '\0';
   int r = lowlevel_scanstring(b, 10, 0, 10);
   if(!r)
   {
      int m = 0, dd = 0, y = 0;
      if(sscanf(b, "%d/%d/%d", &m, &dd, &y) == 3 || sscanf(b, "%d-%d-%d", &m, &dd, &y) == 3)
         d.set(dd, m, y);
      else if(!b[0]) d[0] = d[1] = d[2] = 0;
   }
   return r;
}

void Window::zoom()     {}
void Window::explode()  {}
void Window::implode()  {}

void
Window::gauge(int x, int y, ATTR a, int len, dword val, dword max, bool rewrite)
{
   if(max == 0) max = 1;
   int filled = int((unsigned long long)val * unsigned(len) / max);
   if(filled > len) filled = len;
   for(int i = 0; i < len; i++)
      if(rewrite || i < filled) direct(x + i, y, a, char(i < filled ? '\xDB' : '\xB0'));
}

int
Window::selBox(char **choices, byte battr, int defChoice)
{
   return tsw_selbox(minX + curX - 1, minY + curY - 1, 10, attr, choices, 0, defChoice,
                     SINGLE_BORDER, battr);
}

/* ------------------------------------------------------------------ */
/* FormWindow                                                          */
/* ------------------------------------------------------------------ */

FormWindow::FormWindow() : f(NULL), numFields(0), dispAttr(0), selAttr(0x70), hotkeys(NULL),
                           helpFunc(NULL), cur_field(0) {}

FormWindow::FormWindow(int xa, int ya, int xb, int yb, ATTR a, int type, const char *border,
                       ATTR battr, const char *title, ATTR tattr)
   : Window(xa, ya, xb, yb, a, type, border, battr, title, tattr),
     f(NULL), numFields(0), dispAttr(0), selAttr(0x70), hotkeys(NULL), helpFunc(NULL), cur_field(0)
{
}

FormWindow::FormWindow(Field *fl, int n, ATTR da, ATTR sa, KEY *hot, void (*func)(int))
   : cur_field(0)
{
   define(fl, n, da, sa, hot, func);
}

void
FormWindow::define(Field *fl, int n, ATTR da, ATTR sa, KEY *hot, void (*func)(int))
{
   f = fl; numFields = n; dispAttr = da; selAttr = sa; hotkeys = hot; helpFunc = func;
   if(cur_field >= n) cur_field = 0;
}

static std::string
choiceText(char **list, int i)
{
   int n = 0;
   while(list && list[n]) n++;
   return (i >= 0 && i < n) ? list[i] : "";
}

/* the field's value as text */
static std::string
fieldText(const Field& fd)
{
   char b[64];
   switch(fd.type)
   {
      case FRM_STRING:   return fd.value ? (char *)fd.value : "";
      case FRM_INT:      snprintf(b, sizeof b, "%d", *(int16_t *)fd.value);  return b;
      case FRM_UNSIGNED: snprintf(b, sizeof b, "%u", *(uint16_t *)fd.value); return b;
      case FRM_LONG:     snprintf(b, sizeof b, "%ld", long(*(int32_t *)fd.value)); return b;
      case FRM_SHORT:    snprintf(b, sizeof b, "%u", *(byte *)fd.value);     return b;
      case FRM_CHAR:     { char c = *(char *)fd.value; return std::string(1, c ? c : ' '); }
      case FRM_YESNO:    return *(byte *)fd.value ? "Yes" : "No";
      case FRM_CHOICE:   return choiceText((char **)fd.data, *(byte *)fd.value);
      case FRM_DATE:
      {
         Date& d = *(Date *)fd.value;
         if(!d[1]) return "";
         snprintf(b, sizeof b, "%02d/%02d/%04d", d.month(), d.day(), d.year());
         return b;
      }
   }
   return "";
}

void
FormWindow::showField(int i)
{
   if(i < 0 || i >= numFields || !f[i].value) return;
   if(viewRows && (i < scroll || i >= scroll + viewRows)) return;
   Field& fd = f[i];
   ATTR a = (i == cur_field && selAttr) ? selAttr : (dispAttr ? dispAttr : attr);
   if(fd.type == FRM_FUNCTION)
   {
      if(fd.func) fd.func(0, *this, fd.x, fd.y, char(dispAttr ? dispAttr : attr), fd.value);
      return;
   }
   std::string t = fieldText(fd);
   if(fd.flags & FRM_MASK) t = t.empty() ? "" : "***";      /* PB-X: a password */
   int w = fd.width ? fd.width : fd.len;
   if(int(t.size()) > w) t.resize(size_t(w));
   t.resize(size_t(w), ' ');
   direct(fd.x, fd.y, a, (char *)t.c_str());
}

/* edit field i; returns the key that left it */
int
FormWindow::editField(int i)
{
   Field& fd = f[i];
   int sx = minX + fd.x - 1, sy = minY + fd.y - 1;
   int w = fd.width ? fd.width : fd.len;

   if(helpFunc) helpFunc(i);

   switch(fd.type)
   {
      case FRM_STRING: case FRM_INT: case FRM_UNSIGNED: case FRM_LONG:
      case FRM_SHORT: case FRM_CHAR: case FRM_DATE:
      {
         std::string s = fieldText(fd);
         if(fd.type == FRM_CHAR && s == " ") s.clear();
         int len = fd.type == FRM_CHAR ? 1 : fd.type == FRM_DATE ? 10 : fd.len;
         bool num = fd.type == FRM_INT || fd.type == FRM_UNSIGNED || fd.type == FRM_LONG || fd.type == FRM_SHORT;
         KEY k = editLine(s, len, sx, sy, w, selAttr, (fd.flags & FRM_UPPER) != 0, num, hotkeys, true, (fd.flags & FRM_MASK) != 0);
         if(k == KEY_ESC && !escKeeps) return k;
         switch(fd.type)                     /* any other key keeps the edit */
         {
            case FRM_STRING:   /* only the text and its NUL: bytes after it stay as they were */
            {
               size_t n = s.size() < size_t(fd.len) ? s.size() : size_t(fd.len);
               char *dst = (char *)fd.value;
               if(strncmp(dst, s.c_str(), n + 1) != 0) { memcpy(dst, s.c_str(), n); dst[n] = '\0'; }
               break;
            }
            case FRM_INT:      *(int16_t *)fd.value  = int16_t(atoi(s.c_str())); break;
            case FRM_UNSIGNED: *(uint16_t *)fd.value = uint16_t(strtoul(s.c_str(), NULL, 10)); break;
            case FRM_LONG:     *(int32_t *)fd.value  = int32_t(atol(s.c_str())); break;
            case FRM_SHORT:    *(byte *)fd.value     = byte(atoi(s.c_str())); break;
            case FRM_CHAR:     *(char *)fd.value     = s.empty() ? '\0' : s[0]; break;
            case FRM_DATE:
            {
               Date& d = *(Date *)fd.value;
               int m = 0, dd = 0, y = 0;
               if(s.empty()) d[0] = d[1] = d[2] = 0;
               else if(sscanf(s.c_str(), "%d/%d/%d", &m, &dd, &y) == 3 || sscanf(s.c_str(), "%d-%d-%d", &m, &dd, &y) == 3)
                  d.set(dd, m, y);
               break;
            }
         }
         return k;
      }

      case FRM_YESNO:
      case FRM_CHOICE:
      {
         int n = 0;
         if(fd.type == FRM_CHOICE) while(fd.data && ((char **)fd.data)[n]) n++;
         else n = 2;
         for(;;)
         {
            showField(i);
            tsw_gotoxy(sx, sy);
            KEY k = KB.get();
            if(isHot(hotkeys, k)) return k;
            byte& v = *(byte *)fd.value;
            if(k == ' ' || k == KEY_RT || k == '+') { v = byte(n ? (v + 1) % n : 0); continue; }
            if(k == KEY_LT || k == '-')              { v = byte(n ? (v + n - 1) % n : 0); continue; }
            if(fd.type == FRM_YESNO && (k == 'y' || k == 'Y')) { v = 1; continue; }
            if(fd.type == FRM_YESNO && (k == 'n' || k == 'N')) { v = 0; continue; }
            if(fd.type == FRM_CHOICE && k < 256 && isalnum(k))   /* first letter picks */
            {
               char **l = (char **)fd.data;
               for(int j = 1; j <= n; j++)
               {
                  int c = (v + j) % n;
                  const char *t = l[c];
                  while(*t == ' ') t++;
                  if(toupper(*t) == toupper(k)) { v = byte(c); break; }
               }
               continue;
            }
            if(k == KEY_ENT || k == KEY_ESC || k == KEY_UP || k == KEY_DN || k == KEY_TAB ||
               k == KEY_STAB || k == KEY_PGUP || k == KEY_PGDN)
               return k;
         }
      }

      case FRM_FUNCTION:
      {
         for(;;)
         {
            tsw_changeatt(selAttr, sx, sy, sx + w - 1, sy);
            tsw_gotoxy(sx, sy);
            KEY k = KB.get();
            if(isHot(hotkeys, k)) { showField(i); return k; }
            if(k == KEY_ENT || k == ' ')
            {
               if(fd.func) fd.func(1, *this, fd.x, fd.y, char(selAttr), fd.value);
               showField(i);
               continue;
            }
            if(k == KEY_ESC || k == KEY_UP || k == KEY_DN || k == KEY_TAB ||
               k == KEY_STAB || k == KEY_PGUP || k == KEY_PGDN)
            {
               showField(i);
               return k;
            }
         }
      }
   }
   return KEY_DN;
}

/* a form with more fields than fit: field i is on row i - scroll + 2, its
   label is drawn here */
void
FormWindow::layout()
{
   if(scroll > numFields - viewRows) scroll = numFields - viewRows;
   if(cur_field < scroll) scroll = cur_field;
   if(cur_field >= scroll + viewRows) scroll = cur_field - viewRows + 1;
   if(scroll < 0) scroll = 0;
   tsw_fillrect(minX, minY, maxX, maxY, ' ', attr);
   int c = cur_field;
   cur_field = -1;
   for(int i = scroll; i < scroll + viewRows && i < numFields; i++)
   {
      f[i].y = byte(i - scroll + 2);
      direct(1, f[i].y, attr, labels[size_t(i)].c_str());
      showField(i);
   }
   cur_field = c;
   if(scroll > 0) direct(maxX - minX - 8, 1, attr, "\x18 more");
   if(scroll + viewRows < numFields) direct(maxX - minX - 8, maxY - minY + 1, attr, "\x19 more");
}

int
FormWindow::process()
{
   if(!f || numFields <= 0) return ED_ESC;
   if(tsw_walk.mode == 1)                 /* PB-X: the search writes down what the fields are called */
   {
      TswWalk& w = tsw_walk;
      tsw_walk_tick();
      if(w.done || w.at < w.path.size()) { w.done = true; return ED_ESC; }
      w.done = w.isForm = true;
      for(int i = 0; i < numFields; i++)
      {
         std::string s;
         if(viewRows && size_t(i) < labels.size()) s = labels[size_t(i)];
         else
            for(int x = minX + f[i].x - 2; x >= minX; x--)
            {
               char c = char(tsw_cells(minY + f[i].y - 1)[x - 1] & 0xFF);
               if((unsigned char)c > 0x7E || ((unsigned char)c < 32 && c)) break;
               if((c == ' ' || !c) && s.size() > 1 && s[0] == ' ' && s.find_first_not_of(" :") != std::string::npos) break;
               s.insert(s.begin(), c ? c : ' ');
            }
         while(!s.empty() && strchr(" :.", s.back())) s.pop_back();
         while(!s.empty() && s[0] == ' ') s.erase(0, 1);
         w.found.push_back({ s, i });
      }
      return ED_ESC;
   }
   if(tsw_walk.mode == 2)
   {
      if(tsw_walk.field >= 0 && tsw_walk.field < numFields) cur_field = tsw_walk.field;
      tsw_walk.mode = 0;
   }
   if(cur_field < 0 || cur_field >= numFields) cur_field = 0;

   if(viewRows) layout();
   for(int i = 0; i < numFields; i++) { int c = cur_field; cur_field = -1; showField(i); cur_field = c; }

   for(;;)
   {
      if(viewRows && (cur_field < scroll || cur_field >= scroll + viewRows)) layout();
      int i = cur_field;
      KEY k = KEY(editField(i));
      cur_field = -1;
      showField(i);                         /* back to the display colour */
      cur_field = i;

      if(k == KEY_ESC) return ED_ESC;
      if(isHot(hotkeys, k)) { scanHotKey = k; return ED_HOT; }

      switch(k)
      {
         case KEY_UP: case KEY_STAB:
            cur_field = (cur_field + numFields - 1) % numFields; break;
         case KEY_PGUP: cur_field = viewRows && cur_field > viewRows ? cur_field - viewRows : 0; break;
         case KEY_PGDN: cur_field = viewRows && cur_field + viewRows < numFields ? cur_field + viewRows : numFields - 1; break;
         default:       /* Enter, Tab, Down */
            cur_field = (cur_field + 1) % numFields; break;
      }
   }
}

/* ------------------------------------------------------------------ */
/* SelectWindow                                                        */
/* ------------------------------------------------------------------ */

SelectWindow::SelectWindow(int num, ATTR battr, void (*fn)(int, int, int), ATTR sattr, char *sel,
                           KEY *hot, void (*actionf)(int), void (*empty)(int, int))
{
   define(num, battr, fn, sattr, sel, hot, actionf, empty);
}

void
SelectWindow::define(int num, ATTR battr, void (*fn)(int, int, int), ATTR sattr, char *sel,
                     KEY *hot, void (*actionf)(int), void (*empty)(int, int))
{
   num_entries = num; bar_attr = battr; func = fn; selAttr = sattr; selected = sel;
   hotkeys = hot; action = actionf; emptyfunc = empty;
   start = 0; end = 0; current = 0; hotkey = 0;
}

void SelectWindow::redefine(int num)
{
   num_entries = num;
   if(current >= num) current = num > 0 ? num - 1 : 0;
}

void
SelectWindow::show(int n)
{
   int rows = maxY - minY + 1;
   if(num_entries <= 0) { current = 0; start = 0; }
   else
   {
      if(n < 0) n = 0;
      if(n >= num_entries) n = num_entries - 1;
      current = n;
      if(current < start) start = current;
      if(current >= start + rows) start = current - rows + 1;
      if(start > num_entries - rows) start = num_entries - rows;
      if(start < 0) start = 0;
   }

   tsw_fillrect(minX, minY, maxX, maxY, ' ', attr);
   if(num_entries <= 0)
   {
      if(emptyfunc) emptyfunc(minX, minY);
      return;
   }
   for(int r = 0; r < rows && start + r < num_entries; r++)
   {
      int i = start + r;
      if(func) func(i, minX, minY + r);
      if(selected && selected[i] && selAttr) tsw_changeatt(selAttr, minX, minY + r, maxX, minY + r);
      if(i == current) tsw_changeatt(bar_attr, minX, minY + r, maxX, minY + r);
   }
   end = start + rows - 1;
   tsw_gotoxy(minX, minY + current - start);
}

int
SelectWindow::process()
{
   int rows = maxY - minY + 1;
   CursorState cs(FALSE);
   if(tsw_walk.mode == 1) { tsw_walk_tick(); tsw_walk.done = true; return SL_ESC; }
   tsw_walk.mode = 0;

   for(;;)
   {
      show(current);
      if(action && num_entries > 0) action(current);

      KEY k = KB.get();
      if(isHot(hotkeys, k)) { hotkey = k; return SL_HOTKEY; }

      switch(k)
      {
         case KEY_ESC:  return SL_ESC;
         case KEY_ENT:  if(num_entries > 0) return current; break;
         case KEY_UP:   if(current > 0) current--; break;
         case KEY_DN:   if(current < num_entries - 1) current++; break;
         case KEY_PGUP: current -= rows - 1; if(current < 0) current = 0; break;
         case KEY_PGDN: current += rows - 1; if(current >= num_entries) current = num_entries - 1; break;
         case KEY_HOME: case KEY_CPGUP: current = 0; break;
         case KEY_END:  case KEY_CPGDN: current = num_entries - 1; break;
         default:
            if(hotkeys == NULL && k < 256 && k > 32) { hotkey = k; }
            break;
      }
      if(current < 0) current = 0;
   }
}

/* ------------------------------------------------------------------ */
/* ViewWindow (a list without a bar)                                   */
/* ------------------------------------------------------------------ */

ViewWindow::ViewWindow(int num, void (*fn)(int, int, int), KEY *hot) { define(num, fn, hot); }

void ViewWindow::define(int num, void (*fn)(int, int, int), KEY *hot)
{
   num_entries = num; func = fn; hotkeys = hot; start = 0; end = 0; hotkey = 0;
}

void ViewWindow::showlast()
{
   int rows = maxY - minY + 1;
   end = num_entries - rows;
   if(end < 0) end = 0;
}

int
ViewWindow::process()
{
   int rows = maxY - minY + 1;
   for(;;)
   {
      tsw_fillrect(minX, minY, maxX, maxY, ' ', attr);
      for(int r = 0; r < rows && end + r < num_entries; r++) if(func) func(end + r, minX, minY + r);
      KEY k = KB.get();
      if(isHot(hotkeys, k)) { hotkey = k; return SL_HOTKEY; }
      switch(k)
      {
         case KEY_ESC: return SL_ESC;
         case KEY_UP:  if(end > 0) end--; break;
         case KEY_DN:  if(end + rows < num_entries) end++; break;
         case KEY_PGUP: end -= rows; if(end < 0) end = 0; break;
         case KEY_PGDN: end += rows; if(end > num_entries - rows) end = num_entries - rows; if(end < 0) end = 0; break;
      }
   }
}

/* ------------------------------------------------------------------ */
/* PopMenu                                                             */
/* ------------------------------------------------------------------ */

PopMenu::PopMenu() : current(0), items(NULL), hotkeys(NULL), bar_attr(0x70), high_attr(0x70),
                     num_entries(0), action(NULL), hotkey(0) {}

PopMenu::PopMenu(menu_item *i, ATTR b, ATTR h, KEY *hot, void (*fn)(int)) { current = 0; define(i, b, h, hot, fn); }

void
PopMenu::define(menu_item *i, ATTR b, ATTR h, KEY *hot, void (*fn)(int))
{
   items = i; bar_attr = b; high_attr = h; hotkeys = hot; action = fn; hotkey = 0;
   num_entries = 0;
   while(items && items[num_entries].s) num_entries++;
   if(current >= num_entries) current = 0;
}

void
PopMenu::refresh(int)
{
   for(int i = 0; i < num_entries; i++)
   {
      bool bar = i == current;
      ATTR a = bar ? bar_attr : attr;
      int w = maxX - minX + 1;
      std::string t = items[i].s;
      t.resize(size_t(w), ' ');
      direct(1, i + 1, a, (char *)t.c_str());
      int h1 = items[i].highlight1, h2 = items[i].highlight2;
      if(h1 > 0 && h2 >= h1)
         for(int x = h1; x <= h2 && x <= w; x++)
            direct(x, i + 1, bar ? bar_attr : high_attr, t[size_t(x - 1)]);
   }
}

int
PopMenu::process()
{
   CursorState cs(FALSE);
   if(num_entries <= 0) return 0;
   /* PB-X: a menu opened again starts on the item picked last time (sysop
      2026-12-23), not on the top one.  Menus are told apart by their items. */
   static std::map<std::string, int> last;
   std::string key = std::to_string(num_entries);
   for(int i = 0; i < num_entries; i++) { key += '|'; if(items[i].s) key += items[i].s; }
   if(tsw_walk.mode)
   {
      TswWalk& w = tsw_walk;
      if(w.mode == 1) tsw_walk_tick();
      if(!w.done && w.at < w.path.size() && w.path[w.at] >= 1 && w.path[w.at] <= num_entries)
      {
         w.last = key;
         int c = w.path[w.at++];
         if(w.mode == 2 && w.at == w.path.size() && w.field < 0) w.mode = 0;      /* the menu's own screen opens now */
         return c;
      }
      if(w.mode == 1)
      {
         if(!w.done && w.at == w.path.size() && key != w.last)
            for(int i = 0; i < num_entries; i++)
            {
               std::string s = items[i].s ? items[i].s : "";
               while(!s.empty() && s.back() == ' ') s.pop_back();
               while(!s.empty() && s[0] == ' ') s.erase(0, 1);
               if(!s.empty()) w.found.push_back({ s, i + 1 });
            }
         w.done = true;
         return 0;
      }
      w.mode = 0;
   }
   if(current == 0)
   {
      auto it = last.find(key);
      if(it != last.end() && it->second < num_entries) current = it->second;
   }
   int r = processKeys();
   last[key] = current;
   return r;
}

int
PopMenu::processKeys()
{
   for(;;)
   {
      refresh();
      if(action) action(current + 1);
      KEY k = KB.get();

      for(int i = 0; i < num_entries; i++)
      {
         KEY h = items[i].hotkey;
         bool match = h && (h == k || (h < 256 && k < 256 && toupper(h) == toupper(k)));
         if(match) { current = i; refresh(); return i + 1; }
      }
      if(isHot(hotkeys, k)) { hotkey = k; return SL_HOTKEY; }

      switch(k)
      {
         case KEY_ESC:  return 0;
         case KEY_ENT:  return current + 1;
         case KEY_UP:   current = (current + num_entries - 1) % num_entries; break;
         case KEY_DN:   current = (current + 1) % num_entries; break;
         case KEY_HOME: case KEY_PGUP: current = 0; break;
         case KEY_END:  case KEY_PGDN: current = num_entries - 1; break;
      }
   }
}

/* ------------------------------------------------------------------ */
/* EditWindow (not used by PROCFG; a plain multi-line editor)          */
/* ------------------------------------------------------------------ */

EditWindow::EditWindow() : ed_x(1), ed_y(1), ed_x1(1), ed_y1(1), numlines(0), line(NULL) {}
EditWindow::~EditWindow() { delete [] line; }
void EditWindow::feed(char *) {}
KEY  EditWindow::edit(KEY *) { return KEY_ESC; }
void EditWindow::retrieve(char *t, int) { if(t) *t = '\0'; }

/* ------------------------------------------------------------------ */
/* Keyboard helpers                                                    */
/* ------------------------------------------------------------------ */

char
KeyBoard::choice(const char *s)
{
   for(;;)
   {
      KEY k = uget();
      if(k == KEY_ENT) return s[0];
      for(const char *p = s; *p; p++) if(toupper(byte(*p)) == k) return char(k);
   }
}

bool KeyBoard::ask() { return choice("YN") == 'Y'; }

char tsw_choice(const char *list) { return KB.choice(list); }

/* ------------------------------------------------------------------ */
/* Boxes and errors                                                    */
/* ------------------------------------------------------------------ */

/* tsw_msgbox(attr, "\x4E title", "\x4F line", ..., NULL): each string
   starts with its own colour byte; waits for a key */
void
tsw_msgbox(byte attr, const char *title, ...)
{
   std::vector<std::string> lines;
   va_list va;
   va_start(va, title);
   for(char *s; (s = va_arg(va, char *)) != NULL; ) lines.push_back(s);
   va_end(va);

   size_t w = title ? strlen(title) : 0;
   for(auto& l : lines) if(l.size() > w) w = l.size();
   int width = int(w) + 4, height = int(lines.size()) + 2;
   Window win(1, 1, width, height, attr, SHADOW | CENTERED_X | CENTERED_Y, CHISEL_BORDER,
              attr, NULL, attr);
   win.open();
   if(title && *title) win.title(title + 1, ATTR(byte(title[0])));
   for(size_t i = 0; i < lines.size(); i++)
   {
      const std::string& l = lines[i];
      ATTR a = l.empty() ? attr : ATTR(byte(l[0]));
      win.centerLine(int(i) + 1, l.empty() ? "" : l.c_str() + 1, a);
   }
   CursorState cs(FALSE);
   KB.get();
}

int
tsw_selbox(int x, int y, int maxh, byte attr, char **choices, int, int defChoice,
           const char *border, ATTR b_attr, const char *title, ATTR t_attr)
{
   int n = 0; size_t w = title ? strlen(title) + 4 : 0;
   while(choices && choices[n]) { if(strlen(choices[n]) > w) w = strlen(choices[n]); n++; }
   if(n == 0) return -1;
   int h = n < maxh ? n : maxh;
   static char **list;
   static ATTR   listAttr;
   list = choices; listAttr = attr;
   SelectWindow sw(n, b_attr ? b_attr : 0x70,
                   [](int i, int xx, int yy) { tsw_maputs(xx + 1, yy, listAttr, list[i]); });
   sw.open(x, y, x + int(w) + 3, y + h + 1, attr, SHADOW, border, attr, title, t_attr);
   sw.show(defChoice);
   int r = sw.process();
   return r < 0 ? -1 : r;
}

static ATTR errAttr = 0x4F, errTitleAttr = 0x4E;

void tsw_errorattr(ATTR a, ATTR t) { errAttr = a; errTitleAttr = t; }

void
tsw_nonfatalerror(const char *s, ATTR a, ATTR t)
{
   char ts[8] = { char(t ? t : errTitleAttr) }; strcat(ts, " Error ");
   std::string l = std::string(1, char(a ? a : errAttr)) + s;
   tsw_msgbox(a ? a : errAttr, ts, (char *)l.c_str(), NULL);
}

void
tsw_fatalerror(const char *s, ATTR a, ATTR t)
{
   tsw_nonfatalerror(s, a, t);
   exit(1);
}

void tsw_prependbs(char *s)   { size_t n = strlen(s); if(n && s[n - 1] != '\\') strcat(s, "\\"); }
int  tsw_checkdisk(int)       { return 1; }

/* ------------------------------------------------------------------ */
/* ScreenRestore: puts the screen back when PROCFG exits               */
/* ------------------------------------------------------------------ */

ScreenRestore::ScreenRestore(int m) : buffer(NULL), pos(0), mode(byte(m))
{
   buffer = new word[size_t(tsw_hsize) * tsw_vsize];
   tsw_gettext(buffer, 1, 1, tsw_hsize, tsw_vsize);
}

ScreenRestore::~ScreenRestore()
{
   tsw_puttext(buffer, 1, 1, tsw_hsize, tsw_vsize);
   delete [] buffer;
   if(tsw_refresh) tsw_refresh();
}
