/*
 * pbx_taglines.cpp - PB-X: taglines, as Mystic 1.12 A49 does them
 *
 *   DATA\TAGLINES.DAT          the global taglines, one per line (Mystic's file)
 *   DATA\TAGLINES_<n>.DAT      user n's personal taglines (n = user record + 1)
 *   DATA\USERX\<n>.INI         TaglineMode = On / Off / Global / Personal
 *                              (default: PBX.INI [Taglines] DefaultMode, On)
 * On: the picker after the message is written: a list with a random tagline
 * under the bar; Global / Personal: one at random; Off: none.
 * The tagline is added to the message as "... <tagline>".
 *
 * Picker keys (Mystic's): Up/Down/PgUp/PgDn/Home/End, Enter uses the one under
 * the bar, Esc none, typing searches (Ctrl-A next match, Ctrl-Y clears),
 * Ctrl-R random, Ctrl-V the other database, Ctrl-K copy to personal, Ctrl-N a
 * new tagline (personal; global for the sysop while viewing it), Ctrl-D delete.
 * It is drawn with Mystic's TAGLINES template + TAGLINES.INI from the theme, or
 * without those (or when they are too wide) with prompts 844-847.
 * Without ANSI: prompt 441, Enter / R / S / N, and the arrows.
 */
#include "pbx_msgc.hpp"
#include "pbx_msgc_ini.hpp"
#include "pbx_browse.hpp"
#include "pbx_fit.hpp"
#include "pbx_settings.hpp"
#include "proboard.hpp"
#include "pbx_platform.h"
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <algorithm>

/* ------------------------------------------------------------ files */
static std::string
data_path(const std::string& name)
{
   const char *dd = pbx_data_dir();
   if(dd) return std::string(dd) + name;
   char host[1024];
   pbx_host_path(FileName(syspath, (char *)name.c_str()), host, sizeof host);
   return host;
}

static std::vector<std::string>
read_lines(const std::string& path)
{
   std::vector<std::string> v;
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return v;
   char b[512];
   while(fgets(b, sizeof b, f))
   {
      std::string l = b;
      l.erase(std::remove_if(l.begin(), l.end(), [](char c) { return (unsigned char)c < 32 || c == 127; }), l.end());
      if(l.size() > 75) l.resize(75);
      if(!l.empty()) v.push_back(l);
   }
   fclose(f);
   return v;
}

static bool
write_lines(const std::string& path, const std::vector<std::string>& v)
{
   FILE *f = fopen(path.c_str(), "wb");
   if(!f) return false;
   for(const std::string& l : v) fprintf(f, "%s\r\n", l.c_str());
   fclose(f);
   return true;
}

static std::string global_file()   { return data_path("TAGLINES.DAT"); }
static std::string personal_file() { return data_path("TAGLINES_" + std::to_string(user_recnr + 1) + ".DAT"); }

/* ------------------------------------------- the user's setting */
static std::string
userx_file(long record = -1)
{
   if(record < 0) record = user_recnr;
   std::string d = data_path("USERX");
   pbx_mkdir(d.c_str());
#ifdef _WIN32
   return d + "\\" + std::to_string(record + 1) + ".INI";
#else
   return d + "/" + std::to_string(record + 1) + ".INI";
#endif
}

std::string pbx_userx_get_of(long record, const std::string& key, const std::string& def);

/* PB-X per-user settings: DATA\USERX\<n>.INI, "Key = value" lines */
std::string
pbx_userx_get(const std::string& key, const std::string& def)
{
   return pbx_userx_get_of(user_recnr, key, def);
}

std::string
pbx_userx_get_of(long record, const std::string& key, const std::string& def)
{
   if(record < 0) return def;
   if(FILE *f = fopen(userx_file(record).c_str(), "rt"))
   {
      char b[512];
      while(fgets(b, sizeof b, f))
      {
         char *e = strchr(b, '=');
         if(!e) continue;
         std::string k(b, size_t(e - b)), v = e + 1;
         while(!k.empty() && k.back() == ' ') k.pop_back();
         while(!v.empty() && (v.back() == '\n' || v.back() == '\r' || v.back() == ' ')) v.pop_back();
         while(!v.empty() && v[0] == ' ') v.erase(0, 1);
         if(!strcasecmp(k.c_str(), key.c_str())) { fclose(f); return v; }
      }
      fclose(f);
   }
   return def;
}

/* the keys that have a value */
std::vector<std::string>
pbx_userx_keys(long record)
{
   std::vector<std::string> v;
   FILE *f = record < 0 ? NULL : fopen(userx_file(record).c_str(), "rt");
   if(!f) return v;
   char b[512];
   while(fgets(b, sizeof b, f))
   {
      const char *e = strchr(b, '=');
      if(!e || !e[1 + strspn(e + 1, " \r\n")]) continue;
      std::string k(b, size_t(e - b));
      while(!k.empty() && k.back() == ' ') k.pop_back();
      v.push_back(k);
   }
   fclose(f);
   return v;
}

void
pbx_userx_set(const std::string& key, const std::string& value)
{
   std::vector<std::string> keep;
   if(FILE *f = fopen(userx_file().c_str(), "rt"))
   {
      char b[512];
      while(fgets(b, sizeof b, f))
      {
         std::string l = b;
         while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
         size_t e = l.find('=');
         std::string k = e == std::string::npos ? l : l.substr(0, e);
         while(!k.empty() && k.back() == ' ') k.pop_back();
         if(strcasecmp(k.c_str(), key.c_str())) keep.push_back(l);
      }
      fclose(f);
   }
   if(!value.empty()) keep.push_back(key + " = " + value);
   if(FILE *f = fopen(userx_file().c_str(), "wt")) { for(auto& l : keep) fprintf(f, "%s\n", l.c_str()); fclose(f); }
}

std::string
pbx_tagline_mode()
{
   PbxSettings st;
   st.load(syspath);
   std::string d = st.get("Taglines", "DefaultMode", "On");
   return pbx_userx_get("TaglineMode", d.empty() ? "On" : d);
}

void
pbx_set_tagline_mode(const std::string& mode)
{
   pbx_userx_set("TaglineMode", mode);
}

/* ------------------------------------------------------ the picker */
static std::string
lower(std::string s)
{
   for(char& c : s) c = char(tolower((unsigned char)c));
   return s;
}

/* the plain one: prompt 441 */
static std::string
pick_plain(const std::vector<std::string>& tl)
{
   if(tl.empty()) return "";
   size_t at = size_t(rand()) % tl.size();
   for(;;)
   {
      const std::string& cur = tl[at];
      io << "\r\n";
      pbx_mc_raw("... " + cur);
      io << S_MC_TAGLINE_ASK;
      int k = pbx_mc_key();
      if(k == 13) return cur;
      if(k == 'r' || k == 'R') { at = size_t(rand()) % tl.size(); continue; }
      if(k == MK_UP)   { at = (at + tl.size() - 1) % tl.size(); continue; }
      if(k == MK_DOWN) { at = (at + 1) % tl.size(); continue; }
      if(k == 'n' || k == 'N' || k == MK_ESC) return "";
      if(k == 's' || k == 'S')
      {
         std::string q = lower(pbx_mc_ask(S_MC_TAGLINE_FIND, 30, ""));
         for(size_t i = 0; i < tl.size(); i++) if(lower(tl[i]).find(q) != std::string::npos) { at = i; break; }
      }
   }
}

/* the theme's template fits this screen */
static bool
template_fits(const PbxIni& ini)
{
   int x = 78, y = 12, a = 0;
   ini.coord("coord2", x, y, a);
   return x <= pbx_mc_cols() && y <= pbx_mc_rows();
}

/* own: no template, PB-X draws it with prompts 844-847 */
static std::string
pick_list(PbxIni& ini, bool own, std::vector<std::string>& global, std::vector<std::string>& personal)
{
   auto str = [&](int n, const char *def) { return ini.get("prompts", (std::string("str") + std::to_string(n)).c_str(), def); };
   int x1 = 2, y1 = 4, a1 = 0, x2 = 78, y2 = 12, a2 = 0, sx = 52, sy = 17, sa = 15;
   ini.coord("coord1", x1, y1, a1);
   ini.coord("coord2", x2, y2, a2);
   ini.coord("coord3", sx, sy, sa);
   int searchSize = ini.num("options", "search_size", 26);
   bool pct = ini.flag("percent", "active", false);
   int pFormat = ini.num("percent", "bar_format", 1), pLen = ini.num("percent", "bar_length", 9);
   int pX = ini.num("percent", "location_x", 79), pY = ini.num("percent", "location_y", 4);
   int pLow = ini.num("percent", "low_char", 176), pLowA = ini.num("percent", "low_attr", 8);
   int pHigh = ini.num("percent", "high_char", 219), pHighA = ini.num("percent", "high_attr", 9);
   std::string screen = ini.get("options", "display_file", "taglines");
   if(own) { x1 = 1; y1 = 3; x2 = pbx_mc_cols() - 1; y2 = pbx_mc_rows() - 2; pct = false; }
   int rows = y2 - y1 + 1;
   if(rows < 1) rows = 1;

   bool viewGlobal = !global.empty();
   std::string search;
   int sel = 0, top = 0;
   bool sysop = user.level >= 255 || !stricmp(user.name, cfg.sysopname);

   auto list = [&]() -> std::vector<std::string>& { return viewGlobal ? global : personal; };
   auto drawPercent = [&]()
   {
      if(!pct) return;
      int n = int(list().size());
      int fill = n <= 1 ? pLen : (sel * (pLen - 1)) / (n - 1) + 1;
      for(int i = 0; i < pLen; i++)
      {
         int x = pFormat == 0 ? pX + i : pX, y = pFormat == 0 ? pY : pY + i;
         pbx_mc_goto(x, y);
         io.fullcolor(byte(i < fill ? pHighA : pLowA));
         char c[2] = { char(i < fill ? pHigh : pLow), 0 };
         pbx_mc_raw(c);
      }
   };
   auto random = [&]()                                    /* one at random, in the middle of the ones around it */
   {
      int n = int(list().size());
      sel = n ? rand() % n : 0;
      top = std::max(0, std::min(n - rows, sel - rows / 2));
   };
   auto drawHead = [&]()
   {
      pbx_mc_goto(1, 1);
      io.fullcolor(7);
      io.clreol();
      pbx_mc_info({ std::to_string(list().size()), search.substr(0, size_t(std::max(0, std::min(searchSize, pbx_mc_cols() - 30)))) });
      pbx_fit_line((char *)S_TL_HEAD);
   };
   auto drawRows = [&]()
   {
      auto& l = list();
      if(sel >= int(l.size())) sel = int(l.size()) - 1;
      if(sel < 0) sel = 0;
      if(sel < top) top = sel;
      if(sel >= top + rows) top = sel - rows + 1;
      for(int r = 0; r < rows; r++)
      {
         int i = top + r;
         pbx_mc_goto(x1, y1 + r);
         if(i < int(l.size()))
         {
            pbx_mc_info({ l[size_t(i)], std::to_string(i + 1) });
            if(own)
            {
               std::string t = l[size_t(i)];
               t.resize(size_t(std::min(75, pbx_mc_cols() - 3)), ' ');
               pbx_mc_info({ t, std::to_string(i + 1) });
               io << (char *)(i == sel ? S_TL_ROW_BAR : S_TL_ROW);
               io.fullcolor(7);
            }
            else pbx_show_fields(str(i == sel ? 2 : 1, i == sel ? "|15|17 |$R75|&1 |XX" : "|07|16 |$R75|&1 |XX"));
         }
         else
         {
            io.fullcolor(7);
            pbx_mc_raw(std::string(size_t(x2 - x1 + 1), ' '));
         }
      }
      if(own) { drawHead(); pbx_mc_goto(1, y1 + sel - top); io.flush(); return; }
      drawPercent();
      pbx_mc_info({ std::to_string(l.size()) });
      io << (char *)str(viewGlobal ? 5 : 6, "").c_str();
      pbx_mc_goto(sx, sy);
      io.fullcolor(byte(sa));
      std::string s = search;
      if((int)s.size() > searchSize) s = s.substr(s.size() - size_t(searchSize));
      while((int)s.size() < searchSize) s += ' ';
      pbx_mc_raw(s);
      io << (char *)str(search.empty() ? 3 : 4, "").c_str();
      io.flush();
   };
   auto findFrom = [&](int from) -> bool
   {
      auto& l = list();
      std::string q = lower(search);
      for(size_t k = 0; k < l.size(); k++)
      {
         size_t i = (size_t(from) + k) % l.size();
         if(lower(l[i]).find(q) != std::string::npos) { sel = int(i); return true; }
      }
      return false;
   };
   auto redrawAll = [&]()
   {
      pbx_mc_cls();
      if(own)
      {
         pbx_mc_goto(1, pbx_mc_rows());
         pbx_fit_line((char *)S_TL_FOOT);
      }
      else pbx_mc_screen(screen.c_str());
      drawRows();
   };

   random();
   redrawAll();
   for(;;)
   {
      io.flush();
      int k = pbx_mc_key();
      auto& l = list();
      int n = int(l.size());
      if(k == MK_ESC) return "";
      if(k == 13) return n ? l[size_t(sel)] : "";
      if(k == MK_UP)   { if(sel > 0) sel--; }
      else if(k == MK_DOWN) { if(sel < n - 1) sel++; }
      else if(k == MK_PGUP) { sel -= rows; }
      else if(k == MK_PGDN) { sel += rows; if(sel >= n) sel = n - 1; }
      else if(k == MK_HOME) sel = 0;
      else if(k == MK_END)  sel = n - 1;
      else if(k == 18 && n) random();                                /* Ctrl-R */
      else if(k == 1 && !search.empty() && n) findFrom(sel + 1);     /* Ctrl-A */
      else if(k == 25) search.clear();                               /* Ctrl-Y */
      else if(own && k == 22)                                        /* Ctrl-V: the other list, no pop-up */
      {
         if(global.empty() || personal.empty()) continue;
         viewGlobal = !viewGlobal;
         search.clear();
         random();
      }
      else if(own && (k == 11 || k == 4 || k == 14)) continue;       /* those ask with the template's texts */
      else if(k == 22)
      {
         std::string p = str(7, "GP |#V#2#26#9# Select Database #-,G-Global Tagline Database,P-Personal Tagline Database,-#");
         if(p.empty()) continue;
         /* Mystic: the first word is the keys it answers with (G, P) */
         std::string keys = "GP";
         size_t sp = p.find(' ');
         if(sp != std::string::npos && sp <= 4) { keys = p.substr(0, sp); p = p.substr(sp + 1); }
         io << (char *)p.c_str();
         io.flush();
         int c = toupper((unsigned char)io.inputbuffer.getnext());   /* the key the pop-up chose (none after Esc) */
         if(keys.size() > 0 && c == toupper((unsigned char)keys[0])) viewGlobal = true;
         if(keys.size() > 1 && c == toupper((unsigned char)keys[1])) viewGlobal = false;
         search.clear();
         random();
         redrawAll();
         continue;
      }
      else if(k == 11 && n && viewGlobal)                            /* Ctrl-K */
      {
         io << (char *)str(8, "|#Y#2#10# Confirm #Copy selected Tagline to personal Tagline database?#").c_str();
         if(io.ask(1)) { personal.push_back(l[size_t(sel)]); write_lines(personal_file(), personal); }
         redrawAll();
         continue;
      }
      else if(k == 4 && n)                                            /* Ctrl-D */
      {
         if(viewGlobal && !sysop) { io << (char *)str(11, "|#B#2#10# Status #You do not have access to this function#").c_str(); redrawAll(); continue; }
         io << (char *)str(9, "|#Y#2#10# Confirm #Delete selected Tagline?#").c_str();
         if(io.ask(0))
         {
            l.erase(l.begin() + sel);
            write_lines(viewGlobal ? global_file() : personal_file(), l);
         }
         redrawAll();
         continue;
      }
      else if(k == 14)                                                 /* Ctrl-N */
      {
         bool toGlobal = viewGlobal && sysop;
         io << (char *)str(12, "|SS|#X#2# New Tagline #9#8#72#10#|[X11|[Y09").c_str();
         char b[76] = "";
         io.read(b, 75);
         io << (char *)str(13, "|RS").c_str();
         std::string t = b;
         while(!t.empty() && t.back() == ' ') t.pop_back();
         if(!t.empty())
         {
            if(toGlobal) { global.push_back(t); write_lines(global_file(), global); viewGlobal = true; }
            else { personal.push_back(t); write_lines(personal_file(), personal); viewGlobal = false; }
            sel = int(list().size()) - 1;
         }
         redrawAll();
         continue;
      }
      else if(k == 8 || k == 127) { if(!search.empty()) search.pop_back(); }
      else if(k >= 32 && k < 256)
      {
         if((int)search.size() < 75) search += char(k);
         if(n) findFrom(sel);
      }
      drawRows();
   }
}

/* the tagline to add to a message, "" for none */
std::string
pbx_choose_tagline()
{
   std::string mode = lower(pbx_tagline_mode());
   if(mode == "off" || mode == "no") return "";
   std::vector<std::string> global = read_lines(global_file()), personal = read_lines(personal_file());
   static bool seeded = false;
   if(!seeded) { srand(unsigned(time(NULL)) ^ unsigned(user_recnr)); seeded = true; }
   if(mode == "global")   return global.empty() ? "" : global[size_t(rand()) % global.size()];
   if(mode == "personal") return personal.empty() ? (global.empty() ? "" : global[size_t(rand()) % global.size()])
                                                   : personal[size_t(rand()) % personal.size()];
   if(global.empty() && personal.empty()) return "";
   PbxIni ini;
   if(ansi_mode)
   {
      bool own = !ini.load("TAGLINES.INI") || !template_fits(ini);
      return pick_list(ini, own, global, personal);
   }
   return pick_plain(global.empty() ? personal : global);
}

/* add it to the message text the editor wrote (MSGTMP) */
void
pbx_add_tagline(const char *msgtmp)
{
   std::string t = pbx_choose_tagline();
   pbx_mc_cls();
   if(t.empty()) return;
   if(FILE *f = fopen(msgtmp, "ab")) { fprintf(f, "\r\n... %s\r\n", t.c_str()); fclose(f); }
}

/* function 82 "tagmode": the caller sets their tagline mode */
void
pbx_tagline_mode_menu()
{
   std::string cur = pbx_tagline_mode();
   pbx_mc_info({ cur });
   int k = pbx_mc_popup((char *)S_MC_TAGMODE_TITLE, (char *)S_MC_TAGMODE_MENU);
   const char *m = k == 'O' ? "On" : k == 'G' ? "Global" : k == 'P' ? "Personal" : k == 'F' ? "Off" : nullptr;
   if(m) pbx_set_tagline_mode(m);
}
