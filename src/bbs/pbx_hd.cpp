/*
 * pbx_hd.cpp - PB-X: HD pictures over the menus (docs/HD-MENUS.md)
 *
 * A menu picture (menu function 40) NAME.ANS can have an HD one beside it,
 * NAME.PNG, 8 x 16 pixels for each character, and the same once more as JPEG XL,
 * NAME.JXL.  A caller whose terminal can draw gets it over the ANSI screen; for
 * everybody else, and when there is none, nothing is different.
 *
 * The ANSI screen is always sent first.  The HD picture then has holes where
 * there are words: the light bar's items, what the menu wrote after its picture
 * (item texts, the prompt), and [HD] Text1 = column,row,width,height ... in
 * NAME.INI.  So items, light bar and prompt are text as before, and an item can
 * be changed without a new picture.
 *
 *  SyncTERM with JPEG XL: NAME.JXL is stored in the terminal once (its cache, for
 *     later calls too), then only drawn.
 *  every other one with Sixel: NAME.PNG as a Sixel picture for its size of
 *     characters, each time.
 *
 * Copyright (C) 2027 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <sys/stat.h>
#include <tswin.hpp>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_anim.hpp"
#include "pbx_callerset.hpp"
#include "pbx_codes.hpp"
#include "pbx_fit.hpp"
#include "pbx_lang.hpp"
#include "pbx_lightbar.hpp"
#include "pbx_matrix.hpp"
#include "pbx_msgc.hpp"
#include "pbx_msgc_ini.hpp"
#include "pbx_platform.h"
#include "pbx_hd.hpp"
#include "pbx_sixel.hpp"

typedef std::string S;

/* ---------------------------------------------------------- the terminal */
static const char *const ST = "\x1b\\";
static struct
{
   bool asked = false, answers = false;
   bool sixel = false, jxl = false;
   bool layer = false;                       /* IcyTerm: pictures lie over the text, also over text that comes later */
   bool edge = false;                        /* PB-X's own page: a Sixel picture may go down to the last row, nothing moves up */
   int cellW = 8, cellH = 16, cols = 0, rows = 0;
   bool listed = false;
   std::set<S> has;                          /* our files in SyncTERM's cache */
} term;

static int term_cols() { int c = pbx_session_console ? pbx_session_console->termCols() : 80; return c < 20 ? 80 : c; }

static void
raw(const S& s)
{
   io.flush();
   if(pbx_session_console) { pbx_session_console->outRaw(s); pbx_session_console->flush(); }
}

/* sends a question and, after it, one that every terminal answers (where is the cursor), so nobody waits for an answer
   that doesn't come.  What the caller typed meanwhile is kept for the menu */
static S
ask(const S& q, bool& answered)
{
   struct Hold                                                        /* the answers start like arrow keys, and are none */
   {
      bool was = pbx_arrows_on;
      Hold() { pbx_arrows_on = false; pbx_anim_hold(true); }
      ~Hold() { pbx_arrows_on = was; pbx_anim_hold(false); }
   } hold;
   raw(q + "\x1b[6n");
   S all, typed;
   answered = false;
   enum { KEYS, ESC, CSI, TEXT, TEXT_ESC } at = KEYS;
   S seq;
   for(dword t = clockticks(); !answered && clockdiff(t) < 45 && io.baud; )                 /* 2.5 seconds without a part of an answer */
   {
      const char k = io.readkey();
      if(!k) { msleep(5); continue; }
      if(at != KEYS || k == 27) t = clockticks();
      switch(at)
      {
         case KEYS: if(k == 27) at = ESC; else typed += k; continue;
         case ESC:
            if(k == '[') { at = CSI; seq.clear(); }
            else if(k == '_' || k == 'P') { at = TEXT; all += '\n'; }
            else { typed += char(27); typed += k; at = KEYS; }
            continue;
         case CSI:
            seq += k;
            if(k >= '@' && k <= '~') { all += "\x1b[" + seq; at = KEYS; answered = k == 'R'; }
            continue;
         case TEXT: if(k == 27) at = TEXT_ESC; else if(all.size() < 200000) all += k; continue;
         case TEXT_ESC: at = k == '\\' ? KEYS : TEXT; continue;
      }
   }
   if(at == ESC) typed += char(27);
   if(!typed.empty() && typed.size() < 60) io.inputbuffer.parse(&typed[0]);
   return all;
}

/* ESC [ <start> a ; b ... <end> in what the terminal said: the numbers */
static bool
answer(const S& a, const char *start, char end, std::vector<int>& n)
{
   const S from = S("\x1b[") + start;
   for(size_t p = a.find(from); p != S::npos; p = a.find(from, p + 1))
   {
      size_t i = p + from.size(), e = a.find_first_not_of("0123456789;", i);
      if(e == S::npos || a[e] != end) continue;
      n.clear();
      while(i < e) { n.push_back(atoi(a.c_str() + i)); i = a.find(';', i); if(i >= e) break; i++; }
      return true;
   }
   return false;
}

void
pbx_hd_ask()
{
   const int c = term_cols(), r = pbx_term_rows();
   if(term.asked && (!term.answers || (term.cols == c && term.rows == r))) return;
   term.asked = true;
   term.cols = c; term.rows = r;
   term.sixel = term.jxl = false;
   if(!ansi_mode || pbx_petscii || rip_mode || !pbx_session_console || !io.baud) return;
   const S cterm = S("\x1b[=3n\x1b_SyncTERM:Q;JXL") + ST;
   S a = ask(S("\x1b[c\x1b[<c\x1b[14t\x1b[16t") + (pbx_term_cterm == 1 ? cterm : S()), term.answers);
   if(term.answers && pbx_term_cterm != 1 && a.find("\x1b[=67;84;101;114;109") != S::npos) a += ask(cterm, term.answers);
   if(!term.answers) { LOG(2, "HD menus: this terminal doesn't answer"); return; }

   std::vector<int> n;
   auto four = [&]() { return std::find(n.begin(), n.end(), 4) != n.end(); };
   term.cellW = 8; term.cellH = 16;
   const bool web = a.find("\x1b[=7;100;0;1c") != S::npos;             /* PB-X's own page (web/www/term): pictures as on 8 x 16, whatever its letters are */
   term.edge = web;
   term.layer = a.find("\x1b[=73;99;121;84;101;114;109") != S::npos;
   term.sixel = web || term.layer || (answer(a, "?", 'c', n) && four()) || (answer(a, "<", 'c', n) && four());
   if(answer(a, "=3;", 'n', n) && n.size() == 2) { term.cellH = n[0]; term.cellW = n[1]; }
   else if(!web && answer(a, "6;", 't', n) && n.size() == 2) { term.cellH = n[0]; term.cellW = n[1]; }
   else if(!web && answer(a, "4;", 't', n) && n.size() == 2) { term.cellH = n[0] / r; term.cellW = n[1] / c; }
   if(term.cellH < 6 || term.cellH > 64 || term.cellW < 4 || term.cellW > 40) { term.cellH = 16; term.cellW = 8; }
   term.jxl = term.sixel && !web && !term.layer && a.find("\x1b[=1;1-n") != S::npos;
   LOG(2, "HD menus: this terminal %s (%d x %d characters, %d x %d pixels each)%s", term.sixel ? "can show them" : "can't show them",
       c, r, term.cellW, term.cellH, term.jxl ? ", and keeps them" : "");
}

bool pbx_hd_can() { return term.sixel; }

/* ------------------------------------------------------------- the files */
static S
host(const S& dos)
{
   char b[1024];
   pbx_host_path(dos.c_str(), b, sizeof b);
   return b;
}
static S
stamp(const S& file)                                                  /* changes with the file, "" = there is none */
{
   struct stat st;
   if(stat(file.c_str(), &st) || st.st_size < 24 || st.st_size > 16 << 20) return "";
   return std::to_string((long long)st.st_size) + "." + std::to_string((long long)st.st_mtime);
}
static S
contents(const S& file, size_t most = S::npos)
{
   S s;
   if(FILE *f = fopen(file.c_str(), "rb"))
   {
      char b[16384];
      size_t n;
      while(s.size() < most && (n = fread(b, 1, std::min(sizeof b, most - s.size()), f)) > 0) s.append(b, n);
      fclose(f);
   }
   return s;
}

bool
pbx_hd_beside(const char *name)
{
   S n = name ? name : "";
   size_t s = n.find_last_of("\\/"), d = n.rfind('.');
   if(d != S::npos && (s == S::npos || d > s)) n.resize(d);
   if(n.empty()) return false;
   std::vector<S> dirs = pbx_text_dirs;
   if(dirs.empty()) dirs.push_back((char *)cfg.txtpath);
   if(s != S::npos) dirs.assign(1, "");
   for(S dir : dirs)
   {
      if(!dir.empty() && dir.back() != '\\' && dir.back() != '/') dir += '\\';
      for(const char *size : { "", ".C132", ".C40", ".C40S" }) if(!stamp(host(dir + n + size + ".PNG")).empty()) return true;
   }
   return false;
}

/* ------------------------------------------------------------ the picture */
/* the screen PB-X keeps in memory */
static std::vector<unsigned short>
screen(int cols, int rows)
{
   std::vector<unsigned short> v(size_t(cols) * size_t(rows), 0x0720);
   for(int y = 1; y <= rows; y++)
   {
      const word *c = y < tsw_vsize && y + SCREEN.minY - 1 <= tsw_vsize ? tsw_cells(y + SCREEN.minY - 1) : NULL;
      for(int x = 1; c && x <= cols && x + SCREEN.minX - 1 <= tsw_hsize; x++) v[size_t(y - 1) * size_t(cols) + size_t(x - 1)] = c[x + SCREEN.minX - 2];
   }
   return v;
}

static bool g_watch = false;
static std::vector<PbxHdMenu::Place> g_values;                       /* written by display codes since begin() */

PbxHdValue::PbxHdValue() : x(0), y(0) { if(g_watch) { x = SCREEN.getX(); y = SCREEN.getY(); } }
PbxHdValue::~PbxHdValue() { if(x && g_watch && SCREEN.getY() == y && SCREEN.getX() > x && g_values.size() < 500) g_values.push_back({ x, y, SCREEN.getX() - x, 1 }); }
PbxHdMenu::~PbxHdMenu() { g_watch = false; }

/* nothing to see in either, on the same background */
static bool
alike(unsigned short a, unsigned short b)
{
   auto blank = [](unsigned short c) { c &= 0xff; return !c || c == ' ' || c == 0xff; };
   return a == b || (blank(a) && blank(b) && (a >> 12) == (b >> 12));
}

/* the size of a picture in characters; false: there is none, or it is no good */
static bool
size_of(const S& base, int& cols, int& rows)
{
   const S png = contents(host(base + ".PNG"), 24);
   if(png.empty()) return false;
   auto num = [&](size_t i) { long v = 0; for(size_t k = i; k < i + 4; k++) v = v << 8 | (unsigned char)png[k]; return v; };
   const long w = png.size() == 24 && !png.compare(0, 8, "\x89PNG\r\n\x1a\n") ? num(16) : 0, h = w ? num(20) : 0;
   if(w < 8 || h < 16 || w % 8 || h % 16 || w > 8 * 255 || h > 16 * 255)
   {
      LOG(1, "%s.PNG: not a PNG with 8 x 16 pixels for each character", base.c_str());
      return false;
   }
   cols = int(w / 8); rows = int(h / 16);
   return true;
}

void
PbxHdMenu::begin()
{
   base.clear();
   before.clear();
   g_values.clear();
   g_watch = true;
   if(term.asked) pbx_hd_ask();                                       /* another window size: other letters, maybe */
}

void
PbxHdMenu::shown()
{
   if(!base.empty() || !pbx_hd_can() || pbx_matrix_on || pbx_file_shown.size() < 5 || !pbx_caller_set(PBX_SET_HD)) return;      /* one for a menu */
   if(stricmp(pbx_file_shown.c_str() + pbx_file_shown.size() - 4, ".ANS")) return;
   const S b = pbx_file_shown.substr(0, pbx_file_shown.size() - 4);
   if(!size_of(b, cols, rows) || cols > term_cols() || rows > pbx_term_rows()) return;
   base = b;
   PbxFitPause fit;
   io.flush();
   before = screen(cols, rows);
}

/* the parts without holes, as rectangles of characters */
static std::vector<PbxHdMenu::Place>
pieces(const std::vector<bool>& hole, int cols, int rows)
{
   std::vector<PbxHdMenu::Place> done, open;
   for(int y = 0; y <= rows; y++)
   {
      std::vector<PbxHdMenu::Place> now;
      for(int x = 0; y < rows && x < cols; x++)
      {
         if(hole[size_t(y) * size_t(cols) + size_t(x)]) continue;
         int e = x;
         while(e < cols && !hole[size_t(y) * size_t(cols) + size_t(e)]) e++;
         PbxHdMenu::Place p { x, y, e - x, 1 };
         for(auto i = open.begin(); i != open.end(); ++i)
            if(i->x == p.x && i->w == p.w) { p.y = i->y; p.h = i->h + 1; open.erase(i); break; }
         now.push_back(p);
         x = e;
      }
      done.insert(done.end(), open.begin(), open.end());
      open = now;
   }
   return done;
}

/* SyncTERM: into its cache when it isn't there yet.  The name has a number made from the contents: a new picture is a new file */
static bool
stored(const S& jxl, S& name)
{
   static std::map<S, S> names;                                       /* file and stamp -> name */
   const S st = stamp(jxl), key = jxl + "|" + st;
   if(st.empty()) return false;
   S data;
   if(!names.count(key))
   {
      data = contents(jxl);
      unsigned long long h = 14695981039346656037ull;
      for(char c : data) { h ^= (unsigned char)c; h *= 1099511628211ull; }
      char b[40];
      snprintf(b, sizeof b, "pbxhd_%08lx%08lx.jxl", (unsigned long)(h >> 32 & 0xffffffffu), (unsigned long)(h & 0xffffffffu));
      names[key] = b;
   }
   name = names[key];
   auto list = [&](const S& which)
   {
      bool ok;
      const S a = ask("\x1b_SyncTERM:C;L;" + which + ST, ok);
      for(size_t p = a.find("pbxhd_"); p != S::npos; p = a.find("pbxhd_", p + 1)) { const S f = a.substr(p, a.find_first_of("\t\n", p) - p); term.has.insert(f); }
   };
   if(!term.listed) { term.listed = true; list("pbxhd_*"); }
   if(term.has.count(name)) return true;
   if(data.empty()) data = contents(jxl);
   raw("\x1b_SyncTERM:C;S;" + name + ";" + pbx_base64(data) + ST);
   list(name);
   if(term.has.count(name)) return true;
   LOG(1, "HD menus: the terminal didn't keep %s, Sixel from now on", name.c_str());
   term.jxl = false;
   return false;
}

static S
sixel(const S& png, int cols, int rows, const std::vector<bool>& hole)
{
   static std::map<S, S> made;                                        /* shown before in this call: not made again */
   static size_t bytes = 0;
   S key = png + "|" + stamp(png) + "|" + std::to_string(term.cellW) + "x" + std::to_string(term.cellH) + "|";
   for(bool b : hole) key += b ? '1' : '0';
   auto i = made.find(key);
   if(i != made.end()) return i->second;
   const S s = sixel_over(contents(png), cols, rows, term.cellW, term.cellH, hole, 256);
   if(s.empty()) LOG(1, "%s can't be read", png.c_str());
   if(bytes + s.size() > 8u << 20) { made.clear(); bytes = 0; }
   made[key] = s;
   bytes += s.size();
   return s;
}

/* SyncTERM draws it from its cache: false = not this terminal, or no such file */
static bool
from_cache(const S& base, const std::vector<PbxHdMenu::Place>& parts, int x0, int y0)
{
   S name;
   if(!term.jxl || term.cellW != 8 || term.cellH != 16 || !stored(host(base + ".JXL"), name)) return false;
   S out = "\x1b_SyncTERM:C;LoadJXL;B=1;" + name + ST;
   for(const PbxHdMenu::Place& p : parts)
   {
      char b[200];
      snprintf(b, sizeof b, "\x1b_SyncTERM:P;Paste;SX=%d;SY=%d;SW=%d;SH=%d;DX=%d;DY=%d;B=1\x1b\\", p.x * 8, p.y * 16, p.w * 8, p.h * 16, (x0 + p.x) * 8, (y0 + p.y) * 16);
      out += b;
   }
   raw(out);
   return true;
}

int
pbx_hd_prompt(const S& base, int& x, int& cols)
{
   int rows;
   if(user_recnr < 0 || pbx_matrix_on || stamp(host(base + ".PNG")).empty() || !pbx_caller_set(PBX_SET_HD)) return 0;
   pbx_hd_ask();
   if(!pbx_hd_can() || term.layer || !size_of(base, cols, rows)) return 0;      /* IcyTerm: no text takes it away again */
   const int cx = SCREEN.getX(), cy = SCREEN.getY(), left = (std::min(80, term_cols()) - cols) / 2, last = pbx_term_rows();
   x = left + 1;
   if(left < 0 || cy + rows - 1 > last) return 0;
   const std::vector<unsigned short> s = screen(term_cols(), cy + rows - 1);
   for(size_t i = size_t(cy) * size_t(term_cols()); i < s.size(); i++) if(!alike(s[i], 0x0720)) return 0;      /* something is under it */
   if(from_cache(base, { { 0, 0, cols, rows } }, left, cy - 1)) return rows;
   if(cy + rows - 1 >= last && !term.edge) return 0;                               /* a Sixel picture on the last row would move the screen up */
   const S out = sixel(host(base + ".PNG"), cols, rows, std::vector<bool>(size_t(cols) * size_t(rows), false));
   if(out.empty()) return 0;
   raw("\x1b[" + std::to_string(cy) + ";" + std::to_string(left + 1) + "H" + out + "\x1b[" + std::to_string(cy) + ";" + std::to_string(cx) + "H");
   return rows;
}

/* a prompt's picture with a place of its own */
static bool
prompt_place(const S& base, int& x, int& y)
{
   PbxIni ini;
   const size_t at = base.find_last_of("\\/");
   const S n = base.substr(at == S::npos ? 0 : at + 1);
   if(!ini.load((n.substr(0, n.find('.')) + ".INI").c_str()) || stricmp(ini.file.c_str(), (base + ".INI").c_str())) return false;
   const S v = ini.get("HD", "Prompt");
   if(v.empty()) return false;
   if(sscanf(v.c_str(), "%d,%d", &x, &y) == 2 && x > 0 && y > 0) return true;
   LOG(1, "%s: [HD] Prompt = %.40s is not column,row", ini.file.c_str(), v.c_str());
   return false;
}

bool
pbx_hd_prompt_has(const S& base)
{
   int x, y;
   if(user_recnr < 0 || pbx_matrix_on || stamp(host(base + ".ANM.PNG")).empty() || !pbx_caller_set(PBX_SET_HD) || !prompt_place(base, x, y)) return false;
   pbx_hd_ask();
   return pbx_hd_can() && !term.layer;
}

bool
pbx_hd_prompt_over(const S& base)
{
   int x, y, w, h;
   if(!pbx_hd_prompt_has(base) || !prompt_place(base, x, y) || !size_of(base + ".ANM", w, h)) return false;
   const int rows = pbx_term_rows();
   if(y + h - 1 <= rows && x + w - 1 <= term_cols() && from_cache(base + ".ANM", { { 0, 0, w, h } }, x - 1, y - 1)) return true;
   const int last = rows - !term.edge;                                /* a Sixel picture on the last row would move the screen up */
   if(x + w - 1 > term_cols() || y > last) return false;
   std::vector<bool> hole(size_t(w) * size_t(h), false);
   for(int r = std::max(0, last - y + 1); r < h; r++) for(int c = 0; c < w; c++) hole[size_t(r) * size_t(w) + size_t(c)] = true;
   if(y + h - 1 > last && last < rows && x + w - 1 < term_cols())    /* what the text prompt has there doesn't fit the picture */
   {
      const int cx = SCREEN.getX(), cy = SCREEN.getY();
      const byte a = SCREEN.attrib();
      io << form("\x1b[%d;%dH\x1b[0m", rows, x) << std::string(size_t(w), ' ').c_str() << form("\x1b[%d;%dH", cy, cx);
      io.fullcolor(a);
      io.flush();
   }
   const S out = sixel(host(base + ".ANM.PNG"), w, h, hole);
   if(out.empty()) return false;
   raw("\x1b[" + std::to_string(y) + ";" + std::to_string(x) + "H" + out + "\x1b[" + std::to_string(SCREEN.getY()) + ";" + std::to_string(SCREEN.getX()) + "H");
   return true;
}

/* the picture drawn last: where, and the screen under it then */
static struct { int cols = 0, rows = 0; std::vector<bool> hole; std::vector<unsigned short> text; } drawn;

std::function<bool(int, int)>
pbx_hd_covers(bool art)
{
   if(!drawn.cols || drawn.cols > term_cols() || drawn.rows > pbx_term_rows()) return {};
   const std::vector<unsigned short> now = screen(drawn.cols, drawn.rows);
   size_t was = 0, is = 0;
   for(size_t i = 0; i < now.size(); i++) if(!alike(drawn.text[i], 0x0720)) { was++; if(alike(now[i], drawn.text[i])) is++; }
   if(!was || is * 2 < was) { drawn.cols = 0; return {}; }           /* another screen now */
   return [now, art](int x, int y)
   {
      if(x < 1 || y < 1 || x > drawn.cols || y > drawn.rows) return false;
      const size_t i = size_t(y - 1) * size_t(drawn.cols) + size_t(x - 1);
      return !drawn.hole[i] && alike(now[i], drawn.text[i]) && !(art && alike(now[i], 0x0720));         /* text written there since then has taken it away */
   };
}

void
PbxHdMenu::draw(const std::vector<Place>& text, const char *hotkeys)
{
   g_watch = false;
   if(base.empty()) return;
   PbxFitPause fit;
   io.flush();
   if(!hotkeys && (io.inputbuffer.pollnext() || pbx_session_console->keyReady())) return;
   /* a key that works is there already: no picture that nobody sees */
   while(char k = !hotkeys ? 0 : io.inputbuffer.pollnext() ? io.inputbuffer.pollnext() : io.readkey())
   {
      if(!strchr(hotkeys, toupper((unsigned char)k))) { if(io.inputbuffer.pollnext()) io.inputbuffer.getnext(); continue; }
      if(!io.inputbuffer.pollnext()) { char one[2] = { k, 0 }; io.inputbuffer.parse(one); }
      return;
   }
   if(comstack.pollnext()) return;
   pbx_anim_finish();
   io.flush();

   std::vector<bool> hole(size_t(cols) * size_t(rows), false);
   auto cut = [&](int x, int y, int w, int h)
   {
      for(int r = std::max(1, y); r < y + h && r <= rows; r++)
         for(int c = std::max(1, x); c < x + w && c <= cols; c++) hole[size_t(r - 1) * size_t(cols) + size_t(c - 1)] = true;
   };
   /* what the menu wrote itself.  A lot of it: the screen moved up, and the picture is no longer where it was */
   const std::vector<unsigned short> now = screen(cols, rows);
   size_t changed = 0;
   for(size_t i = 0; i < now.size() && i < before.size(); i++) if(!alike(now[i], before[i])) { hole[i] = true; changed++; }
   if(changed > now.size() / 2) return;
   for(const Place& p : text) cut(p.x, p.y, p.w, p.h);
   for(const Place& p : g_values) cut(p.x, p.y, p.w, p.h);
   const int cx = SCREEN.getX(), cy = SCREEN.getY();
   if(term.layer) cut(cx, cy, 10, 1);                                /* what is typed at the prompt: elsewhere it replaces the picture */
   {
      size_t at = base.find_last_of("\\/");
      S n = base.substr(at == S::npos ? 0 : at + 1);
      PbxIni ini;
      if(ini.load((n.substr(0, n.find('.')) + ".INI").c_str()) && !stricmp(ini.file.c_str(), (base + ".INI").c_str()))      /* only the one beside this very picture */
         for(int i = 1; i <= 60; i++)
         {
            int x, y, w, h = 1;
            const S v = ini.get("HD", ("Text" + std::to_string(i)).c_str());
            if(v.empty()) continue;
            if(sscanf(v.c_str(), "%d,%d,%d,%d", &x, &y, &w, &h) < 3 || x < 1 || y < 1 || w < 1 || h < 1)
               LOG(1, "%s: [HD] Text%d = %.40s is not column,row,width,height", ini.file.c_str(), i, v.c_str());
            else cut(x, y, w, h);
         }
   }

   if(!from_cache(base, pieces(hole, cols, rows), 0, 0))
   {
      if(rows >= pbx_term_rows() && !term.edge)                                    /* a Sixel picture down to the last row would move the screen up: */
      {
         bool words = false;                                         /* that row is black, unless there are words */
         for(size_t i = size_t(rows - 1) * size_t(cols); i < hole.size(); i++) words = words || hole[i];
         if(!words)
         {
            const byte a = SCREEN.attrib();
            io << form("\x1b[%d;1H\x1b[0m\x1b[K\x1b[%d;%dH", rows, cy, cx);
            io.fullcolor(a);
            io.flush();
         }
         cut(1, rows, cols, 1);
      }
      const S out = sixel(host(base + ".PNG"), cols, rows, hole);
      if(out.empty()) return;
      raw("\x1b[1;1H" + out + "\x1b[" + std::to_string(cy) + ";" + std::to_string(cx) + "H");
   }
   drawn.cols = cols; drawn.rows = rows;
   drawn.hole = hole;
   drawn.text = screen(cols, rows);
   pbx_anim_under(pbx_hd_covers());
   over = true;
}

bool
PbxHdMenu::bar(int x, int y, const std::vector<unsigned short>& cells, int box, unsigned char color)
{
   if(!over || term.layer || !term.sixel || (y >= pbx_term_rows() && !term.edge)) return false;
   const size_t at = base.find_last_of("\\/");
   const S png = host(base.substr(0, at == S::npos ? 0 : at + 1) + "LIGHTBAR.PNG"), st = stamp(png);
   if(st.empty()) return false;
   static std::map<S, S> made;
   S key = png + "|" + st + "|" + std::to_string(term.cellW) + "x" + std::to_string(term.cellH) + "|" + std::to_string(box) + "," + std::to_string(color);
   for(unsigned short c : cells) key += "," + std::to_string(c);
   auto i = made.find(key);
   if(i == made.end())
   {
      const S s = sixel_bar(contents(png), cells, box, color, term.cellW, term.cellH);
      if(s.empty()) LOG(1, "%s: not a light bar (a PNG, 48 pixels wide or more)", png.c_str());
      if(made.size() > 300) made.clear();
      i = made.emplace(key, s).first;
   }
   if(i->second.empty()) return false;
   raw("\x1b[" + std::to_string(y) + ";" + std::to_string(x) + "H" + i->second + "\x1b[" + std::to_string(SCREEN.getY()) + ";" + std::to_string(SCREEN.getX()) + "H");
   return true;
}

void
PbxHdMenu::leave()
{
   if(over && term.layer) { io << "\x1b[2J"; io.flush(); }           /* what comes now would be under the picture */
   over = false;
}

/* ------------------------------------------- other screens: last callers, goodbye, the background of an add-on ... */
bool PbxHdFile::off = false;
PbxHdFile::PbxHdFile(bool outermost) : free_(outermost && !off) {}
PbxHdFile::~PbxHdFile()
{
   if(!hd) return;
   delete hd;
   g_watch = menu;                                                    /* an item that a menu runs while it is being shown */
   g_values.swap(values);
}

void
PbxHdFile::opened(const S& file)
{
   if(!free_ || user_recnr < 0 || pbx_matrix_on || !ansi_mode || file.size() < 5 || stricmp(file.c_str() + file.size() - 4, ".ANS")) return;
   if(stamp(host(file.substr(0, file.size() - 4) + ".PNG")).empty() || !pbx_caller_set(PBX_SET_HD)) return;
   /* it has to stand in the upper left corner */
   const S start = contents(host(file), 200);
   if((SCREEN.getX() != 1 || SCREEN.getY() != 1) && start.find("\x1b[2J") == S::npos && start.find('\f') == S::npos && start.find("|CL") == S::npos) return;
   pbx_hd_ask();
   if(!pbx_hd_can() || term.layer) return;                            /* IcyTerm: the lists that are written on it would be under it */
   menu = g_watch;
   values.swap(g_values);
   hd = new PbxHdMenu;
   hd->begin();
}

void
PbxHdFile::shown()
{
   if(!hd) return;
   hd->shown();
   hd->draw({}, NULL);
}
