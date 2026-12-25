/*
 * Copyright (C) 2002-2004  Pekka Enberg <penberg@iki.fi>
 * Copyright (C) 2026 PB-X contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */
/*
 * ansi-esc.c - reading and writing .ANS files
 *
 * PB-X: New Draw's reader stopped (error/assert) on common things in BBS
 * art - ESC[K, ESC[5m blink, ESC[H with no numbers, control characters,
 * lines past 80 columns, SAUCE.  It now skips what it doesn't know, keeps
 * blink (= bright background), and stops at ^Z (where SAUCE starts).
 * The writer ends lines with CR LF and starts each with a colour reset.
 */
#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ansi-esc.h"
#include "edit-buffer.h"

struct ans_ctx {
	unsigned long line, col;
	unsigned long saved_line, saved_col;
	int bold, blink, fg, bg;
};

static void put(struct edit_buffer *buf, struct ans_ctx *c, int ch)
{
	if (c->col >= buf->width) {
		c->col = 0;
		c->line++;
	}
	if (c->line >= buf->height)
		return;
	int fg = c->fg + (c->bold ? 8 : 0);
	int bg = c->bg + (c->blink ? 8 : 0);
	edit_buffer_put(buf, c->col, c->line, CHAR_ATTR_TO_INT(COLOR_ATTR(fg, bg), ch));
	c->col++;
}

static int nums(const char *p, int *v, int max)
{
	int n = 0;
	for (;;) {
		if (n < max)
			v[n] = isdigit((unsigned char)*p) ? atoi(p) : -1;   /* -1 = left out */
		n++;
		while (isdigit((unsigned char)*p))
			p++;
		if (*p != ';')
			break;
		p++;
	}
	return n > max ? max : n;
}

static void sgr(struct ans_ctx *c, const char *p)
{
	static const int dos[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };   /* ANSI -> DOS order */
	int v[16];
	int n = nums(p, v, 16);
	for (int i = 0; i < n; i++) {
		int a = v[i] < 0 ? 0 : v[i];
		if (a == 0) { c->bold = c->blink = 0; c->fg = 7; c->bg = 0; }
		else if (a == 1) c->bold = 1;
		else if (a == 5 || a == 6) c->blink = 1;
		else if (a == 22) c->bold = 0;
		else if (a == 25) c->blink = 0;
		else if (a >= 30 && a <= 37) c->fg = dos[a - 30];
		else if (a == 39) c->fg = 7;
		else if (a >= 40 && a <= 47) c->bg = dos[a - 40];
		else if (a == 49) c->bg = 0;
		else if (a >= 90 && a <= 97) { c->fg = dos[a - 90]; c->bold = 1; }
		else if (a >= 100 && a <= 107) { c->bg = dos[a - 100]; c->blink = 1; }
		/* anything else (underline, reverse, 256 colours): skipped */
	}
}

void ans_read(FILE *in, struct edit_buffer *buf)
{
	struct ans_options o = { false, ANS_ANSI, true, 0 };
	ans_read_as(in, buf, &o);
}

/* found->clear and ->type: what the file looks like */
void ans_read_as(FILE *in, struct edit_buffer *buf, struct ans_options *found)
{
	bool pipes = false, escs = false;
	int back[2], nback = 0;
#define NEXT() (nback ? back[--nback] : fgetc(in))
	struct ans_ctx c = { 0, 0, 0, 0, 0, 0, 7, 0 };
	int ch;

	while ((ch = NEXT()) != EOF && ch != 26) {
		if (ch == 27) {
			if ((ch = NEXT()) != '[') {
				if (ch == EOF || ch == 26)
					break;
				continue;               /* not CSI: drop it */
			}
			char p[64];
			int n = 0;
			while ((ch = NEXT()) != EOF && (isdigit(ch) || ch == ';' || ch == '?' || ch == '='))
				if (n < 63)
					p[n++] = (char)ch;
			p[n] = 0;
			if (ch == EOF || ch == 26)
				break;
			const char *q = (p[0] == '?' || p[0] == '=') ? p + 1 : p;
			int v[2];
			int k = nums(q, v, 2);
			int a = (k > 0 && v[0] > 0) ? v[0] : 1;
			switch (ch) {
			case 'H': case 'f':
				c.line = (k > 0 && v[0] > 0 ? v[0] : 1) - 1;
				c.col  = (k > 1 && v[1] > 0 ? v[1] : 1) - 1;
				break;
			case 'A': c.line = c.line > (unsigned long)a ? c.line - a : 0; break;
			case 'B': c.line += a; break;
			case 'C': c.col += a; if (c.col > buf->width) c.col = buf->width; break;
			case 'D': c.col = c.col > (unsigned long)a ? c.col - a : 0; break;
			case 's': c.saved_line = c.line; c.saved_col = c.col; break;
			case 'u': c.line = c.saved_line; c.col = c.saved_col; break;
			case 'J':
				if (k > 0 && v[0] == 2) {
					found->clear = true;
					edit_buffer_clear(buf);
					c.line = c.col = 0;
				}
				break;
			case 'm': sgr(&c, q); escs = true; break;
			default: break;                 /* K, h, l, n, t ...: nothing to draw */
			}
			continue;
		}
		if (ch == 10) { c.line++; c.col = 0; continue; }
		if (ch == 13) { c.col = 0; continue; }
		if (ch == 9)  { do put(buf, &c, ' '); while (c.col % 8); continue; }
		if (ch == 12) { edit_buffer_clear(buf); c.line = c.col = 0; continue; }
		if (ch == '|') {                        /* |00-|31 colours, |CL */
			int a = NEXT(), b = a == EOF ? EOF : NEXT();
			if (a >= '0' && a <= '3' && b >= '0' && b <= '9' && (a - '0') * 10 + b - '0' < 32) {
				int v = (a - '0') * 10 + b - '0';
				if (v < 16) { c.fg = v & 7; c.bold = v > 7; }
				else        { c.bg = v & 7; c.blink = v > 23; }
				pipes = true;
				continue;
			}
			if (a == 'C' && b == 'L') {
				edit_buffer_clear(buf);
				c.line = c.col = 0;
				found->clear = pipes = true;
				continue;
			}
			back[0] = b; back[1] = a; nback = 2;    /* just a | : read on after it */
		}
		put(buf, &c, ch);
	}
	if (pipes && !escs)
		found->type = ANS_PIPE;
}

#undef NEXT

void ans_write(FILE *out, struct edit_buffer *buf)
{
	struct ans_options o = { false, ANS_ANSI, true, 0 };
	ans_write_as(out, buf, &o);
}

/* text into the line; a line of ANSI that gets too long is broken: the cursor
   goes back up to where it was */
static int emit(FILE *out, const char *s, int used, int limit, unsigned long col)
{
	int n = (int)strlen(s);
	if (limit && used + n + 1 > limit) {
		used = fprintf(out, "\r\n\x1B[A") - 2;
		if (col)
			used += fprintf(out, "\x1B[%luC", col);
	}
	fputs(s, out);
	return used + n;
}

void ans_write_as(FILE *out, struct edit_buffer *buf, const struct ans_options *how)
{
	unsigned long x, y, end = buf->max_height;
	/* blank lines at the end stay out */
	while (end > 0) {
		for (x = 0; x < buf->width && edit_buffer_get(buf, x, end - 1) == 0x0720; x++)
			;
		if (x < buf->width)
			break;
		end--;
	}
	bool ansi = how->type == ANS_ANSI, pipe = how->type == ANS_PIPE;
	if (how->clear)
		fputs(ansi ? "\x1B[0m\x1B[2J\x1B[H" : pipe ? "|CL" : "", out);
	int used = how->clear && ansi ? 11 : 0, pfg = -1, pbg = -1;
	for (y = 0; y < end; y++) {
		/* leave off blank cells (grey on black spaces) at the end of a line */
		unsigned long w = buf->width;
		while (w > 0 && edit_buffer_get(buf, w - 1, y) == 0x0720)
			w--;
		int prev = -1;
		for (x = 0; x < w; x++) {
			int cell = edit_buffer_get(buf, x, y);
			int attr = (cell >> 8) & 0xFF;
			char s[40] = "";
			if (ansi && attr != prev) {
				static const int col[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };   /* DOS -> ANSI order */
				snprintf(s, sizeof s, "\x1B[0;%s%s3%d;4%dm", (attr & 0x08) ? "1;" : "", (attr & 0x80) ? "5;" : "",
				         col[attr & 7], col[(attr >> 4) & 7]);
			}
			if (pipe) {
				if ((attr & 15) != pfg)
					sprintf(s, "|%02d", pfg = attr & 15);
				if ((attr >> 4) != pbg)
					sprintf(s + strlen(s), "|%02d", 16 + (pbg = attr >> 4));
			}
			prev = attr;
			int ch = cell & 0xFF;
			/* characters that move the cursor would spoil the picture */
			if (ch == 0 || ch == 7 || ch == 8 || ch == 9 || ch == 10 ||
			    ch == 12 || ch == 13 || ch == 26 || ch == 27)
				ch = ' ';
			size_t l = strlen(s);
			s[l] = (char)ch;
			s[l + 1] = 0;
			used = emit(out, s, used, ansi ? how->line : 0, x);
		}
		if (ansi)
			fputs("\x1B[0m", out);
		if (pipe && w && pbg > 0)
			fprintf(out, "|%02d", 16 + (pbg = 0));  /* the rest of the line stays black */
		if (y + 1 < end || how->crlf)
			fputs("\r\n", out);
		used = 0;
	}
}
