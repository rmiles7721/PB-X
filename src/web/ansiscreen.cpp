/*
 * ansiscreen.cpp - see ansiscreen.hpp.  Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <map>
#include "ansiscreen.hpp"
#include "font8x16.hpp"
#include "miniz.h"

static const uint32_t VGA[16] = {
   0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
   0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF };
static const int FROM_ANSI[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };

static const uint16_t U437[256] = {
   0x0020,0x263A,0x263B,0x2665,0x2666,0x2663,0x2660,0x2022,0x25D8,0x25CB,0x25D9,0x2642,0x2640,0x266A,0x266B,0x263C,
   0x25BA,0x25C4,0x2195,0x203C,0x00B6,0x00A7,0x25AC,0x21A8,0x2191,0x2193,0x2192,0x2190,0x221F,0x2194,0x25B2,0x25BC,
#define R8(n) n,n+1,n+2,n+3,n+4,n+5,n+6,n+7
   R8(0x20),R8(0x28),R8(0x30),R8(0x38),R8(0x40),R8(0x48),R8(0x50),R8(0x58),R8(0x60),R8(0x68),R8(0x70),
   0x78,0x79,0x7A,0x7B,0x7C,0x7D,0x7E,0x2302,
#undef R8
   0x00C7,0x00FC,0x00E9,0x00E2,0x00E4,0x00E0,0x00E5,0x00E7,0x00EA,0x00EB,0x00E8,0x00EF,0x00EE,0x00EC,0x00C4,0x00C5,
   0x00C9,0x00E6,0x00C6,0x00F4,0x00F6,0x00F2,0x00FB,0x00F9,0x00FF,0x00D6,0x00DC,0x00A2,0x00A3,0x00A5,0x20A7,0x0192,
   0x00E1,0x00ED,0x00F3,0x00FA,0x00F1,0x00D1,0x00AA,0x00BA,0x00BF,0x2310,0x00AC,0x00BD,0x00BC,0x00A1,0x00AB,0x00BB,
   0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,0x2555,0x2563,0x2551,0x2557,0x255D,0x255C,0x255B,0x2510,
   0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0x255E,0x255F,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0x2567,
   0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256B,0x256A,0x2518,0x250C,0x2588,0x2584,0x258C,0x2590,0x2580,
   0x03B1,0x00DF,0x0393,0x03C0,0x03A3,0x03C3,0x00B5,0x03C4,0x03A6,0x0398,0x03A9,0x03B4,0x221E,0x03C6,0x03B5,0x2229,
   0x2261,0x00B1,0x2265,0x2264,0x2320,0x2321,0x00F7,0x2248,0x00B0,0x2219,0x00B7,0x221A,0x207F,0x00B2,0x25A0,0x00A0 };

static void utf8Add(std::string& o, unsigned u)
{
   if(u < 0x80) o += char(u);
   else if(u < 0x800) { o += char(0xC0 | (u >> 6)); o += char(0x80 | (u & 63)); }
   else { o += char(0xE0 | (u >> 12)); o += char(0x80 | ((u >> 6) & 63)); o += char(0x80 | (u & 63)); }
}

std::string cp437_to_utf8_web(const std::string& s)
{
   std::string o;
   for(char c : s)
   {
      unsigned char b = (unsigned char)c;
      if(b == '\n' || b == '\r' || b == '\t') o += c;
      else if(b < 32) utf8Add(o, b ? U437[b] : ' ');
      else utf8Add(o, U437[b]);
   }
   return o;
}

std::string utf8_to_cp437_web(const std::string& s)
{
   static const std::map<unsigned, uint8_t> m = [] {
      std::map<unsigned, uint8_t> t;
      for(int i = 1; i < 256; i++) if((i < 32 || i > 126) && !t.count(U437[i])) t[U437[i]] = uint8_t(i);
      return t; }();
   std::string o;
   for(size_t i = 0; i < s.size();)
   {
      unsigned char b = (unsigned char)s[i];
      unsigned u = b; int n = 0;
      if(b >= 0xF0 && b < 0xF8) { u = b & 7; n = 3; }
      else if(b >= 0xE0 && b < 0xF0) { u = b & 15; n = 2; }
      else if(b >= 0xC0 && b < 0xE0) { u = b & 31; n = 1; }
      else if(b >= 0x80) { i++; o += '?'; continue; }
      i++;
      bool bad = false;
      for(int k = 0; k < n; k++)
      {
         if(i >= s.size() || ((unsigned char)s[i] & 0xC0) != 0x80) { bad = true; break; }
         u = (u << 6) | ((unsigned char)s[i++] & 63);
      }
      if(bad) { o += '?'; continue; }
      if(u < 0x80) { o += char(u); continue; }
      auto it = m.find(u);
      if(it != m.end()) { o += char(it->second); continue; }
      switch(u)
      {
         case 0x2018: case 0x2019: case 0x201A: case 0x00B4: o += '\''; break;
         case 0x201C: case 0x201D: case 0x201E: o += '"'; break;
         case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: o += '-'; break;
         case 0x2026: o += "..."; break;
         case 0x20AC: o += "EUR"; break;
         case 0x00C0: case 0x00C1: case 0x00C2: case 0x00C3: o += 'A'; break;
         case 0x00C8: case 0x00CA: case 0x00CB: o += 'E'; break;
         case 0x00CC: case 0x00CD: case 0x00CE: case 0x00CF: o += 'I'; break;
         case 0x00D2: case 0x00D3: case 0x00D4: case 0x00D5: o += 'O'; break;
         case 0x00D9: case 0x00DA: case 0x00DB: o += 'U'; break;
         case 0x00E3: o += 'a'; break;
         case 0x00F5: o += 'o'; break;
         case 0xFE0F: case 0x200B: case 0x200D: case 0xFEFF: break;
         default: o += '?';
      }
   }
   return o;
}

std::string html_escape(const std::string& s)
{
   std::string o;
   for(char c : s)
      switch(c)
      {
         case '&': o += "&amp;"; break;
         case '<': o += "&lt;"; break;
         case '>': o += "&gt;"; break;
         case '"': o += "&quot;"; break;
         case '\'': o += "&#39;"; break;
         default: o += c;
      }
   return o;
}

/* ------------------------------------------------------------------ */

AnsiScreen::AnsiScreen(int columns, bool pipeCodes, int maxRows)
   : cols(std::max(1, std::min(columns, 500))), maxr(std::max(1, maxRows)), pipes(pipeCodes) { need(0); }

void AnsiScreen::need(int row)
{
   while(int(page.size()) <= row) page.push_back(std::vector<Cell>(size_t(cols)));
}

uint32_t AnsiScreen::color(bool back) const
{
   int f = (fg & 7) | ((fg & 8) || bold ? 8 : 0), b = (bg & 15) | (blink && iceMode ? 8 : 0);
   uint32_t F = fgRgb >= 0 ? uint32_t(fgRgb) : VGA[f], B = bgRgb >= 0 ? uint32_t(bgRgb) : VGA[b];
   return back != rev ? B : F;
}

int AnsiScreen::attrib() const
{
   int f = (fg & 15) | (bold ? 8 : 0), b = (bg & 7) | (blink || (bg & 8) ? 8 : 0);
   return rev ? (f & 7) << 4 | (b & 7) | (f & 8) | (b & 8) << 4 : b << 4 | f;
}

void AnsiScreen::newRow()
{
   y++;
   if(height && y >= top + height) top = y - height + 1;
}

void AnsiScreen::put(uint8_t c)
{
   if(x >= cols) { x = 0; newRow(); }
   if(y >= maxr) { ended = true; return; }
   need(y);
   Cell& k = page[size_t(y)][size_t(x)];
   k.ch = c; k.fg = color(false); k.bg = color(true);
   x++;
}

void AnsiScreen::csi(char cmd, const std::string& a)
{
   std::vector<int> p;
   {
      size_t i = 0;
      while(i <= a.size())
      {
         size_t e = a.find(';', i); if(e == std::string::npos) e = a.size();
         p.push_back(e > i ? atoi(a.substr(i, e - i).c_str()) : -1);
         i = e + 1;
      }
   }
   auto arg = [&](size_t i, int d) { return i < p.size() && p[i] > 0 ? std::min(p[i], 10000) : d; };
   if(!a.empty() && (a[0] == '?' || a[0] == '=' || a[0] == '<' || a[0] == '>'))
   {
      if(a == "?33" && cmd == 'h') iceMode = true;
      if(a == "?33" && cmd == 'l') iceMode = false;
      return;
   }
   switch(cmd)
   {
      case 'H': case 'f': y = std::min(top + arg(0, 1) - 1, low()); x = std::min(arg(1, 1), cols) - 1; break;
      case 'A': y = std::max(top, y - arg(0, 1)); break;
      case 'B': y = std::min(y + arg(0, 1), low()); break;
      case 'C': x = std::min(x + arg(0, 1), cols - 1); break;
      case 'D': x = std::max(0, std::min(x, cols - 1) - arg(0, 1)); break;
      case 'G': x = std::min(arg(0, 1), cols) - 1; break;
      case 'd': y = std::min(top + arg(0, 1) - 1, low()); break;
      case 's': sx = x; sy = y; break;
      case 'u': x = sx; y = sy; break;
      case 'J':
         if(arg(0, 0) == 2) { page.clear(); top = 0; x = y = 0; need(0); }
         else if(arg(0, 0) == 0)
         {
            need(y);
            for(int c = x; c < cols; c++) page[size_t(y)][size_t(c)] = Cell();
            page.resize(size_t(y) + 1);
         }
         break;
      case 'K':
      {
         need(y);
         int m = arg(0, 0), a0 = m == 0 ? x : 0, b0 = m == 1 ? x + 1 : cols;
         Cell e; e.bg = color(true);
         for(int c = std::max(0, a0); c < b0 && c < cols; c++) page[size_t(y)][size_t(c)] = e;
         break;
      }
      case 'm':
         for(size_t i = 0; i < p.size(); i++)
         {
            int n = p[i] < 0 ? 0 : p[i];
            if(n == 0) { fg = 7; bg = 0; bold = blink = rev = false; fgRgb = bgRgb = -1; }
            else if(n == 1) bold = true;
            else if(n == 2 || n == 22) bold = false;
            else if(n == 5 || n == 6) blink = true;
            else if(n == 25) blink = false;
            else if(n == 7) rev = true;
            else if(n == 27) rev = false;
            else if(n >= 30 && n <= 37) { fg = FROM_ANSI[n - 30]; fgRgb = -1; }
            else if(n == 39) { fg = 7; fgRgb = -1; }
            else if(n >= 40 && n <= 47) { bg = FROM_ANSI[n - 40]; bgRgb = -1; }
            else if(n == 49) { bg = 0; bgRgb = -1; }
            else if(n >= 90 && n <= 97) { fg = FROM_ANSI[n - 90] | 8; fgRgb = -1; }
            else if(n >= 100 && n <= 107) { bg = FROM_ANSI[n - 100] | 8; bgRgb = -1; }
            else if((n == 38 || n == 48) && i + 1 < p.size())
            {
               int64_t v = -1;
               if(p[i + 1] == 2 && i + 4 < p.size())
               {
                  v = (int64_t(std::max(0, p[i + 2]) & 255) << 16) | ((std::max(0, p[i + 3]) & 255) << 8) | (std::max(0, p[i + 4]) & 255);
                  i += 4;
               }
               else if(p[i + 1] == 5 && i + 2 < p.size())
               {
                  int c = std::max(0, p[i + 2]) & 255;
                  if(c < 8) v = VGA[FROM_ANSI[c]];
                  else if(c < 16) v = VGA[FROM_ANSI[c - 8] | 8];
                  else if(c < 232)
                  {
                     auto lv = [](int q) { return q ? 55 + 40 * q : 0; };
                     c -= 16;
                     v = (int64_t(lv(c / 36)) << 16) | (lv(c / 6 % 6) << 8) | lv(c % 6);
                  }
                  else { int g = 8 + 10 * (c - 232); v = (int64_t(g) << 16) | (g << 8) | g; }
                  i += 2;
               }
               (n == 38 ? fgRgb : bgRgb) = v;
            }
         }
         break;
      case 't':                                        /* PabloDraw 24 bit: 0;r;g;b back, 1;r;g;b front */
         if(p.size() == 4)
         {
            int64_t v = (int64_t(std::max(0, p[1]) & 255) << 16) | ((std::max(0, p[2]) & 255) << 8) | (std::max(0, p[3]) & 255);
            (p[0] == 1 ? fgRgb : bgRgb) = v;
         }
         break;
      default: break;
   }
}

void AnsiScreen::feed(const std::string& s0)
{
   std::string s = pend + s0;
   pend.clear();
   for(size_t i = 0; i < s.size() && !ended; i++)
   {
      unsigned char c = (unsigned char)s[i];
      if(state == 1)
      {
         if(c == '[') { state = 2; args.clear(); }
         else state = 0;
         continue;
      }
      if(state == 2)
      {
         if(c >= 0x40 && c <= 0x7E) { state = 0; csi(char(c), args); }
         else if(c == 27) state = 1;
         else if(args.size() < 100) args += char(c);
         continue;
      }
      switch(c)
      {
         case 27: state = 1; continue;
         case 26: ended = true; continue;
         case '\r': x = 0; continue;
         case '\n': newRow(); if(y < maxr) need(y); else ended = true; continue;
         case '\t': x = std::min((x / 8 + 1) * 8, cols - 1); continue;
         case '\b': if(x) x--; continue;
         case 7: case 0: continue;
         case 12: csi('J', "2"); continue;
      }
      if(pipes && c == '|')
      {
         char a = i + 1 < s.size() ? s[i + 1] : 0, b = i + 2 < s.size() ? s[i + 2] : 0;
         if(a >= '0' && a <= '3' && b >= '0' && b <= '9')
         {
            int n = (a - '0') * 10 + b - '0';
            if(n < 16) { fg = n; bold = false; fgRgb = -1; i += 2; continue; }
            if(n < 24) { bg = n - 16; blink = false; bgRgb = -1; i += 2; continue; }
            if(n < 32) { bg = n - 24 + 8; bgRgb = -1; i += 2; continue; }
         }
         if(a == 'C' && b == 'R' && !colorsOnly) { x = 0; y++; if(y < maxr) need(y); i += 2; continue; }
         if(a == 'C' && b == 'L' && !colorsOnly) { csi('J', "2"); i += 2; continue; }
      }
      put(c);
   }
}

int AnsiScreen::lastRow() const
{
   for(int r = rows(); r > 0; r--)
      for(const Cell& c : page[size_t(r - 1)]) if((c.ch != ' ' && c.ch) || c.bg) return r;
   return 0;
}

std::string AnsiScreen::html(int from, int to) const
{
   std::string o;
   char b[96];
   for(int r = std::max(0, from); r < to && r < rows(); r++)
   {
      int last = cols;
      while(last > 0 && at(r, last - 1).ch == ' ' && !at(r, last - 1).bg) last--;
      uint32_t f = 1, g = 1;
      bool open = false;
      std::string run;
      auto flush = [&] { o += html_escape(cp437_to_utf8_web(run)); run.clear(); };
      for(int c = 0; c < last; c++)
      {
         const Cell& k = at(r, c);
         if(!open || k.fg != f || k.bg != g)
         {
            flush();
            if(open) o += "</span>";
            f = k.fg; g = k.bg; open = true;
            if(g) snprintf(b, sizeof b, "<span style=\"color:#%06x;background:#%06x\">", f, g);
            else snprintf(b, sizeof b, "<span style=\"color:#%06x\">", f);
            o += b;
         }
         run += char(k.ch == '\n' || k.ch == '\r' || k.ch == '\t' ? ' ' : k.ch);
      }
      flush();
      if(open) o += "</span>";
      o += "\n";
   }
   return o;
}

std::string AnsiScreen::png(int from, int to, int scale) const
{
   scale = std::max(1, std::min(scale, 4));
   from = std::max(0, from);
   to = std::max(from + 1, to);
   int w = cols * 8 * scale, h = (to - from) * 16 * scale;
   std::vector<uint8_t> px(size_t(w) * size_t(h) * 3, 0);
   for(int r = from; r < to && r < rows(); r++)
      for(int c = 0; c < cols; c++)
      {
         const Cell& k = at(r, c);
         for(int yy = 0; yy < 16 * scale; yy++)
         {
            uint8_t bits = FONT8X16[k.ch][yy / scale];
            uint8_t *q = &px[(size_t((r - from) * 16 * scale + yy) * size_t(w) + size_t(c * 8 * scale)) * 3];
            for(int xx = 0; xx < 8 * scale; xx++, q += 3)
            {
               uint32_t v = bits & (0x80 >> (xx / scale)) ? k.fg : k.bg;
               q[0] = uint8_t(v >> 16); q[1] = uint8_t(v >> 8); q[2] = uint8_t(v);
            }
         }
      }
   size_t n = 0;
   void *p = tdefl_write_image_to_png_file_in_memory_ex(px.data(), w, h, 3, &n, 9, MZ_FALSE);
   std::string out;
   if(p) { out.assign((char *)p, n); mz_free(p); }
   return out;
}
