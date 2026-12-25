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
 * pbxdraw.c - PB-X ANSI editor (sysop only)
 *
 * Based on New Draw by Pekka Enberg (GPL 2 or later,
 * https://github.com/andre-st/newdraw), a TheDraw-like ANSI editor.
 * PB-X changes:
 *   - no curses: term.c draws the screen with ANSI and reads the keys
 *     itself, so it works on the sysop's console (from pbxcfg) and
 *     online, where PB-X carries stdin/stdout to the caller;
 *   - TheDraw fonts (.TDF, outline/block/colour, files with several
 *     fonts), outline styles;
 *   - load, help, colour picker, Enter/Delete/Insert, ask before
 *     quitting with changes;
 *   - the .ANS reader takes ordinary BBS art (see ansi-esc.c).
 *
 * usage: pbxdraw [-c cols] [-r rows] [-W width] [-L lines] [-u|-8]
 *                [-d artdir] [-t fontdir] [file]
 *   -c/-r  screen size (default: find out, else 80 x 24)
 *   -W/-L  picture size (default 80 x 1000)
 *   -u     UTF-8 output (Linux terminals), -8 CP437 (BBS callers)
 *   -d     folder for loading/saving pictures, -t folder of .TDF fonts
 */
#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#  include <windows.h>
#else
#  include <dirent.h>
#  include <unistd.h>
#endif

#include "ansi-esc.h"
#include "bin-file.h"
#include "edit-buffer.h"
#include "error.h"
#include "tdf.h"
#include "term.h"

#define PBXDRAW_VERSION "1.1"

/* the character sets of Mystic's ANSI editor, a to m */
#define SETS 13
static const unsigned char highascii_sets[SETS][10] = {
	{ 218, 191, 192, 217, 196, 179, 195, 180, 193, 194 },
	{ 201, 187, 200, 188, 205, 186, 204, 185, 202, 203 },
	{ 213, 184, 212, 190, 205, 179, 198, 181, 207, 209 },
	{ 214, 183, 211, 189, 196, 186, 199, 182, 208, 210 },
	{ 197, 206, 216, 215, 232, 233, 155, 156, 153, 239 },
	{ 176, 177, 178, 219, 223, 220, 221, 222, 254, 250 },
	{ 174, 175, 242, 243, 169, 170, 253, 246, 171, 172 },
	{ 227, 241, 244, 245, 234, 157, 228, 248, 251, 252 },
	{ 224, 225, 226, 229, 230, 231, 235, 236, 237, 238 },
	{ 128, 135, 165, 164, 152, 159, 247, 249, 173, 168 },
	{ 131, 132, 133, 160, 166, 134, 142, 143, 145, 146 },
	{ 136, 137, 138, 130, 144, 140, 139, 141, 161, 158 },
	{ 147, 148, 149, 162, 167, 150, 129, 151, 163, 154 }
};

static int  selected_set = 5;
static int  fg = 7, bg = 0;               /* bg 8-15 = blink/ice */
static bool changed = false;
static bool insert_mode = false;
static bool glyph_keys = false;           /* the number keys draw too */
static struct ans_options save_as;        /* how the file is written */
/* lines cut with ^K, for ^U */
static unsigned int *cut_buf = NULL;
static int  cut_lines = 0;
static bool cut_more = false;             /* the last key was ^K too: add to them */
static char artdir[1024] = "";
static char fontdir[1024] = "";
static char message[128] = "";

/* view: cursor on screen + top-left corner of the picture shown */
static int cy = 0, cx = 0;
static unsigned long top = 0, left = 0;
static int view_h, view_w;

/* TheDraw font typing */
static struct tdf_font font;
static bool font_loaded = false, font_mode = false;
static int  font_style = 0;
static int  font_x0 = 0;                   /* where Enter goes back to */
static char font_label[64] = "";

static int attr_now(void) { return (bg << 4) | fg; }

/* ---- small helpers ---- */

static void path_join(char *out, size_t n, const char *dir, const char *name)
{
	if (!dir[0] || strchr(name, '/') || strchr(name, '\\') ||
	    (name[0] && name[1] == ':')) {
		snprintf(out, n, "%s", name);
		return;
	}
	size_t l = strlen(dir);
	bool sep = l && (dir[l - 1] == '/' || dir[l - 1] == '\\');
#ifdef _WIN32
	snprintf(out, n, "%s%s%s", dir, sep ? "" : "\\", name);
#else
	snprintf(out, n, "%s%s%s", dir, sep ? "" : "/", name);
#endif
}

static bool has_ext(const char *name, const char *exts)
{
	const char *dot = strrchr(name, '.');
	if (!dot)
		return false;
	char e[16];
	size_t i;
	for (i = 0; dot[i] && i < 15; i++)
		e[i] = (char)toupper((unsigned char)dot[i]);
	e[i] = 0;
	/* exts: ".ANS.ASC.BIN." style list */
	char pat[20];
	snprintf(pat, sizeof pat, "%s.", e);
	return strstr(exts, pat) != NULL;
}

static int cmpstr(const void *a, const void *b)
{
	return strcmp(*(char * const *)a, *(char * const *)b);
}

/* file names in dir with one of the extensions; sorted, caller frees */
static int list_dir(const char *dir, const char *exts, char ***out)
{
	int n = 0, cap = 64;
	char **v = malloc(cap * sizeof *v);
#ifdef _WIN32
	char pat[1100];
	path_join(pat, sizeof pat, dir[0] ? dir : ".", "*");
	WIN32_FIND_DATAA fd;
	HANDLE h = FindFirstFileA(pat, &fd);
	if (h != INVALID_HANDLE_VALUE) {
		do {
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				continue;
			if (!has_ext(fd.cFileName, exts))
				continue;
			if (n == cap)
				v = realloc(v, (cap *= 2) * sizeof *v);
			v[n++] = strdup(fd.cFileName);
		} while (FindNextFileA(h, &fd));
		FindClose(h);
	}
#else
	DIR *d = opendir(dir[0] ? dir : ".");
	if (d) {
		struct dirent *e;
		while ((e = readdir(d))) {
			if (e->d_name[0] == '.' || !has_ext(e->d_name, exts))
				continue;
			if (n == cap)
				v = realloc(v, (cap *= 2) * sizeof *v);
			v[n++] = strdup(e->d_name);
		}
		closedir(d);
	}
#endif
	qsort(v, n, sizeof *v, cmpstr);
	*out = v;
	return n;
}

static void free_list(char **v, int n)
{
	for (int i = 0; i < n; i++)
		free(v[i]);
	free(v);
}

/* ---- drawing ---- */

static int  sel_x = -1, sel_y = -1;       /* a block starts here (^B) */
static struct { int w, h; unsigned int *cell; } ghost;   /* a block that is being put down */

static bool in_block(long x, long y)
{
	if (sel_x < 0)
		return false;
	long ex = left + cx, ey = top + cy;
	return x >= (sel_x < ex ? sel_x : ex) && x <= (sel_x > ex ? sel_x : ex) &&
	       y >= (sel_y < ey ? sel_y : ey) && y <= (sel_y > ey ? sel_y : ey);
}

static long last_line(struct edit_buffer *buf)
{
	for (long y = (long)buf->height - 1; y >= 0; y--)
		for (unsigned long x = 0; x < buf->width; x++)
			if (edit_buffer_get(buf, x, y) != 0x0720)
				return y;
	return -1;
}

static void draw_glyph_bar(int y, int x)
{
	for (int i = 0; i < 10; i++) {
		term_puts(y, x, 0x70, i == 0 && !glyph_keys ? "F1" : i == 0 ? " 1" : i == 9 ? " 0" : (char[]){ ' ', (char)('1' + i), 0 });
		term_put(y, x + 2, 0x7F00 | highascii_sets[selected_set][i]);
		x += 3;
	}
}

static void draw_picture(struct edit_buffer *buf, const char *status)
{
	long end = last_line(buf) + 1;
	if ((long)(top + cy) >= end)
		end = top + cy + 1;
	for (int y = 0; y < view_h; y++) {
		for (int x = 0; x < term_cols(); x++) {
			unsigned long by = top + y, bx = left + x;
			int cell = 0x0720;
			if (x < view_w && by < buf->height && bx < buf->width) {
				cell = edit_buffer_get(buf, bx, by);
				if (ghost.cell && x >= cx && x < cx + ghost.w && y >= cy && y < cy + ghost.h)
					cell = ghost.cell[(y - cy) * ghost.w + x - cx];
				if (in_block(bx, by))
					cell = 0x5F00 | (cell & 0xFF);
			} else if (x >= view_w)
				cell = 0x08B0;              /* past the picture's right edge */
			term_put(y + 1, x, cell);
		}
		if ((long)(top + y) == end)
			term_puts(y + 1, (view_w < 80 ? view_w : 80) / 2 - 4, 0x08, "(EOF)");
	}
	/* the status line is at the top, as in Mystic */
	term_fill(0, 0, term_cols(), 0x0720);
	char s[200];
	if (message[0]) {
		term_fill(0, 0, term_cols(), 0x4F20);
		term_puts(0, 1, 0x4F, message);
		message[0] = 0;
	} else if (status) {
		int x = (term_cols() - (int)strlen(status)) / 2;
		for (const char *p = status; *p; p++) {
			static bool hi;
			if (*p == '[') { hi = true; term_put(0, x++, 0x0E00 | '['); continue; }
			if (*p == ']') { hi = false; }
			term_put(0, x++, (hi ? 0x0F00 : 0x0E00) | (unsigned char)*p);
		}
	} else {
		term_puts(0, 0, 0x08, "[X:     Y:     ]      [   ] [      ]    <  /    >");
		snprintf(s, sizeof s, "%lu", left + cx + 1);
		term_puts(0, 1, 0x0F, "X"); term_puts(0, 3, 0x07, s);
		snprintf(s, sizeof s, "%lu", top + cy + 1);
		term_puts(0, 8, 0x0F, "Y"); term_puts(0, 10, 0x07, s);
		if (changed)
			term_put(0, 14, 0x0E2A);
		term_puts(0, 17, attr_now(), "ATTR");
		term_puts(0, 23, 0x07, insert_mode ? "INS" : "OVR");
		term_puts(0, 29, 0x07, font_mode ? "FONT  " : glyph_keys ? "GLYPHS" : "NORMAL");
		term_puts(0, 41, 0x07, "^Z");
		term_puts(0, 44, 0x0F, "Help");
		if (font_mode) {
			snprintf(s, sizeof s, "%.27s", font_label);
			term_puts(0, 52, 0x0E, s);
		} else
			draw_glyph_bar(0, 50);
	}
}

static void draw_status(struct edit_buffer *buf, const char *status)
{
	draw_picture(buf, status);
	term_cursor(cy + 1, cx);
	term_flush();
}

static void draw(struct edit_buffer *buf) { draw_status(buf, NULL); }

/* a double box with a title */
static void box(int y0, int x0, int h, int w, const char *title)
{
	for (int y = 0; y < h; y++) {
		term_fill(y0 + y, x0, w, 0x0720);
		term_put(y0 + y, x0, 0x08BA);
		term_put(y0 + y, x0 + w - 1, 0x08BA);
	}
	term_fill(y0, x0, w, 0x08CD);
	term_fill(y0 + h - 1, x0, w, 0x08CD);
	term_put(y0, x0, 0x08C9);
	term_put(y0, x0 + w - 1, 0x08BB);
	term_put(y0 + h - 1, x0, 0x08C8);
	term_put(y0 + h - 1, x0 + w - 1, 0x08BC);
	term_puts(y0, x0 + (w - (int)strlen(title)) / 2, 0x5F, title);
}

/* one-line question on the status line; returns false on Esc/hang-up */
static bool ask(const char *prompt, char *ans, int max)
{
	int len = (int)strlen(ans);
	for (;;) {
		int sy = 0;
		term_fill(sy, 0, term_cols(), 0x1F20);
		term_puts(sy, 1, 0x1E, prompt);
		int x = 2 + (int)strlen(prompt);
		int room = term_cols() - x - 1;
		const char *shown = len > room ? ans + len - room : ans;
		term_puts(sy, x, 0x1F, shown);
		term_cursor(sy, x + (int)strlen(shown));
		term_flush();
		int k = term_getkey();
		if (k == KEY_HANGUP || k == KEY_ESC)
			return false;
		if (k == 13)
			return true;
		if (k == KEY_BACKSPACE) {
			if (len)
				ans[--len] = 0;
		} else if (k >= 32 && k < 256 && len < max - 1) {
			ans[len++] = (char)k;
			ans[len] = 0;
		}
	}
}

static int ask_key(const char *prompt)
{
	int sy = 0;
	term_fill(sy, 0, term_cols(), 0x1F20);
	term_puts(sy, 1, 0x1E, prompt);
	term_cursor(sy, 2 + (int)strlen(prompt));
	term_flush();
	return term_getkey();
}

/* pick one line from a list; -1 = Esc */
static int pick(const char *title, char **items, int n)
{
	if (n <= 0)
		return -1;
	int h = term_rows() - 4, w = 0;
	if (h > n)
		h = n;
	for (int i = 0; i < n; i++)
		if ((int)strlen(items[i]) > w)
			w = (int)strlen(items[i]);
	if (w < (int)strlen(title) + 2)
		w = (int)strlen(title) + 2;
	if (w > term_cols() - 4)
		w = term_cols() - 4;
	int x0 = (term_cols() - w - 2) / 2, y0 = (term_rows() - h - 2) / 2;
	int sel = 0, first = 0;
	for (;;) {
		if (sel < first)
			first = sel;
		if (sel >= first + h)
			first = sel - h + 1;
		term_fill(y0, x0, w + 2, 0x1FCD);
		term_put(y0, x0, 0x1FC9);
		term_put(y0, x0 + w + 1, 0x1FBB);
		term_puts(y0, x0 + 2, 0x1E, title);
		for (int i = 0; i < h; i++) {
			int a = (first + i == sel) ? 0x70 : 0x1F;
			term_put(y0 + 1 + i, x0, 0x1FBA);
			term_fill(y0 + 1 + i, x0 + 1, w, (a << 8) | ' ');
			char line[256];
			snprintf(line, sizeof line, "%-.*s", w, items[first + i]);
			term_puts(y0 + 1 + i, x0 + 1, a, line);
			term_put(y0 + 1 + i, x0 + w + 1, 0x1FBA);
		}
		term_fill(y0 + h + 1, x0, w + 2, 0x1FCD);
		term_put(y0 + h + 1, x0, 0x1FC8);
		term_put(y0 + h + 1, x0 + w + 1, 0x1FBC);
		term_cursor(y0 + 1 + sel - first, x0 + 1);
		term_flush();
		int k = term_getkey();
		switch (k) {
		case KEY_UP:    if (sel > 0) sel--; break;
		case KEY_DOWN:  if (sel < n - 1) sel++; break;
		case KEY_PPAGE: sel = sel > h ? sel - h : 0; break;
		case KEY_NPAGE: sel = sel + h < n ? sel + h : n - 1; break;
		case KEY_HOME:  sel = 0; break;
		case KEY_END:   sel = n - 1; break;
		case 13:        return sel;
		case KEY_ESC: case KEY_HANGUP: return -1;
		default:
			/* first letter jumps */
			if (k > 32 && k < 127) {
				for (int i = 1; i <= n; i++) {
					int j = (sel + i) % n;
					if (toupper((unsigned char)items[j][0]) == toupper(k)) {
						sel = j;
						break;
					}
				}
			}
		}
	}
}

/* ---- cursor ---- */

static void move_up(struct edit_buffer *buf)
{
	(void)buf;
	if (cy > 0) cy--;
	else if (top > 0) top--;
}

static void move_down(struct edit_buffer *buf)
{
	if (cy < view_h - 1) cy++;
	else if (top + view_h < buf->height) top++;
}

static void move_left(struct edit_buffer *buf)
{
	(void)buf;
	if (cx > 0) cx--;
	else if (left > 0) left--;
}

static void move_right(struct edit_buffer *buf)
{
	if (cx < view_w - 1) cx++;
	else if (left + view_w < buf->width) left++;
}

static void go_to(struct edit_buffer *buf, long x, long y)
{
	if (x < 0) x = 0;
	if (y < 0) y = 0;
	if (x >= (long)buf->width) x = buf->width - 1;
	if (y >= (long)buf->height) y = buf->height - 1;
	if ((unsigned long)x < left) left = x;
	if ((unsigned long)x >= left + view_w) left = x - view_w + 1;
	if ((unsigned long)y < top) top = y;
	if ((unsigned long)y >= top + view_h) top = y - view_h + 1;
	cx = (int)(x - left);
	cy = (int)(y - top);
}

/* ---- editing ---- */

static void put_cell(struct edit_buffer *buf, unsigned long x, unsigned long y, int cell)
{
	if (x < buf->width && y < buf->height) {
		edit_buffer_put(buf, x, y, cell);
		changed = true;
	}
}

static void type_char(struct edit_buffer *buf, int ch)
{
	unsigned long x = left + cx, y = top + cy;
	if (insert_mode)
		for (unsigned long i = buf->width - 1; i > x; i--)
			edit_buffer_put(buf, i, y, edit_buffer_get(buf, i - 1, y));
	put_cell(buf, x, y, CHAR_ATTR_TO_INT(attr_now(), ch));
	move_right(buf);
}

static void delete_char(struct edit_buffer *buf)
{
	unsigned long x = left + cx, y = top + cy;
	for (unsigned long i = x; i + 1 < buf->width; i++)
		edit_buffer_put(buf, i, y, edit_buffer_get(buf, i + 1, y));
	put_cell(buf, buf->width - 1, y, 0x0720);
}

static void font_put(void *ctx, int x, int y, int cell)
{
	put_cell((struct edit_buffer *)ctx, (unsigned long)x, (unsigned long)y, cell);
}

static int font_height(void)
{
	int h = 1, w, gh;
	for (int c = '!'; c <= '~'; c++)
		if (tdf_glyph_size(&font, c, &w, &gh) && gh > h)
			h = gh;
	return h;
}

static void font_type(struct edit_buffer *buf, int ch)
{
	long x = left + cx, y = top + cy;
	int adv = tdf_draw(&font, ch, (int)x, (int)y, attr_now(), font_style, font_put, buf);
	if (!adv) {
		/* try the other case: many fonts have capitals only */
		int other = isupper(ch) ? tolower(ch) : toupper(ch);
		adv = tdf_draw(&font, other, (int)x, (int)y, attr_now(), font_style, font_put, buf);
	}
	if (!adv) {
		snprintf(message, sizeof message, "This font has no '%c'", ch);
		return;
	}
	go_to(buf, x + adv, y);
}

/* ---- commands ---- */

static void cmd_font(struct edit_buffer *buf)
{
	char **files;
	int nf = list_dir(fontdir, ".TDF.", &files);
	if (!nf) {
		snprintf(message, sizeof message, "No .TDF fonts in %s", fontdir[0] ? fontdir : "this folder");
		free(files);
		return;
	}
	/* one line per font (a file can hold several) */
	int n = 0, cap = 64;
	char **names = malloc(cap * sizeof *names);
	int *fileof = malloc(cap * sizeof *fileof), *index = malloc(cap * sizeof *index);
	static struct tdf_font tmp[64];
	for (int i = 0; i < nf; i++) {
		char path[1100];
		path_join(path, sizeof path, fontdir, files[i]);
		int k = tdf_load(path, tmp, 64);
		for (int j = 0; j < k; j++) {
			if (n == cap) {
				cap *= 2;
				names = realloc(names, cap * sizeof *names);
				fileof = realloc(fileof, cap * sizeof *fileof);
				index = realloc(index, cap * sizeof *index);
			}
			char line[200];
			static const char *types[] = { "outline", "block", "colour" };
			snprintf(line, sizeof line, "%-12s %-7s %s", tmp[j].name[0] ? tmp[j].name : "?",
				 types[tmp[j].type], files[i]);
			names[n] = strdup(line);
			fileof[n] = i;
			index[n] = j;
			n++;
			tdf_free(&tmp[j]);
		}
	}
	int sel = pick("TheDraw font (Esc = cancel)", names, n);
	if (sel >= 0) {
		char path[1100];
		path_join(path, sizeof path, fontdir, files[fileof[sel]]);
		int k = tdf_load(path, tmp, 64);
		if (k > index[sel]) {
			if (font_loaded)
				tdf_free(&font);
			font = tmp[index[sel]];
			for (int j = 0; j < k; j++)
				if (j != index[sel])
					tdf_free(&tmp[j]);
			font_loaded = font_mode = true;
			font_x0 = (int)(left + cx);
			snprintf(font_label, sizeof font_label, "%s", font.name[0] ? font.name : files[fileof[sel]]);
			snprintf(message, sizeof message, "Type with %s.  Enter = next line, Esc = stop", font_label);
		}
	}
	free_list(names, n);
	free(fileof);
	free(index);
	free_list(files, nf);
	term_invalidate();
	(void)buf;
}

static void cmd_outline(void)
{
	char a[8] = "";
	snprintf(a, sizeof a, "%d", font_style + 1);
	if (ask("Outline style (1-19):", a, sizeof a)) {
		int v = atoi(a);
		if (v >= 1 && v <= 19)
			font_style = v - 1;
	}
}

static int hexval(int k)
{
	if (k >= '0' && k <= '9') return k - '0';
	k = toupper(k);
	if (k >= 'A' && k <= 'F') return k - 'A' + 10;
	return -1;
}

static void cmd_colour(void)
{
	int k = hexval(ask_key("Foreground 0-F (8-F bright):"));
	if (k < 0)
		return;
	fg = k;
	k = hexval(ask_key("Background 0-F (8-F blink/ice):"));
	if (k >= 0)
		bg = k;
}

/* the file, as save_as says */
static bool write_file(struct edit_buffer *buf, const char *path)
{
	/* keep the old one as name~ (New Draw did this) */
	FILE *old = fopen(path, "rb");
	if (old) {
		char bak[1110];
		snprintf(bak, sizeof bak, "%s~", path);
		FILE *b = fopen(bak, "wb");
		if (b) {
			int c;
			while ((c = fgetc(old)) != EOF)
				fputc(c, b);
			fclose(b);
		}
		fclose(old);
	}
	FILE *out = fopen(path, "wb");
	if (!out) {
		snprintf(message, sizeof message, "Cannot save file (%.90s)", path);
		return false;
	}
	ans_write_as(out, buf, &save_as);
	bool ok = !ferror(out);
	if (fclose(out) != 0)
		ok = false;
	if (!ok) {
		snprintf(message, sizeof message, "Cannot save file (%.90s)", path);
		return false;
	}
	free(buf->filepath);
	buf->filepath = strdup(path);
	changed = false;
	snprintf(message, sizeof message, "File saved: %.100s", path);
	return true;
}

static bool file_there(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (f)
		fclose(f);
	return f != NULL;
}

/* the "Save File" box */
static bool save_file(struct edit_buffer *buf)
{
	static const char *types[] = { "ASCII", "ANSI", "Pipe Code" };
	static const char *labels[] = { "File Name", "Clear Screen", "File Type", "CRLF at EOF", "Line Length", "Save", "Abort Save" };
	char name[1024];
	size_t al = strlen(artdir);
	snprintf(name, sizeof name, "%s", buf->filepath ? buf->filepath : "");
	/* a picture of the art folder: only its name */
	if (al && !strncmp(name, artdir, al)) {
		size_t k = al;
		while (name[k] == '/' || name[k] == '\\')
			k++;
		if (k > al || artdir[al - 1] == '/' || artdir[al - 1] == '\\')
			memmove(name, name + k, strlen(name + k) + 1);
	}
	int sel = 0, len = (int)strlen(name);
	if (len)
		sel = 5;
	for (;;) {
		int w = 72, h = 12, y0 = (term_rows() - h) / 2, x0 = (term_cols() - w) / 2, room = w - 23;
		draw_picture(buf, NULL);
		box(y0, x0, h, w, " Save File ");
		int curx = 0, cury = 0;
		for (int i = 0; i < 7; i++) {
			int y = i < 5 ? y0 + 2 + i : y0 + 8, x = i < 5 ? x0 + 17 - (int)strlen(labels[i]) : i == 5 ? x0 + 3 : x0 + 10;
			term_puts(y, x - 1, i == sel ? 0x5F : 0x07, " ");
			term_puts(y, x, i == sel ? 0x5F : 0x07, labels[i]);
			term_puts(y, x + (int)strlen(labels[i]), i == sel ? 0x5F : 0x07, " ");
			if (i == sel) { cury = y; curx = x; }
			if (i > 4)
				continue;
			term_put(y, x0 + 18, 0x08B3);
			char v[40] = "";
			const char *show = v;
			switch (i) {
			case 0: show = len > room ? name + len - room : name; break;
			case 1: show = save_as.clear ? "Yes" : "No"; break;
			case 2: show = types[save_as.type]; break;
			case 3: show = save_as.crlf ? "Yes" : "No"; break;
			case 4: if (save_as.line) snprintf(v, sizeof v, "%d", save_as.line); else show = "0 (no limit)"; break;
			}
			term_puts(y, x0 + 20, 0x0F, show);
			if (i == sel && i == 0) curx = x0 + 20 + (int)strlen(show);
		}
		term_puts(y0 + 10, x0 + 3, 0x08, sel == 0 ? "Type the name" : sel == 4 ? "Type a number: ANSI lines aren't longer than this" :
		          sel < 5 ? "Space changes it" : "Enter");
		term_cursor(cury, curx);
		term_flush();
		int k = term_getkey();
		if (k == KEY_HANGUP || k == KEY_ESC)
			return false;
		if (k == KEY_UP)   { sel = (sel + 6) % 7; continue; }
		if (k == KEY_DOWN || k == 9) { sel = (sel + 1) % 7; continue; }
		if (sel == 0) {
			if (k == 13) sel = 1;
			else if (k == KEY_BACKSPACE) { if (len) name[--len] = 0; }
			else if (k >= 32 && k < 256 && len < (int)sizeof name - 1) { name[len++] = (char)k; name[len] = 0; }
			continue;
		}
		if (sel == 4) {
			if (k >= '0' && k <= '9') { if (save_as.line < 1000) save_as.line = save_as.line * 10 + k - '0'; continue; }
			if (k == KEY_BACKSPACE) { save_as.line /= 10; continue; }
			if (k == 13) sel = 5;
		}
		else if (sel < 4 && (k == ' ' || k == 13 || k == KEY_LEFT || k == KEY_RIGHT)) {
			if (sel == 1) save_as.clear = !save_as.clear;
			if (sel == 2) save_as.type = (save_as.type + (k == KEY_LEFT ? 2 : 1)) % 3;
			if (sel == 3) save_as.crlf = !save_as.crlf;
			continue;
		}
		else if (sel >= 5 && (k == KEY_LEFT || k == KEY_RIGHT)) { sel = 11 - sel; continue; }
		else if (sel == 6 && k == 13)
			return false;
		if (k == 's' || k == 'S' || (sel == 5 && k == 13)) {
			while (len && name[len - 1] == ' ')
				name[--len] = 0;
			if (!len) { snprintf(message, sizeof message, "Invalid file name"); sel = 0; continue; }
			if (save_as.line && save_as.line < 40)
				save_as.line = 40;
			char path[2100];
			path_join(path, sizeof path, artdir, name);
			if (file_there(path) && (!buf->filepath || strcmp(path, buf->filepath))) {
				int a = ask_key("File exists. Overwrite? (Y/N)");
				if (a != 'y' && a != 'Y')
					continue;
			}
			if (write_file(buf, path))
				return true;
		}
	}
}

static bool load_path(struct edit_buffer *buf, const char *path)
{
	FILE *in = fopen(path, "rb");
	if (!in)
		return false;
	edit_buffer_clear(buf);
	save_as = (struct ans_options){ false, ANS_ANSI, true, 0 };
	if (bin_file_check(path))
		bin_file_read(in, buf, buf->width);
	else
		ans_read_as(in, buf, &save_as);
	fclose(in);
	free(buf->filepath);
	buf->filepath = strdup(path);
	changed = false;
	top = left = 0;
	cx = cy = 0;
	return true;
}

static void cmd_load(struct edit_buffer *buf)
{
	if (changed) {
		int k = ask_key("The picture has changed.  Load anyway? (Y/N)");
		if (k != 'y' && k != 'Y')
			return;
	}
	char **files;
	int n = list_dir(artdir, ".ANS.ASC.BIN.TXT.DIZ.NFO.", &files);
	char **items = malloc((n + 1) * sizeof *items);
	items[0] = strdup("[ type a file name ]");
	for (int i = 0; i < n; i++)
		items[i + 1] = files[i];
	int sel = pick("Load picture (Esc = cancel)", items, n + 1);
	term_invalidate();
	char name[1024] = "";
	if (sel == 0) {
		if (!ask("Load file:", name, sizeof name) || !name[0])
			sel = -1;
	} else if (sel > 0)
		snprintf(name, sizeof name, "%s", items[sel]);
	if (sel >= 0) {
		char path[1100];
		path_join(path, sizeof path, artdir, name);
		if (load_path(buf, path))
			snprintf(message, sizeof message, "Loaded %s", path);
		else
			snprintf(message, sizeof message, "Can't open %s", path);
	}
	free_list(items, n + 1);
	free(files);
}

static void cmd_help(void)
{
	static const char *lines[] = {
		"PB-X ANSI editor " PBXDRAW_VERSION " - based on New Draw by Pekka Enberg (GPL)",
		"",
		"ESC or ^Z  draw menu: colours, characters, open, save, quit",
		"F1-F10     draw the characters at the top right (also 1-0 when # Keys is Glyphs)",
		"^B         block: copy/move, fill, center",
		"^K / ^U    cut the line / paste the lines that were cut",
		"^Y         delete the line           ^V or Ins   insert / overwrite",
		"^X         exit                      Tab         four to the right",
		"",
		"Arrows, Home, End, PgUp, PgDn  move, or  ^E ^S ^D up left right,",
		"                                         ^F ^G home end, ^R ^C page up down",
		"Backspace  erase left                Del         delete",
		"",
		"Also:  Alt-F TheDraw font   Alt-O outline style   Alt-N next characters",
		"       Alt-arrows colours   Alt-C colours by number   Alt-U colour under the cursor",
		"       Alt-L open   Alt-S save   Alt-E clear the picture   Alt-X exit",
		"",
		"Press any key.",
	};
	int n = (int)(sizeof lines / sizeof lines[0]);
	for (int y = 0; y < term_rows(); y++)
		term_fill(y, 0, term_cols(), 0x0720);
	for (int i = 0; i < n && i < term_rows(); i++)
		term_puts(i + 1, 1, i == 0 ? 0x0F : 0x07, lines[i]);
	term_cursor(n + 1, 2);
	term_flush();
	term_getkey();
	term_invalidate();
}

/* ---- lines ---- */

static void insert_line(struct edit_buffer *buf, unsigned long y)
{
	for (unsigned long i = buf->height - 1; i > y; i--)
		for (unsigned long x = 0; x < buf->width; x++)
			edit_buffer_put(buf, x, i, edit_buffer_get(buf, x, i - 1));
	for (unsigned long x = 0; x < buf->width; x++)
		edit_buffer_put(buf, x, y, 0x0720);
	changed = true;
}

static void delete_line(struct edit_buffer *buf, unsigned long y)
{
	for (; y + 1 < buf->height; y++)
		for (unsigned long x = 0; x < buf->width; x++)
			edit_buffer_put(buf, x, y, edit_buffer_get(buf, x, y + 1));
	for (unsigned long x = 0; x < buf->width; x++)
		edit_buffer_put(buf, x, y, 0x0720);
	changed = true;
}

static void cut_line(struct edit_buffer *buf)
{
	if (!cut_more)
		cut_lines = 0;
	unsigned int *n = realloc(cut_buf, (cut_lines + 1) * buf->width * sizeof *n);
	if (!n)
		return;
	cut_buf = n;
	for (unsigned long x = 0; x < buf->width; x++)
		cut_buf[cut_lines * buf->width + x] = edit_buffer_get(buf, x, top + cy);
	cut_lines++;
	delete_line(buf, top + cy);
}

static void paste_lines(struct edit_buffer *buf)
{
	for (int i = cut_lines - 1; i >= 0; i--) {
		insert_line(buf, top + cy);
		for (unsigned long x = 0; x < buf->width; x++)
			edit_buffer_put(buf, x, top + cy, cut_buf[i * buf->width + x]);
	}
}

/* arrows and the like; false: another key */
static bool move_key(struct edit_buffer *buf, int k)
{
	switch (k) {
	case KEY_UP:    case 5:  move_up(buf); break;
	case KEY_DOWN:           move_down(buf); break;
	case KEY_LEFT:  case 19: move_left(buf); break;
	case KEY_RIGHT: case 4:  move_right(buf); break;
	case KEY_HOME:  case 6:  go_to(buf, 0, top + cy); break;
	case KEY_END:   case 7: {
		long x = (long)buf->width - 1;
		while (x > 0 && edit_buffer_get(buf, x - 1, top + cy) == 0x0720)
			x--;
		go_to(buf, x, top + cy);
		break;
	}
	case KEY_PPAGE: case 18: go_to(buf, left + cx, (long)(top + cy) - view_h); break;
	case KEY_NPAGE: case 3:  go_to(buf, left + cx, (long)(top + cy) + view_h); break;
	default: return false;
	}
	return true;
}

static int glyph_key(int k)
{
	if (k >= KEY_F(1) && k <= KEY_F(10))
		return k - KEY_F(1);
	if (glyph_keys && k >= '1' && k <= '9')
		return k - '1';
	if (glyph_keys && k == '0')
		return 9;
	return -1;
}

/* ---- block (^B) ---- */

static void cmd_block(struct edit_buffer *buf)
{
	sel_x = (int)(left + cx);
	sel_y = (int)(top + cy);
	int k;
	for (;;) {
		draw_status(buf, "Select block with arrows keys: [ENTER] when done, [ESCAPE] to abort");
		k = term_getkey();
		if (k == 13)
			break;
		if (k == KEY_ESC || k == KEY_HANGUP) {
			sel_x = -1;
			return;
		}
		move_key(buf, k);
	}
	long ex = left + cx, ey = top + cy;
	long x0 = sel_x < ex ? sel_x : ex, x1 = sel_x > ex ? sel_x : ex;
	long y0 = sel_y < ey ? sel_y : ey, y1 = sel_y > ey ? sel_y : ey;
	int w = (int)(x1 - x0 + 1), h = (int)(y1 - y0 + 1);
	draw_status(buf, "Block operation: [C]opy, [M]ove, [F]ill, ce[N]ter, [Q]uit?");
	do k = term_getkey(); while (k != KEY_HANGUP && k != KEY_ESC && (k > 255 || !strchr("cCmMfFnNqQ", k)));
	if (k == KEY_HANGUP || k == KEY_ESC)
		k = 'Q';
	k = toupper(k);
	if (k == 'F') {
		draw_status(buf, "Fill with: [C]haracter, [A]ttribute, [B]oth, [Q]uit?");
		do k = term_getkey(); while (k != KEY_HANGUP && k != KEY_ESC && (k > 255 || !strchr("cCaAbBqQ", k)));
		int how = k == KEY_HANGUP || k == KEY_ESC ? 'Q' : toupper(k), ch = -1;
		if (how == 'C' || how == 'B') {
			draw_status(buf, "Enter fill character (F1-F10 too), or [ESCAPE] to abort:");
			for (;;) {
				k = term_getkey();
				if (k == KEY_HANGUP || k == KEY_ESC) { how = 'Q'; break; }
				int g = glyph_key(k);
				if (g >= 0) { ch = highascii_sets[selected_set][g]; break; }
				if (k >= 32 && k < 256) { ch = k; break; }
			}
		}
		if (how != 'Q')
			for (long y = y0; y <= y1; y++)
				for (long x = x0; x <= x1; x++) {
					int c = edit_buffer_get(buf, x, y);
					put_cell(buf, x, y, CHAR_ATTR_TO_INT(how == 'C' ? c >> 8 : attr_now(), how == 'A' ? c : ch));
				}
	} else if (k == 'N') {
		/* the text of every line in the middle of the block */
		int *line = malloc(w * sizeof *line);
		for (long y = y0; line && y <= y1; y++) {
			int a = w, b = -1;
			for (int i = 0; i < w; i++) {
				line[i] = edit_buffer_get(buf, x0 + i, y);
				if ((line[i] & 0xFF) != ' ' && (line[i] & 0xFF) != 0) { if (i < a) a = i; b = i; }
			}
			if (b < 0)
				continue;
			int to = (w - (b - a + 1)) / 2;
			for (int i = 0; i < w; i++)
				put_cell(buf, x0 + i, y, i >= to && i - to <= b - a ? line[a + i - to] : 0x0720);
		}
		free(line);
	} else if (k == 'C' || k == 'M') {
		ghost.cell = malloc((size_t)w * h * sizeof *ghost.cell);
		if (ghost.cell) {
			ghost.w = w; ghost.h = h;
			for (int y = 0; y < h; y++)
				for (int x = 0; x < w; x++) {
					ghost.cell[y * w + x] = edit_buffer_get(buf, x0 + x, y0 + y);
					if (k == 'M')
						put_cell(buf, x0 + x, y0 + y, 0x0720);
				}
			bool move = k == 'M';
			long fx = x0, fy = y0;
			sel_x = -1;
			go_to(buf, x0, y0);
			for (;;) {
				draw_status(buf, move ? "Move the block with the arrow keys: [ENTER] puts it down, [ESCAPE] puts it back"
				                      : "Move the copy with the arrow keys: [ENTER] puts it down, [ESCAPE] when done");
				k = term_getkey();
				bool back = k == KEY_ESC || k == KEY_HANGUP;
				if (k == 13 || (back && move)) {
					long px = back ? fx : (long)(left + cx), py = back ? fy : (long)(top + cy);
					for (int y = 0; y < h; y++)
						for (int x = 0; x < w; x++)
							put_cell(buf, px + x, py + y, ghost.cell[y * w + x]);
				}
				if (back || (move && k == 13))
					break;
				move_key(buf, k);
			}
			free(ghost.cell);
			ghost.cell = NULL;
		}
	}
	sel_x = -1;
}

/* ---- the draw menu (ESC, ^Z) ---- */

/* true: leave the editor */
static bool leave(struct edit_buffer *buf)
{
	if (!changed)
		return true;
	int k = ask_key("Save changes? (Y/N, Esc = keep drawing)");
	if (k == 'n' || k == 'N' || k == KEY_HANGUP)
		return true;
	return (k == 'y' || k == 'Y') && save_file(buf);
}

static void clear_picture(struct edit_buffer *buf)
{
	int k = ask_key("Clear the whole picture? (Y/N)");
	if (k == 'y' || k == 'Y') {
		edit_buffer_clear(buf);
		go_to(buf, 0, 0);
		changed = true;
	}
}

static bool draw_menu(struct edit_buffer *buf)
{
	int row = 0;                            /* 0 foreground, 1 background */
	for (;;) {
		int w = 62, h = 15, x0 = (term_cols() - w) / 2;
		int y0 = cy + 1 > term_rows() / 2 ? 1 : term_rows() - h;     /* the cursor's line stays in view */
		if (y0 < 1) y0 = 1;
		char s[80];
		draw_picture(buf, NULL);
		box(y0, x0, h, w, " Draw Menu (ESC/Close) ");
		for (int b = 0; b < 2; b++) {
			int y = y0 + 2 + b * 3;
			term_puts(y, x0 + 9, 0x07, b ? "Background" : "Foreground");
			if (b == row) term_puts(y, x0 + 4, 0x0F, ">>");
			for (int i = 0; i < 16; i++)
				term_put(y + 1, x0 + 6 + i, i == 0 ? 0x08B0 : (i << 8) | 219);
			term_put(y + 2, x0 + 6 + (b ? bg : fg), 0x0F5E);
		}
		snprintf(s, sizeof s, "FG:%02d            BG:%02d", fg, bg);
		term_puts(y0 + 9, x0 + 3, 0x07, s);
		term_puts(y0 + 9, x0 + 10, attr_now(), "  color  ");
		for (int i = 0; i < SETS; i++) {
			int y = y0 + 2 + i / 2, x = x0 + 29 + (i % 2) * 17, a = i == selected_set ? 0x0F : 0x08;
			snprintf(s, sizeof s, "%c.", (i == selected_set ? 'A' : 'a') + i);
			term_puts(y, x, a, s);
			for (int j = 0; j < 10; j++)
				term_put(y, x + 3 + j, (a << 8) | highascii_sets[i][j]);
		}
		static const struct { int y, x; char k; const char *t; } it[] = {
			{ 10, 29, 'O', "Open File" }, { 10, 46, '#', "Keys" }, { 11, 29, 'S', "Save File" }, { 11, 46, 'Q', "Quit Drawing" },
			{ 12, 29, 'T', "TheDraw Font" }, { 12, 46, '?', "Help (keys)" }, { 12, 3, 'W', "Wipe the picture" } };
		for (size_t i = 0; i < sizeof it / sizeof *it; i++) {
			term_put(y0 + it[i].y, x0 + it[i].x, 0x0F00 | it[i].k);
			term_puts(y0 + it[i].y, x0 + it[i].x + 2, 0x07, it[i].t);
		}
		term_puts(y0 + 10, x0 + 53, 0x0F, glyph_keys ? "Glyphs" : "Normal");
		term_cursor(y0 + 2 + row * 3, x0 + 6);
		term_flush();
		int k = term_getkey();
		int *c = row ? &bg : &fg;
		if (k > 0x1000)                    /* ESC and a key, fast: Alt to term.c */
			k &= 0xFF;
		switch (k) {
		case KEY_HANGUP: return true;
		case KEY_ESC: case 13: case 26: return false;
		case KEY_UP: case KEY_DOWN: case 9: row = !row; break;
		case KEY_LEFT:  *c = (*c + 15) & 15; break;
		case KEY_RIGHT: *c = (*c + 1) & 15; break;
		case '#': glyph_keys = !glyph_keys; break;
		case 'o': case 'O': cmd_load(buf); return false;
		case 's': case 'S': save_file(buf); return false;
		case 't': case 'T': cmd_font(buf); return false;
		case 'w': case 'W': clear_picture(buf); return false;
		case '?': cmd_help(); break;
		case 'q': case 'Q': if (leave(buf)) return true; break;
		default:
			if (k > 0 && k < 256 && tolower(k) >= 'a' && tolower(k) < 'a' + SETS)
				selected_set = tolower(k) - 'a';
		}
	}
}

/* ---- main loop ---- */

static int set_from_key(int k)
{
	for (int i = 1; i <= 10; i++)
		if (k == KEY_META(KEY_F(i)))
			return i - 1;
	if (k >= KEY_META('1') && k <= KEY_META('9'))
		return k - KEY_META('1');
	if (k == KEY_META('0'))
		return 9;
	return -1;
}

static void edit_loop(struct edit_buffer *buf)
{
	int before = 0;
	for (;;) {
		draw(buf);
		int k = term_getkey();
		if (k == KEY_HANGUP)
			return;
		cut_more = before == 11;
		before = k;

		int s = set_from_key(k);
		if (s >= 0) {
			selected_set = s;
			continue;
		}

		if (font_mode) {
			if (k == KEY_ESC || k == KEY_META('f') || k == KEY_META('F')) {
				font_mode = false;
				continue;
			}
			if (k == 13) {
				go_to(buf, font_x0, (long)(top + cy) + font_height());
				continue;
			}
			if (k >= 32 && k < 127) {
				font_type(buf, k);
				continue;
			}
		}
		if (move_key(buf, k))
			continue;

		switch (k) {
		case 13:        go_to(buf, 0, (long)(top + cy) + 1); break;
		case 9:         go_to(buf, left + cx + 4 - (left + cx) % 4, top + cy); break;
		case KEY_BACKSPACE:
			if (left + cx > 0) {
				move_left(buf);
				if (insert_mode)
					delete_char(buf);
				else
					put_cell(buf, left + cx, top + cy, 0x0720);
			}
			break;
		case KEY_DC:    delete_char(buf); break;
		case KEY_IC: case 22: insert_mode = !insert_mode; break;
		case 2:         cmd_block(buf); break;
		case 11:        cut_line(buf); break;
		case 21:        paste_lines(buf); break;
		case 25:        delete_line(buf, top + cy); break;
		case KEY_ESC: case 26: case 1: case 15:
			if (draw_menu(buf))
				return;
			break;
		case 24: case KEY_META('x'): case KEY_META('X'):
			if (leave(buf))
				return;
			break;
		case KEY_META(KEY_UP):    bg = (bg + 1) & 15; break;
		case KEY_META(KEY_DOWN):  bg = (bg + 15) & 15; break;
		case KEY_META(KEY_RIGHT): fg = (fg + 1) & 15; break;
		case KEY_META(KEY_LEFT):  fg = (fg + 15) & 15; break;
		case KEY_META('u'): case KEY_META('U'): {
			int a = edit_buffer_get(buf, left + cx, top + cy) >> 8;
			fg = a & 15; bg = (a >> 4) & 15;
			break;
		}
		case KEY_META('c'): case KEY_META('C'): cmd_colour(); break;
		case KEY_META('n'): case KEY_META('N'): selected_set = (selected_set + 1) % SETS; break;
		case KEY_META('f'): case KEY_META('F'): cmd_font(buf); break;
		case KEY_META('o'): case KEY_META('O'): cmd_outline(); break;
		case KEY_META('h'): case KEY_META('H'): cmd_help(); break;
		case KEY_META('l'): case KEY_META('L'): cmd_load(buf); break;
		case KEY_META('s'): case KEY_META('S'):
		case KEY_META('a'): case KEY_META('A'): save_file(buf); break;
		case KEY_META('e'): case KEY_META('E'): clear_picture(buf); break;
		default: {
			int g = glyph_key(k);
			if (g >= 0)
				type_char(buf, highascii_sets[selected_set][g]);
			else if (k >= 32 && k < 256)
				type_char(buf, k);
			break;
		}
		}
	}
}

static void usage(const char *me)
{
	printf("PB-X ANSI editor %s (based on New Draw)\n"
	       "usage: %s [-c cols] [-r rows] [-W width] [-L lines] [-u|-8]\n"
	       "          [-d artdir] [-t fontdir] [file]\n", PBXDRAW_VERSION, me);
}

/* pbxcfg has the editor built in and calls this; pbxdraw is the same as a
   program of its own */
int pbxdraw_main(int argc, char *argv[])
{
	changed = insert_mode = font_mode = false;
	cx = cy = 0;
	top = left = 0;
	message[0] = 0;
	save_as = (struct ans_options){ true, ANS_ANSI, true, 0 };
	int cols = 0, rows = 0;
	unsigned long width = 80, lines = 1000;
	int utf8 = -1;
	const char *file = NULL;

	for (int i = 1; i < argc; i++) {
		const char *a = argv[i];
		const char *v = (i + 1 < argc) ? argv[i + 1] : NULL;
		if (!strcmp(a, "-h") || !strcmp(a, "--help") || !strcmp(a, "/?")) { usage(argv[0]); return 0; }
		else if (!strcmp(a, "-u")) utf8 = 1;
		else if (!strcmp(a, "-8")) utf8 = 0;
		else if (!strcmp(a, "-c") && v) { cols = atoi(v); i++; }
		else if (!strcmp(a, "-r") && v) { rows = atoi(v); i++; }
		else if (!strcmp(a, "-W") && v) { width = strtoul(v, NULL, 10); i++; }
		else if (!strcmp(a, "-L") && v) { lines = strtoul(v, NULL, 10); i++; }
		else if (!strcmp(a, "-d") && v) { snprintf(artdir, sizeof artdir, "%s", v); i++; }
		else if (!strcmp(a, "-t") && v) { snprintf(fontdir, sizeof fontdir, "%s", v); i++; }
		else if (a[0] == '-' && a[1]) { usage(argv[0]); return 1; }
		else file = a;
	}
	if (width < 20) width = 20;
	if (width > 400) width = 400;
	if (lines < 25) lines = 25;
	if (lines > 10000) lines = 10000;

	if (utf8 < 0) {
#ifdef _WIN32
		utf8 = 0;
#else
		const char *l = getenv("LC_ALL");
		if (!l || !*l) l = getenv("LC_CTYPE");
		if (!l || !*l) l = getenv("LANG");
		utf8 = isatty(1) && l && (strstr(l, "UTF-8") || strstr(l, "utf8") || strstr(l, "UTF8"));
#endif
	}

	struct edit_buffer *buf = edit_buffer_create(width, lines, NULL);
	edit_buffer_clear(buf);
	if (file) {
		char path[1100];
		path_join(path, sizeof path, artdir, file);
		if (!load_path(buf, path)) {
			free(buf->filepath);
			buf->filepath = strdup(path);      /* a new picture */
		}
	}

	term_init(utf8 == 1, rows, cols);
	view_h = term_rows() - 1;
	view_w = term_cols() < (int)width ? term_cols() : (int)width;

	edit_loop(buf);

	term_restore();
	if (font_loaded)
		tdf_free(&font);
	font_loaded = false;
	free(cut_buf);
	cut_buf = NULL;
	cut_lines = 0;
	edit_buffer_release(buf);
	return 0;
}

#ifndef PBXDRAW_LIB
int main(int argc, char *argv[]) { return pbxdraw_main(argc, argv); }
#endif
