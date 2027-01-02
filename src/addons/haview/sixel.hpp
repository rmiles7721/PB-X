/*
 * sixel.hpp - a JPEG or PNG file as a Sixel picture of a given size
 * Copyright (C) 2027 PB-X contributors.  GPL 3.
 */
#pragma once
#include <string>
#include <vector>

/* file: the bytes of a JPEG or PNG.  The picture is fitted into maxW x maxH (never
   more than twice its own size); w and h say what it became.  "" = not a picture.
   What is see-through in it gets the colour back (0xRRGGBB). */
std::string sixel_from(const std::string& file, int maxW, int maxH, int colors, int& w, int& h, unsigned back = 0xB4B4B4);

/* The same for a picture that lies over a text screen (PB-X's HD menus, src/bbs/pbx_hd.cpp): stretched to cols x rows
   characters of cellW x cellH pixels.  hole: cols * rows places, row by row; where it is true nothing is drawn, so
   the text stays.  The picture ends above the last rows that are all holes. */
std::string sixel_over(const std::string& file, int cols, int rows, int cellW, int cellH, const std::vector<bool>& hole, int colors);
