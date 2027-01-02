/*
 * pbx_msged2.cpp - PB-X: Message Center posting and the built-in
 * Mystic-style full-screen editor.
 *
 * Screens and settings from the theme's TXTFILES, as Mystic 1.12 has them:
 *   MSG_EDITOR (.ANS)        the editor screen
 *   MSG_EDITOR.INI           [Options] text_attr quote_attr
 *                            [Coords]  Coord1 = left,top of the text window
 *                                      Coord2 = right,bottom of the text window
 *                                      Coord3 = 0,last text row while the quote window is open
 *                                      Coord4 = 0,first quote row,colour
 *                                      Coord5 = 0,last quote row,bar colour
 *                                      Coord6 = x,row,colour of the status line
 *                            [Prompts] str1 To field (&1), str2 Subject field (&2),
 *                                      str3 / str4 insert on / off, str6 no quote data,
 *                                      str7 Esc menu (keys, then a |#V box), str8 help,
 *                                      str10 abort question (|#Y box), str11 new subject
 *   MSG_EDITOR_QUOTE         drawn when the quote window opens
 *   MSG_EDITOR_HELP          help (str8)
 * Keys: arrows, Home, End, PgUp, PgDn, Ins, Del, Backspace, Enter, Ctrl-Y
 * (delete line), Ctrl-Q (quote), Ctrl-Z (save), Esc (the str7 menu: C
 * continue, S save, A abort, Q quote, H help, B subject).
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_MsgBase
#include <string>
#include <vector>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <algorithm>
#include <ctime>
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include <dirent.h>

#include "proboard.hpp"
#include "pbx_hooks.hpp"
#include "pbx_prompt.hpp"
#include "pbx_codes.hpp"
#include "pbx_msgc.hpp"
#include "pbx_callerset.hpp"
#include "pbx_prompt.hpp"
#include "pbx_msgc_ini.hpp"
#include "pbx_fit.hpp"
#include "hunspell.hxx"

/* ------------------------------------------------------- spell check
   Hunspell with Mystic's dictionary: DATA\DICTIONARY.AFF / .DIC.  Each
   caller turns it on or off with Ctrl-L (DATA\USERX\<n>.INI SpellCheck;
   new callers: PBX.INI [Editor] SpellCheck, default No). */
static Hunspell *g_speller = nullptr;
static bool g_spellTried = false;
static Hunspell *speller()
{
   if(g_spellTried) return g_speller;
   g_spellTried = true;
   const char *dd = pbx_data_dir();
   std::string base;
   if(dd) base = dd;
   else { char host[1024]; pbx_host_path(FileName(syspath, ""), host, sizeof host); base = host; }
   std::string aff = base + "DICTIONARY.AFF", dic = base + "DICTIONARY.DIC";
#ifndef _WIN32
   { char b[1024]; snprintf(b, sizeof b, "%s", aff.c_str()); pbx_resolve_case(b, sizeof b); aff = b; }
   { char b[1024]; snprintf(b, sizeof b, "%s", dic.c_str()); pbx_resolve_case(b, sizeof b); dic = b; }
#endif
   FILE *a = fopen(aff.c_str(), "rb"), *d = fopen(dic.c_str(), "rb");
   if(a) fclose(a);
   if(d) fclose(d);
   if(!a || !d) { LOG(2, "Spell check: no %s / %s", aff.c_str(), dic.c_str()); return nullptr; }
   try { g_speller = new Hunspell(aff.c_str(), dic.c_str()); } catch(...) { g_speller = nullptr; }
   return g_speller;
}
static bool word_char(unsigned char c) { return isalpha(c) || c == '\'' || c >= 128; }
static bool spell_ok(const std::string& w)
{
   Hunspell *h = speller();
   if(!h || w.size() < 2) return true;
   for(char c : w) if(isdigit((unsigned char)c)) return true;
   std::string t = w;
   while(!t.empty() && t.back() == '\'') t.pop_back();
   while(!t.empty() && t[0] == '\'') t.erase(0, 1);
   if(t.size() < 2) return true;
   return h->spell(t);
}
std::string pbx_userx_get(const std::string& key, const std::string& def);
void pbx_userx_set(const std::string& key, const std::string& value);

bool pbx_editor_draft = false;             /* the last editor run ended with "Save as draft" */

/* ---------------------------------------------------------- drafts
   DATA\DRAFTS\<user record + 1>_<YYYYMMDDhhmmss>.TXT:
     Area=<n>  To=<name>  Subject=<text>  Reply=<message number, 0 = none>
     then a blank line and the text.  Saved with "Save as draft", or by
     itself when the caller drops while writing (Mystic does both). */
static int  g_draftArea = 0;
static long g_draftReply = 0;
static std::string g_draftTo;

static std::string drafts_dir()
{
   const char *dd = pbx_data_dir();
   std::string d;
   if(dd) d = std::string(dd) + "DRAFTS";
   else { char host[1024]; pbx_host_path(FileName(syspath, "DRAFTS"), host, sizeof host); d = host; }
   pbx_mkdir(d.c_str());
#ifdef _WIN32
   return d + "\\";
#else
   return d + "/";
#endif
}

template<class V> static bool save_draft(const std::string& subj, const V& text)
{
   bool empty = true;
   for(auto& l : text) if(!l.empty()) empty = false;
   if(empty || g_draftArea <= 0) return false;
   time_t now = time(NULL);
   char stamp[32];
   strftime(stamp, sizeof stamp, "%Y%m%d%H%M%S", localtime(&now));
   std::string fn = drafts_dir() + std::to_string(user_recnr + 1) + "_" + stamp + ".TXT";
   FILE *f = fopen(fn.c_str(), "wb");
   if(!f) return false;
   fprintf(f, "Area=%d\r\nTo=%s\r\nSubject=%s\r\nReply=%ld\r\n\r\n", g_draftArea, g_draftTo.c_str(), subj.c_str(), g_draftReply);
   for(auto& l : text) fprintf(f, "%s\r\n", l.c_str());
   fclose(f);
   LOG(2, "Draft saved (area %d)", g_draftArea);
   return true;
}

static int g_editWidth = 0;                                 /* 82 edittext <n>: lines of at most n characters */

namespace
{
std::string initials(const std::string& name)
{
   std::string r;
   bool start = true;
   for(char c : name)
   {
      if(c == ' ') { start = true; continue; }
      if(start && isalpha((unsigned char)c)) r += char(toupper((unsigned char)c));
      start = false;
   }
   if(r.size() > 3) r = r.substr(0, 3);
   return r.empty() ? "?" : r;
}

/* parse "|#V#style#x#y# Title #K-text,K-text#" or "|#Y#style#y#Title#Text#" */
std::vector<std::string> hashFields(const std::string& s)
{
   std::vector<std::string> f;
   size_t p = s.find("|#");
   if(p == std::string::npos) return f;
   p += 2;
   while(p < s.size())
   {
      size_t e = s.find('#', p);
      if(e == std::string::npos) { f.push_back(s.substr(p)); break; }
      f.push_back(s.substr(p, e - p));
      p = e + 1;
   }
   return f;
}

bool yesNoBox(const std::string& def, const char *fallbackText)
{
   std::vector<std::string> f = hashFields(def);
   std::string title = f.size() > 3 ? f[3] : std::string((char *)S_POPUP_CONFIRM), text = f.size() > 4 ? f[4] : fallbackText;
   int c = pbx_mc_popup((" " + title + " ").c_str(), (char *)S_POPUP_YESNO, f.size() > 1 ? atoi(f[1].c_str()) : 1, 0, f.size() > 2 ? atoi(f[2].c_str()) : 0);
   (void)text;
   return c == 'Y';
}

/* a line on the screen.  join, only used for a post: how it goes on in the next line, which is the same paragraph */
struct Line : std::string
{
   char join = 0;                            /* 0: it doesn't, ' ': the space between them was left out, 1: a long word, cut */
   Line(const std::string& s = "", char j = 0) : std::string(s), join(j) {}
   Line(const char *s) : std::string(s) {}
};

struct Editor
{
   PbxIni ini;
   std::vector<Line> lines { Line() };
   size_t most = 0;                          /* a post for a social network: at most this many characters, and paragraphs; 0 = a message */
   long leftShown = -1;
   std::string first, note;                  /* the post to begin with; a line about it for a screen without the theme's */
   int cx = 0, cy = 0, top = 0;
   bool insert = true;
   int x1 = 1, y1 = 6, x2 = 79, y2 = 22;
   int qTopText = 12, qy1 = 15, qy2 = 22, qAttr = 7, qBar = 27;
   int sx = 1, sy = 24, sAttr = 7;
   int textAttr = 7, quoteAttr = 9;
   bool quoting = false;
   std::vector<std::string> quote;
   bool quoteHead = false;                   /* quote[0] is the "On ..., ... said the following" line */
   int qsel = 0, qtop = 0;
   std::string to, subj;
   bool tmpl = false, small = false;
   bool spellOn = false;
   int spellAttr = 12;
   bool autoSuggest = true, suggestDelay = true, suggestShown = false;

   std::string str(int n, const char *def = "") { return ini.get("prompts", (std::string("str") + std::to_string(n)).c_str(), def); }
   int width() { int w = std::max(10, x2 - x1 + 1); return g_editWidth > 10 ? std::min(w, g_editWidth + 1) : w; }
   int bottom() { return quoting ? std::min(qTopText, y2) : y2; }
   int rows() { return std::max(1, bottom() - y1 + 1); }

   void setup()
   {
      ini.load("MSG_EDITOR.INI");
      if(!pbx_petscii && (!pbx_mc_screen_fits("MSG_EDITOR") || !pbx_mc_screen_fits("MSG_EDITOR_QUOTE")))
      {
         /* the theme's are taller than this screen: its texts are used, its places aren't */
         small = true;
         for(auto i = ini.data.begin(); i != ini.data.end();) i = i->first.compare(0, 7, "coords.") ? std::next(i) : ini.data.erase(i);
         for(const char *s : { "str1", "str2", "str3", "str4", "str14", "str15", "str16", "str17" }) ini.data.erase(std::string("prompts.") + s);
      }
      int a;
      ini.coord("Coord1", x1, y1, a);
      ini.coord("Coord2", x2, y2, a);
      int dummy;
      if(ini.coord("Coord3", dummy, qTopText, a)) {}
      if(ini.coord("Coord4", dummy, qy1, a) && a >= 0) qAttr = a;
      if(ini.coord("Coord5", dummy, qy2, a) && a >= 0) qBar = a;
      if(ini.coord("Coord6", sx, sy, a) && a >= 0) sAttr = a;
      textAttr = ini.num("options", "text_attr", 7);
      quoteAttr = ini.num("options", "quote_attr", 9);
      spellAttr = ini.num("options", "spell_attr", 12);
      autoSuggest = ini.flag("options", "auto_suggest", true);
      suggestDelay = ini.flag("options", "suggest_delay", true);
      {
         PbxSettings st;
         st.load(syspath);
         std::string def = st.get("Editor", "SpellCheck", "No");
         std::string v = pbx_userx_get("SpellCheck", def);
         spellOn = !v.empty() && strchr("YyTt1", v[0]) && speller();
      }
      if(x1 < 1) x1 = 1;
      if(x2 < x1) x2 = 79;
      if(y2 < y1) y2 = pbx_mc_rows() - 2;
   }

   void fields()
   {
      pbx_mc_info({ to, subj });
      io << (char *)str(1, "").c_str();
      io << (char *)str(2, "").c_str();
      io << (char *)str(insert ? 3 : 4, "").c_str();
      io << (char *)str(spellOn ? 14 : 15, "").c_str();
   }

   void drawScreen()
   {
      if(most) { leftShown = long(most - length()); subj = leftText(); }
      tmpl = !small && pbx_mc_screen("MSG_EDITOR");
      if(!tmpl)
      {
         pbx_mc_cls();
         pbx_say((char *)S_MC_EDIT_HEAD, { to, most ? note : subj });
         x1 = 1; y1 = 4; x2 = std::min(79, pbx_mc_cols() - 1); y2 = pbx_mc_rows() - 1;
         if(small || most) sy = pbx_mc_rows();
         if(most) { sx = 1; autoSuggest = false; leftShown = -1; }      /* that line has the characters left */
         if(qTopText > y2) qTopText = y2 - 9;
      }
      else fields();
      if(quoting) drawQuote(true);
      drawText(0);
   }

   bool isQuote(const std::string& l) { size_t g = l.find('>'); return g != std::string::npos && g < 6; }

   void drawLine(int i)
   {
      int y = y1 + i - top;
      if(y < y1 || y > bottom()) return;
      pbx_mc_goto(x1, y);
      if(i < int(lines.size()))
      {
         const std::string& t = lines[size_t(i)];
         if(spellOn && !isQuote(t))
         {
            /* words the dictionary doesn't know in spell_attr */
            size_t p = 0;
            while(p < t.size())
            {
               size_t e = p;
               if(word_char((unsigned char)t[p])) { while(e < t.size() && word_char((unsigned char)t[e])) e++; }
               else { while(e < t.size() && !word_char((unsigned char)t[e])) e++; }
               std::string part = t.substr(p, e - p);
               bool bad = word_char((unsigned char)t[p]) && !(int(i) == cy && int(e) == cx) && !spell_ok(part);
               io.fullcolor(byte(bad ? spellAttr : textAttr));
               pbx_mc_raw(part);
               p = e;
            }
         }
         else
         {
            io.fullcolor(byte(isQuote(t) ? quoteAttr : textAttr));
            pbx_mc_raw(t);
         }
      }
      io.fullcolor(byte(textAttr));
      int len = i < int(lines.size()) ? int(lines[size_t(i)].size()) : 0;
      if(x1 + len <= x2) { for(int k = x1 + len; k <= x2; k++) io << ' '; }
   }
   void drawText(int from)
   {
      for(int i = std::max(from, top); i < top + rows(); i++) drawLine(i);
   }
   void place()
   {
      if(cy < top) { top = cy; drawText(top); }
      if(cy >= top + rows()) { top = cy - rows() + 1; drawText(top); }
      pbx_mc_goto(x1 + cx, y1 + cy - top);
   }

   void status(const std::string& s)
   {
      pbx_mc_goto(sx > 0 ? sx : 1, sy);
      io.fullcolor(byte(sAttr));
      pbx_mc_raw(s);
      io.clreol();
   }

   /* word wrap from line i on */
   void wrap(int i)
   {
      int w = width() - 1;
      while(i < int(lines.size()) && int(lines[size_t(i)].size()) > w)
      {
         std::string& l = lines[size_t(i)];
         size_t cut = l.rfind(' ', size_t(w));
         if(cut == std::string::npos || cut == 0) cut = size_t(w);
         std::string rest = l.substr(cut);
         l.resize(cut);
         if(!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
         bool cursorMoves = cy == i && cx > int(cut);
         if(cursorMoves) { cx -= int(cut) + 1; if(cx < 0) cx = 0; cy++; }
         lines.insert(lines.begin() + i + 1, rest);
         i++;
      }
   }

   /* ------------------------------------------------- a post: paragraphs
      What the lines show is always the paragraph wrapped anew, so the text that goes out has line ends only where Enter was pressed. */
   struct Para { int a, b; std::string s; size_t off; };    /* lines a to b; the cursor's place in it */
   Para para(int y, int x)
   {
      Para p { y, y, "", 0 };
      while(p.a > 0 && lines[size_t(p.a - 1)].join) p.a--;
      while(p.b + 1 < int(lines.size()) && lines[size_t(p.b)].join) p.b++;
      for(int i = p.a; i <= p.b; i++)
      {
         if(i == y) p.off = p.s.size() + size_t(x);
         p.s += lines[size_t(i)];
         if(lines[size_t(i)].join == ' ') p.s += ' ';
      }
      return p;
   }
   void addPara(std::vector<Line>& out, const std::string& s)
   {
      const size_t w = size_t(width() - 1);
      size_t p = 0;
      while(s.size() - p > w)
      {
         const size_t cut = s.rfind(' ', p + w);
         if(cut == std::string::npos || cut <= p) { out.push_back(Line(s.substr(p, w), 1)); p += w; }
         else { out.push_back(Line(s.substr(p, cut - p), ' ')); p = cut + 1; }
      }
      out.push_back(Line(s.substr(p)));
   }
   /* these paragraphs take the place of lines a to b; the cursor is at off of the last one */
   void setParas(int a, int b, const std::vector<std::string>& ps, size_t off)
   {
      const std::vector<Line> old = lines;
      std::vector<Line> in;
      size_t i = 0;
      for(const std::string& s : ps) { i = in.size(); addPara(in, s); }
      while(in[i].join && (off > in[i].size() || (off == in[i].size() && in[i].join == 1))) { off -= in[i].size() + (in[i].join == ' '); i++; }
      cy = a + int(i); cx = int(off);
      lines.erase(lines.begin() + a, lines.begin() + b + 1);
      lines.insert(lines.begin() + a, in.begin(), in.end());
      for(int y = top; y < top + rows(); y++)
      {
         const std::string was = y < int(old.size()) ? std::string(old[size_t(y)]) : "", is = y < int(lines.size()) ? std::string(lines[size_t(y)]) : "";
         if(was != is || y == cy) drawLine(y);
      }
   }
   size_t length()
   {
      size_t n = 0;
      for(size_t i = 0; i < lines.size(); i++) n += lines[i].size() + (i + 1 < lines.size() && lines[i].join != 1);
      return n;
   }
   std::string leftText()
   {
      std::string n = std::to_string(std::max(0L, leftShown));
      return pbx_words(pbx_fill((char *)S_SOCIAL_LEFT, { std::string(n.size() < 4 ? 4 - n.size() : 0, ' ') + n }));
   }
   void showLeft()
   {
      const long n = long(most) - long(length());
      if(n == leftShown) return;
      leftShown = n;
      subj = leftText();
      const std::string field = tmpl ? str(2, "") : "";
      if(field.empty()) { status(subj); return; }
      pbx_mc_info({ to, subj });
      io << (char *)field.c_str();
   }
   /* the keys that change the text; false: not one of them */
   bool postKey(int k)
   {
      Para p = para(cy, cx);
      const bool room = length() < most;
      if(k == 13)
      {
         if(!room) { io << '\x07'; return true; }
         setParas(p.a, p.b, { p.s.substr(0, p.off), p.s.substr(p.off) }, 0);
      }
      else if(k == 8)
      {
         if(p.off) { p.s.erase(p.off - 1, 1); setParas(p.a, p.b, { p.s }, p.off - 1); }
         else if(p.a > 0) { const Para q = para(p.a - 1, 0); setParas(q.a, p.b, { q.s + p.s }, q.s.size()); }
      }
      else if(k == MK_DEL || k == 127)
      {
         if(p.off < p.s.size()) { p.s.erase(p.off, 1); setParas(p.a, p.b, { p.s }, p.off); }
         else if(p.b + 1 < int(lines.size())) { const Para q = para(p.b + 1, 0); setParas(p.a, q.b, { p.s + q.s }, p.off); }
      }
      else if(k == 25)                                       /* Ctrl-Y: the line on the screen */
      {
         if(p.a == p.b) { if(lines.size() > 1) lines.erase(lines.begin() + cy); else lines[0].clear(); cx = 0; drawText(cy); return true; }
         const size_t at = para(cy, 0).off;
         p.s.erase(at, cy < p.b ? para(cy + 1, 0).off - at : std::string::npos);
         setParas(p.a, p.b, { p.s }, at);
      }
      else if(k >= 32 && k < 256)
      {
         if(!insert && p.off < p.s.size()) p.s[p.off] = char(k);
         else if(!room) { io << '\x07'; return true; }
         else p.s.insert(p.off, 1, char(k));
         setParas(p.a, p.b, { p.s }, p.off + 1);
      }
      else return false;
      return true;
   }
   /* as it goes out: no spaces at the ends of lines, no empty lines around it, one at most in a row */
   std::string postText()
   {
      std::string t;
      int blank = 0;
      for(int i = 0; i < int(lines.size());)
      {
         Para p = para(i, 0);
         i = p.b + 1;
         while(!p.s.empty() && p.s.back() == ' ') p.s.pop_back();
         if(p.s.empty()) { blank++; continue; }
         if(!t.empty()) t += blank ? "\n\n" : "\n";
         t += p.s;
         blank = 0;
      }
      return t;
   }

   /* --------------------------------------------------- quote window */
   void drawQuote(bool frame)
   {
      if(frame)
      {
         if(small) pbx_mc_cls();
         if(small || !pbx_mc_screen("MSG_EDITOR_QUOTE"))
         {
            pbx_mc_goto(1, qy1 - 1);
            pbx_fit_line((char *)S_QUOTE_LINE);
         }
         drawText(top);
      }
      int h = std::max(1, qy2 - qy1 + 1);
      if(qsel < qtop) qtop = qsel;
      if(qsel >= qtop + h) qtop = qsel - h + 1;
      for(int r = 0; r < h; r++)
      {
         int i = qtop + r;
         pbx_mc_goto(1, qy1 + r);
         io.fullcolor(byte(i == qsel ? qBar : qAttr));
         std::string l = i < int(quote.size()) ? quote[size_t(i)] : "";
         l.resize(size_t(std::min(79, pbx_mc_cols() - 1)), ' ');
         pbx_mc_raw(l);
      }
      io.fullcolor(byte(textAttr));
   }

   /* line i of the quote goes into the message; an empty line follows the header line */
   void addQuote(int i)
   {
      lines.insert(lines.begin() + cy, quote[size_t(i)]);
      cx = 0;
      if(i == 0 && quoteHead)
      {
         size_t before = lines.size();
         wrap(cy);                                      /* a long name, or a narrow screen */
         cy += int(lines.size() - before) + 1;
         lines.insert(lines.begin() + cy, "");
      }
      cy++;
   }

   /* the caller's setting "quote" is off: the lines with numbers, first and last are asked */
   void quoteByNumber()
   {
      pbx_mc_cls();
      linecounter(1);
      for(size_t i = 0; i < quote.size(); i++)
      {
         pbx_say((char *)S_QUOTE_NUM_LINE, { std::to_string(i + 1), quote[i] });
         if(linecounter()) break;
      }
      int a = atoi(pbx_mc_ask(S_QUOTE_NUM_FROM, 4, "").c_str());
      if(a >= 1 && a <= int(quote.size()))
      {
         pbx_mc_info({ std::to_string(quote.size()) });
         int b = atoi(pbx_mc_ask(S_QUOTE_NUM_TO, 4, "").c_str());
         if(b < 1 || b > int(quote.size())) b = int(quote.size());
         for(int i = a; i <= b; i++) addQuote(i - 1);
         cx = 0;
         if(cy >= int(lines.size())) lines.push_back("");
         if(cy >= top + rows()) top = cy - rows() + 1;
      }
      drawScreen();
   }

   void quoteMode()
   {
      if(quote.empty()) { io << (char *)str(6, "|#B#2#10#Status#No quote data available#").c_str(); pbx_mc_key(); drawScreen(); return; }
      if(!pbx_caller_set(PBX_SET_QUOTE)) { quoteByNumber(); return; }
      quoting = true;
      if(cy >= top + rows()) top = cy - rows() + 1;
      drawQuote(true);
      for(;;)
      {
         drawQuote(false);
         int k = pbx_mc_key();
         if(k == MK_UP && qsel > 0) qsel--;
         else if(k == MK_DOWN && qsel + 1 < int(quote.size())) qsel++;
         else if(k == MK_PGUP) qsel = std::max(0, qsel - (qy2 - qy1 + 1));
         else if(k == MK_PGDN) qsel = std::min(int(quote.size()) - 1, qsel + (qy2 - qy1 + 1));
         else if(k == 13 || k == ' ')
         {
            addQuote(qsel);
            cx = 0;
            if(qsel + 1 < int(quote.size())) qsel++;
            if(cy >= top + rows()) top = cy - rows() + 1;
            drawText(top);
         }
         else if(k == MK_ESC || k == 'q' || k == 'Q') break;
      }
      quoting = false;
      drawScreen();
   }

   /* ---------------------------------------------------------- run */
   /* the word at (or just before) the cursor: its start and end */
   bool wordAt(size_t& a, size_t& b)
   {
      const std::string& l = lines[size_t(cy)];
      size_t p = size_t(cx);
      if(p > l.size()) p = l.size();
      if((p == l.size() || !word_char((unsigned char)l[p])) && p > 0 && word_char((unsigned char)l[p - 1])) p--;
      if(p >= l.size() || !word_char((unsigned char)l[p])) return false;
      a = p; b = p;
      while(a > 0 && word_char((unsigned char)l[a - 1])) a--;
      while(b < l.size() && word_char((unsigned char)l[b])) b++;
      return true;
   }

   /* Ctrl-W: suggestions for the word under the cursor */
   void suggestBox()
   {
      Hunspell *h = speller();
      size_t a, b;
      if(!h || !wordAt(a, b)) return;
      std::string w = lines[size_t(cy)].substr(a, b - a);
      std::vector<std::string> sug = h->suggest(w);
      if(sug.empty()) return;
      std::string items;
      static const char keys[] = "123456789";
      for(size_t i = 0; i < sug.size() && i < 9; i++) { if(!items.empty()) items += ","; items += std::string(1, keys[i]) + "-" + sug[i]; }
      int k = pbx_mc_popup((" " + w + " ").c_str(), items);
      const char *p = k ? strchr(keys, k) : nullptr;
      if(p && size_t(p - keys) < sug.size())
      {
         std::string r = sug[size_t(p - keys)];
         if(!most)
         {
            lines[size_t(cy)].replace(a, b - a, r);
            cx = int(a + r.size());
            wrap(cy);
         }
         else if(length() - (b - a) + r.size() <= most)
         {
            Para q = para(cy, int(a));
            q.s.replace(q.off, b - a, r);
            setParas(q.a, q.b, { q.s }, q.off + r.size());
         }
      }
      drawScreen();
   }

   /* the suggestion line (Coord6, str16 / str17) for the word being typed */
   void autoSuggestLine()
   {
      if(!spellOn || !autoSuggest) return;
      size_t a, b;
      std::string text;
      if(wordAt(a, b))
      {
         std::string w = lines[size_t(cy)].substr(a, b - a);
         if(!spell_ok(w))
         {
            std::vector<std::string> sug = speller()->suggest(w);
            for(size_t i = 0; i < sug.size() && i < 6; i++) text += (i ? "  " : "") + sug[i];
         }
      }
      if(text.empty())
      {
         if(suggestShown) { io << (char *)str(17, "").c_str(); status(""); suggestShown = false; }
         return;
      }
      io << (char *)str(16, "").c_str();
      io.fullcolor(byte(sAttr));
      pbx_mc_raw(" " + text);
      io.clreol();
      suggestShown = true;
   }

   /* U: a text file the caller uploads goes in at the cursor (Mystic "Upload Content") */
   void uploadContent()
   {
      io << (char *)str(13, "|CR|09File Name|CR:").c_str();
      std::string dos = std::string(syspath) + "NODE" + std::to_string(node_number) + "\\MSGUP\\";
      char host[1024];
      pbx_host_path(dos.c_str(), host, sizeof host);
      {
         std::string h = host, part;
         for(size_t i = 0; i < h.size(); i++)
            if((h[i] == '/' || h[i] == '\\') && i > 2) { part = h.substr(0, i); pbx_mkdir(part.c_str()); }
         pbx_mkdir(h.c_str());
      }
      { DirScan old((char *)(dos + "*.*").c_str()); for(; int(old); old++) unlink((char *)(std::string(host) + (char *)old.name()).c_str()); }
      upload((char *)(dos + " /D /N").c_str());
      std::string got;
      { DirScan scan((char *)(dos + "*.*").c_str()); if(int(scan)) got = (char *)scan.name(); }
      if(got.empty()) { io << S_MC_UPLOAD_NONE; drawScreen(); return; }
      std::string path = std::string(host) + got;
      FILE *f = fopen(path.c_str(), "rb");
      std::vector<std::string> in;
      if(f)
      {
         std::string l;
         int c;
         while((c = fgetc(f)) != EOF && in.size() < 2000)
         {
            if(c == '\r') continue;
            if(c == '\n') { in.push_back(l); l.clear(); continue; }
            if(c == '\t') { l += "   "; continue; }
            if(c >= 32 || c < 0) l += char(c);
         }
         if(!l.empty()) in.push_back(l);
         fclose(f);
      }
      unlink(path.c_str());
      int at = cy;
      for(const std::string& l : in) lines.insert(lines.begin() + (++at), l);
      for(int y = cy + 1; y <= at && y < int(lines.size()); y++) wrap(y);
      cy = std::min(at, int(lines.size()) - 1);
      cx = 0;
      drawScreen();
   }

   int run()          /* 1 save, 0 abort, 2 save as a draft */
   {
      setup();
      drawScreen();
      if(most)                                               /* the width is known now */
      {
         lines.clear();
         for(size_t a = 0, b; ; a = b + 1) { b = first.find('\n', a); addPara(lines, first.substr(a, b == std::string::npos ? b : b - a)); if(b == std::string::npos) break; }
         drawText(0);
      }
      for(;;)
      {
         if(cy >= int(lines.size())) cy = int(lines.size()) - 1;
         if(cx > int(lines[size_t(cy)].size())) cx = int(lines[size_t(cy)].size());
         if(most) showLeft();
         place();
         if(spellOn && autoSuggest && !pbx_mc_key_within(suggestDelay ? 500 : 0)) { autoSuggestLine(); place(); }
         int k = pbx_mc_key();
         std::string& l = lines[size_t(cy)];
         if(most && (k == 17 || (k == 23 && !spellOn))) continue;             /* nothing to quote */
         if(most && postKey(k)) continue;
         if(k == 23 && spellOn) { suggestBox(); continue; }    /* Ctrl-W */
         if(k == 12)                                          /* Ctrl-L: spell check on / off */
         {
            spellOn = !spellOn && speller();
            pbx_userx_set("SpellCheck", spellOn ? "Yes" : "No");
            if(tmpl) io << (char *)str(spellOn ? 14 : 15, "").c_str();
            drawText(top);
            continue;
         }
         if(k == MK_UP) { if(cy > 0) cy--; }
         else if(k == MK_DOWN) { if(cy + 1 < int(lines.size())) cy++; }
         else if(k == MK_LEFT) { if(cx > 0) cx--; else if(cy > 0) { cy--; cx = int(lines[size_t(cy)].size()); } }
         else if(k == MK_RIGHT) { if(cx < int(l.size())) cx++; else if(cy + 1 < int(lines.size())) { cy++; cx = 0; } }
         else if(k == MK_HOME) cx = 0;
         else if(k == MK_END) cx = int(l.size());
         else if(k == MK_PGUP) cy = std::max(0, cy - rows());
         else if(k == MK_PGDN) cy = std::min(int(lines.size()) - 1, cy + rows());
         else if(k == MK_INS) { insert = !insert; if(tmpl) io << (char *)str(insert ? 3 : 4, "").c_str(); }
         else if(k == 13)
         {
            std::string rest = l.substr(size_t(cx));
            l.resize(size_t(cx));
            lines.insert(lines.begin() + cy + 1, rest);
            cy++; cx = 0;
            drawText(cy - 1);
         }
         else if(k == 8)
         {
            if(cx > 0) { l.erase(size_t(cx - 1), 1); cx--; drawLine(cy); }
            else if(cy > 0)
            {
               cx = int(lines[size_t(cy - 1)].size());
               lines[size_t(cy - 1)] += l;
               lines.erase(lines.begin() + cy);
               cy--;
               wrap(cy);
               drawText(cy);
            }
         }
         else if(k == MK_DEL || k == 127)
         {
            if(cx < int(l.size())) { l.erase(size_t(cx), 1); drawLine(cy); }
            else if(cy + 1 < int(lines.size())) { l += lines[size_t(cy + 1)]; lines.erase(lines.begin() + cy + 1); wrap(cy); drawText(cy); }
         }
         else if(k == 25)                                    /* Ctrl-Y */
         {
            if(lines.size() > 1) lines.erase(lines.begin() + cy); else lines[0].clear();
            cx = 0;
            drawText(cy);
         }
         else if(k == 17) quoteMode();                       /* Ctrl-Q */
         else if(k == 26) return 1;                          /* Ctrl-Z */
         else if(k == MK_ESC)
         {
            std::string m = str(7, "?ACDHQSB |#V#2#28#7# Editor Commands #C-Continue Message,S-Save Message,A-Abort Message,Q-Quote Message,H-Help,B-Change Subject,-#");
            std::vector<std::string> f = hashFields(m);
            std::string title = f.size() > 4 ? f[4] : " Editor Commands ";
            std::string items = f.size() > 5 ? f[5] : "C-Continue Message,S-Save Message,A-Abort Message";
            std::string keep;                                /* only what PB-X does */
            size_t a = 0;
            while(a <= items.size())
            {
               size_t b = items.find(',', a);
               std::string it = items.substr(a, b == std::string::npos ? std::string::npos : b - a);
               a = b == std::string::npos ? items.size() + 1 : b + 1;
               if(toupper((unsigned char)it.c_str()[0]) == 'F' && g_draftArea <= 0) continue;   /* a text file, not a message: no drafts */
               if(it.size() > 2 && strchr(most ? "CSAH" : "CSAQHBFTU", toupper((unsigned char)it[0]))) { if(!keep.empty()) keep += ','; keep += it; }
            }
            int c = pbx_mc_popup(title.c_str(), keep, f.size() > 1 ? atoi(f[1].c_str()) : 1, f.size() > 4 ? atoi(f[2].c_str()) : 0, f.size() > 4 ? atoi(f[3].c_str()) : 0);
            if(c == 'S') return 1;
            if(c == 'F')                                     /* save as a draft */
            {
               if(yesNoBox(str(18, "|#Y#2#10#Confirm#Save as draft message?#"), "Save as draft message?")) return 2;
            }
            else if(c == 'U') { uploadContent(); continue; }
            else if(c == 'T')                                /* tagline mode (Mystic str19) */
            {
               std::string t = str(19, "SDGP |#V#2#20#8# Tagline Mode #-,S-Select a Tagline when saving,D-Do not ask for a Tagline,G-Automatically apply Global Tagline,P-Automatically apply Personal Tagline,-#");
               std::string keys = "SDGP";
               size_t sp = t.find(' ');
               if(sp != std::string::npos && sp <= 6) { keys = t.substr(0, sp); t = t.substr(sp + 1); }
               io << (char *)t.c_str();
               io.flush();
               int m = toupper((unsigned char)io.inputbuffer.getnext());
               static const char *modes[] = { "On", "Off", "Global", "Personal" };
               for(size_t i = 0; i < keys.size() && i < 4; i++)
                  if(m == toupper((unsigned char)keys[i])) pbx_set_tagline_mode(modes[i]);
            }
            if(c == 'A')
            {
               if(yesNoBox(str(10, "|#Y#2#10#Confirm#Abort message?#"), "Abort message?")) return 0;
            }
            else if(c == 'Q') { quoteMode(); continue; }
            else if(c == 'H') { std::string h = str(8, "|DFmsg_editor_help|"); pbx_paused = false; io << (char *)h.c_str(); if(!pbx_paused) pbx_mc_key(); }
            else if(c == 'B')
            {
               io << (char *)str(11, "").c_str();
               char b[80];
               strncpy(b, subj.c_str(), sizeof b - 1); b[sizeof b - 1] = 0;
               io.read(b, 60, READMODE_NOFIELD);
               if(b[0]) subj = b;
            }
            drawScreen();
         }
         else if(k >= 32 && k < 256)
         {
            if(insert || cx >= int(l.size())) l.insert(size_t(cx), 1, char(k)); else l[size_t(cx)] = char(k);
            cx++;
            if(int(l.size()) >= width()) { wrap(cy); drawText(std::max(0, cy - 1)); }
            else drawLine(cy);
         }
      }
   }
};
} // namespace

static Editor *g_activeEditor = nullptr;

/* exit_proboard (a hang-up, time up) while the editor is open: keep a draft */
void pbx_editor_emergency_draft()
{
   Editor *e = g_activeEditor;
   g_activeEditor = nullptr;
   if(e) { try { save_draft(e->subj, e->lines); } catch(...) {} }
}

bool pbx_mystic_editor(const std::string& to, std::string& subj, const std::vector<std::string>& quote,
                       const std::string& quoteFrom, const std::string& quoteDate, bool startFromMsgtmp)
{
   Editor e;
   e.to = to;
   e.subj = subj;
   std::string pre = " " + initials(quoteFrom) + "> ";
   if(!quoteFrom.empty() && !quote.empty())                     /* the first line to quote; only added when it is picked */
   {
      pbx_mc_info({ quoteDate, quoteFrom });
      std::string h;
      for(const char *p = S_MC_QUOTE_HEADER; *p; p++)
      {
         if(*p == '|' && p[1] == '&' && p[2] >= '0' && p[2] <= '9') { h += pbx_prompt_info[p[2] - '0']; p += 2; continue; }
         h += *p;
      }
      if(!h.empty()) { e.quote.push_back(h); e.quoteHead = true; }
   }
   for(const std::string& l : quote) e.quote.push_back(l.empty() ? "" : pre + l);
   if(startFromMsgtmp)
   {
      FILE *f = fopen("MSGTMP", "rb");
      if(f)
      {
         e.lines.clear();
         std::string l;
         int c;
         while((c = fgetc(f)) != EOF)
         {
            if(c == '\n') continue;
            if(c == '\r') { e.lines.push_back(l); l.clear(); continue; }
            l += char(c);
         }
         if(!l.empty()) e.lines.push_back(l);
         fclose(f);
         if(e.lines.empty()) e.lines.push_back("");
      }
   }
   g_activeEditor = &e;
   int r = e.run();
   g_activeEditor = nullptr;
   pbx_mc_cls();
   pbx_editor_draft = (r == 2);
   if(r == 2) { save_draft(e.subj, e.lines); io << S_MC_DRAFT_SAVED; pbx_mc_key(); unlink("MSGTMP"); return false; }
   if(!r) { unlink("MSGTMP"); return false; }
   while(e.lines.size() > 1 && e.lines.back().empty()) e.lines.pop_back();
   bool empty = true;
   for(auto& l : e.lines) if(!l.empty()) empty = false;
   if(empty) { unlink("MSGTMP"); return false; }
   FILE *f = fopen("MSGTMP", "wb");
   if(!f) return false;
   for(auto& l : e.lines) fprintf(f, "%s\r\n", l.c_str());
   fclose(f);
   subj = e.subj;
   return r == 1;                                            /* a draft: MSGTMP kept, not posted */
}

/* a post for a social network in the same editor: paragraphs, and the characters that are left in the place of the subject.
   false = aborted or empty.  Nothing is kept when the caller hangs up */
bool pbx_edit_post(const std::string& to, const std::string& note, size_t most, std::string& text)
{
   Editor e;
   e.to = to; e.note = note; e.most = most; e.first = text;
   const bool ok = e.run() == 1;
   pbx_mc_cls();
   if(ok) text = e.postText();
   return ok && !text.empty();
}

/* ---------------------------------------------------------------- posting */
static std::string trimS(std::string s)
{
   while(!s.empty() && s.back() == ' ') s.pop_back();
   size_t i = s.find_first_not_of(' ');
   return i == std::string::npos ? "" : s.substr(i);
}

static long postWith(int area, Message *orig, const std::string& presetTo, bool kludges = false);
/* the email area (PBX.INI [Email] MailArea), 0 = none */
static int pbx_email_area()
{
   static int a = -1;
   if(a < 0) { PbxSettings st; st.load(syspath); a = atoi(st.get("Email", "MailArea", "0").c_str()); }
   return a;
}
std::vector<std::string> pbx_g_resume_text;        /* the text of a draft being resumed */
static std::string g_resumeTo, g_resumeSubj;
static bool g_resuming = false;
/* a kludge of a message, from the base's own kludges or ^A lines in the text */
std::string pbx_mc_kludge(Message& m, const char *name)
{
   std::vector<std::string> kl;
   std::string want = std::string(name) + ":";
   if(m.msgBase()->readKludges(m, kl))
   {
      for(auto& k : kl) if(!strnicmp(k.c_str(), want.c_str(), want.size())) return trimS(k.substr(want.size()));
      return "";
   }
   for(const std::string& l : pbx_mc_text(m, true, 400))
      if(l.size() > 1 && l[0] == '@' && !strnicmp(l.c_str() + 1, want.c_str(), want.size())) return trimS(l.substr(1 + want.size()));
   return "";
}

void pbx_mail_reply_to(Message& reply, Message& orig)
{
   const int area = pbx_email_area();
   if(area <= 0 || reply.areaNum() != area || orig.areaNum() != area || stricmp(trimS(reply.to).c_str(), trimS(orig.from).c_str())) return;
   std::string to = pbx_mc_kludge(orig, "REPLYADDR"), id = pbx_mc_kludge(orig, "RFCID");
   if(to.empty()) return;
   pbx_msg_add_kludges.push_back("TO-ADDR: " + to);
   if(!id.empty()) pbx_msg_add_kludges.push_back("IN-REPLY-TO: " + id);
}

bool pbx_mail_leaves(int area, const std::string& to, Message *orig)
{
   if(area <= 0 || area != pbx_email_area()) return false;
   if(to.find('@') != std::string::npos) return pbx_internet_address(to);
   return orig && orig->areaNum() == area && !stricmp(trimS(to).c_str(), trimS(orig->from).c_str()) && pbx_internet_address(pbx_mc_kludge(*orig, "REPLYADDR"));
}

void pbx_mc_post_draft(int area, Message *orig, const std::string& subj, const std::string& to)
{
   g_resumeTo = to; g_resumeSubj = subj; g_resuming = true;
   postWith(area, orig, "");
   g_resuming = false;
}

void pbx_mc_post(int area, Message *orig, bool kludges) { postWith(area, orig, "", kludges); }
long pbx_mc_post_to(int area, const std::string& to) { return postWith(area, nullptr, to); }

/* returns the new message's number, 0 if none was saved */
static long postWith(int area, Message *orig, const std::string& presetTo, bool kludges)
{
   MsgArea ma;
   if(!ma.read(area)) return 0;
   PbxShownArea shown(area);                                 /* |MB = where the message goes */
   if(!pbx_mc_can_write(ma)) { io << S_MC_NO_POST_ACCESS; pbx_mc_key(); return 0; }
   if(ma.msgKind == MSG_NET && !orig && presetTo.empty())   /* new netmail: ProBoard's own questions (address) */
   {
      writemsg((char *)form("%d", area));
      return 0;
   }
   int target = (orig && ma.replyBoard) ? ma.replyBoard : area;
   Message msg(target);
   MsgArea& ta = *msg.msgArea;

   strncpy(msg.from, user.name, sizeof msg.from - 1);
   if(ta.flags == 3 || (ta.flags == 2 && user.alias[0]))
   {
      if(ta.flags == 2) { io << "\r\n" << S_ASK_WRITE_MSG_USING_YOUR_ALIAS; if(io.ask(0)) strncpy(msg.from, user.alias, sizeof msg.from - 1); }
      else strncpy(msg.from, user.alias[0] ? user.alias : user.name, sizeof msg.from - 1);
   }

   pbx_mc_cls();
   std::string to = g_resuming ? g_resumeTo : orig ? orig->from : !presetTo.empty() ? presetTo : trimS(pbx_mc_ask(S_MC_ASK_TO, target == pbx_email_area() ? 50 : 35, ""));
   if(to.empty()) to = (ta.msgType == MSG_PVT) ? "" : "All";
   if(to.empty()) { io << S_MC_POST_ABORTED; pbx_mc_key(); return 0; }
   if(pbx_mail_leaves(target, to, orig) && !pbx_internet_mail_ask())
   {
      if(g_resuming)                                         /* the draft stays */
      {
         g_draftArea = area; g_draftTo = to; g_draftReply = orig ? orig->num : 0;
         save_draft(g_resumeSubj, pbx_g_resume_text);
         pbx_g_resume_text.clear();
      }
      return 0;
   }
   if((orig || !presetTo.empty()) && !g_resuming) { io << S_MC_ASK_TO; pbx_mc_raw(to); io << "\r\n"; }
   std::string subj = g_resuming ? g_resumeSubj : trimS(pbx_mc_ask(S_MC_ASK_SUBJECT, 63, orig ? orig->subj : ""));
   if(subj.empty()) { io << S_MC_POST_ABORTED; pbx_mc_key(); return 0; }
   strncpy(msg.to, to.c_str(), sizeof msg.to - 1);

   if(!presetTo.empty()) msg.attr |= MSGATTR_PRIVATE;      /* the mailbox: mail is private */
   else switch(ta.msgType)
   {
      case MSG_BOTH: io << "\r\n" << S_ASK_PRIVATE_MESSAGE; if(io.ask(orig && (orig->attr & MSGATTR_PRIVATE))) msg.attr |= MSGATTR_PRIVATE; break;
      case MSG_PVT:  msg.attr |= MSGATTR_PRIVATE; break;
   }
   if(orig && ta.msgKind == MSG_NET)
   {
      msg.destZone = orig->origZone; msg.destNet = orig->origNet; msg.destNode = orig->origNode; msg.destPoint = orig->pointNum(0);
      if(cfg.killsent) msg.attr |= MSGATTR_KILL;
   }

   std::vector<std::string> q;
   std::string qd;
   if(orig)
   {
      q = pbx_mc_quote(*orig, 72, kludges);
      char b[32];
      snprintf(b, sizeof b, "%02d %s %d", orig->postDate[0], months_short[orig->postDate[1]], orig->postDate.year());
      qd = b;
   }
   unlink("MSGTMP");
   g_draftArea = target; g_draftTo = to; g_draftReply = orig ? orig->num : 0;
   if(!pbx_g_resume_text.empty())                           /* resuming a draft (82 drafts) */
   {
      if(FILE *rf = fopen("MSGTMP", "wb")) { for(auto& l : pbx_g_resume_text) fprintf(rf, "%s\r\n", l.c_str()); fclose(rf); }
   }
   bool resumed = !pbx_g_resume_text.empty();
   pbx_g_resume_text.clear();
   if(!pbx_mystic_editor(to, subj, q, orig ? orig->from : "", qd, resumed)) { if(pbx_editor_draft) return 0; io << S_MC_POST_ABORTED; LOG(1, "Msg aborted (Area %d)", target); pbx_mc_key(); return 0; }
   pbx_add_signature("MSGTMP", target);                     /* PB-X: the caller's own signature (function 94 autosig) */
   pbx_add_tagline("MSGTMP");                               /* PB-X: Mystic's taglines (pbx_taglines.cpp) */
   /* PB-X: an Internet address longer than the 35 characters of the To field
      is kept whole in a TO-ADDR kludge (pbxmail sends to that) */
   /* PB-X: an Internet address longer than the 35 characters of the To field
      is kept whole in a TO-ADDR kludge (pbxmail sends to that) */
   if(to.find('@') != std::string::npos && to.size() > sizeof msg.to - 1)
      pbx_msg_add_kludges.push_back("TO-ADDR: " + to);
   else if(orig) pbx_mail_reply_to(msg, *orig);
   strncpy(msg.subj, subj.c_str(), sizeof msg.subj - 1);
   msg.postDate.today();
   msg.postTime.now();
   long nr = msg.add();
   unlink("MSGTMP");
   if(nr < 1) { io << S_SAVING_MESSAGE_ERROR; pbx_mc_key(); return 0; }
   if(orig && target == area) msg.addReply(*orig);
   user.msgsPosted++;
   pbx_hook_post(*msg.msgArea, user.name, msg.subj, msg.attr & MSGATTR_PRIVATE);
   LOG(1, "Msg #%ld entered (Area %d)%s", msg.msgBase()->msgNum(*msg.msgArea, nr), target, orig ? " (reply)" : "");
   io << S_MC_SAVED;
   return msg.msgBase()->msgNum(*msg.msgArea, nr);
}

bool pbx_not_logged_in = false;

bool pbx_new_message_editor() { return (ansi_mode || avatar) && (cfg.internalfsed || !cfg.editorname[0]); }

bool pbx_edit_new_message(int area, bool netmail, const char *to, char *subj, size_t size, bool fromMsgtmp)
{
   PbxShownArea shown(area);                                 /* |MB = where the message goes */
   /* a draft has no place for a netmail address; and someone who isn't logged in gets nothing of the account's */
   g_draftArea = netmail || pbx_not_logged_in ? 0 : area; g_draftTo = to; g_draftReply = 0;
   std::string s = subj;
   if(!pbx_mystic_editor(to, s, {}, "", "", fromMsgtmp))
   {
      if(!pbx_editor_draft) io << "\n\n" << S_MESSAGE_ABORTED << '\n';
      return false;
   }
   snprintf(subj, size, "%s", s.c_str());
   if(!pbx_not_logged_in)
   {
      pbx_add_signature("MSGTMP", area);
      pbx_add_tagline("MSGTMP");
   }
   return true;
}

/* E: the author or sysop edits a message (its text is replaced) */
void pbx_mc_edit(int area, Message& m)
{
   (void)area;
   m.createMsgTextFile((char *)"MSGTMP", FALSE);
   std::string subj = m.subj;
   if(!pbx_mystic_editor(m.to, subj, {}, "", "", true)) return;
   Message copy(&m, m.areaNum());
   strncpy(copy.subj, subj.c_str(), sizeof copy.subj - 1);
   for(const char *k : { "TO-ADDR", "IN-REPLY-TO" })        /* where an Internet email goes */
   {
      std::string v = pbx_mc_kludge(m, k);
      if(!v.empty()) pbx_msg_add_kludges.push_back(std::string(k) + ": " + v);
   }
   m.remove();
   copy.add();
   unlink("MSGTMP");
   io << S_MC_SAVED;
}

/* 82 edittext [n]: the editor on an empty page (lines of at most n characters); the text is left in MSGTMP in the
   node's folder (NEWS.PEX makes a news item of it), no MSGTMP = nothing written.
   82 editfile <file>: the editor on a text file (the news); a name without a
   path is in the system folder.  The old file is kept as <file>.bak. */
void pbx_edit_text(const std::string& file, int lineWidth)
{
   int keepArea = g_draftArea;
   g_draftArea = 0;                                         /* not a message: a hang-up keeps no draft of it */
   unlink("MSGTMP");
   std::string subj, host;
   if(!file.empty())
   {
      std::string dos = file.find_first_of("\\/:") == std::string::npos ? std::string(syspath) + file : file;
      char h[1024];
      pbx_host_path(dos.c_str(), h, sizeof h);
#ifndef _WIN32
      pbx_resolve_case(h, sizeof h);
#endif
      host = h;
      FILE *in = fopen(h, "rb"), *out = fopen("MSGTMP", "wb");
      if(in && out)
      {
         int c, last = 0;
         while((c = fgetc(in)) != EOF)
         {
            if(c == 26) break;
            if(c == '\n' && last != '\r') fputc('\r', out);
            fputc(c, out);
            last = c;
         }
      }
      if(in) fclose(in);
      if(out) fclose(out);
      size_t cut = dos.find_last_of("\\/:");
      subj = cut == std::string::npos ? dos : dos.substr(cut + 1);
   }
   g_editWidth = lineWidth;
   bool ok = pbx_mystic_editor("", subj, {}, "", "", !file.empty());
   g_editWidth = 0;
   g_draftArea = keepArea;
   if(file.empty()) return;                                 /* edittext: MSGTMP stays for whoever asked */
   if(ok)
   {
      std::string tmp = host + ".new";
      FILE *in = fopen("MSGTMP", "rb"), *out = fopen(tmp.c_str(), "wb");
      bool good = in && out;
      int c;
      while(good && (c = fgetc(in)) != EOF) if(fputc(c, out) == EOF) good = false;
      if(in) fclose(in);
      if(out && fclose(out) != 0) good = false;
      if(good)
      {
         unlink((host + ".bak").c_str());
         rename(host.c_str(), (host + ".bak").c_str());
         good = rename(tmp.c_str(), host.c_str()) == 0;
      }
      else unlink(tmp.c_str());
      LOG(1, "%s %s", good ? "Text file edited:" : "ERROR: could not save", host.c_str());
   }
   unlink("MSGTMP");
}

/* ---------------------------------------------------- 82 drafts (Mystic MF) */
struct DraftInfo { std::string file; int area = 0; long reply = 0; std::string to, subj; std::vector<std::string> text; };

static std::vector<DraftInfo> list_drafts()
{
   std::vector<DraftInfo> v;
   std::string dir = drafts_dir(), pre = std::to_string(user_recnr + 1) + "_";
   std::vector<std::string> names;
   if(DIR *d = opendir(dir.c_str()))
   {
      while(dirent *e = readdir(d))
         if(!strncmp(e->d_name, pre.c_str(), pre.size())) names.push_back(e->d_name);
      closedir(d);
   }
   std::sort(names.begin(), names.end());
   for(const std::string& n : names)
   {
      FILE *f = fopen((dir + n).c_str(), "rb");
      if(!f) continue;
      DraftInfo d;
      d.file = dir + n;
      char b[1024];
      bool body = false;
      while(fgets(b, sizeof b, f))
      {
         std::string l = b;
         while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
         if(body) { d.text.push_back(l); continue; }
         if(l.empty()) { body = true; continue; }
         if(!l.compare(0, 5, "Area=")) d.area = atoi(l.c_str() + 5);
         else if(!l.compare(0, 3, "To=")) d.to = l.substr(3);
         else if(!l.compare(0, 8, "Subject=")) d.subj = l.substr(8);
         else if(!l.compare(0, 6, "Reply=")) d.reply = atol(l.c_str() + 6);
      }
      fclose(f);
      v.push_back(d);
   }
   return v;
}

void pbx_drafts(bool scanOnly)
{
   std::vector<DraftInfo> v = list_drafts();
   if(v.empty()) { if(!scanOnly) { io << S_MC_NO_DRAFTS; } return; }
   if(scanOnly)
   {
      pbx_mc_info({ std::to_string(v.size()) });
      io << S_MC_DRAFTS_ASK;
      if(!io.ask(1)) return;
   }
   for(;;)
   {
      v = list_drafts();
      if(v.empty()) return;
      std::string items;
      static const char keys[] = "123456789ABCDEFGHIJKLMNOPRSTUVWXYZ";
      for(size_t i = 0; i < v.size() && i < sizeof keys - 1; i++)
      {
         MsgArea ma;
         std::string an = ma.read(v[i].area) ? (char *)ma.name : "?";
         std::string t = v[i].subj + "  (" + an + ")";
         if(t.size() > 60) t.resize(60);
         for(char& c : t) if(c == ',') c = ';';
         if(!items.empty()) items += ",";
         items += std::string(1, keys[i]) + "-" + t;
      }
      int k = pbx_mc_popup((char *)S_MC_DRAFTS_TITLE, items);
      if(!k) return;
      const char *p = strchr(keys, k);
      if(!p) return;
      DraftInfo d = v[size_t(p - keys)];
      int c = pbx_mc_popup((char *)S_MC_DRAFT_TITLE, (char *)S_MC_DRAFT_MENU);
      if(c == 'D') { unlink(d.file.c_str()); continue; }
      if(c != 'R') continue;
      unlink(d.file.c_str());                            /* a new draft is made if they save again */
      pbx_g_resume_text = d.text;
      Message orig;
      if(d.reply > 0 && orig.read(d.reply, d.area))
      {
         pbx_mc_post_draft(d.area, &orig, d.subj, d.to);
      }
      else pbx_mc_post_draft(d.area, nullptr, d.subj, d.to);
      return;
   }
}
