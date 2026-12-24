/*
 * petscii.hpp - PB-X: what a Commodore (PETSCII) caller gets
 *
 * PB-X and its doors write CP437 with ANSI codes.  This turns that into
 * PETSCII for the lower-case character set: colours, a background as reverse
 * video, cursor positions as HOME and cursor keys, line and block characters.
 * It follows where the cursor is, also through PETSCII screens sent as they
 * are (raw), so a position works after one.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#ifndef PBX_PETSCII__HPP
#define PBX_PETSCII__HPP
#include <string>

class PetsciiOut
{
public:
   void init(int c, int r);
   std::string text(const std::string& s);      /* CP437 + ANSI -> PETSCII */
   std::string raw(const std::string& s);       /* PETSCII: only followed */
   std::string answers;                         /* what a terminal would answer (ESC[6n): for the keyboard */

private:
   int  cols = 40, rows = 25;
   int  x = 1, y = 1;                 /* the cursor as ANSI sees it */
   enum { NONE, HELD } edge = NONE;            /* HELD: the last column's character waits (cell()) */
   unsigned char held = 0; int heldCol = 0; bool heldRvs = false;
   bool cr = false;                   /* a CR came, maybe with LF behind it */
   int  fg = 7, bg = 0; bool bold = false, inv = false;
   int  colour = -1; bool rvs = false;         /* what the Commodore has now */
   int  sx = 1, sy = 1;
   int  esc = 0; bool odd = false; std::string par;
   int  strKind = 0; bool strEsc = false;
   int  width[64] = { 0 };            /* the last column written on each row */
   std::string o;

   void set(int c, bool r);
   void cell(unsigned char ch, int c, bool r);
   void print(unsigned char u);
   void settle(bool moving);
   void lineFeed();
   void scrolled();
   void go(int nx, int ny);
   void clear();
   void eraseLine(int from, int to);
   void csi(char cmd);
   void one(unsigned char u);
};
#endif
