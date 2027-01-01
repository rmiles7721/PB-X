/*
 * pbx_inifile.hpp - PB-X: write a settings file so that nobody ever reads half of it
 */
#pragma once
#include <string>

/* The last line of every .INI file PB-X writes: a reader that finds it knows
   that the file is whole.  One without it (from a text editor) is as good. */
#define PBX_INI_END "; (end of file)"

/* All of the file or nothing: written beside it first, then put in its place.
   When another program keeps the old one open for more than two seconds, or the
   folder doesn't allow it, it is written over instead.  path: host path */
bool pbx_write_file(const std::string& path, std::string data);
