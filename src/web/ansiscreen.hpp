/*
 * ansiscreen.hpp - PB-X: ANSI / pipe-code text on a page of character cells,
 * as HTML (web messages) or as a picture (pbxpng).  Code page 437.
 */
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

class AnsiScreen
{
public:
   bool colorsOnly = false;                           /* of the | codes only the colours, not |CL and |CR (what strangers wrote) */
   int height = 0;                             /* rows of the caller's screen: places count from its top, and it scrolls; 0: one long page */
   struct Cell { uint8_t ch = ' '; uint32_t fg = 0xAAAAAA, bg = 0; };

   explicit AnsiScreen(int columns = 80, bool pipeCodes = true, int maxRows = 1000);
   void feed(const std::string& s);            /* stops at Ctrl-Z (a SAUCE record) */
   void ice(bool on) { iceMode = on; }         /* blinking = bright background */
   int  columns() const { return cols; }
   int  rows() const { return int(page.size()); }   /* up to the last line used */
   int  cursorRow() const { return y; }
   int  cursorCol() const { return x < cols ? x : cols - 1; }
   int  topRow() const { return top; }         /* with a height: the first row still on the screen */
   bool iceOn() const { return iceMode; }
   int  attrib() const;                        /* the colour now, as on a PC: background * 16 + text, 128 = blinking */
   int  lastRow() const;                       /* the last line with something on it, + 1 */
   const Cell& at(int row, int col) const { return page[size_t(row)][size_t(col)]; }

   /* rows [from, to) as lines of <span>s, or as a PNG (scale 1, 2, 3 ...) */
   std::string html(int from, int to) const;
   std::string png(int from, int to, int scale) const;

private:
   int cols, maxr;
   bool pipes, iceMode = false;
   std::vector<std::vector<Cell>> page;
   int x = 0, y = 0, sx = 0, sy = 0, top = 0;
   int fg = 7, bg = 0;
   bool bold = false, blink = false, rev = false;
   int64_t fgRgb = -1, bgRgb = -1;
   int state = 0;
   std::string args, pend;
   bool ended = false;

   void put(uint8_t c);
   void need(int row);
   void newRow();
   int  low() const { return height ? std::min(top + height, maxr) - 1 : maxr - 1; }
   void csi(char cmd, const std::string& a);
   uint32_t color(bool back) const;
};

std::string cp437_to_utf8_web(const std::string& s);
std::string utf8_to_cp437_web(const std::string& s);    /* characters it doesn't have: ? or the nearest */
std::string html_escape(const std::string& s);
