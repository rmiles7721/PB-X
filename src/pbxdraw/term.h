/*
 * term.h - PB-X pbxdraw: terminal input/output without curses
 *
 * pbxdraw runs in two places: on the sysop's own console (started from
 * pbxcfg) and online as a door, where PB-X carries its standard input
 * and output to the caller (PBX_RUN_STDIO).  Curses can't drive a pipe
 * on Windows, so this small layer writes ANSI itself and reads the
 * keys the terminal sends.
 *
 * Copyright (C) 2026 PB-X contributors.  GNU GPL version 2 or later.
 */
#ifndef PBXDRAW_TERM_H
#define PBXDRAW_TERM_H 1

#include <stdbool.h>

/* key codes above 0xFF (curses-like names, the editor came from curses) */
#define KEY_UP        0x101
#define KEY_DOWN      0x102
#define KEY_LEFT      0x103
#define KEY_RIGHT     0x104
#define KEY_HOME      0x105
#define KEY_END       0x106
#define KEY_BACKSPACE 0x107
#define KEY_PPAGE     0x108
#define KEY_NPAGE     0x109
#define KEY_DC        0x10A    /* Delete */
#define KEY_IC        0x10B    /* Insert */
#define KEY_ESC       0x10C    /* Esc pressed on its own */
#define KEY_F(n)      (0x110 + (n))
#define KEY_META(ch)  (0x1000 | (ch))   /* Alt + key (Esc, then the key) */
#define KEY_HANGUP    (-1)

void term_init(bool utf8, int rows, int cols);   /* rows/cols 0 = find out */
void term_restore(void);
int  term_rows(void);
int  term_cols(void);
bool term_utf8(void);

int  term_getkey(void);                 /* waits; KEY_HANGUP when input ends */

/* screen drawing: cells are (attr << 8) | ch, CP437 characters */
void term_put(int y, int x, int cell);  /* into the back buffer */
void term_puts(int y, int x, int attr, const char *s);
void term_fill(int y, int x, int n, int cell);
void term_cursor(int y, int x);
void term_flush(void);                  /* send only what changed */
void term_invalidate(void);             /* next flush redraws everything */

#endif
