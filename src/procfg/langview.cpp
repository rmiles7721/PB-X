/*
 * langview.cpp - PB-X: a language prompt as a caller sees it (pbxcfg's
 * language editor, V).  The whole screen is black with the prompt on it: its
 * colours, its display files and animations, and the box of |IW##.
 *
 * pbx.exe does the real thing (src/bbs: language.cpp, io.cpp, pbx_codes.cpp).
 * There is no caller here, so the codes about a caller show an example, and
 * programs, sounds and pictures aren't started.  Nothing is written.
 *
 * Copyright (C) 2026 PB-X contributors.  GNU GPL version 3 or later.
 */
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <strings.h>
#include <vector>
#include "procfg.hpp"
#include "langview.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_themes.hpp"
#include "pbx_version.h"
#include "../web/ansiscreen.hpp"

namespace {

const int COLS = 80, ROWS = 25;                          /* the caller's screen */

std::string now(const char *f)
{
   char b[64];
   time_t t = time(NULL);
   strftime(b, sizeof b, f, localtime(&t));
   return b;
}

/* ------------------------------------------------------- example values */
/* the caller is made up; the board's name, place and sysop are the real ones */
std::map<std::string, std::string> pipeValues()
{
   return {
      {"UN","John Doe"},{"FN","John"},{"UH","Johnny"},{"UC","Springfield"},{"UA","1 Main Street"},{"UZ","12345"},{"UO","USA"},
      {"UP","555-0100"},{"UD","555-0101"},{"UK","john@example.com"},{"UI","Comment"},{"UG","Male"},{"BI","01/31/80"},{"AG","46"},
      {"U#","12"},{"U1",""},{"U2",""},{"U3",""},{"UX","192.0.2.1"},{"UY","192.0.2.1"},{"SI","telnet"},{"BD","TELNET"},{"PW","0"},
      {"SL","50"},{"SD","Normal user"},{"XD","0"},{"XS","0"},{"CS","25"},{"CT","1"},{"FO","01/15/26"},{"LO",now("%m/%d/%y")},
      {"TL","60"},{"TO","5"},{"ST","60"},{"TB","0"},{"NE","600"},{"DA",now("%m/%d/%y")},{"TI",now("%I:%M%p")},{"TM",now("%H:%M")},{"TS",now("%H:%M:%S")},
      {"MB","General"},{"MG","Local"},{"MS","Local"},{"MN","GENERAL"},{"MT","150"},{"MP","10"},{"PS","10"},{"PC","40%"},{"ME","0"},{"MF","0"},
      {"MU","0"},{"MW","0"},{"SP","0"},{"FB","Uploads"},{"FG","Files"},{"FS","Files"},{"FU","3"},{"FK","500"},{"DL","8"},{"DK","2000"},
      {"KT","0"},{"DT","0"},{"SK","10000"},{"SX","10000"},{"RD","0"},{"RK","0"},{"SB","0"},{"SC","0"},{"TE","Ansi"},{"US","25"},{"UL","ENGLISH"},
      {"UF","MM/DD/YY"},{"UE","Full"},{"UQ","Standard"},{"UB","Lightbar"},{"UJ","Lightbar"},{"UM","On"},{"ML","On"},{"EI","On"},{"HK","On"},
      {"AS","Off"},{"AV","Yes"},{"CM","On"},{"IL","Off"},{"QA","ZIP"},{"QE","Yes"},{"QL","No"},{"BN",cfg.bbsname},{"BL",cfg.location},
      {"SN",cfg.sysopname},{"DN","example.com"},{"VR",PBX_VERSION},{"OS","Windows"},{"ND","1"},{"NT",std::to_string(int(cfg.numnodes))},
      {"NA","1"},{"TC","1000"},{"MD","MAIN"},{"QO","A random line of QUOTES.TXT"} };
}

std::map<std::string, std::string> percentValues()
{
   return {
      {"AB","0"},{"AD","1 Main Street"},{"BD","TELNET"},{"BN",cfg.bbsname},{"CM","150"},{"CN","Local"},{"CT","Local"},{"CR","0"},{"DA",now("%m/%d/%y")},
      {"DD","10000"},{"KD","10000"},{"DK","2000"},{"DL","8"},{"DS","50"},{"SL","50"},{"DT",atoi(now("%H").c_str()) < 12 ? "morning" : atoi(now("%H").c_str()) < 18 ? "afternoon" : "evening"},
      {"ED",""},{"EX","0"},{"F#","1"},{"FB","Uploads"},{"FD","01/15/26"},{"FN","John"},{"GN","Mr."},{"HM","150"},{"KR","25%"},{"NR","25%"},
      {"LC",now("%m/%d/%y")},{"LN","Doe"},{"LO","Springfield"},{"M#","1"},{"MB","General"},{"ML","60"},{"TL","60"},{"MO","5"},{"TO","5"},{"ND","1"},
      {"O1","ANSI"},{"O2","25"},{"O3","On"},{"O4","On"},{"O5","On"},{"O6","On"},{"O7","Off"},{"O8","Off"},{"O9","On"},{"PC","40%"},{"PD","555-0101"},
      {"PN","555-0101"},{"PS","10"},{"PV","555-0100"},{"RN","John Doe"},{"SC","1000"},{"SN",cfg.sysopname},{"SX","Male"},{"TA","0"},{"TB","0"},
      {"TC","25"},{"TI",now("%H:%M")},{"TK","0"},{"TT","300"},{"TU","100"},{"UA","46"},{"UB","01/31/80"},{"UK","500"},{"UL","3"},{"UN","Johnny"},
      {"UU","12"},{"VR",std::string("PB-X ") + PBX_VERSION},{"ZP","12345"},{"UC","1"},{"DB","0"},{"ES","0"},{"EW","0"},{"FK","0"},{"IL","0"},
      {"MR","0"},{"QD","0"},{"QU","0"},{"TD","0"},{"AO",""},{"PO",""},{"BP",""},{"PW",""},{"D1",""},{"D2",""},{"D3",""},{"S1",""},{"S2",""},{"S3",""} };
}

/* Ctrl-F and Ctrl-K codes of display files */
std::string controlValue(bool k, char c)
{
   static const char *F[][2] = {
      {"A","John Doe"},{"B","Springfield"},{"D","555-0101"},{"E","555-0100"},{"H","ABC-----------------------------"},{"I","ABC-----------------------------"},
      {"J","ABC-----------------------------"},{"K","ABC-----------------------------"},{"L","0"},{"M","10"},{"N","150"},{"O","50"},{"P","25"},{"Q","3"},
      {"R","500"},{"S","8"},{"T","2000"},{"U","5"},{"V","25"},{"W","John"},{"X","ON "},{"Y","ON "},{"Z","ON "},{"0","ON "},{"1","Johnny"},{"2","ON "},
      {"3","ON "},{"4","State"},{"5","31 Jan 1980"},{"7","0"},{"8","OFF"},{"9","OFF"},{"<","MM/DD/YY"},{"[","10000"},{"!","0"},{"$","1 Main Street"},
      {"&","12345"},{"`","Male"},{"~","0"},{":","15 Jan 2026"},{"\"","USA"},{"*","1"},{"+","1"},{"(","Files"},{")","Local"},{"]","Comment"},{"_","60"},{"\\","ENGLISH"} };
   static const char *K[][2] = {
      {"A","1000"},{"B","Jane Doe"},{"C","5000"},{"D","1"},{"E","150"},{"F","0"},{"H","100"},{"K","5"},{"L","0"},{"M","5"},{"N","0"},{"O","60"},
      {"P",PBX_VERSION},{"Q","60"},{"R","38400"},{"T","10000"},{"U","600"},{"V","00:00"},{"W","1"},{"Y","General"},{"Z","Uploads"},{"0","150"},{"1","1"},
      {"2","1"},{"$","10"},{"&","0"},{"'","0"},{"(","English"} };
   if(!k && c == 'F') return now("%d %b %Y");
   if(!k && c == 'G') return now("%H:%M:%S");
   if(k && c == 'G')  return now("%A");
   if(k && c == 'S')  return now("%a");
   if(k && c == 'I')  return now("%H:%M");
   if(k && c == 'J')  return now("%d %b %Y");
   if(k) { for(auto& e : K) if(e[0][0] == c) return e[1]; }
   else for(auto& e : F) if(e[0][0] == c) return e[1];
   return "";
}

/* ----------------------------------------------------------- the screen */
class PromptView
{
public:
   PromptView(const char *lang, const LanguageFile& lf, const _LanguageString *all, int n);
   void prompt(const _LanguageString& l);
   void finish();                                        /* what waits for the caller: the box, the animation */
   void show();

private:
   AnsiScreen s;
   const _LanguageString *all;
   int  num;
   std::vector<std::string> dirs, inside, notes;
   std::string anim;
   int  box = 0, saved = 7;
   bool cursor = true;
   char fType = 0, fFill = ' ';                          /* |$R## ... : how the next value is laid out */
   int  fWidth = 0;
   bool fPad = false;

   void attr(int a);
   void line()                       { s.feed("\r\n"); }
   void note(const std::string& t)   { for(auto& n : notes) if(n == t) return; notes.push_back(t); }
   std::string laid(std::string v);
   bool load(const std::string& name, const char *ext, std::string& data);
   void file(std::string name);
   void text(const std::string& t, bool isFile);
   size_t pipe(const std::string& t, size_t i);
   size_t percent(const std::string& t, size_t i, bool isFile);
   size_t control(const std::string& t, size_t i);
   size_t escape(const std::string& t, size_t i);
};

std::string slash(std::string d) { if(!d.empty() && d.back() != '\\' && d.back() != '/') d += '\\'; return d; }

/* the folders with the screens: the theme's, those of the themes it falls back to, the board's own */
PromptView::PromptView(const char *lang, const LanguageFile& lf, const _LanguageString *a, int n) : s(COLS, false, 2000), all(a), num(n)
{
   s.height = ROWS;
   auto add = [&](const std::string& d) { if(d.size() >= 3) dirs.push_back(slash(d)); };
   add(pbx_theme_path(syspath, lang, lf.txtPath, "TXTFILES"));
   std::string up = pbx_lang_parent(lf);
   for(int i = 0; i < 8 && !up.empty(); i++)
   {
      LanguageFile h;
      File f;
      if(!f.open(pbx_lang_pbl(syspath, up.c_str()).c_str(), fmode_read) || f.read(&h, sizeof h) != sizeof h) break;
      add(pbx_theme_path(syspath, up.c_str(), h.txtPath, "TXTFILES"));
      up = pbx_lang_parent(h);
   }
   add(cfg.txtpath);
}

void PromptView::attr(int a)
{
   static const char c[] = "04261537";
   s.feed(std::string("\x1b[0;") + (a & 8 ? "1;" : "") + (a & 128 ? "5;" : "") + "3" + c[a & 7] + ";4" + c[(a >> 4) & 7] + "m");
}

std::string PromptView::laid(std::string v)
{
   if(fPad) v = " " + v + " ";
   int n = int(v.size()), gap = fWidth - n;
   switch(tolower(fType))
   {
      case 't': if(n > fWidth) v.resize(size_t(fWidth)); break;
      case 'r': if(gap > 0) v += std::string(size_t(gap), fFill); break;
      case 'l': if(gap > 0) v = std::string(size_t(gap), fFill) + v; break;
      case 'c': if(gap > 0) v = std::string(size_t(gap / 2), fFill) + v + std::string(size_t(gap - gap / 2), fFill); break;
   }
   fType = 0; fWidth = 0; fFill = ' '; fPad = false;
   return v;
}

bool PromptView::load(const std::string& name, const char *ext, std::string& data)
{
   std::vector<std::string> in = dirs;
   if(name.find(':') != std::string::npos || name[0] == '\\' || name[0] == '/') in = { "" };
   for(const std::string& d : in)
   {
      char host[1024];
      pbx_host_path((d + name + ext).c_str(), host, sizeof host);
#ifndef _WIN32
      pbx_resolve_case(host, sizeof host);
#endif
      FILE *f = fopen(host, "rb");
      if(!f) continue;
      char b[4096];
      size_t n;
      data.clear();
      while((n = fread(b, 1, sizeof b, f)) > 0 && data.size() < 4000000) data.append(b, n);
      fclose(f);
      return true;
   }
   return false;
}

void PromptView::file(std::string name)
{
   size_t dot = name.rfind('.');
   if(dot != std::string::npos && name.find_first_of("/\\", dot) == std::string::npos) name.resize(dot);
   if(name.empty()) return;
   for(const std::string& x : inside) if(!strcasecmp(x.c_str(), name.c_str())) return;       /* a file that shows itself */
   if(inside.size() > 12) return;
   std::string data;
   if(!load(name, ".ANS", data))
   {
      if(!load(name, ".ASC", data)) { note("There is no screen " + name + ".ANS: callers see nothing for it"); return; }
      attr(7);
   }
   inside.push_back(name);
   text(data, true);
   inside.pop_back();
}

/* ESC: a whole sequence at a time, so nothing in it is taken for a code */
size_t PromptView::escape(const std::string& t, size_t i)
{
   if(i + 1 >= t.size()) return 1;
   if(strchr("]_P^X", t[i + 1]))                         /* sounds, fonts, Sixel pictures */
   {
      size_t e = t.find("\x1b\\", i + 2), b = t[i + 1] == ']' ? t.find('\x07', i + 2) : std::string::npos;
      if(b < e) return b - i + 1;
      return e == std::string::npos ? t.size() - i : e - i + 2;
   }
   if(t[i + 1] != '[') return 2;
   size_t e = i + 2;
   while(e < t.size() && (t[e] < 0x40 || t[e] > 0x7E) && e - i < 100) e++;
   if(e >= t.size()) return t.size() - i;
   if((t[e] == 'M' || t[e] == '|') && e == i + 2)        /* ANSI music, to its Ctrl-N */
   {
      size_t m = t.find('\x0E', e);
      if(m != std::string::npos && m - e < 2000) return m - i + 1;
   }
   std::string q = t.substr(i, e - i + 1);
   if(q == "\x1b[?25l") cursor = false;
   else if(q == "\x1b[?25h") cursor = true;
   else s.feed(q);
   return e - i + 1;
}

/* |XX at i: how long the code is; 0: it isn't one */
size_t PromptView::pipe(const std::string& t, size_t i)
{
   auto at = [&](size_t k) { return i + k < t.size() ? t[i + k] : '\0'; };
   auto digits = [&](size_t k) { return isdigit((unsigned char)at(k)) && isdigit((unsigned char)at(k + 1)); };
   auto number = [&](size_t k) { return (at(k) - '0') * 10 + at(k + 1) - '0'; };
   const char a = at(1), b = at(2);
   if(!a || !b) return 0;
   const std::string code = { a, b };

   if(digits(1) && number(1) < 32)
   {
      int n = number(1), c = s.attrib();
      attr(n < 16 ? (c & 0xF0) | n : n < 24 ? (c & 0x0F) | (n - 16) << 4 : (c & 0x0F) | (n - 24) << 4 | 0x80);
      return 3;
   }
   if(a == '[')
   {
      if(b == 'K') { s.feed("\x1b[K"); return 3; }
      if(b == '0' || b == '1') { cursor = b == '1'; return 3; }
      if(!strchr("ABCDXY", b) || !digits(3)) return 0;
      s.feed("\x1b[" + std::to_string(number(3)) + (b == 'X' ? 'G' : b == 'Y' ? 'd' : b));
      return 5;
   }
   if(a == '&' && isalnum((unsigned char)b)) { s.feed(laid("|&" + std::string(1, b))); return 3; }     /* filled in by PB-X: shown as it is */
   if(a == '!' && b >= '1' && b <= '9') return 3;
   if(a == '$' && strchr("CLRTclrDX", b) && digits(3))
   {
      const bool with = strchr("clrDX", b) != NULL;
      if(with && !at(5)) return 0;
      if(b == 'D' || b == 'X')
      {
         int n = number(3) - (b == 'X' ? s.cursorCol() : 0);
         if(n > 0) s.feed(std::string(size_t(n), at(5)));
         return 6;
      }
      fType = b; fWidth = number(3); fFill = with ? at(5) : ' ';
      return with ? 6 : 5;
   }
   /* |XXname| */
   static const char *named[] = { "DF", "AN", "PX", "JS", "PY", "MX", "DX", "TP", "AU", "AM", "IG" };
   for(const char *n : named)
      if(code == n)
      {
         size_t e = t.find('|', i + 3);
         if(e == std::string::npos || e == i + 3 || t.find('\n', i) < e) return 0;
         std::string arg = t.substr(i + 3, e - i - 3);
         if(code == "DF") file(arg);
         else if(code == "AN") anim = arg;
         else if(strchr("TAI", a)) note("A sound, picture or video that isn't shown here: |" + code + arg + "|");
         else note("A program that isn't run here: |" + code + arg + "|");
         return e - i + 1;
      }
   if(a == '#' && strchr("BIXVYH", b))
   {
      note("A box or pop-up menu that isn't drawn here: |#" + std::string(1, b));
      size_t e = t.find_first_of("\r\n", i);
      size_t last = t.rfind('#', e == std::string::npos ? e : e - 1);
      return last > i + 2 ? last - i + 1 : 3;
   }
   if(code == "CH" && at(3)) { s.feed(std::string(1, at(3))); return 4; }
   if(code == "HX" && isxdigit((unsigned char)at(3)) && isxdigit((unsigned char)at(4)))
   {
      text(std::string(1, char(strtol(t.substr(i + 3, 2).c_str(), NULL, 16))), true);
      return 5;
   }
   if((code == "FL" || code == "FD") && at(3) >= '1' && at(3) <= '4' && isalnum((unsigned char)at(4)))
   {
      s.feed(laid(b == 'L' ? "On" : std::string(1, char(toupper((unsigned char)at(4))))));
      return 5;
   }
   if(code == "IW" && digits(3)) { box = std::max(number(3), 4); return 5; }
   if((code == "IN" || code == "IS" || code == "RP" || code == "SF" || code == "DI") && digits(3)) return 5;
   if(a == 'T' && isdigit((unsigned char)b))
   {
      PbxSettings st;
      st.load(syspath);
      std::string c = st.get("Codes", "ThemeColors");
      if(c.empty()) c = "0F 03 0D 0B 09 0E 1F 0C 8C 0A";
      size_t k = size_t(b == '0' ? 9 : b - '1') * 3;
      if(c.size() >= k + 2) attr(int(strtol(c.substr(k, 2).c_str(), NULL, 16)));
      return 3;
   }
   if(code == "PD") { fPad = true; return 3; }
   if(code == "CY" || code == "CN" || code == "CD" || code == "LC") { s.ice(code == "CY"); return 3; }
   if(code == "BS") { s.feed("\b \b"); return 3; }
   if(code == "SA") { saved = s.attrib(); return 3; }
   if(code == "RA") { attr(saved); return 3; }
   if(code == "SS") { s.feed("\x1b[s"); return 3; }
   if(code == "RS") { s.feed("\x1b[u"); return 3; }
   if(code == "CL") { s.feed("\x0c"); return 3; }
   if(code == "CR") { line(); return 3; }
   if(code == "NL") { if(s.cursorCol() > 0) line(); return 3; }
   if(code == "PI") { s.feed("|"); return 3; }
   if(code == "PA")
   {
      if(num > 6 && inside.size() < 12) { inside.push_back("|PA"); prompt(all[6]); inside.pop_back(); finish(); }
      line();
      return 3;
   }
   static const char *silent[] = { "IF", "IB", "TF", "LF", "PB", "PE", "PN", "AA", "AO", "PO", "BE", "XX", "DE", "-Y", "-N" };
   for(const char *n : silent) if(code == n) return 3;
   const auto values = pipeValues();
   auto v = values.find(code);
   if(v == values.end()) return 0;
   s.feed(laid(v->second));
   return 3;
}

/* %a, %-20.20c: what PB-X fills in there isn't known here, so the code itself is shown, as wide as the value would be.  %XX: Renegade's codes */
size_t PromptView::percent(const std::string& t, size_t i, bool isFile)
{
   if(!isFile)
   {
      size_t e = i + 1;
      while(e < t.size() && (isdigit((unsigned char)t[e]) || t[e] == '-' || t[e] == '.')) e++;
      if(e < t.size() && islower((unsigned char)t[e]))
      {
         std::string w = t.substr(i + 1, e - i - 1), v = std::string("%") + t[e];
         int n = std::min(abs(atoi(w.c_str())), COLS);
         if(int(v.size()) < n) v.insert(w[0] == '-' ? v.size() : 0, size_t(n) - v.size(), ' ');
         s.feed(v);
         return e - i + 1;
      }
   }
   if(i + 2 >= t.size()) return 0;
   const std::string code = { char(toupper((unsigned char)t[i + 1])), char(toupper((unsigned char)t[i + 2])) };
   if(code == "DF")
   {
      size_t e = t.find('%', i + 3);
      if(e == std::string::npos || e == i + 3 || e - i > 82) return 0;
      file(t.substr(i + 3, e - i - 3));
      return e - i + 1;
   }
   if(code == "PA" || code == "CL" || code == "BS") return pipe("|" + code, 0);
   if(code == "LF") { line(); return 3; }
   if(code == "DE") return 3;
   const auto values = percentValues();
   auto v = values.find(code);
   if(v == values.end()) return 0;
   s.feed(laid(v->second));
   return 3;
}

/* Ctrl-F, Ctrl-K and the other control keys of a display file */
size_t PromptView::control(const std::string& t, size_t i)
{
   const char c = t[i];
   if(c == 24) { size_t e = t.find('|', i); return e == std::string::npos ? 1 : e - i + 1; }
   if(c == 22 && i + 1 < t.size())                       /* Avatar */
   {
      static const char mv[] = "ABDC";                   /* ^V ^C .. ^F: up, down, left, right */
      const char k = t[i + 1];
      if(k == 1 && i + 2 < t.size()) { attr(t[i + 2] & 0x7F); return 3; }
      if(k == 2) { attr(s.attrib() | 0x80); return 2; }
      if(k >= 3 && k <= 6) { s.feed(std::string("\x1b[") + mv[k - 3]); return 2; }
      if(k == 7) { s.feed("\x1b[K"); return 2; }
      if(k == 8 && i + 3 < t.size()) { s.feed("\x1b[" + std::to_string((unsigned char)t[i + 2]) + ";" + std::to_string((unsigned char)t[i + 3]) + "H"); return 4; }
      return 2;
   }
   if(c == 25 && i + 2 < t.size()) { s.feed(std::string((unsigned char)t[i + 2], t[i + 1])); return 3; }
   if(c != 6 && c != 11) return 1;
   size_t e = i + 1;
   int w = 2;
   char side = '@';
   for(; e < t.size() && strchr("@#%.", t[e]); e++) { w++; if(t[e] != '.') side = t[e]; }
   if(e >= t.size()) return t.size() - i;
   const char k = t[e];
   if(c == 11)
   {
      if(k == '/') { s.feed("\x1b[K"); return e - i + 1; }
      if(k == 'X') return e - i + 1;
      if(k == '!')
      {
         size_t q = t.find_first_of("|\r\n", e);
         if(q == std::string::npos) return t.size() - i;
         if(t[q] == '|') file(t.substr(e + 1, q - e - 1));
         return q - i + 1;
      }
      if(k == ']')
      {
         int n = atoi(t.substr(e + 1, 3).c_str());
         if(n >= 0 && n < num && inside.size() < 12) { inside.push_back("^K]"); prompt(all[n]); inside.pop_back(); }
         return e - i + 4;
      }
      if(k == '[') { attr(int(strtol(t.substr(e + 1, 2).c_str(), NULL, 16))); return e - i + 3; }
   }
   std::string v = controlValue(c == 11, k);
   if(w > 2)
   {
      if(int(v.size()) > w) v.resize(size_t(w));
      size_t gap = size_t(w) - v.size(), left = side == '#' ? gap : side == '%' ? gap / 2 : 0;
      v = std::string(left, ' ') + v + std::string(gap - left, ' ');
   }
   s.feed(v);
   return e - i + 1;
}

void PromptView::text(const std::string& t, bool isFile)
{
   static const unsigned char renegade[10] = { 15, 3, 13, 11, 9, 14, 31, 12, 140, 10 };
   for(size_t i = 0; i < t.size();)
   {
      const unsigned char c = (unsigned char)t[i];
      size_t n = 0;
      if(c == 27) n = escape(t, i);
      else if(c == '|') n = pipe(t, i);
      else if(c == '%') n = percent(t, i, isFile);
      else if(c == '^' && isFile && i + 1 < t.size() && isdigit((unsigned char)t[i + 1])) { attr(renegade[t[i + 1] - '0']); n = 2; }
      else if(c == '\n') { line(); n = 1; }
      else if(c == 26 && isFile) return;                 /* the end; SAUCE follows */
      else if(c == 26) { if(i + 1 < t.size()) attr((unsigned char)t[i + 1]); n = 2; }
      else if(!isFile && (c == 24 || c == 25) && i + 1 < t.size())      /* @pNAME@ @aNAME@ (see prompt()) */
      {
         size_t l = (unsigned char)t[i + 1];
         std::string name = t.substr(i + 2, l);
         if(c == 25) file(name); else note("A program that isn't run here: @p" + name + "@");
         n = l + 2;
      }
      else if(!isFile && c < 8) { attr("\x08\x0C\x0A\x0E\x09\x0D\x0B\x0F"[c]); n = 1; }
      else if(c == '\t' && !isFile) n = 1;               /* waits for Enter */
      else if(isFile && c < 27 && c != '\r' && c != '\t' && c != '\b' && c != 12) n = control(t, i);
      if(n) { i += n; continue; }
      s.feed(std::string(1, char(c)));
      i++;
   }
}

/* ProBoard's own codes, as pbx.exe turns them into bytes when it reads a language (ReadLanguage in src/bbs/language.cpp) */
void PromptView::prompt(const _LanguageString& l)
{
   const std::string p = l.s ? l.s : "";
   std::string o;
   auto colour = [&](int c) { o += char(26); o += char(c); };
   auto name = [&](char kind, std::string n) { if(n.size() > 200) n.resize(200); o += kind; o += char(n.size()); o += n; };
   if(!(l.flags & LANG_NOCOLOR)) colour(l.color);
   bool high = false, named = false;
   const bool whole = p.size() > 1 && isalnum((unsigned char)p[1]);
   if(whole && p[0] == '@' && p.find('@', 1) == std::string::npos) name(25, p.substr(1));
   else if(whole && (p[0] == '!' || p[0] == '#')) o += std::string("|") + (p[0] == '!' ? "MX" : "PY") + p.substr(1) + "|";
   else
      for(size_t i = 0; i < p.size(); i++)
      {
         const char c = p[i], d = i + 1 < p.size() ? p[i + 1] : '\0';
         named = false;
         if(c == '@' && (d == 'p' || d == 'a'))
         {
            size_t e = p.find('@', i + 2);
            if(e == std::string::npos) break;
            name(d == 'p' ? 24 : 25, p.substr(i + 2, e - i - 2));
            i = e;
            named = true;
         }
         else if(c == '^') { high = !high; colour(high ? l.highlight : l.color); }
         else if(c == '\\' && (d == '\\' || d == '^')) { o += d; i++; }
         else if(c == '\\' && isxdigit((unsigned char)d)) { colour(int(strtol(p.substr(i + 1, 2).c_str(), NULL, 16))); i += 2; }
         else if(c == '\\')
         {
            size_t k = i + 2 < p.size() ? std::string("BGCRPYW").find(p[i + 2]) : std::string::npos;
            colour((k == std::string::npos ? 0 : int(k) + 1) | (d == 'H' ? 8 : 0));
            i += 2;
         }
         else o += c;
      }
   if(l.flags & LANG_PROMPT)
   {
      if(!named) o += ' ';
      colour(l.promptcolor);
   }
   text(o, false);
}

void PromptView::finish()
{
   if(box)
   {
      attr((s.attrib() & 15) | (cfg.promptColor & 15) << 4);
      if(num > 559 && all[559].s) text(all[559].s, false);      /* INPUT_COLOR, the theme's own */
      s.feed(std::string(size_t(box), ' ') + "\x1b[" + std::to_string(box) + "D");
      box = 0;
   }
   std::string data, n = anim;
   anim.clear();
   if(n.empty()) return;
   if(!load(n, ".ANM", data)) { note("There is no animation " + n + ".ANM: callers see nothing for it"); return; }
   const int keep = s.attrib();
   bool first = false;                                   /* the first frame of each animation in the file */
   for(size_t i = 0; i < data.size();)
   {
      size_t e = data.find('\n', i);
      if(e == std::string::npos) e = data.size();
      std::string f = data.substr(i, e - i);
      i = e + 1;
      while(!f.empty() && (f.back() == '\r' || f.back() == '\x1a')) f.pop_back();
      if(!f.empty() && f.find_first_not_of("0123456789 ") == std::string::npos && isdigit((unsigned char)f[0])) { first = true; continue; }
      if(!first || f.empty() || f[0] == ':') continue;
      first = false;
      s.feed("\x1b[s");
      text(f, true);
      s.feed("\x1b[u");
      attr(keep);
   }
}

int nearest(uint32_t c)                                  /* 256 and 24 bit colours: the nearest of the 16 */
{
   static const uint32_t pal[16] = { 0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
                                     0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF };
   int best = 0;
   long least = -1;
   for(int i = 0; i < 16; i++)
   {
      long d = 0;
      for(int k = 0; k < 24; k += 8) { long q = long((c >> k) & 255) - long((pal[i] >> k) & 255); d += q * q; }
      if(least < 0 || d < least) { least = d; best = i; }
   }
   return best;
}

void PromptView::show()
{
   int row = s.cursorRow(), col = s.cursorCol(), top = s.topRow();
   if(!notes.empty())                                    /* below the prompt */
   {
      s.height = 0;
      int y = std::max(s.lastRow(), row + 1) + 1;
      s.feed("\x1b[0;1;30m\x1b[" + std::to_string(y - top + 1) + ";1H");
      for(size_t i = 0; i < notes.size(); i++) s.feed((i ? "\r\n" : "") + notes[i].substr(0, COLS - 1));
      top = std::max(top, s.cursorRow() + 1 - int(tsw_vsize));
   }
   const int last = std::max(0, std::max(s.lastRow(), row + 1) - int(tsw_vsize));
   top = std::min(top, last);

   SaveBuffer under;
   under.copy(1, 1, tsw_hsize, tsw_vsize);
   const bool ice = tsw_ice;
   CursorState cs(FALSE);
   tsw_ice = s.iceOn();
   for(;;)
   {
      for(int y = 0; y < tsw_vsize; y++)
         for(int x = 0; x < tsw_hsize; x++)
         {
            AnsiScreen::Cell c;
            if(top + y < s.rows() && x < COLS) c = s.at(top + y, x);
            tsw_maputc(x + 1, y + 1, ATTR(nearest(c.bg) << 4 | nearest(c.fg)), char(c.ch ? c.ch : ' '));
         }
      const bool on = cursor && row >= top && row < top + tsw_vsize;
      if(on) { tsw_gotoxy(col + 1, row - top + 1); tsw_cursoron(); } else tsw_cursoroff();
      const KEY k = KB.get();
      if(k == KEY_UP)        top--;
      else if(k == KEY_DN)   top++;
      else if(k == KEY_PGUP) top -= tsw_vsize - 1;
      else if(k == KEY_PGDN) top += tsw_vsize - 1;
      else if(k == KEY_HOME) top = 0;
      else if(k == KEY_END)  top = last;
      else break;
      if(!last) break;                                   /* all of it is on the screen: any key goes back */
      top = std::max(0, std::min(top, last));
   }
   tsw_ice = ice;
   under.paste(1, 1);
}

}  // namespace

void
view_prompt(const char *lang, const LanguageFile& lf, const _LanguageString& l, const _LanguageString *all, int num)
{
   PromptView v(lang, lf, all, num);
   v.prompt(l);
   v.finish();
   v.show();
}
