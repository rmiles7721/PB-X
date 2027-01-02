/* pbx_hd.hpp - PB-X: HD pictures over the menus (pbx_hd.cpp, docs/HD-MENUS.md) */
#pragma once
#include <functional>
#include <string>
#include <vector>

void pbx_hd_ask();                     /* asks the caller's terminal what it can show, once (again when its window changes) */
bool pbx_hd_can();                     /* it can show them.  Never asks: false until pbx_hd_ask() did */

bool pbx_hd_beside(const char *name);   /* menu picture NAME has an HD one, of any size, in the caller's theme or one it falls back to */

/* a moving prompt BASE.ANM is to start: draws BASE.PNG in the middle of the cursor's row instead.  Says how many rows
   that are, and the first column and the columns; 0 = it can't */
int  pbx_hd_prompt(const std::string& base, int& x, int& cols);

/* the same with a place of its own: NAME.INI [HD] Prompt = column,row, and the picture is NAME.ANM.PNG.  It lies over the
   prompt as it is at its end and stays there.  false = there is none, or it can't */
bool pbx_hd_prompt_has(const std::string& base);
bool pbx_hd_prompt_over(const std::string& base);

/* where the HD picture drawn last is still to be seen, {} = nowhere.  art: only where the ANSI screen isn't empty */
std::function<bool(int x, int y)> pbx_hd_covers(bool art = false);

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
   /* the light bar as a picture, LIGHTBAR.PNG of the same theme, over these characters, with their letters on it */
   bool bar(int x, int y, const std::vector<unsigned short>& cells, int box, unsigned char color);
   void leave();                       /* an item runs now */
private:
   std::string base;                   /* the file shown, without .ANS; "" = no HD picture */
   int cols = 0, rows = 0;             /* of the picture, in characters */
   std::vector<unsigned short> before; /* the screen with only the picture */
   bool over = false;                  /* a picture is on the screen now */
};

/* around a display file that is shown by itself: no menu, no reader, not inside another one (fossilio::sendfile) */
class PbxHdFile
{
public:
   static bool off;                           /* this one is for a PbxHdMenu */
   explicit PbxHdFile(bool outermost);
   ~PbxHdFile();
   void opened(const std::string& file);      /* this one is about to be shown */
   void shown();                              /* all of it is on the screen: the HD picture beside it, if there is one */
private:
   PbxHdMenu *hd = nullptr;
   bool free_ = false, menu = false;
   std::vector<PbxHdMenu::Place> values;
   PbxHdFile(const PbxHdFile&);
   PbxHdFile& operator=(const PbxHdFile&);
};
