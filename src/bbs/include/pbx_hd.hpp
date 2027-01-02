/* pbx_hd.hpp - PB-X: HD pictures over the menus (pbx_hd.cpp, docs/HD-MENUS.md) */
#pragma once
#include <string>
#include <vector>

void pbx_hd_ask();                     /* asks the caller's terminal what it can show, once (again when its window changes) */
bool pbx_hd_can();                     /* it can show them.  Never asks: false until pbx_hd_ask() did */

bool pbx_hd_beside(const char *name);   /* menu picture NAME has an HD one, of any size, in the caller's theme or one it falls back to */

/* a moving prompt BASE.ANM is to start: draws BASE.PNG in the middle of the cursor's row instead.  Says how many rows
   that are, and the first column and the columns; 0 = it can't */
int  pbx_hd_prompt(const std::string& base, int& x, int& cols);

/* around a value that a display code writes: while an HD picture may follow, the place is kept */
struct PbxHdValue { int x, y; PbxHdValue(); ~PbxHdValue(); };

/* a menu, or another screen of the theme with values on it */
class PbxHdMenu
{
public:
   ~PbxHdMenu();
   void begin();                       /* the menu is about to be shown */
   void shown();                       /* a menu picture was just shown (pbx_file_shown): is there an HD one beside it? */
   /* everything of the menu is on the screen: draws it.  text: where the items are; hotkeys: the keys that work, NULL = all */
   struct Place { int x, y, w, h; };
   void draw(const std::vector<Place>& text, const char *hotkeys);
   void leave();                       /* an item runs now */
private:
   std::string base;                   /* the file shown, without .ANS; "" = no HD picture */
   int cols = 0, rows = 0;             /* of the picture, in characters */
   std::vector<unsigned short> before; /* the screen with only the picture */
   bool over = false;                  /* a picture is on the screen now */
};
