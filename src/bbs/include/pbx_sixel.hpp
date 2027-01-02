/* pbx_sixel.hpp - PB-X: pictures over a text screen (pbx_sixel.cpp) */
#pragma once
#include <string>
#include <vector>

/* A JPEG or PNG as a Sixel picture that lies over a text screen (PB-X's HD menus, src/bbs/pbx_hd.cpp): stretched to cols x rows
   characters of cellW x cellH pixels.  hole: cols * rows places, row by row; where it is true nothing is drawn, so
   the text stays.  The picture ends above the last rows that are all holes. */
std::string sixel_over(const std::string& file, int cols, int rows, int cellW, int cellH, const std::vector<bool>& hole, int colors);

/* A light bar: the picture's first and last 16 pixels are its ends, what is between them is made as long as it takes.
   It lies over cells (character + 256 * colour), from the first one to one past the last letter; their letters are drawn
   on it, the first <box> in yellow, the others in the bar's own colour. */
std::string sixel_bar(const std::string& png, const std::vector<unsigned short>& cells, int box, unsigned char color, int cellW, int cellH);
