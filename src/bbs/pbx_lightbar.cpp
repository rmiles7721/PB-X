/*
 * pbx_lightbar.cpp - PB-X: a light bar for menus with a picture
 *
 * A menu picture (menu function 40, NAME) gets a bar when the theme has
 * NAME.INI (NAME.C40.INI, NAME.C40S.INI, NAME.C132.INI) with
 *
 *   [Lightbar]
 *   Color = 79              the bar's colour (background * 16 + foreground)
 *   Rows  = 24              the rows the picture needs
 *   Item1 = B,4,8,24        key, column, row, width; up to Item60
 *
 * The bar colours what is on the screen already: what it covers comes from
 * the screen PB-X keeps in memory, and is put back when the bar moves.
 * Without that file a menu works as it always did.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <tswin.hpp>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_fit.hpp"
#include "pbx_lang.hpp"
#include "pbx_matrix.hpp"
#include "pbx_msgc.hpp"
#include "pbx_msgc_ini.hpp"
#include "pbx_lightbar.hpp"

typedef std::chrono::steady_clock Clock;
static long ms_since(Clock::time_point t) { return long(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count()); }

/* ------------------------------------------------------------ arrow keys */
/* ESC [ A may come in pieces: an ESC is the Escape key only when nothing
   follows it for a while */
static const long ESC_ALONE = 400, ESC_BROKEN = 1500;
bool pbx_arrows_on = false;
static enum { NONE, ESC, SEQUENCE } g_state = NONE;
static std::string g_seq;                    /* what came after the ESC */
static Clock::time_point g_last;
static std::deque<byte> g_keys;              /* keys to give out first */
static std::deque<int> g_arrows;             /* MK_UP ... not used yet */

static void
arrow(char last)
{
   int k = 0, n = atoi(g_seq.c_str() + 1);
   switch(last)
   {
      case 'A': k = MK_UP; break;
      case 'B': k = MK_DOWN; break;
      case 'C': k = MK_RIGHT; break;
      case 'D': k = MK_LEFT; break;
      case 'H': k = MK_HOME; break;
      case 'F': case 'K': k = MK_END; break;
      case '~': k = n == 1 || n == 7 ? MK_HOME : n == 4 || n == 8 ? MK_END : 0; break;
   }
   if(k && g_arrows.size() < 50) g_arrows.push_back(k);
}

byte
pbx_arrows_feed(byte c)
{
   g_last = Clock::now();
   switch(g_state)
   {
      case NONE:
         if(c != 27) return c;
         g_state = ESC;
         return 0;
      case ESC:
         if(c == '[' || c == 'O') { g_state = SEQUENCE; g_seq = char(c); return 0; }
         if(c != 27) { g_state = NONE; g_keys.push_back(c); }
         return 27;
      case SEQUENCE:
         if(c == 27) { g_state = ESC; return 0; }
         if(c < 0x40) { if(g_seq.size() < 20) g_seq += char(c); return 0; }
         g_state = NONE;
         arrow(char(c));
         return 0;
   }
   return c;
}

byte
pbx_arrows_late()
{
   if(!g_keys.empty()) { byte c = g_keys.front(); g_keys.pop_front(); return c; }
   if(!pbx_arrows_on) return 0;
   if(g_state == ESC && ms_since(g_last) > ESC_ALONE) { g_state = NONE; return 27; }
   if(g_state == SEQUENCE && ms_since(g_last) > ESC_BROKEN)
   {
      g_state = NONE;
      if(g_seq.size() > 1) return 0;
      g_keys.push_back(byte(g_seq[0]));           /* Escape, and then the key [ or O */
      return 27;
   }
   return 0;
}

/* ------------------------------------------------------- 80 or 132 columns */
bool pbx_as_80 = false;
std::string pbx_file_shown;
int pbx_view_cols(int c) { return pbx_as_80 && c > 80 ? 80 : c; }

static int term_cols() { int c = pbx_session_console ? pbx_session_console->termCols() : 80; return c < 20 ? 80 : c; }
int pbx_term_rows() { int r = pbx_session_console ? pbx_session_console->termRows() : 25; return r <= 10 ? 25 : r; }

/* narrow and too low for the .C40 screens, which can have 35 rows and more: NAME.C40S goes first.  Only when the
   terminal told its rows */
bool
pbx_short_screen()
{
   int r = pbx_session_console ? pbx_session_console->termRows() : 0;
   return term_cols() < 80 && r > 10 && r < 35;
}

/* NAME.C132.ANS -> "C132", NAME.ANS -> "" */
static std::string
size_of(const std::string& path)
{
   size_t d = path.rfind('.'), e = d == std::string::npos || !d ? d : path.rfind('.', d - 1);
   if(e == std::string::npos) return "";
   std::string s = path.substr(e + 1, d - e - 1);
   for(char& c : s) c = char(toupper((unsigned char)c));
   return s == "C40" || s == "C40S" || s == "C132" ? s : "";
}
/* the theme it is from: 0 = the caller's own, 1 = the one that falls back to ... */
static size_t
theme_of(const std::string& path)
{
   for(size_t i = 0; i < pbx_text_dirs.size(); i++)
      if(!strnicmp(path.c_str(), pbx_text_dirs[i].c_str(), pbx_text_dirs[i].size())) return i;
   return 0;
}
/* NAME without folder and extension, in capitals */
static std::string
name_of(const std::string& path)
{
   size_t s = path.find_last_of("\\/");
   std::string n = path.substr(s == std::string::npos ? 0 : s + 1);
   n = n.substr(0, n.find('.'));
   for(char& c : n) c = char(toupper((unsigned char)c));
   return n;
}

/* ------------------------------------------------------------- the .INI */
static std::map<std::string, std::string> g_used;      /* menu -> the item last used there in this call */

static std::string
plain(std::string s)                                   /* without a remark and the blanks around it */
{
   for(size_t i = 1; i < s.size(); i++) if(s[i] == ';' && isspace((unsigned char)s[i - 1])) { s.resize(i); break; }
   size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
   return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

void
PbxLightbar::enter(const char *m)
{
   menu = m;
   at = g_used.count(menu) ? g_used[menu] : "";
}

void
PbxLightbar::begin()
{
   pause();
   pictures.clear();
   present = false;
   cols = term_cols();
   rows = pbx_term_rows();
}

void
PbxLightbar::picture(const char *name)
{
   if(!ansi_mode || pbx_petscii || rip_mode || !*name) return;
   std::string n = name;
   size_t s = n.find_last_of("\\/"), d = n.rfind('.');
   if(d != std::string::npos && (s == std::string::npos || d > s)) n.resize(d);
   PbxIni ini;
   if(!ini.load((n + ".INI").c_str())) return;
   Picture p;
   p.name = name_of(n);
   p.ini = ini.file;
   p.rows = ini.num("Lightbar", "Rows", 0);
   int color = ini.num("Lightbar", "Color", 112);
   for(int i = 1; i <= 60; i++)
   {
      std::string item = "Item" + std::to_string(i), v = plain(ini.get("Lightbar", item.c_str()));
      if(v.empty()) continue;
      /* the key can be a comma: the last three are numbers */
      int num[3] = { 0, 0, 0 };
      size_t e = v.size();
      bool ok = true;
      for(int k = 2; k >= 0 && ok; k--)
      {
         size_t c = e ? v.rfind(',', e - 1) : std::string::npos;
         if(c == std::string::npos) { ok = false; break; }
         num[k] = atoi(v.c_str() + c + 1);
         e = c;
      }
      std::string key = ok ? plain(v.substr(0, e)) : "";
      if(key.size() > 1 && key[0] == '#' && isdigit((unsigned char)key[1])) key = std::string(1, char(atoi(key.c_str() + 1)));
      for(char& c : key) c = char(toupper((unsigned char)c));
      if(key.empty() || !key[0] || key.size() > 8 || num[0] < 1 || num[1] < 1 || num[2] < 1)
      {
         LOG(1, "%s: %s = %.40s is not key,column,row,width", ini.file.c_str(), item.c_str(), v.c_str());
         continue;
      }
      p.bars.push_back({ key, num[0], num[1], num[2], byte(color) });
   }
   if(!p.bars.empty()) pictures.push_back(p);
}

bool
PbxLightbar::fits(const Picture& p) const
{
   if(p.rows > rows) return false;
   for(const Bar& b : p.bars) if(b.y > rows || b.x + b.w - 1 > cols) return false;
   return true;
}

bool
PbxLightbar::mayHave() const
{
   for(const Picture& p : pictures) if(fits(p)) return true;
   return false;
}

void
PbxLightbar::prepare()
{
   /* made for 132 columns and more rows than there are: the 80 column one then, and all that is shown with it */
   for(const Picture& p : pictures)
      if(size_of(p.ini) == "C132" && p.rows > rows && !pbx_as_80)
      {
         std::vector<Picture> was;
         was.swap(pictures);
         pbx_as_80 = true;
         for(const Picture& q : was) picture(q.name.c_str());
         present = true;                     /* a window that gets higher later shows the wide one */
         break;
      }
   present = present || !pictures.empty();
   pbx_arrows_on = present;
}

/* the places in the .INI are right only for the picture it was made for: not for one of another size, or of a theme
   that falls back to the one with the .INI */
void
PbxLightbar::shown(const char *name)
{
   if(pbx_file_shown.empty()) return;
   for(Picture& p : pictures)
      if(p.name == name_of(name) && p.name == name_of(pbx_file_shown)
         && (size_of(pbx_file_shown).empty() || size_of(pbx_file_shown) == size_of(p.ini)) && theme_of(p.ini) <= theme_of(pbx_file_shown))
         p.seen = true;
}

static std::vector<unsigned short>
cells(int x, int y, int w)
{
   const word *c = y < tsw_vsize ? tsw_cells(y + SCREEN.minY - 1) : NULL;
   std::vector<unsigned short> v;
   for(; w > 0; x++, w--) v.push_back(c && x > 0 ? c[x + SCREEN.minX - 2] : word(0x0720));
   return v;
}

/* " G " on a colour of its own, also with half blocks for its ends, and at most one blank before the item: how many
   characters from there to the item.  Without one: 1 when there is a blank before the item, for the bar's round end */
static int
key_box(int x, int y)
{
   const int most = std::min(10, x - 1);
   const std::vector<unsigned short> c = cells(x - most, y, most);
   auto at = [&](int back) { return back <= most ? c[size_t(most - back)] : 0; };
   int i = (at(1) & 0xff) == ' ' && !(at(1) >> 12) ? 2 : 1, n = 0;
   const int blank = i - 1;
   auto half = [&](int c, int to) { return (at(i) & 0xff) == c && !(at(i) >> 12) && (!to || (at(i) >> 8 & 15) == to) ? 1 : 0; };
   i += half(0xdd, 0);
   const int back = at(i) >> 12;
   bool letter = false;
   for(; back && at(i) >> 12 == back && (at(i) & 0xff) >= ' ' && (at(i) & 0xff) < 127; i++, n++) letter = letter || (at(i) & 0xff) > ' ';
   i += half(0xde, back);
   if(!letter || n > 5) return blank;
   return i <= most && (at(i) & 0xff) == ' ' && !(at(i) >> 12) ? i : i - 1;      /* and the blank before it, for the round end */
}

void
PbxLightbar::places(const std::function<void(int x, int y, int w)>& each) const
{
   for(const Picture& p : pictures)
      if(p.seen) for(const Bar& b : p.bars) { const int k = key_box(b.x, b.y); each(b.x - k, b.y, b.w + k); }
}

void
PbxLightbar::ready(const std::function<bool(const std::string&)>& can)
{
   bars.clear();
   sel = -1;
   for(const Picture& p : pictures)
      if(p.seen && fits(p))
         for(const Bar& b : p.bars) if(can(b.key)) bars.push_back(b);
   for(size_t i = 0; i < bars.size(); i++) if(sel < 0 || (bars[i].key == at && bars[size_t(sel)].key != at)) sel = int(i);
   if(sel < 0) return;
   PbxFitPause fit;
   io.flush();                               /* the screen in memory has the caller's size */
   cover();
   if(!draw()) paint(true);
   io.flush();
}

void
PbxLightbar::pause()
{
   pbx_arrows_on = false;
   pbx_as_80 = false;
   bars.clear();
   sel = -1;
}

void
PbxLightbar::used(const std::string& key)
{
   g_arrows.clear();
   for(const Picture& p : pictures)
      for(const Bar& b : p.bars)
         if(b.key == key) { at = g_used[menu] = key; return; }
}

/* ------------------------------------------------------------- the bar */
/* keeps what the bar will cover */
void
PbxLightbar::cover()
{
   const Bar& b = bars[size_t(sel)];
   under = cells(b.x, b.y, b.w);
   box = key_box(b.x, b.y);
   tried = drawn = false;
}

/* the bar as a picture, when the menu is one (PbxHdMenu::bar) */
bool
PbxLightbar::draw()
{
   const Bar& b = bars[size_t(sel)];
   tried = true;
   if(!picture_bar) return false;
   std::vector<unsigned short> all = cells(b.x - box, b.y, box);
   all.insert(all.end(), under.begin(), under.end());
   return drawn = picture_bar(b.x - box, b.y, all, box, b.color);
}

void
PbxLightbar::paint(bool on)
{
   const Bar& b = bars[size_t(sel)];
   const int cx = SCREEN.getX(), cy = SCREEN.getY();
   const byte ca = SCREEN.attrib();
   std::vector<unsigned short> row = under;
   if(b.y >= rows && b.x + b.w - 1 >= cols) row.pop_back();    /* a character in the last place of the screen scrolls it */
   const int before = !on && drawn ? box : 0;                  /* the picture was over the key too */
   if(before) { const std::vector<unsigned short> k = cells(b.x - before, b.y, before); row.insert(row.begin(), k.begin(), k.end()); }
   io << form("\x1b[%d;%dH", b.y, b.x - before);
   int last = -1;
   for(unsigned short cell : row)
   {
      const int a = on ? b.color : cell >> 8;
      const unsigned char c = (unsigned char)(cell & 0xFF);
      if(a != last) { io.fullcolor(byte(a)); last = a; }
      io << (c == 255 || (c < 32 && (!c || strchr("\a\b\t\n\f\r\x16\x19\x1a\x1b", c))) ? ' ' : char(c));
   }
   io << form("\x1b[%d;%dH", cy, cx);
   io.fullcolor(ca);
}

void
PbxLightbar::move(int k)
{
   const int n = int(bars.size());
   int to = sel;
   if(k == MK_UP)        to = (sel + n - 1) % n;
   else if(k == MK_DOWN) to = (sel + 1) % n;
   else if(k == MK_HOME) to = 0;
   else if(k == MK_END)  to = n - 1;
   else
   {
      /* the nearest column on that side, and there the closest row */
      const Bar& b = bars[size_t(sel)];
      const bool right = k == MK_RIGHT;
      auto gap = [&](const Bar& o) { return right ? o.x - (b.x + b.w) : b.x - (o.x + o.w); };
      const Bar *side = nullptr;
      for(const Bar& o : bars)
         if(gap(o) >= 0 && (!side || gap(o) < gap(*side))) side = &o;
      if(!side) return;
      int best = INT_MAX;
      for(int i = 0; i < n; i++)
      {
         const Bar& o = bars[size_t(i)];
         if(gap(o) < 0 || o.x >= side->x + side->w || o.x + o.w <= side->x) continue;
         int d = abs(o.y - b.y);
         if(d < best) { best = d; to = i; }
      }
   }
   if(to == sel) return;
   paint(false);
   sel = to;
   at = bars[size_t(sel)].key;
   cover();
   /* one step: the picture at once.  An arrow key held down: plain bars until it is let go (wait) */
   const bool single = g_arrows.empty() && ms_since(moved) > 150;
   moved = Clock::now();
   if(!single || !draw()) paint(true);
   io.flush();
}

int
PbxLightbar::wait(const char *hotkeys, long seconds)
{
   PbxFitPause fit;
   SCREEN.placeCursor();
   timer.check();
   timer.clearinactivity();
   io.flush();
   Clock::time_point start = Clock::now(), info = start, resized;
   bool size_differs = false;
   int c2 = cols, r2 = rows;                 /* the size seen last */
   for(;;)
   {
      int c = 0;
      if(comstack.pollnext()) c = (unsigned char)comstack.getnext();
      else if((c = (unsigned char)io.inputbuffer.getnext()) != 0) io.external = 0;
      else if(g_arrows.empty() || size_differs) c = io.readkey();

      const int tc = term_cols(), tr = pbx_term_rows();
      if(tc != c2 || tr != r2) { c2 = tc; r2 = tr; resized = Clock::now(); }
      size_differs = tc != cols || tr != rows;
      if(size_differs && ms_since(resized) > 300) return AGAIN;          /* when the caller is done dragging */

      if(c)
      {
         if(!hotkeys || strchr(hotkeys, toupper(c))) return c;
         start = Clock::now();
         continue;
      }
      if(!g_arrows.empty() && !size_differs)
      {
         int k = g_arrows.front();
         g_arrows.pop_front();
         if(sel >= 0) move(k);
         start = Clock::now();
         continue;
      }
      if(sel >= 0 && !tried && g_state == NONE && ms_since(moved) > 150) { draw(); io.flush(); }
      if(!pbx_matrix_on && pbx_mail_waiting()) return AGAIN;
      if(seconds > 0 && g_state == NONE && ms_since(start) >= seconds * 1000) return TIMER;
      if(ms_since(info) > 5000) { update_display(); info = Clock::now(); }
      timer.checkinactivity();
      pbx_idle();
   }
}
