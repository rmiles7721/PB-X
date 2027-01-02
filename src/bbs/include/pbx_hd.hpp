/* pbx_hd.hpp - PB-X: HD pictures over the menus (pbx_hd.cpp, docs/HD-MENUS.md) */
#pragma once
#include <string>
#include <vector>

void pbx_hd_ask();                     /* asks the caller's terminal what it can show, once (again when its window changes) */
bool pbx_hd_can();                     /* it can show them.  Never asks: false until pbx_hd_ask() did */

bool pbx_hd_beside(const char *name);   /* menu picture NAME has an HD one, of any size, in the caller's theme or one it falls back to */

class PbxHdMenu
{
public:
   void begin();                       /* the menu is about to be shown */
   void shown();                       /* a menu picture was just shown (pbx_file_shown): is there an HD one beside it? */
   /* everything of the menu is on the screen: draws it.  text: where the items are; hotkeys: the keys that work */
   struct Place { int x, y, w, h; };
   void draw(const std::vector<Place>& text, const char *hotkeys);
   void leave();                       /* an item runs now */
private:
   std::string base;                   /* the file shown, without .ANS; "" = no HD picture */
   int cols = 0, rows = 0;             /* of the picture, in characters */
   std::vector<unsigned short> before; /* the screen with only the picture */
   bool over = false;                  /* a picture is on the screen now */
};
