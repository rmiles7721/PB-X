/*
 * haview.cpp - PB-X add-on: screens with what Home Assistant says
 *
 *   HAVIEW name          the screen made from <Folder>\name.JSN
 *   HAVIEW name /PIC     its first picture at once
 *
 * Home Assistant sends each screen as JSON over MQTT; pbxd keeps the newest in a
 * file ([MQTT Sub n], Action = file, {topic} in File).  What is on a screen is
 * decided in Home Assistant: the add-on only lays it out, so a new one needs a
 * topic and a menu item, and no program.  HAVIEW.DOC has the format.
 * Pictures come from Home Assistant itself when a caller asks for one, with the
 * address in the JSON (it has a key that changes every few minutes), as Sixel.
 * Copyright (C) 2027 PB-X contributors.  GPL 3.
 */
#include "../common/addontext.hpp"
#include "../tgrelay/http.hpp"
#include "../tgrelay/minijson.hpp"
#include "../websites/webpage.hpp"
#include "sixel.hpp"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <deque>
#include <sys/stat.h>

namespace {
enum { K_GONE = -2, K_NONE = -1, K_UP = 256, K_DOWN, K_PGUP, K_PGDN };
enum Sixel { SIX_UNKNOWN, SIX_NO, SIX_YES };
typedef std::chrono::steady_clock Clock;

S cut(const S& s, int n) { return n <= 0 ? S() : int(s.size()) <= n ? s : n > 3 ? s.substr(0, size_t(n - 2)) + ".." : s.substr(0, size_t(n)); }
S times(char c, int n) { return n > 0 ? S(size_t(n), c) : S(); }

/* UTF-8 to what the caller's screen has; small pictures (emoji) are left out */
S dos(const S& u)
{
   S t;
   for(size_t i = 0; i < u.size(); )
   {
      const unsigned char c = static_cast<unsigned char>(u[i]);
      size_t n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
      if(i + n > u.size()) break;
      unsigned long v = 0;
      if(n == 3) v = (c & 15ul) << 12 | (static_cast<unsigned char>(u[i + 1]) & 63ul) << 6 | (static_cast<unsigned char>(u[i + 2]) & 63ul);
      if(n < 4 && !(v >= 0x2600 && v < 0x2C00) && !(v >= 0xFE00 && v < 0xFE10) && v != 0x200D) t += u.substr(i, n);
      i += n;
   }
   t = web_cp437(t);
   S o;
   for(char c : t) { if(static_cast<unsigned char>(c) < 32 || c == 127) c = ' '; if(c != ' ' || (!o.empty() && o.back() != ' ')) o += c; }
   return trim(o);
}

struct Row { enum Kind { TEXT, BAR } kind = TEXT; S label, value; int percent = 0; int dot = -1; };
struct Section { S head; bool wide = false; std::vector<Row> rows; };
struct Picture { int key = 0; S label, url; };
struct Page { S title, time; std::vector<Section> parts; std::vector<Picture> pics; S empty; };

/* the nearest of the colours people have names for: "#FF1E1E" is Red */
const char *colorName(const S& hex, int& attr)
{
   static const struct { const char *name; int r, g, b, attr; } C[] = {
      { "Black", 0, 0, 0, 8 }, { "Gray", 128, 128, 128, 7 }, { "White", 255, 255, 255, 15 }, { "Red", 230, 25, 25, 12 }, { "Dark red", 130, 10, 20, 4 },
      { "Orange", 255, 130, 20, 6 }, { "Brown", 120, 75, 40, 6 }, { "Yellow", 255, 235, 40, 14 }, { "Gold", 215, 175, 50, 14 }, { "Beige", 235, 215, 180, 7 },
      { "Green", 30, 170, 60, 10 }, { "Dark green", 20, 90, 40, 2 }, { "Light green", 150, 230, 120, 10 }, { "Cyan", 40, 210, 220, 11 }, { "Light blue", 130, 190, 245, 11 },
      { "Blue", 30, 80, 220, 9 }, { "Dark blue", 15, 30, 110, 1 }, { "Purple", 130, 50, 190, 5 }, { "Pink", 250, 140, 185, 13 }, { "Magenta", 225, 30, 190, 13 } };
   if(hex.size() < 7 || hex[0] != '#') return nullptr;
   for(int i = 1; i < 7; i++) if(!isxdigit(static_cast<unsigned char>(hex[size_t(i)]))) return nullptr;
   const long v = strtol(hex.substr(1, 6).c_str(), nullptr, 16);
   const int r = int(v >> 16), g = int(v >> 8 & 255), b = int(v & 255);
   int best = 1 << 30; const char *n = nullptr;
   for(auto& c : C)
   {
      const int d = 3 * (c.r - r) * (c.r - r) + 4 * (c.g - g) * (c.g - g) + 2 * (c.b - b) * (c.b - b);
      if(d < best) { best = d; n = c.name; attr = c.attr; }
   }
   return n;
}

struct View
{
   AddonIni ini { "HAVIEW" };
   AddonWords w { "HAVIEW" };
   int cols = 80, rows = 24;
   bool gone = false;
   std::deque<int> typed;
   int pushed = -1;
   Sixel sixel = SIX_UNKNOWN;
   int pixW = 0, pixH = 0, cellW = 0, cellH = 0;
   bool answered = false;
   S file, name;

   int attr(const char *key, int def) const { S v = w.get(key); return v.empty() ? def : atoi(v.c_str()) & 127; }
   void raw(const S& s) { if(!gone && !s.empty() && H->link_write(s.data(), int(s.size())) == -2) gone = true; }
   static S sgr(int a)
   {
      static const char o[] = "04261537";
      char b[32];
      snprintf(b, sizeof b, "\x1b[0%s;3%c;4%cm", a & 8 ? ";1" : "", o[a & 7], o[(a >> 4) & 7]);
      return b;
   }
   static S at(int x, int y) { return "\x1b[" + std::to_string(y) + ";" + std::to_string(x) + "H"; }
   static S codes(const S& t, int most = 1000)                             /* |00-|23 of a .LNG file */
   {
      int a = 7, n = 0;
      S o = sgr(a);
      for(size_t i = 0; i < t.size(); i++)
      {
         if(t[i] == '|' && i + 2 < t.size() && isdigit(static_cast<unsigned char>(t[i + 1])) && isdigit(static_cast<unsigned char>(t[i + 2])))
         {
            int c = atoi(t.substr(i + 1, 2).c_str());
            if(c < 16) a = (a & 0x70) | c; else if(c < 24) a = (a & 15) | (c - 16) << 4;
            o += sgr(a); i += 2;
         }
         else if(n < most) { o += t[i]; n++; }
      }
      return o;
   }
   S line(int y, const S& body) const { return at(1, y) + "\x1b[0m\x1b[K" + body; }

   /* ---- keys, and the terminal's answers */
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
      while((c = byte(300)) >= 0 && s.size() < 100) { s += char(c); if(c >= '@' && c <= '~') break; }
      if(gone) return K_GONE;
      return s.empty() ? K_NONE : sequence(s);
   }
   int sequence(const S& s)
   {
      const char end = s.back(), lead = s[0];
      std::vector<int> n;
      for(size_t i = strchr("?<=>", lead) ? 1 : 0; i < s.size(); )
      {
         n.push_back(atoi(s.c_str() + i));
         size_t e = s.find(';', i);
         if(e == S::npos) break;
         i = e + 1;
      }
      auto has = [&](int v) { return std::find(n.begin() + (n.empty() ? 0 : 1), n.end(), v) != n.end(); };
      if(end == 'c' && (lead == '?' || lead == '<'))                       /* what it can do: 4 = Sixel; SyncTERM and the like say it in the second form */
      {
         if(has(4)) sixel = SIX_YES; else if(sixel == SIX_UNKNOWN && lead == '?') sixel = SIX_NO;
      }
      else if(end == 'S' && lead == '?' && n.size() >= 4 && n[0] == 2 && n[1] == 0) { sixel = SIX_YES; if(n[2] > 100 && n[3] > 100) { pixW = n[2]; pixH = n[3]; } }
      else if(end == 't' && n.size() >= 3 && n[0] == 4) { if(n[1] > 100 && n[2] > 100) { pixH = n[1]; pixW = n[2]; } }
      else if(end == 't' && n.size() >= 3 && n[0] == 6) { cellH = n[1]; cellW = n[2]; }
      else if(end == 'R' && n.size() >= 2) { answered = true; if(n[0] >= 12 && n[0] < 200) rows = n[0]; }
      else if(end == 'A') return K_UP;
      else if(end == 'B') return K_DOWN;
      else if(end == 'V') return K_PGUP;
      else if(end == 'U') return K_PGDN;
      else if(end == '~') return n[0] == 5 ? K_PGUP : n[0] == 6 ? K_PGDN : K_NONE;
      return K_NONE;
   }
   void ask()                                                              /* every terminal answers the last one */
   {
      raw("\x1b[0m\x1b[2J\x1b[H\x1b[c\x1b[<c\x1b[?2;1S\x1b[14t\x1b[16t\x1b[255;255H\x1b[6n");
      auto end = Clock::now() + std::chrono::milliseconds(1500);
      while(!answered && !gone && Clock::now() < end) { int k = next(50); if(k >= 0) typed.push_back(k); }
      if(!cellH || !cellW) { cellH = pixH ? pixH / rows : 16; cellW = pixW ? pixW / cols : 8; }
      if(cellH < 6 || cellH > 64 || cellW < 4 || cellW > 40) { cellH = 16; cellW = 8; }
      raw("\x1b[0m\x1b[2J\x1b[H");
   }
   int get(int ms)                                                         /* K_NONE: nothing yet */
   {
      if(!typed.empty()) { int k = typed.front(); typed.pop_front(); return k; }
      int k = next(ms);
      return k > 0 && k < 128 ? toupper(k) : k;
   }

   /* ---- the page */
   /* words of a screen in the caller's language: T_<letters and digits of the English> in the .LNG */
   S tr(const S& utf8) const
   {
      S t = dos(utf8), k = "t_";
      for(char c : t) if(isalnum(static_cast<unsigned char>(c)) && static_cast<unsigned char>(c) < 128) k += c;
      auto i = w.m.find(lower(k));
      return i == w.m.end() || i->second.empty() ? t : i->second;
   }
   bool stale = false, missing = false;
   S seen;                                                                 /* the file as it was read last */
   bool load(Page& p)                                                      /* false: nothing new */
   {
      S t;
      FILE *f = fopen(file.c_str(), "rb");
      if(f) { char b[4096]; size_t n; while((n = fread(b, 1, sizeof b, f)) > 0 && t.size() < 200000) t.append(b, n); fclose(f); }
      struct stat st;
      const bool old = !stat(file.c_str(), &st) && time(nullptr) - st.st_mtime > ini.num("haview/oldminutes", 10) * 60;
      const bool same = t == seen && old == stale && !seen.empty();
      seen = t; stale = old;
      if(same) return false;
      p = Page();
      mj::Value v;
      missing = t.empty() || !mj::parse(t, v) || v.type != mj::Value::Object;
      if(missing) { if(!t.empty()) addon_log("HAVIEW: " + file + " isn't JSON"); return true; }
      p.title = tr(v["title"].str()); p.time = dos(v["time"].str()); p.empty = tr(v["empty"].str());
      for(auto& r : v["rows"].a)
      {
         if(r.has("h") || p.parts.empty())
         {
            Section s; s.head = tr(r["h"].str()); s.wide = r["w"].truthy();
            p.parts.push_back(s);
            if(r.has("h")) continue;
         }
         Row x; x.label = tr(r["l"].str()); x.value = tr(r["v"].str());
         if(r.has("p") && (r["p"].type == mj::Value::Number || !r["p"].str().empty())) { x.kind = Row::BAR; x.percent = std::max(0, std::min(100, atoi(r["p"].str().c_str()))); }
         if(r.has("c")) { int a = 7; const char *n = colorName(r["c"].str(), a); if(n) { x.dot = a; S c = tr(n); x.value += x.value.empty() ? c : ", " + c; } }
         p.parts.back().rows.push_back(x);
      }
      p.parts.erase(std::remove_if(p.parts.begin(), p.parts.end(), [](const Section& s) { return s.rows.empty(); }), p.parts.end());
      for(auto& x : v["pics"].a)
      {
         Picture q; S k = dos(x["k"].str()); q.key = k.empty() ? 0 : toupper(static_cast<unsigned char>(k[0])); q.label = tr(x["l"].str()); q.url = x["u"].str();
         if(q.key > ' ' && q.key < 127 && !strchr("QR", q.key) && q.url.compare(0, 5, "/api/") == 0 && q.url.find_first_of(" \r\n\"\\") == S::npos) p.pics.push_back(q);
      }
      return true;
   }

   std::vector<S> section(const Section& s, int width) const
   {
      std::vector<S> o;
      if(!s.head.empty()) { S h = cut(s.head, width - 4); o.push_back(sgr(attr("ColorHead", 11)) + h + " " + sgr(attr("ColorLine", 8)) + times('\xC4', width - 1 - int(h.size()))); }
      int lw = 0;
      for(auto& r : s.rows) lw = std::max(lw, int(r.label.size()));
      lw = std::min(lw, width / 2);
      for(auto& r : s.rows)
      {
         S l = cut(r.label, lw); if(lw) l += times(' ', lw + 2 - int(l.size()));
         S t = " " + sgr(attr("ColorLabel", 3)) + l;
         int room = width - 1 - int(l.size());
         if(r.kind == Row::BAR)
         {
            S n = std::to_string(r.percent) + "%";
            int b = std::min(40, room - 6), f = b * r.percent / 100;
            if(b < 4) b = f = 0;
            t += sgr(attr("ColorBar", 10)) + times('\xDB', f) + sgr(attr("ColorLine", 8)) + times('\xB0', b - f) + sgr(attr("ColorValue", 15)) + " " + n;
         }
         else
         {
            if(r.dot >= 0) { t += sgr(r.dot) + "\xDB\xDB "; room -= 3; }
            t += sgr(attr("ColorValue", 15)) + cut(r.value, room);
         }
         o.push_back(t);
      }
      return o;
   }
   static int width(const S& s)                                            /* on the screen: without the colours */
   {
      int n = 0;
      for(size_t i = 0; i < s.size(); i++) { if(s[i] == 27) { while(i < s.size() && s[i] != 'm') i++; } else n++; }
      return n;
   }
   std::vector<S> layout(const Page& p) const
   {
      const int W = cols - 1;
      std::vector<S> o;
      auto gap = [&] { if(!o.empty()) o.push_back(""); };
      if(missing) { o = { " " + codes(w.get("NoData"), W - 1) }; return o; }
      if(stale) o.push_back(" " + codes(w.get("Old", { p.time }), W - 1));
      std::vector<const Section *> c;
      for(auto& s : p.parts)
         if(s.wide || W < 70) { gap(); for(auto& l : section(s, W)) o.push_back(l); }
         else c.push_back(&s);
      if(c.empty()) { if(p.parts.empty() && !p.empty.empty()) { gap(); o.push_back(" " + sgr(attr("ColorValue", 15)) + cut(p.empty, W - 1)); } return o; }
      /* two columns: cut where they are most alike */
      const int half = (W - 3) / 2;
      size_t all = 0, best = c.size(), low = ~size_t(0);
      for(auto s : c) all += s->rows.size() + 2;
      size_t n = 0;
      for(size_t i = 0; i < c.size(); i++) { n += c[i]->rows.size() + 2; size_t m = std::max(n, all - n); if(m < low) { low = m; best = i + 1; } }
      std::vector<S> a, b;
      for(size_t i = 0; i < c.size(); i++) { auto& to = i < best ? a : b; if(!to.empty()) to.push_back(""); for(auto& l : section(*c[i], half)) to.push_back(l); }
      gap();
      for(size_t i = 0; i < std::max(a.size(), b.size()); i++)
      {
         S l = i < a.size() ? a[i] : S();
         if(i < b.size() && !b[i].empty()) l += "\x1b[0m" + times(' ', half + 3 - width(l)) + b[i];
         o.push_back(l);
      }
      return o;
   }
   void head(const S& title, const S& right)
   {
      const int W = cols - 1;
      S t = cut(title, W - int(right.size()) - 2);
      raw(line(1, sgr(attr("ColorTitle", 15)) + t + times(' ', W - int(t.size()) - int(right.size())) + sgr(attr("ColorDim", 8)) + right)
         + line(2, sgr(attr("ColorLine", 8)) + times('\xC4', W)));
   }
   void draw(const Page& p, int& top)
   {
      std::vector<S> l = layout(p);
      const int body = rows - 3;
      top = std::max(0, std::min(top, int(l.size()) - 1) / body * body);
      head(missing ? S("Home Assistant") : p.title, missing || p.time.empty() ? S() : w.get("AsOf", { p.time }));
      S o;
      for(int i = 0; i < body; i++) o += line(3 + i, top + i < int(l.size()) ? l[size_t(top + i)] : S());
      S keys;
      for(auto& x : p.pics) keys += w.get("KeyPic", { S(1, char(x.key)), x.label }) + "  ";
      if(int(l.size()) > body) keys += w.get("KeyMore", { std::to_string(top / body + 1), std::to_string((int(l.size()) + body - 1) / body) }) + "  ";
      raw(o + line(rows, codes(keys + w.get("KeyQuit"), cols - 1)));
   }

   /* ---- a picture */
   bool picture(Page& p, int key)                                          /* false: the caller is done */
   {
      if(sixel != SIX_YES)
      {
         raw("\x1b[0m\x1b[2J" + line(1, codes(w.get("NoSixel"), cols - 1)) + line(2, codes(w.get("TryIt"), cols - 1)));
         int k; do k = get(1000); while(k == K_NONE);
         if(k != w_yes()) return !gone;
         sixel = SIX_YES;                                                  /* and doesn't ask again on this screen */
      }
      while(!gone)
      {
         load(p);                                                          /* the address is good for some minutes only */
         const Picture *q = nullptr;
         for(auto& x : p.pics) if(!key || x.key == key) { q = &x; break; }
         raw("\x1b[0m\x1b[2J");
         head(q && !q->label.empty() ? p.title == q->label ? p.title : p.title + " - " + q->label : p.title, S());
         S bytes, err, six;
         int pw = 0, ph = 0;
         if(!q) err = "-";
         else
         {
            raw(line(rows, codes(w.get("Fetching"), cols - 1)));
            S base = trim(ini.text("haview/server")); while(!base.empty() && base.back() == '/') base.pop_back();
            int status = 0; std::vector<S> none;
            if(base.empty()) { addon_log("HAVIEW: Server isn't set (pbxcfg, Add-ons, HAVIEW, Its settings)"); err = "-"; }
            else if(!http_post(base + q->url, "", 15, status, bytes, err, nullptr, &none)) { addon_log("HAVIEW: " + name + ": no picture: " + err); err = "-"; }
            else if(status != 200) { addon_log("HAVIEW: " + name + ": no picture: Home Assistant answers " + std::to_string(status)); err = "-"; }
            else
            {
               six = sixel_from(bytes, std::min(int(ini.num("haview/width", 640)), (cols - 1) * cellW), (rows - 4) * cellH, int(ini.num("haview/colors", 128)), pw, ph);
               if(six.empty()) { addon_log("HAVIEW: " + name + ": what Home Assistant sent is no JPEG or PNG picture"); err = "-"; }
            }
         }
         time_t t = time(nullptr); char now[16]; strftime(now, sizeof now, w.get("Clock").empty() ? "%H:%M:%S" : w.get("Clock").c_str(), localtime(&t));
         if(err.empty()) raw(at(std::max(1, (cols - pw / cellW) / 2 + 1), 3) + six);
         else raw(line(4, " " + codes(w.get("NoPicture"), cols - 2)));
         raw(line(rows, codes(w.get("PicKeys", { now }), cols - 1)));
         for(;;)
         {
            int k = get(1000);
            if(k == K_NONE) continue;
            if(k == K_GONE) return false;
            if(k == 'R') break;
            if(k == 'Q' || k == 27 || k == 13 || k == 8 || k == ' ') return true;
         }
      }
      return false;
   }
   int w_yes() const { S y = w.get("Yes"); return y.empty() ? 'Y' : toupper(static_cast<unsigned char>(y[0])); }

   void start(const S& args)
   {
      size_t sp = args.find(' ');
      name = args.substr(0, sp);
      const bool pic = sp != S::npos && lower(trim(args.substr(sp))) == "/pic";
      int c = 0, r = 0;
      const bool ansi = (H->user_screen(&c, &r) & 1) != 0;
      if(c >= 30) cols = std::min(c, 250);
      if(r >= 12) rows = r;
      if(!ansi) { w.say("NoAnsi"); addon_prompt(PROMPT_PRESS_ENTER); return; }
      if(name.empty() || name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") != S::npos)
      {
         addon_log("HAVIEW: the menu item needs the name of a screen: HAVIEW name"); H->write(codes(w.get("NoData")).c_str()); addon_prompt(PROMPT_PRESS_ENTER); return;
      }
      S folder = trim(ini.text("haview/folder", "DATA\\HA"));
#ifndef _WIN32
      std::replace(folder.begin(), folder.end(), '\\', '/');
#endif
      if(!strchr("/\\", folder[0]) && (folder.size() < 2 || folder[1] != ':')) folder = S(H->sys_dir ? H->sys_dir : "") + folder;
      if(!strchr("/\\", folder.back())) folder += ADDON_SEP;
      file = folder + name + ".JSN";

      H->set_status(w.get("Status").c_str());
      ask();
      Page p;
      load(p);
      if(missing) addon_log("HAVIEW: nothing from Home Assistant in " + file);
      if(pic && !missing) picture(p, 0);
      else
      {
         int top = 0;
         draw(p, top);
         while(!gone)
         {
            int k = get(2000), was = top;
            if(k == K_GONE || k == 'Q' || k == 27 || k == 13 || k == 8) break;
            if(k == K_NONE) { if(load(p)) draw(p, top); continue; }        /* something new: at once on the screen */
            if(k == ' ' || k == K_DOWN || k == K_PGDN) { top += rows - 3; if(top >= int(layout(p).size())) top = k == ' ' ? 0 : was; }
            else if(k == K_UP || k == K_PGUP) top = std::max(0, top - (rows - 3));
            else if(std::any_of(p.pics.begin(), p.pics.end(), [&](const Picture& x) { return x.key == k; }))
            {
               if(!picture(p, k)) break;
               raw("\x1b[0m\x1b[2J"); draw(p, top);
            }
            if(top != was) draw(p, top);
         }
      }
      raw("\x1b[0m\x1b[2J\x1b[H");
      H->set_status("");
      if(!gone) H->write("|07");
   }
};

int PBX_ADDON_CALL on_load(const PbxHost *h)
{
   ADDON_NEEDS_NEW("HAVIEW")
   H = h;
   return 0;
}
int PBX_ADDON_CALL on_run(const char *args)
{
   try { View v; v.start(trim(args ? args : "")); return 0; }
   catch(const std::exception& e) { addon_log(S("HAVIEW: ") + e.what()); }
   catch(...) { addon_log("HAVIEW: a fault"); }
   return 1;
}
const PbxAddon A = { PBX_ADDON_API, sizeof(PbxAddon), "HAVIEW", "1.0", "Screens from Home Assistant, with pictures", on_load, nullptr, nullptr, nullptr, nullptr, on_run };
}
extern "C" PBX_ADDON_EXPORT const PbxAddon *pbx_addon_entry(void) { return &A; }
