/* pbx_browse.hpp - PB-X: gallery / text files (pbx_browse.cpp), BBS list (pbx_bbslist.cpp) */
#pragma once
#include <string>
struct PbxIni;
struct PbxPercent                          /* Mystic's [Percent] bar */
{
   bool on = false;
   int format = 1, len = 10, x = 79, y = 4, low = 176, lowA = 8, high = 219, highA = 9;
   void load(const PbxIni& ini, const char *sec, int x, int y, int len);
   void draw(int pos, int count) const;
};
void pbx_show_fields(const std::string& text);     /* shows text; values are cut to their |$R## |$L## |$C## fields */
std::string pbx_narrow_line(const std::string& text);   /* a list line made for 80 columns, for a narrower screen */
bool pbx_send_file(const std::string& host);      /* a file by its host path, spaces allowed; true = the caller has it */
bool pbx_sent_last();                             /* the same, asked while it still runs: a download can end the call */
void pbx_gallery(char *data);                     /* function 88 */
void pbx_bbslist(char *data);                     /* function 89 */
void pbx_textfiles(char *data);                   /* function 90 */
