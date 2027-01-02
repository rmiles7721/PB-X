/* pbx_sixel.hpp - PB-X: pictures over a text screen (pbx_sixel.cpp) */
#pragma once
#include <string>
#include <vector>

/* A JPEG or PNG as a Sixel picture that lies over a text screen (PB-X's HD menus, src/bbs/pbx_hd.cpp): stretched to cols x rows
   characters of cellW x cellH pixels.  hole: cols * rows places, row by row; where it is true nothing is drawn, so
   the text stays.  The picture ends above the last rows that are all holes. */
std::string sixel_over(const std::string& file, int cols, int rows, int cellW, int cellH, const std::vector<bool>& hole, int colors);
