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

#define PBXDRAW_VERSION "1.0"

static unsigned char highascii_sets[15][11] = {
	{ 218, 191, 192, 217, 196, 179, 195, 180, 193, 194, 197 }, /* single */
	{ 201, 187, 200, 188, 205, 186, 204, 185, 202, 203, 206 }, /* double horizontal */
	{ 214, 183, 211, 189, 196, 186, 199, 182, 208, 210, 215 }, /* double vertical */
	{ 213, 184, 212, 190, 205, 179, 198, 181, 207, 209, 216 }, /* double horizontal */
	{ 176, 177, 178, 219, 220, 223, 221, 222,  22, 254,  32 }, /* solid blocks */
	{ 197, 206, 215, 216,   1,   2,   3,   4,   5,   6,  32 },
	{  16,  17,  18,  19,  21,  23,  25,  29,  30,  31,  32 },
	{  28, 168, 127, 128, 129, 130, 131, 132, 133, 134,  32 },
	{ 135, 136, 137, 138, 139, 140, 141, 142, 143, 144,  32 },
	{ 145, 146, 147, 148, 149, 150, 151, 152, 153, 154,  32 },
	{ 155, 156, 157, 158, 159, 160, 161, 162, 163, 164,  32 },
	{ 165, 166, 167, 169, 170, 171, 172, 173, 174, 175,  32 },
	{ 224, 225, 226, 227, 228, 229, 230, 231, 232, 233,  32 },
	{ 234, 235, 236, 237, 238, 239, 240, 241, 242, 243,  32 },
	{ 244, 245, 246, 247, 248, 249, 250, 251, 252, 253,  32 }
};

static int  selected_set = 4;
static int  fg = 7, bg = 0;               /* bg 8-15 = blink/ice */
static bool changed = false;
static bool insert_mode = false;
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

static void draw(struct edit_buffer *buf)
{
	for (int y = 0; y < view_h; y++)
		for (int x = 0; x < term_cols(); x++) {
			unsigned long by = top + y, bx = left + x;
			int cell = 0x0720;
			if (x < view_w && by < buf->height && bx < buf->width)
				cell = edit_buffer_get(buf, bx, by);
			else if (x >= view_w)
				cell = 0x08B0;              /* past the picture's right edge */
			term_put(y, x, cell);
		}

	/* status line */
	int sy = term_rows() - 1;
	term_fill(sy, 0, term_cols(), 0x1720);
	char s[200];
	snprintf(s, sizeof s, "%3lu,%-4lu", left + cx + 1, top + cy + 1);
	term_puts(sy, 0, 0x1F, s);
	term_puts(sy, 9, attr_now(), " Colour ");
	if (font_mode) {
		snprintf(s, sizeof s, " Font: %-12.12s", font_label);
		term_puts(sy, 18, 0x1E, s);
		if (font.type == TDF_OUTLINE) {
			snprintf(s, sizeof s, "Outline %2d", font_style + 1);
			term_puts(sy, 37, 0x1E, s);
		}
	} else {
		int x = 18;
		for (int i = 0; i < 10; i++) {
			snprintf(s, sizeof s, "%d=", (i + 1) % 10);
			term_puts(sy, x, 0x17, s);
			term_put(sy, x + 2, 0x1F00 | highascii_sets[selected_set][i]);
			x += 4;
		}
	}
	snprintf(s, sizeof s, "%s%s Alt-H help", insert_mode ? "INS " : "", changed ? "*" : " ");
	term_puts(sy, term_cols() - (int)strlen(s) - 1, 0x1B, s);
	if (message[0]) {
		term_fill(sy, 0, term_cols(), 0x4F20);
		term_puts(sy, 1, 0x4F, message);
		message[0] = 0;
	}
	term_cursor(cy, cx);
	term_flush();
}

/* one-line question on the status line; returns false on Esc/hang-up */
static bool ask(const char *prompt, char *ans, int max)
{
	int len = (int)strlen(ans);
	for (;;) {
		int sy = term_rows() - 1;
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
	int sy = term_rows() - 1;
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

static bool save_file(struct edit_buffer *buf, bool ask_name)
{
	char name[1024];
	snprintf(name, sizeof name, "%s", buf->filepath ? buf->filepath : "");
	if (ask_name || !name[0]) {
		if (!ask("Save as:", name, sizeof name) || !name[0])
			return false;
	}
	char path[1100];
	path_join(path, sizeof path, artdir, name);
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
		snprintf(message, sizeof message, "Can't write %s", path);
		return false;
	}
	ans_write(out, buf);
	fclose(out);
	free(buf->filepath);
	buf->filepath = strdup(path);
	changed = false;
	snprintf(message, sizeof message, "Saved %s", path);
	return true;
}

static bool load_path(struct edit_buffer *buf, const char *path)
{
	FILE *in = fopen(path, "rb");
	if (!in)
		return false;
	edit_buffer_clear(buf);
	if (bin_file_check(path))
		bin_file_read(in, buf, buf->width);
	else
		ans_read(in, buf);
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
		"Arrows, Home, End, PgUp, PgDn  move     Enter  next line",
		"Backspace  erase left       Del  delete     Ins  insert on/off",
		"F1-F10     draw the characters shown on the status line",
		"Alt-F1..Alt-F10 (or Alt-1..Alt-0)  choose a character set",
		"Alt-Up/Down  background colour   Alt-Left/Right  foreground",
		"Alt-C      choose colours by number (0-F)",
		"Alt-F      TheDraw font: pick one, then type; Esc stops",
		"Alt-O      outline style (outline fonts)",
		"Alt-N      next character set",
		"Alt-L      load a picture     Alt-S  save     Alt-A  save as",
		"Alt-E      clear the picture",
		"Alt-X      quit",
		"",
		"Alt = press Esc, then the key, if your terminal has no Alt.",
		"",
		"Press any key.",
	};
	int n = (int)(sizeof lines / sizeof lines[0]);
	for (int y = 0; y < term_rows(); y++)
		term_fill(y, 0, term_cols(), 0x0720);
	for (int i = 0; i < n && i < term_rows(); i++)
		term_puts(i + 1, 2, i == 0 ? 0x0F : 0x07, lines[i]);
	term_cursor(n + 1, 2);
	term_flush();
	term_getkey();
	term_invalidate();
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
	for (;;) {
		draw(buf);
		int k = term_getkey();
		if (k == KEY_HANGUP)
			return;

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

		switch (k) {
		case KEY_UP:    move_up(buf); break;
		case KEY_DOWN:  move_down(buf); break;
		case KEY_LEFT:  move_left(buf); break;
		case KEY_RIGHT: move_right(buf); break;
		case KEY_HOME:  go_to(buf, 0, top + cy); break;
		case KEY_END:   go_to(buf, buf->width - 1, top + cy); break;
		case KEY_PPAGE: go_to(buf, left + cx, (long)(top + cy) - view_h); break;
		case KEY_NPAGE: go_to(buf, left + cx, (long)(top + cy) + view_h); break;
		case 13:        go_to(buf, 0, (long)(top + cy) + 1); break;
		case KEY_BACKSPACE:
			if (left + cx > 0) {
				move_left(buf);
				put_cell(buf, left + cx, top + cy, CHAR_ATTR_TO_INT(attr_now(), ' '));
			}
			break;
		case KEY_DC:    delete_char(buf); break;
		case KEY_IC:    insert_mode = !insert_mode; break;
		case KEY_META(KEY_UP):    bg = (bg + 1) & 15; break;
		case KEY_META(KEY_DOWN):  bg = (bg + 15) & 15; break;
		case KEY_META(KEY_RIGHT): fg = (fg + 1) & 15; break;
		case KEY_META(KEY_LEFT):  fg = (fg + 15) & 15; break;
		case KEY_META('c'): case KEY_META('C'): cmd_colour(); break;
		case KEY_META('n'): case KEY_META('N'): selected_set = (selected_set + 1) % 15; break;
		case KEY_META('f'): case KEY_META('F'): cmd_font(buf); break;
		case KEY_META('o'): case KEY_META('O'): cmd_outline(); break;
		case KEY_META('h'): case KEY_META('H'): cmd_help(); break;
		case KEY_META('l'): case KEY_META('L'): cmd_load(buf); break;
		case KEY_META('s'): case KEY_META('S'): save_file(buf, false); break;
		case KEY_META('a'): case KEY_META('A'): save_file(buf, true); break;
		case KEY_META('e'): case KEY_META('E'):
			if (ask_key("Clear the whole picture? (Y/N)") == 'y') {
				edit_buffer_clear(buf);
				changed = true;
			}
			break;
		case KEY_META('x'): case KEY_META('X'):
			if (!changed)
				return;
			k = ask_key("The picture has changed.  Save it first? (Y/N, Esc = keep editing)");
			if (k == 'n' || k == 'N' || k == KEY_HANGUP)
				return;
			if ((k == 'y' || k == 'Y') && save_file(buf, false))
				return;
			break;
		default:
			if (k >= KEY_F(1) && k <= KEY_F(10))
				type_char(buf, highascii_sets[selected_set][k - KEY_F(1)]);
			else if (k >= 32 && k < 256)
				type_char(buf, k);
			break;
		}
	}
}

static void usage(const char *me)
{
	printf("PB-X ANSI editor %s (based on New Draw)\n"
	       "usage: %s [-c cols] [-r rows] [-W width] [-L lines] [-u|-8]\n"
	       "          [-d artdir] [-t fontdir] [file]\n", PBXDRAW_VERSION, me);
}

int main(int argc, char *argv[])
{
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
	edit_buffer_release(buf);
	return 0;
}
