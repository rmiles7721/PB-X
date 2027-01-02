/*
 * websites.cpp - PB-X add-on: saved web sites, as pages of text
 *
 *   WEBSITES             the list of sites; one is opened with Enter or its number
 *   WEBSITES name        that site (its folder's name) at once
 *
 * The sites are folders, as HTTrack or wget make them, in the folder named in
 * ADDONS\WEBSITES\WEBSITES.INI.  Callers only see pages of these; nothing is
 * fetched from the Internet.  Words and colours: the .LNG files there.
 * Copyright (C) 2026-2027 PB-X contributors.  GPL 3.
 */
#include "../common/addontext.hpp"
#include "webpage.hpp"
#include <algorithm>
#include <chrono>
#include <deque>

namespace {
enum { K_GONE = -2, K_NONE = -1, K_UP = 256, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_END, K_PGUP, K_PGDN };

struct Screen
{
   AddonIni ini { "WEBSITES" };
   AddonWords w { "WEBSITES" };
   int cols = 80, rows = 24;
   bool gone = false;
   std::deque<int> typed;
   int pushed = -1;
   int color[WS_COUNT], bar, titleColor;

   Screen()
   {
      H->user_screen(&cols, &rows);
      if(cols < 30) cols = 80;
      if(cols > 250) cols = 250;
      if(rows < 12) rows = 24;
      static const char *n[] = { "ColorText", "ColorLink", "ColorHeading", "ColorNumber", "ColorDim" };
      static const int d[] = { 7, 11, 15, 3, 8 };
      for(int i = 0; i < WS_COUNT; i++) color[i] = attr(n[i], d[i]);
      bar = attr("ColorBar", 31); titleColor = attr("ColorTitle", 15);
   }
   int attr(const char *key, int def) const { S v = w.get(key); return v.empty() ? def : atoi(v.c_str()) & 127; }

   /* bytes as they are: what is in a page must not become a colour or other code of the board */
   void raw(const S& s) { if(!gone && !s.empty() && H->link_write(s.data(), int(s.size())) == -2) gone = true; }
   static S sgr(int a)
   {
      static const char o[] = "04261537";
      char b[32];
      snprintf(b, sizeof b, "\x1b[0%s;3%c;4%cm", a & 8 ? ";1" : "", o[a & 7], o[(a >> 4) & 7]);
      return b;
   }
   static S at(int x, int y) { return "\x1b[" + std::to_string(y) + ";" + std::to_string(x) + "H"; }
   /* the words of a .LNG file: |00-|23 */
   static S codes(const S& t, int most = 1000, int *len = nullptr)
   {
      S o; int a = 7, n = 0;
      o = sgr(a);
      for(size_t i = 0; i < t.size(); i++)
      {
         if(t[i] == '|' && i + 2 < t.size() && isdigit((unsigned char)t[i + 1]) && isdigit((unsigned char)t[i + 2]))
         {
            int c = atoi(t.substr(i + 1, 2).c_str());
            if(c < 16) a = (a & 0x70) | c; else if(c < 24) a = (a & 15) | (c - 16) << 4;
            o += sgr(a); i += 2;
         }
         else if(n < most) { o += t[i]; n++; }
      }
      if(len) *len = n;
      return o;
   }
   S row(int y, const S& body) const { return at(1, y) + "\x1b[0m\x1b[K" + body; }
   S key(const char *wide) const { return cols < 80 ? S(wide) + "40" : S(wide); }

   /* ---- keys; the terminal's "the cursor is at row ; column" tells how high the window is */
   int byte(int ms)
   {
      if(pushed >= 0) { int k = pushed; pushed = -1; return k; }
      int k = H->get_key(ms);
      if(k == -2) gone = true;
      return k;
   }
   int next(int ms)
   {
      int c = byte(ms);
      if(c < 0) return gone ? K_GONE : K_NONE;
      if(c == 10) return K_NONE;
      if(c != 27) return c == 127 ? 8 : c;
      c = byte(300);
      if(c < 0) return gone ? K_GONE : 27;
      if(c != '[' && c != 'O') { pushed = c; return 27; }
      S s;
      while((c = byte(300)) >= 0 && s.size() < 12) { s += char(c); if(c >= '@' && c <= '~') break; }
      if(gone) return K_GONE;
      if(s.empty()) return K_NONE;
      switch(s.back())
      {
         case 'A': return K_UP;    case 'B': return K_DOWN;  case 'C': return K_RIGHT; case 'D': return K_LEFT;
         case 'H': return K_HOME;  case 'F': case 'K': return K_END;  case 'V': return K_PGUP;  case 'U': return K_PGDN;
         case 'Z': return K_UP;
         case 'R': { int r = atoi(s.c_str()); if(r > 1 && s.find(';') != S::npos) { answered = true; if(r >= 12 && r < 200) rows = r; } return K_NONE; }
         case '~': switch(atoi(s.c_str())) { case 1: case 7: return K_HOME; case 4: case 8: return K_END; case 5: return K_PGUP; case 6: return K_PGDN; }
      }
      return K_NONE;
   }
   bool answered = false;
   void askRows()
   {
      raw("\x1b[s\x1b[255;255H\x1b[6n\x1b[u");
      auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
      while(!answered && !gone && std::chrono::steady_clock::now() < end) { int k = next(50); if(k >= 0) typed.push_back(k); }
   }
   int get()
   {
      if(!typed.empty()) { int k = typed.front(); typed.pop_front(); return k; }
      for(;;) { int k = next(1000); if(k != K_NONE) return k; }
   }
   static int up(int k) { return k > 0 && k < 128 ? toupper(k) : k; }

   void say(const S& key, std::initializer_list<S> v = {}) { note(w.get(key, v)); }
   /* a line at the bottom until a key, or two seconds; the key counts */
   void note(const S& t)
   {
      raw(row(rows, codes(t, cols - 1)));
      int k = next(2000);
      if(k >= 0) typed.push_back(k);
   }
   /* false: Esc, or nothing typed */
   bool input(const S& key, S& t, size_t most, bool digits)
   {
      int n; S q = codes(w.get(key), cols - 8, &n);
      size_t room = size_t(std::max(5, cols - 2 - n));
      for(;;)
      {
         S v = t.size() > room ? t.substr(t.size() - room) : t;
         raw(row(rows, q + sgr(15) + v));
         int k = get();
         if(k == K_GONE || k == 27) return false;
         if(k == 13) return !t.empty();
         if(k == 8) { if(t.empty()) return false; t.pop_back(); }
         else if(k >= 32 && k < 255 && t.size() < most && (!digits || isdigit(k))) t += char(k);
      }
   }
};

S cut(const S& s, int n) { return n <= 0 ? S() : int(s.size()) <= n ? s : n > 3 ? s.substr(0, size_t(n - 3)) + "..." : s.substr(0, size_t(n)); }

/* ---- one site.  Returns false when the caller is done with all of them */
struct Reader
{
   Screen& s; const WebSite& site; S name; bool numbers;
   struct Place { S file; int top, sel; };
   std::vector<Place> back;
   WebPage p; S file; int top = 0, sel = 0;
   bool cutOff = false;
   int body() const { return s.rows - 4; }
   int last() const { return std::max(0, (int(p.lines.size()) - 1) / body() * body()); }

   Reader(Screen& sc, const WebSite& w, const S& n) : s(sc), site(w), name(n) { numbers = s.ini.yes("websites/numbers", true); }

   bool load(const S& f, const S& anchor)
   {
      WebPage q; bool c; S now = f;
      for(int i = 0; ; i++)
      {
         if(!web_load(site, now, q, c)) return false;
         if(q.refresh.empty() || i > 5) break;
         WebSite::Target t = site.find(now, "", q.refresh);               /* "this page has moved" */
         if(!t.found || t.file == now) break;
         now = t.file;
      }
      std::swap(p, q); file = now; cutOff = c;
      p.layout(s.cols - 1, numbers);
      if(p.lines.empty()) { WebLine l; l.text = trim(s.w.get("Empty")); l.segs.push_back({ 0, int(l.text.size()), WS_DIM, 0 }); p.lines.push_back(l); }
      top = std::max(0, std::min(p.lineOf(anchor), int(p.lines.size()) - 1));
      sel = 0;
      return true;
   }
   std::vector<int> visible() const                                        /* links that start on this screen */
   {
      std::vector<int> v;
      for(int i = top; i < top + body() && i < int(p.lines.size()); i++)
         for(auto& g : p.lines[size_t(i)].segs) if(g.link && std::find(v.begin(), v.end(), g.link) == v.end() && !before(g.link)) v.push_back(g.link);
      return v;
   }
   bool before(int link) const { if(top) for(auto& g : p.lines[size_t(top - 1)].segs) if(g.link == link) return true; return false; }

   S line(int i) const
   {
      S o;
      if(i < int(p.lines.size())) for(auto& g : p.lines[size_t(i)].segs)
         o += Screen::sgr(g.link && g.link == sel ? s.bar : s.color[g.style]) + p.lines[size_t(i)].text.substr(size_t(g.col), size_t(g.len));
      return o;
   }
   S foot() const
   {
      S o, t;
      if(sel) { const WebLink& l = p.links[size_t(sel) - 1]; t = web_cp437("/" + l.file + (l.anchor.empty() ? "" : "#" + l.anchor)); }
      else if(cutOff) t = trim(s.w.get("Cut"));
      int w = s.cols - 1;
      t = cut(t, w - 4);
      o = t.empty() ? S(size_t(w), '\xC4') : "\xC4 " + t + " " + S(size_t(w - 3 - int(t.size())), '\xC4');
      o = s.row(s.rows - 1, Screen::sgr(s.color[WS_DIM]) + o);
      int pages = (int(p.lines.size()) + body() - 1) / body(), now = std::min(pages, (top + body() - 1) / body() + 1);
      return o + s.row(s.rows, Screen::codes(s.w.get(s.key("Keys"), { std::to_string(now), std::to_string(pages) }), s.cols - 1));
   }
   void draw()
   {
      auto v = visible();
      if(std::find(v.begin(), v.end(), sel) == v.end()) sel = v.empty() ? 0 : v[0];
      int w = s.cols - 1;
      S o = "\x1b[0m\x1b[2J" + Screen::at(1, 1) + Screen::sgr(s.titleColor) + cut(p.title, w);
      o += s.row(2, Screen::sgr(s.color[WS_DIM]) + S(size_t(w), '\xC4'));
      for(int i = 0; i < body(); i++) { S l = line(top + i); if(!l.empty()) o += Screen::at(1, 3 + i) + l; }
      s.raw(o + foot());
   }
   void choose(int n)
   {
      int old = sel; sel = n;
      S o;
      for(int i = top; i < top + body() && i < int(p.lines.size()); i++)
         for(auto& g : p.lines[size_t(i)].segs) if(g.link && (g.link == old || g.link == n)) { o += Screen::at(1, 3 + i - top) + line(i); break; }
      s.raw(o + foot());
   }
   void open(int n)
   {
      WebLink l = p.links[size_t(n) - 1];
      Place here { file, top, sel };
      if(l.file == file && !l.anchor.empty())
      {
         int y = p.lineOf(l.anchor);
         if(y < 0) { s.say("NoPlace"); return; }
         top = std::min(y, int(p.lines.size()) - 1); sel = 0;
      }
      else if(!load(l.file, l.anchor)) { s.say("CantShow"); return; }
      back.push_back(here);
      if(back.size() > 100) back.erase(back.begin());
   }
   bool goBack()
   {
      if(back.empty()) return false;
      Place b = back.back(); back.pop_back();
      if(b.file == file || load(b.file, "")) { top = std::min(b.top, int(p.lines.size()) - 1); sel = b.sel; }
      return true;
   }
   void search(const S& t)
   {
      S f = lower(t); int n = int(p.lines.size());
      for(int k = 1; k <= n; k++) { int i = (top + k) % n; if(lower(p.lines[size_t(i)].text).find(f) != S::npos) { top = i; sel = 0; return; } }
      s.say("NotFound");
   }
   bool run()                                                              /* true: back to the list of sites */
   {
      S home = site.start(), find;
      if(!load(home, "")) { s.say("CantShow"); return true; }
      home = file;
      bool redraw = true;
      while(!s.gone)
      {
         if(redraw) draw();
         redraw = true;
         int k = Screen::up(s.get()), step = 0;
         switch(k)
         {
            case K_GONE: return false;
            case K_DOWN: case K_RIGHT: case 9: step = 1; break;
            case K_UP: case K_LEFT: step = -1; break;
            case ' ': case K_PGDN: if(top + body() < int(p.lines.size())) { top += body(); sel = 0; } else redraw = false; break;
            case 'B': case K_PGUP: if(top) { top = std::max(0, top - body()); sel = 0; } else redraw = false; break;
            case K_HOME: top = 0; sel = 0; break;
            case K_END: top = last(); sel = 0; break;
            case 13: if(sel) open(sel); else if(top + body() < int(p.lines.size())) top += body(); else redraw = false; break;
            case 'G': case 8: if(!goBack()) { s.say("NoBack"); } break;
            case 'H': if(file != home) { back.push_back({ file, top, sel }); if(!load(home, "")) s.say("CantShow"); } else { top = 0; sel = 0; } break;
            case 'F': { S t; if(s.input("Find", t, 60, false)) { find = t; search(find); } break; }
            case 'N': if(!find.empty()) search(find); else redraw = false; break;
            case 'L': return true;
            case 'Q': case 27: return false;
            default:
               if(k >= '0' && k <= '9' && !p.links.empty())
               {
                  S t(1, char(k));
                  if(!s.input("Number", t, 5, true)) break;
                  int n = atoi(t.c_str());
                  if(n >= 1 && n <= int(p.links.size())) open(n); else s.say("NoNumber");
               }
               else redraw = false;
         }
         if(!step) continue;
         auto v = visible();
         auto it = std::find(v.begin(), v.end(), sel);
         redraw = false;
         if(it != v.end() && (step > 0 ? it + 1 != v.end() : it != v.begin())) choose(*(it + step));
         else if(step > 0 ? top + body() < int(p.lines.size()) : top > 0)   /* past the last one: the next screen */
         {
            top = step > 0 ? top + body() : std::max(0, top - body());
            v = visible(); sel = v.empty() ? 0 : step > 0 ? v[0] : v.back();
            redraw = true;
         }
      }
      return false;
   }
};

/* ---- the list of sites */
struct Sites
{
   Screen s;
   S folder;
   struct Site { S dir, name; };
   std::vector<Site> all;

   Sites()
   {
      folder = trim(s.ini.text("websites/folder"));
#ifndef _WIN32
      std::replace(folder.begin(), folder.end(), '\\', '/');
#endif
      while(folder.size() > 1 && strchr("/\\", folder.back()) && folder[folder.size() - 2] != ':') folder.pop_back();
      if(!folder.empty() && !strchr("/\\", folder[0]) && (folder.size() < 2 || folder[1] != ':')) folder = S(H->sys_dir ? H->sys_dir : "") + folder;
      if(folder.empty()) return;
      std::map<S, S> names;                                                /* SITES.TXT: folder = name shown */
      if(!addon_read(folder + ADDON_SEP "SITES.TXT", names)) addon_read(folder + ADDON_SEP "sites.txt", names);
      for(auto& e : web_folders(folder))
      {
         auto n = names.find(lower(web_cp437(e.name)));
         all.push_back({ e.name, n == names.end() || n->second.empty() ? web_cp437(e.name) : n->second });
      }
      std::sort(all.begin(), all.end(), [](const Site& a, const Site& b) { return lower(a.name) < lower(b.name); });
   }
   bool read(const Site& x)
   {
      WebSite w; w.root = folder + ADDON_SEP + x.dir;
      addon_log("WEBSITES: reads " + web_cp437(x.dir));
      return Reader(s, w, x.name).run();
   }
   void menu()
   {
      int sel = 0, top = 0;
      while(!s.gone)
      {
         int body = s.rows - 5, n = int(all.size());
         if(sel < top || sel >= top + body) top = sel / body * body;
         auto item = [&](int i)
         {
            S t = S(i < 9 ? "  " : i < 99 ? " " : "") + std::to_string(i + 1) + "  " + all[size_t(i)].name + " ";
            if(t.size() < 44) t.resize(44, ' ');
            return Screen::at(1, 4 + i - top) + Screen::sgr(i == sel ? s.bar : s.color[WS_TEXT]) + t.substr(0, size_t(s.cols - 1));
         };
         S o = "\x1b[0m\x1b[2J" + Screen::at(1, 1) + Screen::codes(s.w.get("Title"), s.cols - 1) + s.row(2, Screen::sgr(s.color[WS_DIM]) + S(size_t(s.cols - 1), '\xC4'));
         for(int i = top; i < n && i < top + body; i++) o += item(i);
         s.raw(o + s.row(s.rows, Screen::codes(s.w.get(s.key("ListKeys")), s.cols - 1)));
         for(bool redraw = false; !redraw && !s.gone; )
         {
            int k = Screen::up(s.get()), old = sel;
            if(k == K_GONE || k == 'Q' || k == 27) return;
            if(k == K_DOWN || k == K_RIGHT || k == 9) sel = (sel + 1) % n;
            else if(k == K_UP || k == K_LEFT) sel = (sel + n - 1) % n;
            else if(k == K_PGDN || k == ' ') sel = std::min(n - 1, sel + body);
            else if(k == K_PGUP || k == 'B') sel = std::max(0, sel - body);
            else if(k == K_HOME) sel = 0;
            else if(k == K_END) sel = n - 1;
            else if(k >= '0' && k <= '9')
            {
               S t(1, char(k));
               redraw = true;
               if(!s.input("SiteNumber", t, 4, true)) break;
               int g = atoi(t.c_str());
               if(g < 1 || g > n) { s.say("NoNumber"); break; }
               sel = g - 1; k = 13;
            }
            if(k == 13) { if(!read(all[size_t(sel)])) return; redraw = true; }
            else if(sel != old) { if(sel < top || sel >= top + body) redraw = true; else s.raw(item(old) + item(sel)); }
         }
      }
   }
   void start(const S& args)
   {
      int c, r;
      if(!(H->user_screen(&c, &r) & 1)) { s.w.say("NoAnsi"); addon_prompt(PROMPT_PRESS_ENTER); return; }
      if(all.empty())
      {
         addon_log(folder.empty() ? S("WEBSITES: Folder isn't set (pbxcfg, Add-ons, WEBSITES, Its settings)") : "WEBSITES: no sites in " + folder);
         s.w.say("NoSites"); addon_prompt(PROMPT_PRESS_ENTER); return;
      }
      int one = -1;
      if(!args.empty())
      {
         for(size_t i = 0; i < all.size(); i++) if(lower(web_cp437(all[i].dir)) == lower(args)) one = int(i);
         if(one < 0) { addon_log("WEBSITES: there is no site " + args); s.w.say("NoSites"); addon_prompt(PROMPT_PRESS_ENTER); return; }
      }
      H->set_status(s.w.get("Status").c_str());
      s.raw("\x1b[0m\x1b[2J" + Screen::at(1, 1));
      s.askRows();
      if(one >= 0) read(all[size_t(one)]); else menu();
      s.raw("\x1b[0m\x1b[2J" + Screen::at(1, 1));
      H->set_status("");
      if(!s.gone) H->write("|07");
   }
};
int PBX_ADDON_CALL on_load(const PbxHost *h)
{
   ADDON_NEEDS_NEW("WEBSITES")
   H = h;
   return 0;
}
int PBX_ADDON_CALL on_run(const char *args)
{
   try { Sites x; x.start(trim(args ? args : "")); return 0; }
   catch(const std::exception& e) { addon_log(S("WEBSITES: ") + e.what()); }
   catch(...) { addon_log("WEBSITES: a fault"); }
   return 1;
}
const PbxAddon A = { PBX_ADDON_API, sizeof(PbxAddon), "WEBSITES", "1.0", "Saved web sites, as pages of text", on_load, nullptr, nullptr, nullptr, nullptr, on_run };
}
extern "C" PBX_ADDON_EXPORT const PbxAddon *pbx_addon_entry(void) { return &A; }
