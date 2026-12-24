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
void pbx_send_file(const std::string& host);      /* a file by its host path, spaces allowed */
void pbx_gallery(char *data);                     /* function 88 */
void pbx_bbslist(char *data);                     /* function 89 */
void pbx_textfiles(char *data);                   /* function 90 */
