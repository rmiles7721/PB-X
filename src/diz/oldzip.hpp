/*
 * oldzip.hpp - PB-X: the ways PKZIP packed files before "deflate" (1989-1992):
 * Shrink (method 1), Reduce (2-5) and Implode (6).  Written for PB-X from
 * PKWARE's APPNOTE.TXT.  Unpacking only.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

/* The first bytes of a file, at most `most`; size and crc are what the ZIP
   says about the whole file.  False = damaged, or another method.  When all of
   it is unpacked its checksum is checked too. */
bool pbx_unzip_old(int method, unsigned flags, const std::string& packed, size_t size, uint32_t crc, size_t most, std::string& out);
