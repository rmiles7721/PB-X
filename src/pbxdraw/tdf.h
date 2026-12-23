/*
 * tdf.h - PB-X pbxdraw: TheDraw fonts (.TDF)
 *
 * Copyright (C) 2026 PB-X contributors.  GNU GPL version 2 or later.
 */
#ifndef PBXDRAW_TDF_H
#define PBXDRAW_TDF_H 1

#include <stddef.h>

#define TDF_OUTLINE 0
#define TDF_BLOCK   1
#define TDF_COLOR   2

struct tdf_font {
	char           name[13];
	int            type;          /* TDF_OUTLINE / TDF_BLOCK / TDF_COLOR */
	int            spacing;
	unsigned short table[94];     /* offsets for '!'..'~', 0xFFFF = none */
	unsigned char *data;          /* glyph block */
	size_t         datalen;
};

/* all fonts in one .TDF file (a file can hold several); returns how many
   were read into fonts[0..max-1], 0 if it isn't a TheDraw font file */
int  tdf_load(const char *path, struct tdf_font *fonts, int max);
void tdf_free(struct tdf_font *font);

/* one character: its size (0 if the font has no such character) */
int  tdf_glyph_size(const struct tdf_font *f, int ch, int *w, int *h);

/* draw character ch with its top-left at (x, y).  put(x, y, cell) gets
   (attr << 8) | char cells; block and outline fonts use attr, colour
   fonts carry their own colours.  Returns the width the cursor moves on
   (glyph width + font spacing), 0 if the font lacks the character. */
int  tdf_draw(const struct tdf_font *f, int ch, int x, int y, int attr,
	      int outline_style, void (*put)(void *ctx, int x, int y, int cell),
	      void *ctx);

#endif
