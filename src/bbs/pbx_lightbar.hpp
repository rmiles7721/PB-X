/* pbx_lightbar.hpp - PB-X: a light bar for menus with a picture (pbx_lightbar.cpp, docs/MENUKEYS.md) */
#pragma once
#include <chrono>
#include <functional>
#include <string>
#include <vector>

/* ---- arrow keys while such a menu is shown or waits (called by fossilio::readkey) */
extern bool pbx_arrows_on;
byte pbx_arrows_feed(byte c);          /* a byte from the caller: the key, or 0 = it is part of an arrow key */
byte pbx_arrows_late();                /* a key that waited to see if it starts an arrow key, 0 = none */

/* ---- the screens' width */
extern bool pbx_as_80;                 /* this menu is shown as for 80 columns on a wider, but too low, screen */
int pbx_view_cols(int cols);           /* the columns to choose screens, .INI files and prompts by */
int pbx_term_rows();                   /* the rows of the caller's window */
bool pbx_short_screen();               /* fewer than 80 columns and 35 rows: NAME.C40S before NAME.C40 */
extern std::string pbx_file_shown;     /* the file the last display file came from, "" = none */

class PbxLightbar
{
public:
   enum { TIMER = -1, AGAIN = -2 };    /* what wait() returns besides keys: the TIMER's seconds are over / show the menu again */

   ~PbxLightbar() { pause(); }
   void enter(const char *menu);                         /* another menu, or this one again after an item */
   void begin();                                         /* the menu is about to be shown ... */
   void picture(const char *name);                       /* ... with these pictures: reads NAME.INI */
   void prepare();                                       /* ... all were named */
   void shown(const char *name);                         /* that picture is on the screen now */
   void places(const std::function<void(int x, int y, int w)>& each) const;      /* where the items of the pictures shown are */
   void ready(const std::function<bool(const std::string&)>& can);    /* everything is shown.  can: this caller has an item with this key */
   void pause();                                         /* something else gets the keys and the screen */
   void used(const std::string& key);                    /* an item was chosen */

   bool active() const  { return present; }              /* there is a picture with a [Lightbar] */
   bool hasBars() const { return sel >= 0; }
   bool mayHave() const;                                 /* before it is shown: bars fit this screen */
   std::string key() const { return sel >= 0 ? bars[size_t(sel)].key : ""; }
   /* draws the bar as a picture (PbxHdMenu::bar) over these characters, the first <box> of them with the item's key; false = it can't */
   std::function<bool(int x, int y, const std::vector<unsigned short>& cells, int box, byte color)> picture_bar;
   int  wait(const char *hotkeys, long seconds);         /* hotkeys: only these end it, NULL = every key */

private:
   struct Bar { std::string key; int x, y, w; byte color; };
   struct Picture { std::string name, ini; int rows = 0; bool seen = false; std::vector<Bar> bars; };
   std::vector<Picture> pictures;
   std::vector<Bar> bars;                                /* the ones shown for this caller */
   std::vector<unsigned short> under;                    /* what the bar covers */
   std::string menu, at;
   bool present = false;
   int sel = -1, cols = 80, rows = 25;
   bool tried = false, drawn = false;                    /* the bar as a picture: for this item; it is there now */
   std::chrono::steady_clock::time_point moved;
   int box = 0;                                          /* characters before the item with its key, drawn with such a bar */

   bool fits(const Picture& p) const;
   void paint(bool on);
   void cover();
   bool draw();
   void move(int arrow);
};
