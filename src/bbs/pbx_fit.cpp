/*
 * pbx_fit.cpp - PB-X: language prompts on a screen narrower than 80 columns
 *
 * A theme has one text for each prompt, made for 80 columns.  On a phone (40
 * columns) the terminal broke those lines anywhere.  Here a prompt's output is
 * kept until the prompt is complete, with every code in it filled in, and each
 * line that is too long is made to fit:
 *   - lines (ÄÄÄÄ ====) get shorter, then dot leaders and wide gaps
 *   - what is still too long goes on in the next line, between words
 *   - the lists' headings and rows (PbxFitTable) lose columns instead
 * A line that fits is sent as it is.  A prompt that moves the cursor is too:
 * it is a drawing.
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <string.h>
#include <algorithm>
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_msgc.hpp"
#include "pbx_fit.hpp"

int pbx_fit_lines = 0;

namespace {
bool g_on = false;                       /* output is being kept */
int  g_fields = 0;                       /* inside pbx_show_fields() */
std::string g_kept;
ATTR g_attr = 7;                         /* the colour when it started */
const PbxFitTable *g_table = nullptr;
int  g_col = 0;                          /* a table: the column of the 80 wide line, from 0 */

struct Cell { std::string pre; char c = 0; int col = 0; };       /* a character, the codes before it, its column when 80 wide */
typedef std::vector<Cell> Cells;

bool rule(char c)  { return c && strchr("\xC4\xCD\xDB\xDC\xDF\xB0\xB1\xB2\xF0-=_*~", c) != nullptr; }
bool frame(char c) { unsigned char u = (unsigned char)c; return u >= 0xB3 && u <= 0xDA; }                 /* the lines of a box */
bool side(char c)  { return c && strchr("\xB3\xB4\xB5\xB6\xB9\xBA\xC3\xC6\xC7\xCC", c) != nullptr; }
int  width(const Cells& l) { int n = 0; for(const Cell& c : l) if(c.c) n++; return n; }

/* a character out of the line; its codes stay */
void take_out(Cells& l, size_t i)
{
   std::string pre = l[i].pre;
   l.erase(l.begin() + long(i));
   if(i < l.size()) l[i].pre = pre + l[i].pre;
   else { Cell c; c.pre = pre; l.push_back(c); }
}

/* runs of at least "least" of the same character (what) lose what is too much, the longest first */
void shrink(Cells& l, int& over, int least, int left, bool (*what)(char))
{
   while(over > 0)
   {
      size_t at = 0, len = 0;
      for(size_t i = 0; i < l.size();)
      {
         size_t e = i + 1;
         while(e < l.size() && l[e].c == l[i].c) e++;
         bool lead = l[i].c == ' ' && i == 0;                    /* the indent stays */
         if(l[i].c && !lead && what(l[i].c) && int(e - i) > left && int(e - i) >= least && e - i > len) { at = i; len = e - i; }
         i = e;
      }
      if(!len) return;
      least = std::min(least, left + 1);                         /* one that was long enough may go down to "left" */
      take_out(l, at + len - 1);
      over--;
   }
}

bool g_dry = false;                      /* pbx_fit_rows(): only counted */
int  g_dry_col = 0, g_dry_rows = 0;

void send(const std::string& s) { if(!g_dry) for(char c : s) io << c; }
void put(char c) { if(g_dry) g_dry_col++; else io << c; }

void new_line()
{
   if(g_dry) { g_dry_col = 0; g_dry_rows++; return; }
   io << '\n';
   pbx_fit_lines++;
   linecounter(-2);
}

/* a box too wide for the screen goes on without its frame; false: nothing else was in this line */
bool unbox(Cells& l)
{
   size_t i = 0;
   while(i < l.size() && l[i].c == ' ') i++;
   if(i == l.size() || !frame(l[i].c) || rule(l[i].c)) return true;
   bool text = false;
   for(i = 0; i < l.size();)
   {
      if(side(l[i].c)) l[i].c = ' ';
      if(l[i].c && frame(l[i].c)) { take_out(l, i); if(i + 1 == l.size() && !l[i].c) break; continue; }
      if(l[i].c && l[i].c != ' ') text = true;
      i++;
   }
   return text;
}

/* one line, start = the column it starts in (from 0), last = the prompt ends here: the cursor stays on it */
void put_line(Cells l, int start, bool last)
{
   const int cols = pbx_mc_cols();
   if(g_table)
   {
      if(g_table->squeeze)
      {
         int over = start + width(l) - cols, at = 0;
         if(over > 0) shrink(l, over, 5, 1, rule);
         if(over > 0) shrink(l, over, 2, 1, [](char c) { return c == ' '; });
         for(Cell& c : l) if(c.c) c.col = at++;
      }
      for(const Cell& c : l)
      {
         bool in = false;
         for(auto& k : g_table->keep) if(c.col >= k.first && c.col < k.second) in = true;
         send(c.pre);
         if(c.c && in && SCREEN.getX() < cols) io << c.c;
      }
      return;
   }
   const Cells whole = l;
   int w = width(l), text = w;
   for(size_t i = l.size(); i-- > 0 && (!l[i].c || l[i].c == ' '); ) if(l[i].c) text--;
   if(start + w <= cols)
   {
      for(const Cell& c : l) { send(c.pre); if(c.c) put(c.c); }
      return;
   }
   const int room = cols - 1;
   int over = start + (last ? w : text) - room;
   size_t indent = 0;
   while(indent < l.size() && l[indent].c == ' ') indent++;
   if(indent > 4)                                                /* in the middle of 80 columns */
      for(; over > 0 && indent > 0; over--, indent--) take_out(l, 0);
   if(over > 0) shrink(l, over, 5, 1, rule);
   if(over > 0) shrink(l, over, 4, 2, [](char c) { return c == '.'; });
   if(over > 0) shrink(l, over, 3, 1, [](char c) { return c == ' '; });

   if(over > 0)                                                  /* two things far apart: the second one goes below */
   {
      size_t from = 0, n = 0;
      bool any = false;
      for(size_t i = 0; i < whole.size(); i++)
      {
         if(whole[i].c == ' ') { if(any) { if(!n) from = i; n++; } continue; }
         if(!whole[i].c) continue;
         if(n >= 8)
         {
            put_line(Cells(whole.begin(), whole.begin() + long(from)), start, false);
            Cells rest(whole.begin() + long(from), whole.end());
            for(; n > 0; n--) take_out(rest, 0);
            new_line();
            put_line(rest, 0, last);
            return;
         }
         any = true;
         n = 0;
      }
   }
   if(start || indent > 4 || indent == l.size()) indent = 0;

   int x = start;
   for(size_t i = 0; i < l.size();)
   {
      if(!l[i].c || l[i].c == ' ')
      {
         send(l[i].pre);
         if(l[i].c)
         {
            bool more = false;
            for(size_t k = i; k < l.size(); k++) if(l[k].c && l[k].c != ' ') more = true;
            if(x < room && (more || last)) { put(' '); x++; }
         }
         i++;
         continue;
      }
      size_t e = i;
      int n = 0;
      while(e < l.size() && l[e].c != ' ') { if(l[e].c) n++; e++; }
      if(x + n > room && x > int(indent))
      {
         new_line();
         for(x = 0; x < int(indent); x++) put(' ');
      }
      for(; i < e; i++)
      {
         if(l[i].c && x >= room) { new_line(); x = 0; }          /* one word longer than the line */
         send(l[i].pre);
         if(l[i].c) { put(l[i].c); x++; }
      }
   }
}

/* the kept text into lines; false: it moves the cursor */
bool lines(const std::string& s, std::vector<Cells>& out)
{
   out.assign(1, Cells());
   Cell cur;
   int col = g_table ? g_col : 0;
   auto newline = [&] { if(!cur.pre.empty()) { out.back().push_back(cur); cur = Cell(); } out.push_back(Cells()); col = 0; };
   for(size_t i = 0; i < s.size(); i++)
   {
      unsigned char c = (unsigned char)s[i];
      if(c == 27)
      {
         size_t e = i + 1;
         if(e < s.size() && strchr("]_P^X", s[e]))               /* a sound, a font: to its end */
         {
            while(e < s.size() && s[e] != 7 && !(s[e] == '\\' && s[e - 1] == 27)) e++;
         }
         else
         {
            if(e >= s.size() || s[e] != '[') return false;
            for(e++; e < s.size() && !(s[e] >= '@' && s[e] <= '~'); e++) {}
            if(e >= s.size() || (!strchr("mhl", s[e]) && s[e - 1] != ' ')) return false;      /* "ESC[0;40 D" picks a font */
         }
         cur.pre += s.substr(i, e - i + 1);
         i = e;
      }
      else if(c == '\n') newline();
      else if(c == '\r')
      {
         if(i + 1 < s.size() && s[i + 1] == '\n') continue;      /* '\n' sends its own */
         if(!out.back().empty()) return false;
         cur.pre += char(c); col = 0;
      }
      else if(c == '\f')
      {
         newline();
         out.back().push_back(Cell());
         out.back().back().pre = "\f";
      }
      else if(c == '\b' || c == '\t') return false;
      else if(c == 7 || c == 255 || c == 0) cur.pre += char(c);
      else { cur.c = char(c); cur.col = col++; out.back().push_back(cur); cur = Cell(); }
   }
   if(!cur.pre.empty()) out.back().push_back(cur);
   if(g_table) g_col = col;
   return true;
}

/* a prompt without its codes and fields */
std::string visible(const char *s)
{
   std::string out;
   for(; *s; s++)
   {
      if(*s == 26) { if(s[1]) s++; continue; }
      if(*s == '|' && s[1] && s[2])
      {
         if(s[1] == 'C' && s[2] == 'R') out += '\n';
         const bool width = s[1] == '$' && s[2] != 'D' && isdigit((unsigned char)s[3]) && s[4];
         s += width ? 4 : 2;
         continue;
      }
      if((unsigned char)*s >= ' ' || *s == '\n') out += *s;
   }
   return out;
}

bool is_prompt(const char *text)
{
   if(g_fields || g_table) return true;
   for(int i = 0; i < pb_num_lang; i++) if(pb_lang[i].s == text) return true;
   if(text == (char *)S_PRESS_ENTER_TO_CONTINUE) return true;
   return pbx_lang_filled(text);                     /* parse_lang() made it */
}
}

bool pbx_narrow() { return !avatar && pbx_mc_cols() < 80; }
int  pbx_fit_width(int wide) { return pbx_narrow() ? std::min(wide, pbx_mc_cols() - 1) : wide; }
int  pbx_fit_col()
{
   if(!g_on) return SCREEN.getX();
   std::vector<Cells> l;
   int was = g_col;
   bool ok = lines(g_kept, l);
   g_col = was;
   return !ok ? SCREEN.getX() : width(l.back()) + (l.size() == 1 ? SCREEN.getX() : 1);
}

bool
pbx_fit_take(char c)
{
   if(!g_on) return false;
   g_kept += c;
   if(c == 27 || SCREEN.inEscape()) SCREEN << c;                 /* the colour is asked for while the prompt is read */
   return true;
}

void
pbx_fit_emit()
{
   if(!g_on || g_kept.empty()) return;
   g_on = false;
   std::string s;
   s.swap(g_kept);
   SCREEN.attrib(g_attr);
   std::vector<Cells> l;
   if(!lines(s, l)) send(s);
   else
   {
      bool wide = false;
      if(!g_table)
         for(Cells& c : l) if(width(c) > pbx_mc_cols()) { size_t i = 0; while(c[i].c == ' ') i++; if(side(c[i].c) || (frame(c[i].c) && !rule(c[i].c))) wide = true; }
      if(wide)
         for(size_t i = l.size(); i-- > 0; ) if(!unbox(l[i]))
         {
            std::string pre;
            for(const Cell& c : l[i]) pre += c.pre;
            if(l.size() == 1) continue;
            l.erase(l.begin() + long(i));
            Cell c; c.pre = pre;
            if(i < l.size()) l[i].insert(l[i].begin(), c); else l.back().push_back(c);
         }
      for(size_t i = 0; i < l.size(); i++)
      {
         bool page = !l[i].empty() && l[i][0].pre[0] == '\f' && !l[i][0].c;      /* a new page, not a new line */
         if(i && !page) io << '\n';
         if(page) { io << '\f'; l[i].erase(l[i].begin()); }
         put_line(l[i], SCREEN.getX() - 1, i + 1 == l.size());
      }
   }
   g_attr = SCREEN.attrib();
   g_on = true;
}

PbxFitScope::PbxFitScope(const char *text) : mine(false)
{
   if(g_on || !text || !*text || !pbx_narrow() || SCREEN.inEscape() || !is_prompt(text)) return;
   mine = g_on = true;
   g_kept.clear();
   g_attr = SCREEN.attrib();
}
PbxFitScope::PbxFitScope() : mine(false)
{
   if(g_on || !pbx_narrow() || SCREEN.inEscape()) return;
   mine = g_on = true;
   g_kept.clear();
   g_attr = SCREEN.attrib();
}
PbxFitScope::~PbxFitScope() { if(mine) { pbx_fit_emit(); g_on = false; } }

PbxFitPause::PbxFitPause() : was(g_on) { pbx_fit_emit(); g_on = false; }
PbxFitPause::~PbxFitPause() { if(was) { g_on = true; g_kept.clear(); g_attr = SCREEN.attrib(); } }

PbxFitFields::PbxFitFields()  { g_fields++; }
PbxFitFields::~PbxFitFields() { g_fields--; }

int
pbx_fit_visible(const char *prompt) { return int(visible(prompt).size()); }

int
pbx_fit_rows(std::initializer_list<const char *> prompts)
{
   const PbxFitTable *table = g_table;
   g_table = nullptr;
   g_dry = true;
   g_dry_col = g_dry_rows = 0;
   for(const char *p : prompts)
   {
      std::vector<Cells> l;
      lines(visible(p), l);
      for(size_t i = 0; i < l.size(); i++)
      {
         if(i) new_line();
         put_line(l[i], g_dry_col, i + 1 == l.size());
      }
   }
   g_dry = false;
   g_table = table;
   return g_dry_rows + 1;
}

void
pbx_fit_wipe(int before)
{
   io.fullcolor(7);
   if(ansi_mode)
      for(int n = pbx_fit_lines - before; n > 0; n--) io << "\r\x1b[K\x1b[A";
   io << '\r' << String(' ', pbx_mc_cols() - 1) << '\r';
}

/* ------------------------------------------------------------ tables */
PbxFitTable::PbxFitTable()
{
   keep.push_back({ 0, 1000 });                     /* the edge of the screen cuts it */
}

PbxFitTable::PbxFitTable(const char *row, std::initializer_list<int> fields, int tail, std::initializer_list<std::pair<int, int>> widths)
{
   keep.push_back({ 0, 1000 });
   if(!pbx_narrow() || !row) return;
   struct Item { int field, w; bool blank, right; };              /* field 0: what is between them */
   std::vector<Item> it;
   auto gap = [&](char c, int n) { if(it.empty() || it.back().field) it.push_back({ 0, 0, true, false }); it.back().w += n; if(c != ' ') it.back().blank = false; };
   int pend = 0;
   bool right = false;
   auto field = [&](int n)
   {
      if(!pend) { pend = 5; for(auto& w : widths) if(w.first == n) pend = w.second; }
      it.push_back({ n, pend, false, right });
      pend = 0; right = false;
   };
   for(const char *s = row; *s && *s != '\n'; s++)
   {
      auto num = [](const char *p) { return isdigit((unsigned char)p[0]) && isdigit((unsigned char)p[1]) ? (p[0] - '0') * 10 + p[1] - '0' : -1; };
      if(*s == 26) { if(s[1]) s++; continue; }
      if(*s == '|' && s[1] && s[2])
      {
         if(s[1] == '&') { field(isdigit((unsigned char)s[2]) ? (s[2] == '0' ? 10 : s[2] - '0') : toupper(s[2]) - 'A' + 10); s += 2; continue; }
         if(s[1] == '$' && num(s + 3) >= 0)
         {
            if(s[2] == 'D' && s[5]) { gap(s[5], num(s + 3)); s += 5; continue; }
            if(strchr("RLC", s[2])) { pend = num(s + 3); right = s[2] == 'L'; s += 4; continue; }
         }
         if(s[1] == 'C' && s[2] == 'R') break;
         s += 2;
         continue;
      }
      if(*s == '%')
      {
         const char *e = s + 1;
         int n = 0;
         bool dot = false, minus = false;
         for(; *e && strchr("-.0123456789", *e); e++) if(*e == '.') dot = true; else if(*e == '-') minus = true; else if(!dot) n = n * 10 + *e - '0';
         if(islower((unsigned char)*e)) { pend = n; right = !minus; field(*e - 'a' + 1); s = e; continue; }
      }
      if((unsigned char)*s >= ' ') gap(*s, 1);
   }
   std::vector<bool> stay(it.size());
   int last = -1;
   for(size_t i = 0; i < it.size(); i++)
   {
      if(it[i].field) stay[i] = std::find(fields.begin(), fields.end(), it[i].field) != fields.end();
      else            stay[i] = i == 0 || stay[i - 1];            /* what follows a field goes with it */
      if(stay[i] && !(it[i].blank && !tail)) last = int(i);
   }
   std::vector<int> w(it.size());
   int total = tail;
   for(size_t i = 0; i < it.size(); i++) { w[i] = it[i].w; if(stay[i] && int(i) <= last) total += w[i]; }
   for(; total > pbx_mc_cols() - 1; total--)
   {
      int big = -1;
      for(size_t i = 0; i < it.size(); i++) if(stay[i] && it[i].field && !it[i].right && w[i] > 4 && (big < 0 || w[i] > w[size_t(big)])) big = int(i);
      if(big < 0) break;
      w[size_t(big)]--;
   }
   keep.clear();
   int at = 0;
   for(size_t i = 0; i < it.size(); i++) { if(stay[i]) keep.push_back({ at, at + w[i] }); at += it[i].w; }
   if(tail) keep.push_back({ at, 1000 });
}

void
pbx_fit_line(const char *prompt)
{
   PbxFitTable line;
   line.squeeze = true;
   PbxFitTable::Row one(line);
   io << prompt;
}

PbxFitTable::Row::Row(const PbxFitTable& t) : was(g_table), col(g_col) { if(pbx_narrow()) { g_table = &t; g_col = 0; } }
PbxFitTable::Row::~Row() { g_table = was; g_col = col; }
