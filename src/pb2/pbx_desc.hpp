/*
 * pbx_desc.hpp - colours in file descriptions (FILE_ID.DIZ)
 *
 * A description may have ANSI (as drawn: cursor movement too), the pipe
 * colour codes |00 to |23 and PCBoard's @X codes.  A picture without line ends
 * has its width in the SAUCE record.  In the file lists it is kept with pipe codes.
 * It is a stranger's text: only colours ever reach the caller, no other
 * display code and no other escape sequence.
 */
#pragma once
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

/* a pipe colour code at s[i]: 0..23, else -1 */
inline int
pbx_desc_pipe(const std::string& s, size_t i)
{
   if(s[i] != '|' || i + 2 >= s.size() || s[i + 1] < '0' || s[i + 1] > '2' || s[i + 2] < '0' || s[i + 2] > '9') return -1;
   int n = (s[i + 1] - '0') * 10 + s[i + 2] - '0';
   return n < 24 ? n : -1;
}

/* how long the part is that a file list may have before the description: "MM-DD-YYYY  size [n] ", "size [n] "
   or "[n] " (n = how often it was taken).  0 without the [n]: then it is all description.  count = n, or -1 */
inline size_t
pbx_desc_front(const std::string& d, int *count = nullptr)
{
   auto digits = [&](size_t i) { while(i < d.size() && d[i] >= '0' && d[i] <= '9') i++; return i; };
   auto blanks = [&](size_t i) { while(i < d.size() && (d[i] == ' ' || d[i] == '\t')) i++; return i; };
   if(count) *count = -1;
   size_t i = 0, e;
   if(digits(0) == 2 && d[2] == '-' && digits(3) == 5 && d[5] == '-' && digits(6) == 10 && blanks(10) > 10) i = blanks(10);
   if((e = digits(i)) > i && blanks(e) > e) i = blanks(e);
   if(i >= d.size() || d[i] != '[' || (e = digits(i + 1)) == i + 1 || e >= d.size() || d[e] != ']') return 0;
   if(count) *count = atoi(d.c_str() + i + 1);
   return blanks(e + 1);
}

struct PbxDescColour                       /* a colour that ANSI and pipe codes change */
{
   int fg = 7, bg = 0;
   void pipe(int n) { if(n < 16) fg = n; else bg = n - 16; }
   void sgr(const std::string& p)          /* the numbers of ESC[...m */
   {
      static const int c[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };
      size_t i = 0;
      do
      {
         size_t e = p.find(';', i);
         int n = atoi(p.substr(i, e == std::string::npos ? e : e - i).c_str());
         if(n == 0) { fg = 7; bg = 0; }
         else if(n == 1) fg |= 8;
         else if(n == 22) fg &= 7;
         else if(n == 7) { int f = fg & 7; fg = bg; bg = f; }
         else if(n >= 30 && n <= 37) fg = (fg & 8) | c[n - 30];
         else if(n >= 40 && n <= 47) bg = c[n - 40];
         else if(n >= 90 && n <= 97) fg = 8 | c[n - 90];
         i = e == std::string::npos ? e : e + 1;
      } while(i != std::string::npos);
   }
   std::string ansi() const
   {
      static const int c[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };
      char b[24];
      snprintf(b, sizeof b, "\x1b[0;%s3%d;4%dm", fg & 8 ? "1;" : "", c[fg & 7], c[bg & 7]);
      return b;
   }
   bool operator==(const PbxDescColour& o) const { return fg == o.fg && bg == o.bg; }
};

/* the escape sequence at s[i] (an ESC): its end, its numbers, its letter (0 = not a CSI sequence) */
inline size_t
pbx_desc_esc(const std::string& s, size_t i, std::string& num, char& fin)
{
   num.clear(); fin = 0;
   if(i + 1 >= s.size() || s[i + 1] != '[') return i + 1;
   size_t k = i + 2;
   while(k < s.size() && (unsigned char)s[k] >= 0x20 && (unsigned char)s[k] < 0x40) num += s[k++];
   if(k < s.size()) fin = s[k++];
   return k;
}

/* without its codes and control characters */
inline std::string
pbx_desc_plain(const std::string& s)
{
   std::string o, num;
   char fin;
   for(size_t i = 0; i < s.size(); )
   {
      if(s[i] == 27) { i = pbx_desc_esc(s, i, num, fin); continue; }
      if(pbx_desc_pipe(s, i) >= 0) { i += 3; continue; }
      if((unsigned char)s[i] >= 32 && s[i] != 127) o += s[i];
      i++;
   }
   return o;
}

inline bool
pbx_desc_coloured(const std::string& s)
{
   for(size_t i = 0; i < s.size(); i++) if(s[i] == 27 || pbx_desc_pipe(s, i) >= 0) return true;
   return false;
}

/* a line of a list, ready for an ANSI caller, in pieces of at most width
   characters (broken at spaces); nothing but text and colours */
inline std::vector<std::string>
pbx_desc_show(const std::string& s, size_t width)
{
   std::vector<std::string> v;
   std::string line, num;
   PbxDescColour col;
   size_t len = 0, brk = 0, brkLen = 0;
   PbxDescColour brkCol;
   bool set = false, brkSet = false;
   char fin;
   for(size_t i = 0; i < s.size(); )
   {
      int p;
      if(s[i] == 27)
      {
         i = pbx_desc_esc(s, i, num, fin);
         if(fin == 'm') { col.sgr(num); line += col.ansi(); set = true; }
         continue;
      }
      if((p = pbx_desc_pipe(s, i)) >= 0) { col.pipe(p); line += col.ansi(); set = true; i += 3; continue; }
      unsigned char c = (unsigned char)s[i++];
      if(c < 32 || c == 127) continue;
      if(len >= width)
      {
         if(c == ' ') { v.push_back(line); line = set ? col.ansi() : ""; len = 0; brk = 0; continue; }
         if(brk)
         {
            std::string rest = line.substr(brk);
            v.push_back(line.substr(0, brk));
            line = (brkSet ? brkCol.ansi() : "") + rest;
            len -= brkLen;
         }
         else { v.push_back(line); line = set ? col.ansi() : ""; len = 0; }
         brk = 0;
      }
      line += char(c);
      len++;
      if(c == ' ') { brk = line.size(); brkLen = len; brkCol = col; brkSet = set; }
   }
   v.push_back(line);
   return v;
}

/* a FILE_ID.DIZ as drawn -> lines with pipe codes, at most width characters
   and maxLines lines; no empty lines at the ends, one at a time between */
inline std::vector<std::string>
pbx_desc_lines(const std::string& t0, size_t maxLines, size_t width)
{
   std::string t = t0;
   struct Cell { char c = ' '; PbxDescColour a; };
   std::vector<std::vector<Cell>> scr;
   PbxDescColour col;
   size_t x = 0, y = 0, sx = 0, sy = 0;
   const size_t W = 160, H = 400;
   size_t wrap = W, sa = t.rfind("SAUCE00");
   if(sa != std::string::npos && sa + 98 <= t.size())
   {
      size_t n = (unsigned char)t[sa + 96] + 256 * (unsigned char)t[sa + 97];
      if((unsigned char)t[sa + 94] == 1 && n >= 20 && n < W) wrap = n;          /* 1 = a text file, n = its width */
      t.resize(sa);
   }
   auto hex = [](char h) { return h >= '0' && h <= '9' ? h - '0' : h >= 'A' && h <= 'F' ? h - 'A' + 10 : h >= 'a' && h <= 'f' ? h - 'a' + 10 : -1; };
   auto put = [&](char c) {
      if(x >= wrap) { x = 0; y++; }
      if(x >= W || y >= H) return;
      if(scr.size() <= y) scr.resize(y + 1);
      if(scr[y].size() <= x) scr[y].resize(x + 1);
      scr[y][x].c = c; scr[y][x].a = col;
      x++;
   };
   std::string num;
   char fin;
   for(size_t i = 0; i < t.size(); )
   {
      unsigned char c = (unsigned char)t[i];
      int p;
      if(c == 26 || !c) break;
      if(c == 27)
      {
         i = pbx_desc_esc(t, i, num, fin);
         size_t a = size_t(atoi(num.c_str())), b = num.find(';') == std::string::npos ? 0 : size_t(atoi(num.c_str() + num.find(';') + 1));
         if(a > 999) a = 999;
         if(b > 999) b = 999;
         size_t n = a ? a : 1;
         switch(fin)
         {
            case 'm': col.sgr(num); break;
            case 'C': x += n; break;
            case 'D': x = x > n ? x - n : 0; break;
            case 'A': y = y > n ? y - n : 0; break;
            case 'B': y += n; break;
            case 'H': case 'f': y = n - 1; x = b ? b - 1 : 0; break;
            case 'J': if(a == 2) { scr.clear(); x = y = 0; } break;
            case 's': sx = x; sy = y; break;
            case 'u': x = sx; y = sy; break;
         }
         continue;
      }
      if((p = pbx_desc_pipe(t, i)) >= 0) { col.pipe(p); i += 3; continue; }
      if(c == '@' && i + 3 < t.size() && (t[i + 1] == 'X' || t[i + 1] == 'x') && hex(t[i + 2]) >= 0 && hex(t[i + 3]) >= 0)
      {
         col.bg = hex(t[i + 2]) & 7; col.fg = hex(t[i + 3]);
         i += 4;
         continue;
      }
      i++;
      if(c == '\n') { y++; x = 0; }
      else if(c == '\r') x = 0;
      else if(c == '\t') put(' ');
      else if(c >= 32 && c != 127) put(char(c));
   }
   /* wider than fits: without the empty columns all lines have on the left */
   size_t wide = 0, left = W;
   for(auto& row : scr)
   {
      size_t n = row.size(), k = 0;
      while(n && row[n - 1].c == ' ' && !row[n - 1].a.bg) n--;
      while(k < n && row[k].c == ' ' && !row[k].a.bg) k++;
      if(n > wide) wide = n;
      if(n && k < left) left = k;
   }
   if(wide > width && left && left < W)
      for(auto& row : scr) row.erase(row.begin(), row.begin() + long(left < row.size() ? left : row.size()));
   std::vector<std::string> v;
   for(auto& row : scr)
   {
      size_t n = row.size();
      while(n && row[n - 1].c == ' ' && !row[n - 1].a.bg) n--;
      if(n > width) n = width;
      if(!n) { if(!v.empty() && !v.back().empty() && v.size() < maxLines) v.push_back(""); continue; }
      if(v.size() >= maxLines) break;
      std::string o;
      PbxDescColour cur;
      if(row[0].c == ' ') o = "|07";                      /* the lists drop spaces after the "|" that starts a line */
      for(size_t k = 0; k < n; k++)
      {
         const Cell& e = row[k];
         char b[16];
         bool fgSeen = e.c != ' ';
         if(e.a.bg != cur.bg) { snprintf(b, sizeof b, "|%02d", 16 + e.a.bg); o += b; cur.bg = e.a.bg; }
         if(fgSeen && e.a.fg != cur.fg) { snprintf(b, sizeof b, "|%02d", e.a.fg); o += b; cur.fg = e.a.fg; }
         o += e.c;
      }
      v.push_back(o.size() > 440 ? pbx_desc_plain(o) : o);     /* the lists read lines of 499 */
   }
   while(!v.empty() && v.back().empty()) v.pop_back();
   return v;
}
