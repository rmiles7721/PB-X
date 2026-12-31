/*
 * pbx_msgart.cpp - PB-X: ANSI pictures in messages
 *
 * A picture in a message is full of cursor codes: the programs that post them keep the lines short by
 * breaking a row in two and going back with ESC [A ESC [40C.  Sent to the caller as they are, those codes
 * draw all over the reader's screen.  Here the message is drawn on a page in memory first; the reader
 * shows the finished rows in its window.  docs/MSGCENTER.md
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "pbx_msgart.hpp"

namespace
{
typedef unsigned char uchar;
const int WIDTH = 80;                        /* what message pictures are drawn for */
const int SCREEN = 25;                       /* "to the bottom" (ESC [255B) */
const int FAR = 3000;                        /* cursor codes go no further down than this; lines of text do */
enum { OWN = 1, BOLD = 2, BLINK = 4, REV = 8 };      /* OWN: not coloured by the message */
enum : uint32_t { C256 = 0x01000000, CRGB = 0x02000000 };

struct Look
{
   uint32_t fg = 7, bg = 0;                  /* 0-7, 8-15 bright, C256 | n, CRGB | rrggbb; ANSI order */
   uchar flags = OWN;
   bool operator==(const Look& o) const { return fg == o.fg && bg == o.bg && flags == o.flags; }
};
struct Cell { uchar ch = ' '; Look look; };

bool newline(char c) { return c == '\r' || c == '\n'; }
/* a colour code at s[i]: its number, else -1 */
int pipeCode(const std::string& s, size_t i)
{
   auto digit = [&](size_t k) { return k < s.size() && s[k] >= '0' && s[k] <= '9'; };
   if(s[i] != '|' || !digit(i + 1) || !digit(i + 2)) return -1;
   const int n = (s[i + 1] - '0') * 10 + s[i + 2] - '0';
   return n < 32 ? n : -1;
}
const uchar ORDER[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };      /* PC colours in ANSI's order */

size_t lineEnd(const std::string& s, size_t i) { while(i < s.size() && !newline(s[i])) i++; return i; }

/* the end of the escape sequence at s[i] (past it); a line end or another ESC cuts it off */
size_t csiEnd(const std::string& s, size_t i, char& final)
{
   final = 0;
   for(i += 2; i < s.size(); i++)
   {
      uchar c = uchar(s[i]);
      if(c < 32) return i;
      if(c >= 0x40 && c <= 0x7E) { final = char(c); return i + 1; }
   }
   return i;
}

struct Page
{
   const std::string& s;
   std::vector<std::vector<Cell>> rows;
   int x = 0, y = 0, sx = 0, sy = 0, top = 0, last = -1;      /* last: the lowest row with something on it */
   Look now;
   bool ice = false;
   bool wrapped = false;                     /* a character in column 80 has just moved the cursor to the next line */
   bool swallow = false;                     /* full rows end with a line end of their own: it isn't an empty line */
   bool drawing = false;                     /* more than plain text since top */
   char prev = ' ';
   int textWidth;
   bool codes;                               /* |00 to |31 are colours */

   Page(const std::string& t, int width, bool pipes) : s(t), textWidth(width), codes(pipes)
   {
      Page probe(t, width, pipes, 0);
      probe.run();
      swallow = probe.fullBreak > probe.fullOn;
      run();
   }

private:
   int fullBreak = 0, fullOn = 0;            /* full rows followed by a line end / by more of the picture */
   Page(const std::string& t, int width, bool pipes, int) : s(t), textWidth(width), codes(pipes) {}

   void put(char c)
   {
      if(wrapped) { fullOn++; wrapped = false; }
      if(int(rows.size()) <= y) rows.resize(size_t(y) + 1);
      std::vector<Cell>& r = rows[size_t(y)];
      if(int(r.size()) <= x) r.resize(size_t(x) + 1);
      r[size_t(x)].ch = uchar(c);
      r[size_t(x)].look = now;
      if(c != ' ' || now.bg) last = std::max(last, y);
      if(uchar(c) >= 0x80) drawing = true;
      prev = c;
      if(++x >= WIDTH) { x = 0; y++; wrapped = true; }
   }
   void clear(int row, int a, int b)         /* columns [a, b) */
   {
      if(row >= int(rows.size())) { if(!now.bg) return; rows.resize(size_t(row) + 1); }
      std::vector<Cell>& r = rows[size_t(row)];
      if(int(r.size()) < b) { if(now.bg) r.resize(size_t(b)); else b = int(r.size()); }
      for(int i = a; i < b; i++) { r[size_t(i)].ch = ' '; r[size_t(i)].look = now; }
      if(now.bg && b > a) last = std::max(last, row);
   }
   /* a picture that starts at the top of the screen: under the text in front of it, not over it */
   void pictureStarts()
   {
      if(!drawing && last >= top) { top = last + 1; if(y < top) y = top; }
      drawing = true;
   }
   void lineBreak()
   {
      if(wrapped) { fullBreak++; wrapped = false; if(swallow) { x = 0; return; } }
      x = 0; y++;
   }

   void pipeColor(int n)
   {
      now.flags &= uchar(~OWN);
      if(n < 16) { now.fg = uint32_t(ORDER[n & 7] + (n & 8)); now.flags &= uchar(~BOLD); }
      else { now.bg = ORDER[n & 7]; if(n < 24) now.flags &= uchar(~BLINK); else now.flags |= BLINK; }
   }
   bool quoted(size_t i)                     /* the line there is one: a > in its first characters, as in the reader */
   {
      for(int k = 0; k < 6 && i < s.size() && !newline(s[i]); i++)
      {
         if(pipeCode(s, i) >= 0) { i += 2; continue; }
         if(s[i] == '>') return true;
         k++;
      }
      return false;
   }

   void colors(const std::vector<int>& p)
   {
      now.flags &= uchar(~OWN);
      for(size_t i = 0; i < p.size(); i++)
      {
         int n = std::max(0, p[i]);
         if(n == 0) { now = Look(); now.flags = 0; }
         else if(n == 1) now.flags |= BOLD;
         else if(n == 2 || n == 22) now.flags &= uchar(~BOLD);
         else if(n == 5 || n == 6) now.flags |= BLINK;
         else if(n == 25) now.flags &= uchar(~BLINK);
         else if(n == 7) now.flags |= REV;
         else if(n == 27) now.flags &= uchar(~REV);
         else if(n == 8) now.fg = now.bg;
         else if(n >= 30 && n <= 37) now.fg = uint32_t(n - 30);
         else if(n == 39) now.fg = 7;
         else if(n >= 40 && n <= 47) now.bg = uint32_t(n - 40);
         else if(n == 49) now.bg = 0;
         else if(n >= 90 && n <= 97) now.fg = uint32_t(n - 90 + 8);
         else if(n >= 100 && n <= 107) now.bg = uint32_t(n - 100 + 8);
         else if(n == 38 || n == 48)
         {
            uint32_t& c = n == 38 ? now.fg : now.bg;
            auto at = [&](size_t k) { return uint32_t(std::max(0, k < p.size() ? p[k] : 0)) & 255; };
            if(i + 1 < p.size() && p[i + 1] == 5) { c = C256 | at(i + 2); i += 2; }
            else if(i + 1 < p.size() && p[i + 1] == 2) { c = CRGB | at(i + 2) << 16 | at(i + 3) << 8 | at(i + 4); i += 4; }
            else return;
         }
      }
   }

   size_t escape(size_t i)                   /* s[i] is ESC; returns where to go on */
   {
      if(i + 1 >= s.size()) return i + 1;
      char k = s[i + 1];
      if(strchr("]P_^X", k))                 /* a string for the terminal (title, font, sound ...): not drawn */
      {
         for(size_t j = i + 2; j < s.size() && j < i + 4000; j++)
         {
            if(s[j] == 7) return j + 1;
            if(s[j] == 27 && j + 1 < s.size() && s[j + 1] == '\\') return j + 2;
         }
         return i + 2;                       /* it never ends: only the start goes */
      }
      if(k == '7') { sx = x; sy = y; return i + 2; }
      if(k == '8') { x = sx; y = sy; wrapped = false; return i + 2; }
      if(k != '[') return i + (uchar(k) < 32 ? 1 : 2);

      char cmd;
      size_t e = csiEnd(s, i, cmd);
      if(!cmd) return e;
      std::string a = s.substr(i + 2, e - i - 3);
      if(cmd == 'M' || cmd == 'N' || cmd == '|')          /* ANSI music, up to ^N */
      {
         for(size_t z = e; z < s.size() && z < e + 2000; z++) if(s[z] == 0x0E) return z + 1;
         return e;
      }
      if(!a.empty() && (a[0] == '?' || a[0] == '=' || a[0] == '<' || a[0] == '>'))
      {
         if(a == "?33") { if(cmd == 'h') ice = true; if(cmd == 'l') ice = false; }
         return e;
      }
      std::vector<int> p;
      for(size_t b = 0; b <= a.size(); )
      {
         size_t z = std::min(a.find(';', b), a.size());
         p.push_back(z > b ? std::min(atoi(a.substr(b, std::min(z - b, size_t(6))).c_str()), 9999) : -1);
         b = z + 1;
      }
      auto arg = [&](size_t n, int d) { return n < p.size() && p[n] > 0 ? p[n] : d; };
      if(cmd != 'm' && cmd != 't') wrapped = false;
      const int bottom = std::max(last, top + SCREEN - 1);
      auto down = [&](int from, int n) { return n >= 100 ? bottom : std::min(from + n, std::max(FAR, from)); };
      switch(cmd)
      {
         case 'm': colors(p); break;
         case 't':                           /* PabloDraw: 1;r;g;b text, 0;r;g;b background */
            if(p.size() == 4)
            {
               now.flags &= uchar(~OWN);
               (p[0] == 1 ? now.fg : now.bg) = CRGB | uint32_t(arg(1, 0) & 255) << 16 | uint32_t(arg(2, 0) & 255) << 8 | uint32_t(arg(3, 0) & 255);
            }
            break;
         case 'H': case 'f': pictureStarts(); y = down(top, arg(0, 1) - 1); x = std::min(arg(1, 1), WIDTH) - 1; break;
         case 'd': pictureStarts(); y = down(top, arg(0, 1) - 1); break;
         case 'A': y = std::max(top, y - arg(0, 1)); break;
         case 'B': y = down(y, arg(0, 1)); break;
         case 'C': x = std::min(x + arg(0, 1), WIDTH - 1); break;
         case 'D': x = std::max(0, x - arg(0, 1)); break;
         case 'E': y = down(y, arg(0, 1)); x = 0; break;
         case 'F': y = std::max(top, y - arg(0, 1)); x = 0; break;
         case 'G': x = std::min(arg(0, 1), WIDTH) - 1; break;
         case 's': sx = x; sy = y; break;
         case 'u': x = sx; y = std::max(sy, top); break;
         case 'b': for(int n = std::min(arg(0, 1), WIDTH); n > 0; n--) put(prev); break;
         case 'K':
            clear(y, arg(0, 0) == 0 ? x : 0, arg(0, 0) == 1 ? x + 1 : WIDTH);
            break;
         case 'J':
            if(arg(0, 0) == 2)
            {
               pictureStarts();
               for(int r = top; r < int(rows.size()); r++) rows[size_t(r)].clear();
               last = top - 1;
               if(now.bg) for(int r = top; r < top + SCREEN - 1; r++) clear(r, 0, WIDTH);
               y = top; x = 0;
            }
            else if(arg(0, 0) == 0 || arg(0, 0) == 1)
            {
               bool below = arg(0, 0) == 0;
               clear(y, below ? x : 0, below ? WIDTH : x + 1);
               for(int r = below ? y + 1 : top; r < (below ? int(rows.size()) : y); r++) clear(r, 0, WIDTH);
            }
            break;
      }
      return e;
   }

   /* a paragraph in one long line, as message programs send text: where to break it */
   void wrapText(size_t i, std::vector<size_t>& breaks)
   {
      breaks.clear();
      size_t end = lineEnd(s, i), space = std::string::npos;
      int col = 0, atSpace = 0, run = 0;
      std::vector<size_t> b;
      for(; i < end; i++)
      {
         uchar c = uchar(s[i]);
         if(c == 27)
         {
            char cmd = 0;
            if(i + 1 >= end || s[i + 1] != '[') return;
            i = csiEnd(s, i, cmd) - 1;
            if(cmd != 'm') return;
            continue;
         }
         if(codes && pipeCode(s, i) >= 0) { i += 2; continue; }
         if(c < 32 || (c >= 0xB0 && c <= 0xDF)) return;      /* drawn, not written */
         run = c == ' ' ? run + 1 : 0;
         if(run > 2 && col > 2) return;
         if(c == ' ') { space = i; atSpace = col; }
         if(++col > textWidth)
         {
            if(space == std::string::npos || atSpace < textWidth / 2) return;
            b.push_back(space);
            col -= atSpace + 1;
            space = std::string::npos; atSpace = 0;
         }
      }
      breaks.swap(b);
   }

   /* the tear and origin lines at the end */
   size_t tail()
   {
      size_t e = s.size();
      while(e && newline(s[e - 1])) e--;
      auto start = [&](size_t z) { while(z && !newline(s[z - 1])) z--; return z; };
      size_t a = start(e), found = std::string::npos;
      if(!s.compare(a, 10, " * Origin:"))
      {
         found = a;
         size_t z = a;
         while(z && newline(s[z - 1])) z--;
         a = z ? start(z) : a;
      }
      if(!s.compare(a, 3, "---") && (a + 3 >= s.size() || s[a + 3] == ' ' || newline(s[a + 3]))) found = a;
      return found;
   }

   void run()
   {
      const size_t foot = tail();
      std::vector<size_t> breaks;
      size_t nb = 0;
      const bool plain = codes && s.find('\x1b') == std::string::npos;
      bool quote = false;
      for(size_t i = 0; i < s.size(); )
      {
         char c = s[i];
         if(i == 0 || newline(s[i - 1]))
         {
            if(i == foot)
            {
               if(y <= last) y = last + 1;                /* never over the picture */
               x = 0; wrapped = false;
               now = Look();
            }
            if(plain)                                     /* someone else's colours end with the quote, and don't reach into it */
            {
               const bool q = quoted(i);
               if(q || quote) now = Look();
               quote = q;
            }
            if(x == 0) wrapText(i, breaks); else breaks.clear();
            nb = 0;
         }
         if(nb < breaks.size() && i == breaks[nb]) { nb++; x = 0; y++; i++; continue; }
         if(newline(c))
         {
            lineBreak();
            if(c == '\r' && i + 1 < s.size() && s[i + 1] == '\n') i++;
            i++;
            continue;
         }
         if(c == 27) { i = escape(i); continue; }
         if(codes && pipeCode(s, i) >= 0) { pipeColor(pipeCode(s, i)); i += 3; continue; }
         i++;
         if(c == '\t') { do put(' '); while(x % 8); continue; }
         if(c == 0 || c == 7) continue;
         if(c == 5 && last < 0) continue;                 /* Mystic's "no pausing here", at the start of display files */
         if(c == 12) { pictureStarts(); for(size_t r = size_t(top); r < rows.size(); r++) rows[r].clear(); last = top - 1; x = 0; y = top; continue; }
         if(c == 8) { if(x) x--; continue; }
         if(c == 26 && (!s.compare(i, 5, "SAUCE") || !s.compare(i, 5, "COMNT"))) break;
         if(c == 26 && (i >= s.size() || newline(s[i]))) continue;             /* the end of the file that was posted */
         if(uchar(c) == 0x8D && i < s.size() && newline(s[i])) continue;      /* a soft line end */
         put(pbx_safe_char(c));
      }
   }
};

void addNum(std::string& o, uint32_t n) { o += std::to_string(n); }

std::string look(const Look& k)
{
   std::string o = "\x1b[0";                /* always starts afresh: no need to know what was on */
   if(k.flags & BOLD || (k.fg >= 8 && k.fg < 16)) o += ";1";
   if(k.flags & BLINK) o += ";5";
   if(k.flags & REV) o += ";7";
   if(k.fg < 16) { o += ';'; addNum(o, 30 + (k.fg & 7)); }
   if(k.bg < 8)  { o += ';'; addNum(o, 40 + k.bg); }
   o += 'm';
   auto more = [&](uint32_t c, int base)
   {
      if(c & (C256 | CRGB))
      {
         o += "\x1b["; addNum(o, uint32_t(base + 8));
         if(c & C256) { o += ";5;"; addNum(o, c & 255); }
         else { o += ";2;"; addNum(o, c >> 16 & 255); o += ';'; addNum(o, c >> 8 & 255); o += ';'; addNum(o, c & 255); }
         o += 'm';
      }
   };
   more(k.fg, 30);
   if(k.bg >= 8 && k.bg < 16) { o += "\x1b["; addNum(o, 100 + k.bg - 8); o += 'm'; }
   more(k.bg, 40);
   return o;
}

Look own(int attr)                           /* a PC colour byte */
{
   Look k;
   k.fg = ORDER[attr & 7]; k.bg = ORDER[attr >> 4 & 7];
   k.flags = uchar((attr & 8 ? BOLD : 0) | (attr & 128 ? BLINK : 0));
   return k;
}
}

bool pbx_is_art(const std::string& text) { return text.find('\x1b') != std::string::npos; }
bool pbx_has_codes(const std::string& text)
{
   for(size_t i = text.find('|'); i != std::string::npos; i = text.find('|', i + 1)) if(pipeCode(text, i) >= 0) return true;
   return false;
}

char pbx_safe_char(char c)
{
   switch(c)
   {
      case 0: return ' ';
      case 5: return 6;                      /* a club: terminals answer it with their name */
      case 7: case 8: case 9: case 10: case 11: case 12: case 13: case 14: case 15: return '*';
      case 0x13: return '!';                 /* stops the caller's screen */
      case 0x16: return '_';                 /* Avatar */
      case 0x18: return '^';
      case 0x19: return 'v';
      case 0x1A: return '>';
      case 0x1B: return '<';
      case 0x1C: case 0x1D: return '-';
   }
   return c;
}

std::string pbx_art_cut(const std::string& row, int cols)
{
   std::string o;
   for(size_t i = 0; i < row.size(); )
   {
      if(row[i] == 27) { char f; size_t e = csiEnd(row, i, f); o.append(row, i, e - i); i = e; continue; }
      if(cols-- > 0) o += row[i];
      i++;
   }
   return o;
}

std::vector<std::string> pbx_art_rows(const std::string& text, const PbxArtView& v, bool& ice)
{
   Page pg(text, std::min(WIDTH, v.cols) - 1, v.codes);
   ice = pg.ice;
   std::vector<std::string> out;
   for(int r = 0; r <= pg.last; r++)
   {
      std::string o;
      std::vector<Cell> row = pg.rows[size_t(r)];
      size_t gt = 0;
      while(gt < row.size() && gt < 6 && row[gt].ch != '>') gt++;
      const bool quote = v.attr == 7 && gt < row.size() && gt < 6;        /* quoted text stands out, as in the reader */
      const Look mine = own(quote ? 14 : v.attr);
      size_t end = row.size();
      while(end && row[end - 1].ch == ' ' && !row[end - 1].look.bg && !(row[end - 1].look.flags & REV)) end--;
      end = std::min(end, size_t(v.left + v.cols));
      Look cur;                              /* what the caller has: the reader's own colour */
      cur.flags = OWN;
      if(quote && v.colors) o += look(mine);
      for(size_t i = size_t(v.left); i < end; i++)
      {
         const Cell& c = row[i];
         Look k = c.look;
         if(k.flags & OWN) { k = Look(); }
         if(v.colors && !(k == cur)) { o += look(k.flags & OWN ? mine : k); cur = k; }
         o += char(c.ch);
      }
      if(v.colors && (quote || !(cur == Look()))) o += "\x1b[0m";
      out.push_back(o);
   }
   return out;
}
