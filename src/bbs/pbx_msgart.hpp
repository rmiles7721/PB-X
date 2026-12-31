/* pbx_msgart.hpp - PB-X: ANSI pictures in messages (pbx_msgart.cpp) */
#pragma once
#include <string>
#include <vector>

struct PbxArtView
{
   int  attr   = 7;                 /* the reader's own text colour, for what the message didn't colour */
   int  cols   = 80;                /* columns to show ... */
   int  left   = 0;                 /* ... from this one (a caller with a narrow screen) */
   bool colors = true;              /* false: characters only */
   bool codes  = false;             /* colour codes in the text, |00 to |31, are colours; no other | code ever does anything */
};

/* The message drawn on a page of its own, 80 columns wide, and given back row by row: characters and
   colours only, nothing in it can move the cursor or do anything else to the caller's terminal.
   ice: the message asked for bright backgrounds instead of blinking */
std::vector<std::string> pbx_art_rows(const std::string& text, const PbxArtView& v, bool& ice);

bool        pbx_is_art(const std::string& text);       /* has escape codes */
bool        pbx_has_codes(const std::string& text);    /* has colour codes, |00 to |31 */
char        pbx_safe_char(char c);                     /* a control character that terminals act on: a harmless look-alike */
std::string pbx_art_cut(const std::string& row, int cols);   /* the first cols characters of a row */
