/*
 * pbx_msgc_areas.cpp - PB-X: Message Center area index (Mystic's MSG_INDEX)
 * and the reader for Mystic's .INI screen settings (MSG_INDEX.INI,
 * MSG_EDITOR.INI), taken from the theme's TXTFILES (language fallback).
 *
 * MSG_INDEX.INI as Mystic 1.12 has it: [Info] display_file / help_file,
 * [Options] all_groups, view_mode, show_divs, new_at_top, snap_new, sort,
 * date_format, scan_on / scan_off, [Coords] Coord1 (top left of the list)
 * Coord2 (bottom right), [Prompts] str1-str12 (lines: 1-6 not selected,
 * 7-12 selected: plain, tagged, new, new+tagged, new personal, +tagged),
 * str13 (browse prompt), str15 (group divider), str16 (calculating), str25.
 * Line fields: &1 area name, &2 network (echo tag), &3 total, &4 new,
 * &5 last post date, &6 tagged areas, &7 scan on/off, &8 new to you.
 * Keys: arrows / PgUp / PgDn / Home / End move, Enter as action_mode says,
 * Space tags, Ctrl-V view mode (all / subscribed / unsubscribed), S toggles
 * the new scan of the area, N next area with new messages, ? help, Q / Esc quit.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_MsgBase
#include <string>
#include <vector>
#include <map>
#include <set>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <algorithm>
#include "proboard.hpp"
#include "pbx_areaorder.hpp"
#include "pbx_lang.hpp"
#include "pbx_codes.hpp"
#include "pbx_msgc.hpp"
#include "pbx_msgc_ini.hpp"

static std::string lowerS(std::string s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static std::string trimS(std::string s)
{
   size_t a = s.find_first_not_of(" \t\r\n");
   if(a == std::string::npos) return "";
   size_t b = s.find_last_not_of(" \t\r\n");
   s = s.substr(a, b - a + 1);
   if(s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
   return s;
}

bool PbxIni::load(const char *name)
{
   data.clear();
   std::vector<std::string> dirs = pbx_text_dirs;
   if(dirs.empty()) dirs.push_back(cfg.txtpath);
   /* the size version first, as for screens: NAME.C40.INI for callers
      narrower than 80 columns, NAME.C132.INI for 132 or wider */
   std::vector<std::string> names;
   {
      int cols = pbx_mc_cols();
      std::string n = name, base = n, ext;
      size_t dot = n.rfind('.');
      if(dot != std::string::npos) { base = n.substr(0, dot); ext = n.substr(dot); }
      if(pbx_petscii && cols < 80) names.push_back(base + ".PET" + ext);   /* 40 x 25: the .C40 layouts are for 45 rows or more */
      else
      {
         if(cols < 80)   names.push_back(base + ".C40" + ext);
         if(cols >= 132) names.push_back(base + ".C132" + ext);
         names.push_back(n);
      }
   }
   for(const std::string& nm : names)
   for(const std::string& d : dirs)
   {
      std::string p = d;
      if(!p.empty() && p.back() != '\\' && p.back() != '/') p += '\\';
      p += nm;
      File f;
      if(!f.open(p.c_str(), fmode_read)) continue;
      std::string all;
      char b[4096];
      int n;
      while((n = f.read(b, sizeof b)) > 0) all.append(b, size_t(n));
      f.close();
      std::string sec;
      size_t a = 0;
      while(a < all.size())
      {
         size_t e = all.find('\n', a);
         std::string l = all.substr(a, e == std::string::npos ? std::string::npos : e - a);
         a = e == std::string::npos ? all.size() : e + 1;
         std::string t = trimS(l);
         if(t.empty() || t[0] == ';') continue;
         if(t[0] == '[') { size_t c = t.find(']'); sec = lowerS(t.substr(1, c == std::string::npos ? std::string::npos : c - 1)); continue; }
         size_t eq = t.find('=');
         if(eq == std::string::npos) continue;
         std::string k = lowerS(trimS(t.substr(0, eq)));
         /* the value keeps its spaces (prompts): only the line's own ends go */
         std::string v = t.substr(eq + 1);
         size_t s = v.find_first_not_of(" \t");
         v = s == std::string::npos ? "" : v.substr(s);
         if(v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
         data[sec + "." + k] = v;
         pbx_trust_text(v.c_str());                   /* the sysop's own text */
      }
      return true;
   }
   return false;
}
std::string PbxIni::get(const char *sec, const char *key, const char *def) const
{
   auto it = data.find(lowerS(sec) + "." + lowerS(key));
   return it == data.end() ? def : it->second;
}
bool PbxIni::flag(const char *sec, const char *key, bool def) const
{
   std::string v = lowerS(get(sec, key, def ? "true" : "false"));
   return v == "true" || v == "yes" || v == "1" || v == "on";
}
int PbxIni::num(const char *sec, const char *key, int def) const
{
   std::string v = get(sec, key, "");
   return v.empty() ? def : atoi(v.c_str());
}
bool PbxIni::coord(const char *key, int& x, int& y, int& attr) const
{
   std::string v = get("coords", key, "");
   if(v.empty()) return false;
   int a[3] = { 0, 0, -1 };
   int i = 0;
   for(size_t p = 0; p <= v.size() && i < 3;)
   {
      size_t c = v.find(',', p);
      std::string w = trimS(v.substr(p, c == std::string::npos ? std::string::npos : c - p));
      a[i++] = (w == "A" || w == "a") ? -1 : atoi(w.c_str());
      if(c == std::string::npos) break;
      p = c + 1;
   }
   x = a[0]; y = a[1]; attr = a[2];
   return true;
}

/* ------------------------------------------------------------ the index */
namespace
{
struct AreaRow
{
   int area = 0;                 /* 0: a group divider */
   std::string name, net, last;
   long total = 0, fresh = 0, toyou = 0;
   int group = 0;
};

std::string fmtDate(Date d, std::string f)
{
   if(!d.ok()) return "";
   std::string r;
   for(size_t i = 0; i < f.size();)
   {
      if(f.compare(i, 4, "YYYY") == 0) { r += std::to_string(d.year()); i += 4; }
      else if(f.compare(i, 3, "NNN") == 0) { r += months_short[d[1]]; i += 3; }
      else if(f.compare(i, 2, "DD") == 0) { char b[4]; snprintf(b, sizeof b, "%02d", d[0]); r += b; i += 2; }
      else if(f.compare(i, 2, "MM") == 0) { char b[4]; snprintf(b, sizeof b, "%02d", d[1]); r += b; i += 2; }
      else if(f.compare(i, 2, "YY") == 0) { char b[4]; snprintf(b, sizeof b, "%02d", d[2] % 100); r += b; i += 2; }
      else r += f[i++];
   }
   return r;
}

std::string groupName(int g)
{
   File f;
   if(!g || !f.open(FileName(syspath, "MGROUPS.PB"))) return "";
   _AreaGroup ag;
   f.seek(long(g - 1) * long(sizeof ag));
   if(f.read(&ag, sizeof ag) != sizeof ag) return "";
   return ag.name;
}
}

void pbx_mc_area_index()
{
   PbxIni ini;
   ini.load("MSG_INDEX.INI");
   std::string screen = ini.get("info", "display_file", "msg_index");
   std::string help = ini.get("info", "help_file", "msg_index_help");
   bool allGroups = ini.flag("options", "all_groups", true);
   int view = ini.num("options", "view_mode", 1);
   bool divs = ini.flag("options", "show_divs", true);
   bool newTop = ini.flag("options", "new_at_top", true);
   bool snap = ini.flag("options", "snap_new", true);
   bool sortName = ini.flag("options", "sort", true);
   std::string dfmt = ini.get("options", "date_format", "DD NNN YYYY");
   std::string scanOn = ini.get("options", "scan_on", "ON"), scanOff = ini.get("options", "scan_off", "OFF");
   /* Enter on an area, as Mystic: 0 read it, 1 make it the current area and go
      back to the menu, 2 new scan on/off, 3 QWK scan on/off (in PB-X the same
      selection as 2).  Other than 0: no tags and no Ctrl-V.  PB-X's older
      enter_action = list | menu still works and goes first */
   int action = ini.num("options", "action_mode", 0);
   if(action < 0 || action > 3) action = 0;
   {
      std::string e = lowerS(ini.get("options", "enter_action", ""));
      if(e == "list") action = 0; else if(e == "menu") action = 1;
   }
   const bool noIndex = ini.flag("options", "no_index", false);
   int stay = 0;                                             /* the area the bar goes back to */
   int x1 = 3, y1 = 5, x2 = 78, y2 = 18, at = -1;
   ini.coord("Coord1", x1, y1, at);
   ini.coord("Coord2", x2, y2, at);
   auto str = [&](int n, const char *def) { return ini.get("prompts", (std::string("str") + std::to_string(n)).c_str(), def); };
   std::set<int> tagged;

   for(;;)
   {
      /* the rows */
      io << (char *)str(16, "").c_str();
      std::vector<AreaRow> rows;
      std::map<int, std::vector<AreaRow>> byGroup;
      for(int a = 1; a <= MsgArea::highAreaNum(); a++)
      {
         MsgArea ma;
         if(!ma.read(a) || !pbx_mc_can_read(ma)) continue;
         if(!allGroups && !pbx_mc_in_group(ma, user.msgGroup)) continue;
         bool sub = user.combinedBoards.connected(a);
         if(view == 1 && !sub) continue;
         if(view == 2 && sub) continue;
         AreaRow r;
         r.area = a;
         r.name = ma.name;
         r.net = ma.tag;
         r.total = ma.numMsgs();
         long lr = ma.lastRead(user_recnr), hi = ma.highMsg();
         if(hi > lr)
         {
            std::vector<long> nums = pbx_mc_numbers(a);
            for(long n : nums) if(n > lr)
            {
               r.fresh++;
               Message m;
               if(m.read(n, a) && (!strcmpl(m.to, user.name) || (user.alias[0] && !strcmpl(m.to, user.alias)))) r.toyou++;
            }
         }
         Message last;
         if(hi > 0 && last.read(hi, a)) r.last = fmtDate(last.postDate, dfmt);
         r.group = ma.allGroups ? 0 : ma.groups[0];
         byGroup[divs ? r.group : 0].push_back(r);
      }
      std::vector<int> order = pbx_groups_by_name(false);      /* the groups by name; the areas of every group last */
      for(auto& g : byGroup) if(std::find(order.begin(), order.end(), g.first) == order.end()) order.push_back(g.first);
      for(int gn : order)
      {
         auto it = byGroup.find(gn);
         if(it == byGroup.end()) continue;
         auto& g = *it;
         auto& v = g.second;
         if(sortName) std::stable_sort(v.begin(), v.end(), [](const AreaRow& a, const AreaRow& b) { return strcmpl((char *)a.name.c_str(), (char *)b.name.c_str()) < 0; });
         if(newTop) std::stable_sort(v.begin(), v.end(), [](const AreaRow& a, const AreaRow& b) { return (a.fresh > 0) > (b.fresh > 0); });
         if(divs && byGroup.size() > 1) { AreaRow d; d.name = groupName(g.first); rows.push_back(d); }
         for(auto& r : v) rows.push_back(r);
      }

      int sel = 0;
      for(size_t i = 0; i < rows.size(); i++) if(rows[i].area) { sel = int(i); break; }
      if(snap) for(size_t i = 0; i < rows.size(); i++) if(rows[i].area && rows[i].fresh) { sel = int(i); break; }
      if(stay) for(size_t i = 0; i < rows.size(); i++) if(rows[i].area == stay) { sel = int(i); break; }
      stay = 0;
      int top = 0, height = std::max(1, y2 - y1 + 1);

      bool tmpl = pbx_mc_screen(screen.c_str());
      if(!tmpl) { pbx_mc_cls(); x1 = 1; y1 = 2; height = pbx_mc_rows() - 3; }
      io << (char *)(allGroups ? str(26, "") : str(27, "")).c_str();
      io << (char *)str(view == 0 ? 18 : view == 1 ? 19 : 20, "").c_str();
      io << (char *)str(13, "").c_str();

      auto draw = [&](int i, int y, bool bar)
      {
         pbx_mc_goto(x1, y);
         if(i < 0 || i >= int(rows.size())) { io << "\x1b[0m"; io << (char *)str(25, "").c_str(); if(!tmpl) io.clreol(); return; }
         AreaRow& r = rows[size_t(i)];
         if(!r.area)
         {
            pbx_mc_info({ r.name });
            io << (char *)str(15, "|09-- |14|&1").c_str();
            io << "\x1b[0m";
            return;
         }
         bool tg = tagged.count(r.area) > 0;
         int n = r.toyou ? 5 : r.fresh ? 3 : 1;
         if(tg) n++;
         if(bar) n += 6;
         const int room = pbx_mc_cols() - 14;                /* PB-X's own line, for the width there is */
         std::string own = std::string(bar ? "|17|15" : r.fresh ? "|15" : "|07") + (tg ? "*" : " ")
                         + "|$R" + (room < 10 ? "10" : std::to_string(std::min(room, 60))) + "|&1 |$L05|&3 |$L05|&4";
         std::string nm = r.name;
         if(room >= 10 && int(nm.size()) > std::min(room, 60) && str(n, "").empty()) nm.resize(size_t(std::min(room, 60)));
         pbx_mc_info({ nm, r.net, std::to_string(r.total), std::to_string(r.fresh), r.last,
                       std::to_string(tagged.size()), user.combinedBoards.connected(r.area) ? scanOn : scanOff,
                       std::to_string(r.toyou) });
         io << (char *)str(n, own.c_str()).c_str();
         io << "\x1b[0m";
         if(!tmpl) io.clreol();
      };

      bool redraw = true, rebuild = false;
      while(!rebuild)
      {
         if(sel < top) { top = sel; redraw = true; }
         if(sel >= top + height) { top = sel - height + 1; redraw = true; }
         if(redraw) { for(int r = 0; r < height; r++) draw(top + r, y1 + r, top + r == sel); redraw = false; }
         pbx_mc_info({ "", "", "", "", "", std::to_string(tagged.size()) });
         io << (char *)str(17, "").c_str();
         pbx_mc_goto(1, pbx_mc_rows());
         int k = pbx_mc_key();
         int ku = k < 256 ? toupper(k) : k;
         int old = sel;
         auto step = [&](int d)
         {
            int s = sel;
            for(;;)
            {
               s += d;
               if(s < 0 || s >= int(rows.size())) return;
               if(rows[size_t(s)].area) { sel = s; return; }
            }
         };
         if(k == MK_UP) step(-1);
         else if(k == MK_DOWN) step(1);
         else if(k == MK_PGUP || k == MK_LEFT) { for(int i = 0; i < height; i++) step(-1); if(top > 0) { top = std::max(0, top - height); redraw = true; } }
         else if(k == MK_PGDN || k == MK_RIGHT) { for(int i = 0; i < height; i++) step(1); const int last = std::max(0, int(rows.size()) - height); if(top < last) { top = std::min(last, top + height); redraw = true; } }
         else if(k == MK_HOME) { sel = 0; if(!rows.empty() && !rows[0].area) step(1); }
         else if(k == MK_END) { sel = int(rows.size()) - 1; if(sel >= 0 && !rows[size_t(sel)].area) step(-1); }
         else if(k == 'q' || k == 'Q' || k == MK_ESC) { pbx_mc_cls(); return; }
         else if(k == '?') { pbx_mc_help(help.c_str()); rebuild = true; }
         else if(k == ' ' && action == 0 && sel < int(rows.size()) && rows[size_t(sel)].area)
         {
            int a = rows[size_t(sel)].area;
            if(tagged.count(a)) tagged.erase(a); else tagged.insert(a);
            step(1);
            redraw = true;
         }
         else if(k == 22 && action == 0)                            /* Ctrl-V: view mode */
         {
            std::string s = str(21, "ASU |#V#2#26#9# View Mode #-,S-All Subscribed Bases,U-All Unsubscribed Bases,A-All Message Bases,-#");
            size_t sp = s.find(' ');
            std::string items = sp == std::string::npos ? "" : s.substr(sp + 1);
            size_t h = items.rfind('#', items.size() >= 2 ? items.size() - 2 : 0);
            std::string list = h == std::string::npos ? "" : items.substr(h + 1);
            if(!list.empty() && list.back() == '#') list.pop_back();
            int c = pbx_mc_popup(" View Mode ", list);
            if(c == 'A') view = 0; else if(c == 'S') view = 1; else if(c == 'U') view = 2;
            rebuild = true;
         }
         else if((ku == 'S' || (k == 13 && action >= 2)) && sel < int(rows.size()) && rows[size_t(sel)].area)
         {
            std::vector<int> which;
            if(tagged.empty()) which.push_back(rows[size_t(sel)].area); else which.assign(tagged.begin(), tagged.end());
            for(int a : which) user.combinedBoards.toggle(a);
            tagged.clear();
            redraw = true;
         }
         else if(ku == 'N') { for(size_t i = size_t(sel) + 1; i < rows.size(); i++) if(rows[i].area && rows[i].fresh) { sel = int(i); break; } }
         else if(k == 13 && sel < int(rows.size()) && rows[size_t(sel)].area)
         {
            user.msgArea = uint16_t(rows[size_t(sel)].area);
            if(action == 1) { pbx_mc_cls(); return; }
            pbx_mc_open_area(user.msgArea, noIndex);
            stay = user.msgArea;
            rebuild = true;
         }
         if(sel != old && !redraw)
         {
            if(old >= top && old < top + height) draw(old, y1 + old - top, false);
            draw(sel, y1 + sel - top, true);
         }
      }
   }
}
