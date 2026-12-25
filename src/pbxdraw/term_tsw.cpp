/*
 * term_tsw.cpp - term.h on pbxcfg's own screen (TSWIN), so the editor draws in
 * pbxcfg's window, or in the caller's terminal when pbxcfg runs over the BBS.
 *
 * Copyright (C) 2026 PB-X contributors.  GNU GPL version 2 or later.
 */
#include <cstring>
#include "tswin.hpp"

namespace {
/* the key codes of term.h, which has the same names as tswin.hpp */
enum { T_UP = 0x101, T_DOWN, T_LEFT, T_RIGHT, T_HOME, T_END, T_BACKSPACE, T_PPAGE, T_NPAGE, T_DC, T_IC, T_ESC, T_F = 0x110, T_META = 0x1000 };
int g_x, g_y;
void (*g_help)();
}

extern "C" {
void term_init(bool, int, int) { tsw_ice = true; g_help = KB.helpnow(); KB.helpfunc(NULL); tsw_cursoron(); }   /* F1 draws */
void term_restore(void)        { tsw_ice = false; KB.helpfunc(g_help); tsw_cursoroff(); }
int  term_rows(void)           { return tsw_vsize; }
int  term_cols(void)           { return tsw_hsize; }
bool term_utf8(void)           { return false; }
void term_invalidate(void)     {}

void term_put(int y, int x, int cell)
{
   if(y < 0 || x < 0 || y >= tsw_vsize || x >= tsw_hsize) return;
   int c = cell & 0xFF;
   tsw_maputc(x + 1, y + 1, ATTR((cell >> 8) & 0xFF), char(c ? c : ' '));
}
void term_puts(int y, int x, int attr, const char *s) { for(; *s; s++) term_put(y, x++, (attr << 8) | (unsigned char)*s); }
void term_fill(int y, int x, int n, int cell)         { while(n-- > 0) term_put(y, x++, cell); }
void term_cursor(int y, int x)                        { g_x = x; g_y = y; }
void term_flush(void)                                 { tsw_gotoxy(g_x + 1, g_y + 1); }

int term_getkey(void)
{
   KEY k = KB.get();
   if(k == KEY_NONE) return -1;                       /* the line or the window is gone */
   if(k == 0x1B) return T_ESC;
   if(k == 8) return T_BACKSPACE;
   if(k < 0x100) return k;
   static const struct { KEY k; int t; } map[] = {
      { KEY_UP, T_UP }, { KEY_DN, T_DOWN }, { KEY_LT, T_LEFT }, { KEY_RT, T_RIGHT }, { KEY_HOME, T_HOME }, { KEY_END, T_END },
      { KEY_PGUP, T_PPAGE }, { KEY_PGDN, T_NPAGE }, { KEY_DEL, T_DC }, { KEY_INS, T_IC },
      { KEY_ALTA, T_META | 'a' }, { KEY_ALTC, T_META | 'c' }, { KEY_ALTE, T_META | 'e' }, { KEY_ALTF, T_META | 'f' },
      { KEY_ALTH, T_META | 'h' }, { KEY_ALTL, T_META | 'l' }, { KEY_ALTN, T_META | 'n' }, { KEY_ALTO, T_META | 'o' },
      { KEY_ALTS, T_META | 's' }, { KEY_ALTU, T_META | 'u' }, { KEY_ALTX, T_META | 'x' } };
   for(auto& m : map) if(k == m.k) return m.t;
   if(k >= KEY_F1 && k <= KEY_F10)     return T_F + 1 + ((k - KEY_F1) >> 8);
   if(k >= KEY_AF1 && k <= KEY_AF10)   return T_META | (T_F + 1 + ((k - KEY_AF1) >> 8));
   if(k >= KEY_ALT1 && k <= KEY_ALT9)  return T_META | ('1' + ((k - KEY_ALT1) >> 8));
   if(k == KEY_ALT0)                   return T_META | '0';
   return 0;
}
}
