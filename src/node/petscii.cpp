/*
 * petscii.cpp - PB-X: CP437 and ANSI codes for a Commodore (petscii.hpp)
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "petscii.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>

/* ANSI colours 0-15 as Commodore colour codes: the VIC (40 columns) and the
   C128's 80 column screen, where some of the codes are other colours */
static const unsigned char c40[16] = { 0x90,0x1C,0x1E,0x95,0x1F,0x9C,0x9F,0x9B, 0x97,0x96,0x99,0x9E,0x9A,0x9C,0x9F,0x05 };
static const unsigned char c80[16] = { 0x90,0x1C,0x1E,0x95,0x1F,0x81,0x97,0x9B, 0x98,0x96,0x99,0x9E,0x9A,0x9C,0x9F,0x05 };

struct Glyph { unsigned char c; bool shape, rvs; };     /* shape: drawn in the text colour, whatever the background */
static Glyph glyph(unsigned char u)
{
   static const char acc[] = "CueaaaaceeeiiiAAEaAooouuyOUcLY faiounNao?  ++!<>"; /* 128-175 */
   static const unsigned char box[] = {                                     /* 179-218 */
      0xDD,0xB3,0xB3,0xB3,0xAE,0xAE,0xB3,0xDD,0xAE,0xBD,0xBD,0xBD,0xAE,0xAD,0xB1,0xB2,0xAB,0xC0,0xDB,0xAB,
      0xAB,0xAD,0xB0,0xB1,0xB2,0xAB,0xC0,0xDB,0xB1,0xB1,0xB2,0xB2,0xAD,0xAD,0xB0,0xB0,0xDB,0xDB,0xBD,0xB0 };
   static_assert(sizeof acc - 1 == 48 && sizeof box == 40, "tables");
   if(u >= 'a' && u <= 'z') return { (unsigned char)(u - 'a' + 0x41), false, false };
   if(u >= 'A' && u <= 'Z') return { (unsigned char)(u - 'A' + 0xC1), false, false };
   if(u == 156) return { 0x5C, false, false };                               /* pound */
   if(u >= 128 && u < 176) return glyph((unsigned char)acc[u - 128]);
   if(u >= 179 && u <= 218) return { box[u - 179], false, false };
   switch(u)
   {
      case 176: case 177: return { 0xA6, true, false };                      /* shades */
      case 178: return { 0xA6, true, true };
      case 219: return { 0x20, true, true };                                 /* blocks */
      case 220: return { 0xA2, true, false };
      case 221: return { 0xA1, true, false };
      case 222: return { 0xA1, true, true };
      case 223: return { 0xA2, true, true };
      case 1: case 2: case 3: case 4: case 5: case 6: case 15: case 254: return { '*', false, false };
      case 16: case 26: return { '>', false, false };
      case 17: return { '<', false, false };
      case 24: case 30: return { '^', false, false };
      case 25: case 31: return { 0xD6, false, false };                       /* V */
      case 249: case 250: return { '.', false, false };
      case 251: return { 0xBA, false, false };                               /* tick */
      case 248: return { 'O' - 'A' + 0x41, false, false };
      case 225: return { 'S' - 'A' + 0x41, false, false };
      case 230: return { 'U' - 'A' + 0x41, false, false };
      case 241: return { '+', false, false };
      case 246: return { '/', false, false };
      case '`': return { '\'', false, false };
      case '{': return { '(', false, false };
      case '}': return { ')', false, false };
      case '|': return { 0xDD, false, false };
      case '~': return { '-', false, false };
      case '_': return { 0xA4, false, false };
      case '\\': return { '/', false, false };
   }
   return { u >= 32 && u < 127 ? u : (unsigned char)0x20, false, false };
}

void PetsciiOut::init(int c, int r)
{
   cols = c; rows = std::min(r, 60);
   x = y = sx = sy = 1; edge = NONE; cr = false; colour = -1; rvs = false;
   memset(width, 0, sizeof width);
}

/* colour and reverse on the Commodore; -1 = any colour will do */
void PetsciiOut::set(int c, bool r)
{
   if(c >= 0 && c != colour) { o += char(c); colour = c; }
   if(r != rvs) { o += char(r ? 0x12 : 0x92); rvs = r; }
}

void PetsciiOut::scrolled()
{
   for(int i = 1; i < rows; i++) width[i] = width[i + 1];
   width[rows] = 0;
}

void PetsciiOut::lineFeed() { if(y < rows) y++; else scrolled(); }

/* one character where the cursor is */
void PetsciiOut::cell(unsigned char ch, int c, bool r)
{
   if(edge != NONE) { settle(false); x = 1; }
   if(ch != 0x20 || r) width[y] = std::max(width[y], x);
   if(x < cols) { set(c, r); o += char(ch); x++; return; }
   /* the last column: a Commodore goes to the next line at once (and moves
      what is below, or scrolls), so it waits until something follows */
   held = ch; heldCol = c; heldRvs = r; edge = HELD; x = cols + 1;
}

/* the cursor is beyond the last column; moving: it goes somewhere else now,
   not on to the next line.  Else the Commodore ends up on the next line */
void PetsciiOut::settle(bool moving)
{
   if(edge == NONE) return;
   bool print = edge == HELD && (!moving || (cols >= 80 && y < rows));
   if(edge == HELD && !print) { edge = NONE; x = cols; return; }     /* the character is left out */
   if(print) { set(heldCol, heldRvs); o += char(held); }
   edge = NONE;
   if(moving) { o += char(0x91); x = 1; return; }                    /* back up: the first column of its line */
   lineFeed();
}

void PetsciiOut::go(int nx, int ny)
{
   nx = std::max(1, std::min(cols, nx)); ny = std::max(1, std::min(rows, ny));
   settle(true);
   int dx = nx - x, dy = ny - y;
   if(abs(dx) + abs(dy) <= nx + ny - 1)
   {
      o.append(size_t(abs(dy)), char(dy < 0 ? 0x91 : 0x11));
      o.append(size_t(abs(dx)), char(dx < 0 ? 0x9D : 0x1D));
   }
   else
   {
      o += char(0x13);
      o.append(size_t(ny - 1), char(0x11));
      o.append(size_t(nx - 1), char(0x1D));
   }
   x = nx; y = ny;
}

void PetsciiOut::clear()
{
   set(-1, false);
   o += char(0x93);
   x = y = 1; edge = NONE;
   memset(width, 0, sizeof width);
}

/* blanks over from..to of this line; the cursor stays */
void PetsciiOut::eraseLine(int from, int to)
{
   int ox = std::min(x, cols), oy = y;
   int b = inv ? fg : bg;
   int last = b ? cols - 1 : std::min(width[y], cols - 1);           /* only what is there */
   to = std::min(to, last);
   settle(true);
   if(from > to) { go(ox, oy); return; }
   go(from, oy);
   for(int i = from; i <= to; i++) print(' ');
   if(!b && width[oy] <= to) width[oy] = from - 1;
   go(ox, oy);
}

void PetsciiOut::print(unsigned char u)
{
   const unsigned char *map = cols >= 80 ? c80 : c40;
   int f = fg + (bold ? 8 : 0), b = bg;
   if(inv) { b = f & 7; f = bg; }
   Glyph g = glyph(u);
   if(g.shape) cell(g.c, map[f], g.rvs);
   else if(!b) cell(g.c, g.c == 0x20 ? -1 : map[f], false);
   else cell(g.c, map[b == 7 ? 7 : b + 8], true);                    /* a background: reversed, in its lighter colour */
}

void PetsciiOut::csi(char cmd)
{
   int p[8] = { 0 }, n = 0; bool any = false;
   for(char c : par)
   {
      if(c == ';') { if(n < 7) n++; any = true; }
      else { p[n] = std::min(p[n] * 10 + c - '0', 999); any = true; }
   }
   int one = p[0] ? p[0] : 1;
   int cx = std::min(x, cols);
   switch(cmd)
   {
      case 'm':
         for(int i = 0; i <= n; i++)
         {
            int v = any ? p[i] : 0;
            if(v == 0) { fg = 7; bg = 0; bold = inv = false; }
            else if(v == 1) bold = true;
            else if(v == 2 || v == 22) bold = false;
            else if(v == 7) inv = true;
            else if(v == 27) inv = false;
            else if(v >= 30 && v <= 37) fg = v - 30;
            else if(v == 39) fg = 7;
            else if(v >= 40 && v <= 47) bg = v - 40;
            else if(v == 49) bg = 0;
            else if(v >= 90 && v <= 97) { fg = v - 90; bold = true; }
            else if(v >= 100 && v <= 107) bg = v - 100;
            else if(v == 38 || v == 48) break;                       /* 256 colours: left as it is */
         }
         break;
      case 'H': case 'f': go(p[1] ? p[1] : 1, one); break;
      case 'G': go(one, y); break;
      case 'd': go(cx, one); break;
      case 'A': go(cx, y - one); break;
      case 'B': go(cx, y + one); break;
      case 'C': go(cx + one, y); break;
      case 'D': go(cx - one, y); break;
      case 's': sx = cx; sy = y; break;
      case 'u': go(sx, sy); break;
      case 'J':
         if(p[0] == 2) clear();
         else if(p[0] == 0)
         {
            int ox = cx, oy = y;
            eraseLine(cx, cols);
            for(int r = oy + 1; r <= rows; r++) if(width[r] || bg) { go(1, r); eraseLine(1, cols); }
            go(ox, oy);
         }
         break;
      case 'K': if(p[0] == 0) eraseLine(cx, cols); else if(p[0] == 1) eraseLine(1, cx); else if(p[0] == 2) eraseLine(1, cols); break;
      case 'n':
         if(p[0] == 6) answers += "\x1b[" + std::to_string(y) + ";" + std::to_string(cx) + "R";
         else if(p[0] == 5) answers += "\x1b[0n";
         break;
   }
}

void PetsciiOut::one(unsigned char u)
{
   if(strKind)                                             /* ESC ] ... (TAP+, sound, pictures): nothing for a Commodore */
   {
      if((u == '\\' && strEsc) || (u == 7 && strKind == ']')) strKind = 0;
      strEsc = u == 27;
      return;
   }
   if(esc == 1)
   {
      esc = 0;
      if(u == '[') { esc = 2; par.clear(); odd = false; }
      else if(strchr("]_P^X", u) && u) { strKind = u; strEsc = false; }
      else if(u == '(' || u == ')') esc = 3;
      return;
   }
   if(esc == 3) { esc = 0; return; }
   if(esc == 2)
   {
      if((u >= '0' && u <= '9') || u == ';') { if(par.size() < 60) par += char(u); return; }
      if(u >= 0x20 && u <= 0x3F) { odd = true; return; }      /* private codes, fonts */
      esc = 0;
      if(u >= 0x40 && u <= 0x7E) { if(!odd) csi(char(u)); return; }
   }
   if(u == 27) { esc = 1; if(cr) { cr = false; settle(true); go(1, y); } return; }

   if(cr)
   {
      cr = false;
      if(u == '\n')
      {
         if(edge != NONE) settle(false);                      /* already there: no empty line */
         else { o += char(0x0D); rvs = false; lineFeed(); }   /* CR also ends reverse */
         x = 1;
         return;
      }
      if(u == '\r') { cr = true; return; }
      go(1, y);
   }
   switch(u)
   {
      case '\r': cr = true; return;
      case '\n':
      {
         int ox = std::min(x, cols);
         if(edge != NONE) settle(false);
         else { o += char(0x0D); rvs = false; lineFeed(); }
         x = 1;
         go(ox, y);
         return;
      }
      case '\f': clear(); return;
      case '\b': if(x > 1) go(std::min(x, cols) - 1, y); return;
      case '\t': do print(' '); while(x <= cols && (x - 1) % 8); return;
      case 7: o += char(7); return;
   }
   if(u < 32 && !((u >= 1 && u <= 6) || (u >= 15 && u <= 17) || (u >= 24 && u <= 26) || u >= 30)) return;
   print(u);
}

std::string PetsciiOut::text(const std::string& s)
{
   o.clear();
   for(char c : s) one((unsigned char)c);
   return std::move(o);
}

std::string PetsciiOut::raw(const std::string& s)
{
   o.clear();
   if(cr) { cr = false; go(1, y); }
   if(edge != NONE) { settle(false); x = 1; }
   std::string before = std::move(o);
   o.clear();
   for(char ch : s)
   {
      unsigned char u = (unsigned char)ch;
      auto right = [&] { if(++x > cols) { x = 1; lineFeed(); } };
      if(memchr(c40, u, 16) || memchr(c80, u, 16)) { colour = u; continue; }
      switch(u)
      {
         case 0x93: x = y = 1; memset(width, 0, sizeof width); continue;
         case 0x13: x = y = 1; continue;
         case 0x11: lineFeed(); continue;
         case 0x91: if(y > 1) y--; continue;
         case 0x1D: right(); continue;
         case 0x9D: case 0x14: if(x > 1) x--; else if(y > 1) { y--; x = cols; } continue;
         case 0x0D: case 0x8D: x = 1; rvs = false; lineFeed(); continue;
         case 0x12: rvs = true; continue;
         case 0x92: rvs = false; continue;
      }
      if((u & 0x7F) < 0x20) continue;
      width[y] = std::max(width[y], x);
      right();
   }
   return before + s;
}
