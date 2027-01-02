/*
 * sixel.hpp - a JPEG or PNG file as a Sixel picture of a given size
 * Copyright (C) 2027 PB-X contributors.  GPL 3.
 */
#pragma once
#include <string>

/* file: the bytes of a JPEG or PNG.  The picture is fitted into maxW x maxH (never
   more than twice its own size); w and h say what it became.  "" = not a picture.
   What is see-through in it gets the colour back (0xRRGGBB). */
std::string sixel_from(const std::string& file, int maxW, int maxH, int colors, int& w, int& h, unsigned back = 0xB4B4B4);
