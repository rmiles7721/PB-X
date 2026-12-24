/*
 * listedit.cpp - PB-X: a list of lines, edited like the security levels:
 * Ins, Del, Enter; Alt-C copy, Ctrl-P paste; Alt-U / Alt-D move up / down
 */
#include <string.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <tswin.hpp>
#include "procfg.hpp"
#include "listedit.hpp"

static const std::vector<std::string> *g_items;
static int g_width;

static void
showLine(int i, int x, int y)
{
   char b[90];
   snprintf(b, sizeof b, " %3d  %-*.*s", i + 1, g_width - 7, g_width - 7, i < (int)g_items->size() ? (*g_items)[size_t(i)].c_str() : "");
   tsw_maputs(x, y, 0x30, b);
}

static bool
editLine(std::string& s, const char *title, const char *hint, int len)
{
   char v[81];
   snprintf(v, sizeof v, "%s", s.c_str());
   Field frm[] = { { FRM_STRING, v, 0, 0, 0, short(len > 80 ? 80 : len), short(len > 68 ? 68 : len), 3, 2 } };
   FormWindow w(3, 11, 77, 15, 0x3F, SHADOW | BRACKETS | CENTERED_X, CHISEL_BORDER, 0x3B, NULL, 0x31);
   w.define(frm, 1, 0x31, 0x4E);
   w.escKeeps = true;
   w.open();
   w.title(title, 0x3E);
   tsw_showfooter(hint, BAR_NORM, BAR_HIGH);
   tsw_cursoron();
   w.process();
   tsw_cursoroff();
   std::string n = v;
   while(!n.empty() && n.back() == ' ') n.pop_back();
   while(!n.empty() && n[0] == ' ') n.erase(0, 1);
   s = n;
   return !n.empty();
}

bool
edit_list(std::vector<std::string>& items, const char *title, const char *hint, int len, int width)
{
   static std::string clip;                 /* also from one list to another */
   std::vector<std::string> v = items;
   KEY keys[] = { KEY_INS, KEY_DEL, KEY_ALTC, KEY_CTLP, KEY_ALTU, KEY_ALTD, 0 };
   if(width > 76) width = 76;
   g_items = &v;
   g_width = width - 2;
   {
      SelectWindow sw((int)v.size(), 0x1F, showLine, 0, NULL, keys);
      int x1 = (80 - width) / 2 + 1;
      sw.open(x1, 4, x1 + width - 1, 21, 0x30, SHADOW, CHISEL_BORDER, 0x3F, NULL, 0x38);
      sw.title(title, 0x3E);
      for(;;)
      {
         tsw_showfooter("\x1<Ins>\x1 Add \x1<Del>\x1 Delete \x1<Enter>\x1 Edit \x1<AltC>\x1 Copy \x1<CtrlP>\x1 Paste \x1<AltU>\x1/\x1<AltD>\x1 Move", BAR_NORM, BAR_HIGH);
         g_items = &v;
         sw.redefine((int)v.size());
         int c = sw.process();
         if(c == SL_ESC) break;
         int at = v.empty() ? 0 : sw.current < 0 ? 0 : sw.current >= (int)v.size() ? (int)v.size() - 1 : sw.current;
         if(c == SL_HOTKEY)
         {
            switch(sw.hotkey)
            {
               case KEY_INS:
               {
                  std::string s;
                  if(editLine(s, title, hint, len)) { v.insert(v.begin() + at, s); sw.current = at; }
                  break;
               }
               case KEY_DEL:  if(!v.empty()) v.erase(v.begin() + at); break;
               case KEY_ALTC: if(!v.empty()) clip = v[size_t(at)]; break;
               case KEY_CTLP: if(!clip.empty()) v.insert(v.begin() + at, clip); break;
               case KEY_ALTU: if(at > 0 && !v.empty()) { std::swap(v[size_t(at)], v[size_t(at - 1)]); sw.current = at - 1; } break;
               case KEY_ALTD: if(at + 1 < (int)v.size()) { std::swap(v[size_t(at)], v[size_t(at + 1)]); sw.current = at + 1; } break;
            }
            continue;
         }
         if(!v.empty()) { std::string s = v[size_t(at)]; if(editLine(s, title, hint, len)) v[size_t(at)] = s; }
         else { std::string s; if(editLine(s, title, hint, len)) v.push_back(s); }
      }
   }
   if(v == items || ask_save() != 0) return false;
   items = v;
   return true;
}
