/*
 * tdf.c - PB-X pbxdraw: TheDraw fonts (.TDF)
 *
 * File layout (as tdfiglet by Trollforge and RetroFont by Mike Krüger
 * read it; see doc/TheDrawFonts.md in RetroFont):
 *
 *   0x13 "TheDraw FONTS file" 0x1A        20-byte header
 *   then font records, each:
 *     55 AA 00 FF      start mark
 *     1 byte           name length, then 12 bytes name
 *     4 bytes          reserved
 *     1 byte           type: 0 outline, 1 block, 2 colour
 *     1 byte           spacing (columns between letters)
 *     2 bytes          glyph block length (little endian)
 *     94 x 2 bytes     offsets of '!'..'~' in the block, FFFF = none
 *     block            glyphs: width, height, then cells up to a 0 byte;
 *                      13 = next row, colour fonts store char + attribute,
 *                      0xFF = hard blank, '&' = end-of-row padding mark.
 *                      Outline fonts use 'A'..'Q' for the 17 outline
 *                      pieces (drawn in the chosen style), '@' and 'O'
 *                      for fill and holes.
 *   a 0 byte after the last font.
 *
 * Copyright (C) 2026 PB-X contributors.  GNU GPL version 2 or later.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tdf.h"
#include "tdfoutline.h"

static const char magic[] = "\x13TheDraw FONTS file\x1a";

int
tdf_load(const char *path, struct tdf_font *fonts, int max)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return 0;
	fseek(f, 0, SEEK_END);
	long len = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (len < 20 + 213 || len > 4 * 1024 * 1024) {
		fclose(f);
		return 0;
	}
	unsigned char *m = malloc(len);
	if (!m || fread(m, 1, len, f) != (size_t)len) {
		free(m);
		fclose(f);
		return 0;
	}
	fclose(f);
	if (memcmp(m, magic, 20)) {
		free(m);
		return 0;
	}

	int n = 0;
	long p = 20;
	while (n < max && p + 213 <= len) {
		if (!(m[p] == 0x55 && m[p + 1] == 0xAA && m[p + 2] == 0x00 && m[p + 3] == 0xFF))
			break;
		struct tdf_font *t = &fonts[n];
		memset(t, 0, sizeof *t);
		int nl = m[p + 4] > 12 ? 12 : m[p + 4];
		memcpy(t->name, m + p + 5, nl);
		t->name[nl] = 0;
		t->type    = m[p + 21];
		t->spacing = m[p + 22];
		size_t bl  = m[p + 23] | (m[p + 24] << 8);
		for (int i = 0; i < 94; i++)
			t->table[i] = (unsigned short)(m[p + 25 + 2 * i] | (m[p + 26 + 2 * i] << 8));
		if (p + 213 + (long)bl > len)
			bl = len - (p + 213);
		t->data = malloc(bl ? bl : 1);
		if (!t->data)
			break;
		memcpy(t->data, m + p + 213, bl);
		t->datalen = bl;
		if (t->type <= TDF_COLOR)
			n++;
		else
			free(t->data);           /* unknown type: skip it */
		p += 213 + (long)bl;
	}
	free(m);
	return n;
}

void
tdf_free(struct tdf_font *font)
{
	free(font->data);
	font->data = NULL;
}

static const unsigned char *
glyph(const struct tdf_font *f, int ch)
{
	if (ch < '!' || ch > '~')
		return NULL;
	unsigned off = f->table[ch - '!'];
	if (off == 0xFFFF || off + 2 > f->datalen)
		return NULL;
	return f->data + off;
}

int
tdf_glyph_size(const struct tdf_font *f, int ch, int *w, int *h)
{
	const unsigned char *g = glyph(f, ch);
	if (!g)
		return 0;
	*w = g[0];
	*h = g[1];
	return 1;
}

int
tdf_draw(const struct tdf_font *f, int ch, int x, int y, int attr,
	 int outline_style, void (*put)(void *ctx, int x, int y, int cell),
	 void *ctx)
{
	if (ch == ' ') {
		/* most fonts have no space: leave a gap */
		const unsigned char *g = glyph(f, ' ');
		(void)g;
		return 4 + f->spacing;
	}
	const unsigned char *g = glyph(f, ch);
	if (!g)
		return 0;
	int w = g[0];
	const unsigned char *p = g + 2, *end = f->data + f->datalen;
	int row = 0, col = 0;
	if (outline_style < 0 || outline_style > 18)
		outline_style = 0;

	while (p < end && *p) {
		unsigned char c = *p++;
		if (c == 13) {
			row++;
			col = 0;
			continue;
		}
		int a = attr;
		if (f->type == TDF_COLOR) {
			if (p >= end)
				break;
			a = *p++;
		}
		if (c == '&' && f->type != TDF_COLOR)
			continue;                 /* padding mark */
		if (c == 0xFF)
			c = ' ';                  /* hard blank */
		else if (f->type == TDF_OUTLINE) {
			if (c >= 'A' && c <= 'Q')
				c = tdf_outline[outline_style][c - 'A'];
			else if (c == '@' || c == 'O' || c == 'R')
				c = ' ';
		}
		if (c < 32)
			c = ' ';
		put(ctx, x + col, y + row, ((a & 0xFF) << 8) | c);
		col++;
	}
	return w + f->spacing;
}
