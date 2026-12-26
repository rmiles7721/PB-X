/*
 * editecho.cpp - PB-X: the echo lists (AREAS.BBS, FILEECHO.BBS): which area of the
 * board an echo is in, or none (pass-through: only for the links), and who gets it.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <tswin.hpp>
#include "procfg.hpp"
#include "area.hpp"
#include "pbx_platform.h"
#include "ftncfg.hpp"
#include "pbx_dbglog.hpp"
#include "netmail.hpp"

typedef std::string S;

bool ftn_setting(const char *key, const S& value);                 /* editftn.cpp */

static std::vector<S> g_lines;
static int g_width = 70;

static void
showLine(int i, int x, int y)
{
   S s = g_lines[size_t(i)];
   s.resize(size_t(g_width), ' ');
   tsw_maputs(x + 1, y, 0x5F, s.c_str());
}

static S
trim(S s)
{
   while(!s.empty() && isspace((unsigned char)s.back())) s.pop_back();
   while(!s.empty() && isspace((unsigned char)s[0])) s.erase(0, 1);
   return s;
}
static S up(S s) { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }

static S
areaName(int n, bool file)
{
   if(!n) return "(pass-through)";
   S name;
   if(file) { FileArea a; if(a.read(n)) name = a.name; } else { MsgArea a; if(a.read(n)) name = a.name; }
   return std::to_string(n) + " " + (name.empty() ? S("(no such area)") : name);
}

static bool
line(const char *title, const char *label, const char *hint, char *v, int len)
{
   int lw = int(strlen(label));
   Field f[1];
   memset((void *)f, 0, sizeof f);
   f[0].type = FRM_STRING; f[0].value = v; f[0].len = len; f[0].width = 56 - lw; f[0].x = lw + 6; f[0].y = 2;
   FormWindow w(8, 10, 72, 13, 0x3F, SHADOW | BRACKETS, CHISEL_BORDER, 0x3B, NULL, 0x31);
   KEY keys[] = { KEY_ENT, 0 };
   w.define(f, 1, 0x3E, 0x4E, keys);
   w.open();
   w.attrib(0x3F);
   w.title(title, 0x3E);
   w << "\n  " << label << ":";
   tsw_showfooter(hint, BAR_NORM, BAR_HIGH);
   tsw_cursoron();
   int r = w.process();
   tsw_cursoroff();
   return r == ED_HOT;
}

/* one letter or digit after another: a tag as other systems take it */
static bool
goodTag(const S& t)
{
   if(t.empty() || t.size() > 60) return false;
   for(char c : t) if((unsigned char)c <= ' ' || (unsigned char)c > 126 || strchr("*?\"<>|,;", c)) return false;
   return true;
}

/* -1 = Esc, 0 = pass-through, else the area */
static int
pickArea(bool file)
{
   std::vector<int> num = { 0 };
   g_lines = { "       Pass-through: only for the links, not in the BBS" };
   auto add = [&](int i, const char *name, const char *more) {
      char b[200];
      snprintf(b, sizeof b, "%5d  %-38.38s %s", i, name, more);
      g_lines.push_back(b); num.push_back(i); };
   if(file) { FileArea a; for(int i = 1; i <= a.numAreas(); i++) if(a.read(i) && a.name[0]) add(i, a.name, a.filepath); }
   else     { MsgArea a;  for(int i = 1; i <= a.numAreas(); i++) if(a.read(i) && a.name[0] && (a.msgKind == MSG_ECHO || a.msgKind == MSG_PVTECHO)) add(i, a.name, a.tag); }
   g_width = 71;
   SelectWindow sw(int(num.size()), 0x70, showLine, 0, NULL, NULL);
   sw.open(3, 3, 77, 21, 0x5F, SHADOW | BRACKETS, CHISEL_BORDER, 0x5D, NULL, 0x51);
   sw.title(file ? "File area" : "Message area (Echomail areas only)", 0x5E);
   tsw_showfooter("\x1<Enter>\x1 Take this one   \x1<Esc>\x1 Cancel", BAR_NORM, BAR_HIGH);
   int c = sw.process();
   return c >= 0 && c < int(num.size()) ? num[size_t(c)] : -1;
}

/* write one echo into the list as it is on the disk now (pbxtoss may have changed it).
   old "": a new one; e.tag "": take it out */
static bool
store(bool file, const S& old, const FtnEcho& e)
{
   FtnConfig c;
   if(!c.load(syspath)) return false;
   std::vector<FtnEcho>& v = file ? c.fileEchoes : c.echoes;
   size_t at = v.size();
   for(size_t i = 0; i < v.size(); i++) if(!old.empty() && v[i].tag == old) at = i;
   if(e.tag.empty()) { if(at < v.size()) v.erase(v.begin() + long(at)); }
   else if(at < v.size()) v[at] = e;
   else v.push_back(e);
   if(file ? c.saveFileEchoes() : c.saveAreas()) { pbx_logf(PBXL_NORMAL, "echo %s saved", (e.tag.empty() ? old : e.tag).c_str()); return true; }
   note("Echoes", file ? "FILEECHO.BBS can't be written" : "AREAS.BBS can't be written");
   return false;
}

static bool
linkedTo(const FtnEcho& e, const FtnAddr& a)
{
   return std::find(e.links.begin(), e.links.end(), a) != e.links.end();
}

/* [FTN] SysopEchoes with this tag on or off: what names it alone goes, and it is added when the rest says something else */
static S
sysopList(const FtnConfig& c, const S& old, const S& tag, bool yes)
{
   FtnConfig t;
   t.sysopEchoes.clear();
   for(size_t p = 0; p < c.sysopEchoes.size(); )
   {
      size_t e = c.sysopEchoes.find_first_of(" ,;\t", p); if(e == S::npos) e = c.sysopEchoes.size();
      S w = c.sysopEchoes.substr(p, e - p);
      p = e + 1;
      if(w.empty() || w == tag || w == "-" + tag || (!old.empty() && (w == old || w == "-" + old))) continue;
      t.sysopEchoes += (t.sysopEchoes.empty() ? "" : " ") + w;
   }
   if(t.sysopEcho(tag) != yes) t.sysopEchoes += (t.sysopEchoes.empty() ? "" : " ") + S(yes ? "" : "-") + tag;
   return t.sysopEchoes;
}

/* one echo; true = saved */
static bool
editOne(const FtnConfig& c, bool file, const S& old, FtnEcho& e)
{
   FtnEcho was = e;
   bool sysop = c.sysopEcho(e.tag);
   const bool sysopWas = sysop;
   int at = old.empty() ? 1 : 0;
   for(;;)
   {
      /* the links of its network; every link when it has none yet */
      S net;
      for(const FtnAddr& a : e.links) if(net.empty()) net = c.network(a);
      std::vector<FtnAddr> who;
      for(const FtnLink& l : c.links) if(net.empty() || c.network(l.addr) == net || linkedTo(e, l.addr)) who.push_back(l.addr);
      for(const FtnAddr& a : e.links) if(std::find(who.begin(), who.end(), a) == who.end()) who.push_back(a);
      g_lines = { "Echo        " + e.tag, S(file ? "File area   " : "BBS area    ") + (e.area ? areaName(e.area, file) : S("Pass-through: only for the links, not in the BBS")),
                  S("Sysops only ") + (sysop ? "Yes: points can't take it by AreaFix" : "No") };
      for(const FtnAddr& a : who)
      {
         const FtnLink *l = c.link(a);
         char b[160];
         snprintf(b, sizeof b, "[%c] %-24s %-30.30s %s", linkedTo(e, a) ? '\xFB' : ' ', a.str(false, true).c_str(), l ? l->name.c_str() : "(no such link)",
                  !l ? "" : !l->active ? "off" : l->uplink ? "uplink" : "");
         g_lines.push_back(b);
      }
      g_width = 68;
      KEY hot[] = { ' ', 0 };
      SelectWindow sw(int(g_lines.size()), 0x70, showLine, 0, NULL, hot);
      sw.open(5, 5, 76, std::min(21, 7 + int(g_lines.size())), 0x5F, SHADOW | BRACKETS, CHISEL_BORDER, 0x5D, NULL, 0x51);
      sw.title(e.tag.c_str(), 0x5E);
      sw.current = std::min(at, int(g_lines.size()) - 1);
      tsw_showfooter("\x1<Enter>\x1/\x1<Space>\x1 Change this line; at a link: gets this echo or not   \x1<Esc>\x1 Done", BAR_NORM, BAR_HIGH);
      int r = sw.process();
      at = sw.current;
      if(r == SL_ESC) break;
      int k = r == SL_HOTKEY ? at : r;
      if(k < 0 || k >= int(g_lines.size())) continue;
      if(k == 0)
      {
         char v[64];
         snprintf(v, sizeof v, "%s", e.tag.c_str());
         if(!line("Echo", "Tag", "The echo's name in the network, e.g. FSX_GEN", v, 60)) continue;
         S t = up(trim(v));
         bool twice = false;
         for(const FtnEcho& x : file ? c.fileEchoes : c.echoes) if(x.tag == t && t != old) twice = true;
         if(!goodTag(t) || twice) note("Echo", twice ? t + " is in the list already" : S("No spaces, and none of these: * ? \" < > | , ;"));
         else { if(sysop == c.sysopEcho(e.tag)) sysop = c.sysopEcho(t); e.tag = t; }
      }
      else if(k == 1)
      {
         int n = pickArea(file);
         if(n < 0) continue;
         S other;
         for(const FtnEcho& x : file ? c.fileEchoes : c.echoes) if(n && x.area == n && x.tag != old) other = x.tag;
         if(!other.empty()) { note("Echo", "That area is " + other + " already"); continue; }
         if(!n && e.area) note("Pass-through", "New " + S(file ? "files" : "mail") + " of this echo isn't kept in the BBS any more.\nThe area itself stays: delete it under " +
                               (file ? "File Areas" : "Message Areas") + " if you don't need it.");
         e.area = n;
      }
      else if(k == 2) sysop = !sysop;
      else
      {
         const FtnAddr a = who[size_t(k - 3)];
         auto i = std::find(e.links.begin(), e.links.end(), a);
         if(i != e.links.end()) e.links.erase(i); else e.links.push_back(a);
      }
   }
   const bool same = !old.empty() && was.tag == e.tag && was.area == e.area && was.links.size() == e.links.size() && std::equal(was.links.begin(), was.links.end(), e.links.begin()) && sysop == sysopWas;
   if(same || ask_save() != 0) return false;
   if(sysop != c.sysopEcho(e.tag)) ftn_setting("SysopEchoes", sysopList(c, old, e.tag, sysop));
   return store(file, old, e);
}

void
edit_echoes(bool file)
{
   int at = 0;
   S find, go;
   for(;;)
   {
      FtnConfig c;
      if(!c.load(syspath)) { note("Echoes", "There is no FTN.INI: this board isn't in a network"); return; }
      std::vector<FtnEcho>& v = file ? c.fileEchoes : c.echoes;
      g_lines.clear();
      int through = 0;
      for(size_t i = 0; i < v.size(); i++)
      {
         const FtnEcho& e = v[i];
         S to;
         for(const FtnAddr& a : e.links) to += (to.empty() ? "" : " ") + a.str();
         char b[200];
         snprintf(b, sizeof b, "%-26.26s %-21.21s %-22.22s", e.tag.c_str(), areaName(e.area, file).c_str(), to.empty() ? "(no links)" : to.c_str());
         g_lines.push_back(b);
         if(!e.area) through++;
         if(!go.empty() && e.tag == go) at = int(i);
      }
      go.clear();
      const int n = int(v.size());
      at = std::max(0, std::min(at, n - 1));
      g_width = 72;
      KEY hot[] = { KEY_INS, KEY_DEL, ' ', '/', 'f', 'F', 0 };
      SelectWindow sw(n, 0x70, showLine, 0, NULL, hot);
      sw.open(2, 3, 77, 21, 0x5F, SHADOW | BRACKETS, CHISEL_BORDER, 0x5D, NULL, 0x51);
      sw.title((S(file ? "File echoes: " : "Echoes: ") + std::to_string(n) + ", " + std::to_string(through) + " pass-through").c_str(), 0x5E);
      if(n) sw.show(at);
      sw.current = at;
      tsw_showfooter("\x1<Ins>\x1 Add \x1<Del>\x1 Remove \x1<Enter>\x1 Area and links \x1<F>\x1 Find", BAR_NORM, BAR_HIGH);
      int r = sw.process();
      at = sw.current;
      if(r == SL_ESC) return;
      const bool on = at >= 0 && at < n;
      if(r == SL_HOTKEY && sw.hotkey == KEY_INS)
      {
         char t[64] = "";
         if(!line("New echo", "Tag", "The echo's name in the network, e.g. FSX_GEN", t, 60)) continue;
         FtnEcho e;
         e.tag = up(trim(t));
         bool twice = false;
         for(const FtnEcho& x : v) if(x.tag == e.tag) { twice = true; go = x.tag; }
         if(twice || !goodTag(e.tag)) { if(!e.tag.empty()) note("Echo", twice ? e.tag + " is in the list already" : S("No spaces, and none of these: * ? \" < > | , ;")); continue; }
         if(editOne(c, file, "", e)) go = e.tag;
      }
      else if(r == SL_HOTKEY && sw.hotkey == KEY_DEL)
      {
         if(on && ask_confirm((char *)("Remove " + v[size_t(at)].tag + " from the list?").c_str())) store(file, v[size_t(at)].tag, FtnEcho());
      }
      else if(r == SL_HOTKEY && sw.hotkey != ' ')
      {
         char t[64];
         snprintf(t, sizeof t, "%s", find.c_str());
         if(!line("Find", "Part of the name", "Enter with the same text: the next one", t, 40)) continue;
         find = up(trim(t));
         bool hit = false;
         for(int i = 1; i <= n && !find.empty() && !hit; i++)
         {
            const S& tag = v[size_t((at + i) % n)].tag;
            if(tag.find(find) != S::npos) { go = tag; hit = true; }
         }
         if(!hit && !find.empty()) note("Find", "No echo has " + find + " in its name");
      }
      else if(on)
      {
         FtnEcho e = v[size_t(at)];
         if(editOne(c, file, v[size_t(at)].tag, e)) go = e.tag;
      }
   }
}
