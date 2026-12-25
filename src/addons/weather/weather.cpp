/*
 * weather.cpp - PB-X add-on: the weather bar and the weather screen
 *
 * pbxd fetches the weather from Open-Meteo (https://open-meteo.com, no
 * account) every so many minutes and writes the display files that
 * ADDONS\WEATHER\WEATHER.INI names, one section each.  How a screen looks is
 * in a .TPL file, its words in a .LNG file, its colours in a [Palette ...]
 * section; nothing the caller sees is in this program.  When the weather can't
 * be fetched the old files stay.
 *
 * Menu function 60, data "WEATHER": fetch now.
 *
 * After sm-weather.py by Captain Obvious, Shadowscope BBS, which follows
 * xqtr's "Weather status bar in your BBS".
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "pbx_addon.h"
#include "../tgrelay/http.hpp"
#include "../tgrelay/minijson.hpp"
#ifdef _WIN32
#include <windows.h>
#endif

typedef std::string S;
typedef std::map<S, S> Map;
static const PbxHost *g_host;
static S g_dir;                                            /* ADDONS\WEATHER\ */

static void say(const S& s) { if(g_host && g_host->log) g_host->log(("weather: " + s).c_str()); }
static S trim(S s)
{
   while(!s.empty() && strchr(" \t\r\n", s.back())) s.pop_back();
   size_t a = s.find_first_not_of(" \t");
   return a == S::npos ? "" : s.substr(a);
}
static S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }

/* ---------------------------------------------------- UTF-8 -> CP437 */
static const unsigned short CP[128] = { 0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, 0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5, 0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, 0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192, 0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA, 0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB, 0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510, 0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567, 0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580, 0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4, 0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229, 0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248, 0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0 };
static S cp437(const S& s)
{
   S o;
   for(size_t i = 0; i < s.size(); )
   {
      unsigned char c = (unsigned char)s[i];
      int n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
      if(n == 1) { o += char(c); i++; continue; }
      if(!n || i + n > s.size()) return s;                 /* not UTF-8: DOS text already */
      unsigned u = c & (0xFF >> (n + 1));
      for(int k = 1; k < n; k++) { if((s[i + k] & 0xC0) != 0x80) return s; u = u << 6 | (s[i + k] & 0x3F); }
      i += n;
      if(u == 0xFEFF) continue;
      char x = '?';
      for(int k = 0; k < 128; k++) if(CP[k] == u) x = char(128 + k);
      o += x;
   }
   return o;
}
static bool readFile(const S& f, S& t)
{
   FILE *fp = fopen(f.c_str(), "rb");
   if(!fp) return false;
   char b[8192]; size_t n;
   t.clear();
   while((n = fread(b, 1, sizeof b, fp)) > 0) t.append(b, n);
   fclose(fp);
   t = cp437(t);
   t.erase(std::remove(t.begin(), t.end(), '\r'), t.end());
   return true;
}
static std::vector<S> split(const S& s, char c)
{
   std::vector<S> v;
   for(size_t p = 0;;) { size_t e = s.find(c, p); v.push_back(s.substr(p, e == S::npos ? e : e - p)); if(e == S::npos) return v; p = e + 1; }
}
static void keyValue(const S& line, Map& m)
{
   size_t e = line.find('=');
   if(e == S::npos) return;
   S v = trim(line.substr(e + 1));
   if(!v.empty() && v[0] == '"') { size_t q = v.find('"', 1); v = v.substr(1, q == S::npos ? q : q - 1); }
   else for(size_t p = 0; (p = v.find(';', p)) != S::npos; p++) if(p == 0 || v[p - 1] == ' ' || v[p - 1] == '\t') { v = trim(v.substr(0, p)); break; }
   m[low(trim(line.substr(0, e)))] = v;
}
struct Conf
{
   std::vector<std::pair<S, Map>> sec;
   bool load(const S& f)
   {
      S t;
      if(!readFile(f, t)) return false;
      for(const S& l0 : split(t, '\n'))
      {
         S l = trim(l0);
         if(l.empty() || l[0] == ';' || l[0] == '#') continue;
         if(l[0] == '[') { sec.push_back({ low(trim(l.substr(1, l.find(']') - 1))), Map() }); continue; }
         if(!sec.empty()) keyValue(l, sec.back().second);
      }
      return true;
   }
   Map get(const S& name) const { for(auto& s : sec) if(s.first == low(name)) return s.second; return Map(); }
};
static S val(const Map& m, const char *k, const S& def = "") { auto i = m.find(k); return i == m.end() || i->second.empty() ? def : i->second; }

/* -------------------------------------------- the weather as words */
static size_t width(const S& s)                            /* without the |NN codes */
{
   size_t n = 0;
   for(size_t i = 0; i < s.size(); i++)
      if(s[i] == '|' && i + 2 < s.size() && isdigit((unsigned char)s[i + 1]) && isdigit((unsigned char)s[i + 2])) i += 2; else n++;
   return n;
}
static S pad(S s, size_t w) { size_t n = width(s); if(n < w) s.append(w - n, ' '); return s; }
static S str(const char *f, double v) { char b[64]; snprintf(b, sizeof b, f, v); return b; }
static S num(double v) { return std::to_string(long(std::floor(v + 0.5))); }

struct Report
{
   const mj::Value& cur; const mj::Value& hr; const mj::Value& dy; const mj::Value& units;
   Map conf, lng, pal;
   bool metric, h24;
   S deg() const { return S("\xF8") + (metric ? "C" : "F"); }
   S speed() const { return metric ? "km/h" : "mph"; }
   S color(const S& n) const { return n == "end" ? "|07|16" : val(pal, n.c_str(), "|07"); }
   S tempc(double t) const { return color(t <= (metric ? 5 : 40) ? "cold" : t >= (metric ? 27 : 80) ? "warm" : "hi") + num(t) + deg(); }
   S word(const char *k) const { auto i = lng.find(k); return i == lng.end() ? S("{") + k + "}" : i->second; }
   S cond(const mj::Value& c, bool shortOne) const
   {
      std::vector<S> v = split(val(lng, ("code" + std::to_string(int(c.n))).c_str()), '|');
      S s = trim(shortOne && v.size() > 1 ? v[1] : v[0]);
      return s;
   }
   S compass(const mj::Value& d) const { std::vector<S> v = split(val(lng, "compass", "N,NE,E,SE,S,SW,W,NW"), ','); size_t i = size_t(std::fmod(d.n + 22.5, 360) / 45); return i < v.size() ? v[i] : ""; }
   S clock(const S& iso, bool shortOne) const
   {
      if(iso.size() < 16) return "";
      int h = atoi(iso.c_str() + 11), m = atoi(iso.c_str() + 14);
      char b[16];
      if(h24) snprintf(b, sizeof b, "%02d:%02d", h, m);
      else if(shortOne && !m) snprintf(b, sizeof b, "%d%c", h % 12 ? h % 12 : 12, h < 12 ? 'a' : 'p');
      else snprintf(b, sizeof b, "%d:%02d%c", h % 12 ? h % 12 : 12, m, h < 12 ? 'a' : 'p');
      return b;
   }
   S date(const S& iso, const char *form) const
   {
      if(iso.size() < 10) return "";
      struct tm t; memset(&t, 0, sizeof t);
      t.tm_year = atoi(iso.c_str()) - 1900; t.tm_mon = atoi(iso.c_str() + 5) - 1; t.tm_mday = atoi(iso.c_str() + 8); t.tm_hour = 12;
      mktime(&t);
      std::vector<S> wd = split(val(lng, "weekdays"), ','), mo = split(val(lng, "months"), ',');
      S f = val(lng, form), o;
      for(size_t i = 0; i < f.size(); i++)
      {
         size_t e = f[i] == '{' ? f.find('}', i) : S::npos;
         if(e == S::npos) { o += f[i]; continue; }
         S k = f.substr(i + 1, e - i - 1);
         size_t w = size_t((t.tm_wday + 6) % 7), m = size_t(t.tm_mon);
         o += k == "wd" ? (w < wd.size() ? wd[w] : "") : k == "mon" ? (m < mo.size() ? mo[m] : "") : k == "dd" ? str("%02.0f", t.tm_mday) : std::to_string(t.tm_mday);
         i = e;
      }
      return o;
   }
   S wind(double v, const mj::Value& dir) const { long n = long(std::floor(v + 0.5)); return n ? std::to_string(n) + " " + speed() + " " + compass(dir) : word("calm"); }
   static const mj::Value& at(const mj::Value& a, size_t i) { static mj::Value none; return i < a.a.size() ? a.a[i] : none; }

   S value(const S& k, int hour, int day) const
   {
      double t = cur["temperature_2m"].n;
      if(k.compare(0, 2, "h.") == 0)
      {
         size_t i = size_t(hour);
         S x = k.substr(2);
         if(i >= hr["time"].a.size()) return "";
         if(x == "time") return clock(at(hr["time"], i).s, true);
         if(x == "temp") return num(at(hr["temperature_2m"], i).n) + deg();
         if(x == "tempc") return tempc(at(hr["temperature_2m"], i).n);
         if(x == "cond") return cond(at(hr["weather_code"], i), false);
         if(x == "short") return cond(at(hr["weather_code"], i), true);
         if(x == "rainpp") return num(at(hr["precipitation_probability"], i).n) + "%";
         if(x == "rainw") return num(at(hr["precipitation_probability"], i).n) + "% " + word("rainword");
         return "";
      }
      if(k.compare(0, 2, "d.") == 0)
      {
         size_t i = size_t(day);
         S x = k.substr(2);
         if(x == "name") return i ? date(at(dy["time"], i).s, "dayname") : word("today");
         if(x == "sname") return i ? date(at(dy["time"], i).s, "dayshort") : word("today");
         if(x == "hic") return tempc(at(dy["temperature_2m_max"], i).n);
         if(x == "loc") return tempc(at(dy["temperature_2m_min"], i).n);
         if(x == "cond") return cond(at(dy["weather_code"], i), false);
         if(x == "rainpp") return num(at(dy["precipitation_probability_max"], i).n) + "%";
         if(x == "wind") return num(at(dy["wind_speed_10m_max"], i).n) + " " + speed() + " " + compass(at(dy["wind_direction_10m_dominant"], i));
         if(x == "windn") return num(at(dy["wind_speed_10m_max"], i).n) + " " + compass(at(dy["wind_direction_10m_dominant"], i));
         return "";
      }
      if(k == "name") return val(conf, "name");
      if(k == "dot") return "\xFA";
      if(k == "temp") return num(t) + deg();
      if(k == "tempc") return tempc(t);
      if(k == "cond") return cond(cur["weather_code"], false);
      if(k == "feelst") return num(cur["apparent_temperature"].n) + deg();
      if(k == "hum") return num(cur["relative_humidity_2m"].n) + "%";
      if(k == "dewt") return num(cur["dew_point_2m"].n) + deg();
      if(k == "hin") return num(at(dy["temperature_2m_max"], 0).n);
      if(k == "lon") return num(at(dy["temperature_2m_min"], 0).n);
      if(k == "hic") return tempc(at(dy["temperature_2m_max"], 0).n);
      if(k == "loc") return tempc(at(dy["temperature_2m_min"], 0).n);
      if(k == "windt" || k == "windg" || k == "windgs")
      {
         S w = wind(cur["wind_speed_10m"].n, cur["wind_direction_10m"]);
         long g = long(std::floor(cur["wind_gusts_10m"].n + 0.5)), n = long(std::floor(cur["wind_speed_10m"].n + 0.5));
         if(k != "windt" && g > n + 4) w += k == "windg" ? word("gusts") + " " + std::to_string(g) : word("gustshort") + std::to_string(g);
         return w;
      }
      if(k == "prest") return metric ? num(cur["pressure_msl"].n) + " hPa" : str("%.2f inHg", cur["pressure_msl"].n * 0.02953);
      if(k == "rainpp") return num(at(dy["precipitation_probability_max"], 0).n) + "%";
      if(k == "rainamt") { double r = at(dy["precipitation_sum"], 0).n; return r <= 0 ? "" : str(metric ? " %.1f mm" : " %.2f in", r); }
      if(k == "cloud") return num(cur["cloud_cover"].n) + "%";
      if(k == "vist")
      {
         if(cur["visibility"].type != mj::Value::Number) return word("na");
         double v = cur["visibility"].n;
         bool ft = units["visibility"].s.find("ft") != S::npos;
         v = metric ? (ft ? v / 3280.84 : v / 1000) : (ft ? v / 5280 : v / 1609.34);
         return str(metric ? "%.0f km" : "%.0f mi", std::min(v, 99.0));
      }
      if(k == "uvn") return num(cur["uv_index"].n);
      if(k == "uvmax") return num(at(dy["uv_index_max"], 0).n);
      if(k == "uvw") { double u = cur["uv_index"].n; std::vector<S> v = split(val(lng, "uv"), ','); size_t i = u < 3 ? 0 : u < 6 ? 1 : u < 8 ? 2 : u < 11 ? 3 : 4; return i < v.size() ? v[i] : ""; }
      S up = at(dy["sunrise"], 0).s, down = at(dy["sunset"], 0).s;
      if(k == "sunrise") return clock(up, false);
      if(k == "sunset") return clock(down, false);
      if(k == "daylen" && up.size() > 15 && down.size() > 15)
      {
         int m = atoi(down.c_str() + 11) * 60 + atoi(down.c_str() + 14) - atoi(up.c_str() + 11) * 60 - atoi(up.c_str() + 14);
         if(m < 0) m += 1440;
         char b[24]; snprintf(b, sizeof b, "%dh %02dm", m / 60, m % 60); return b;
      }
      if(k == "date") return date(cur["time"].s, "date");
      if(k == "time") return clock(cur["time"].s, false);
      return word(k.c_str());
   }
   /* one template line; wide = @width */
   S line(const S& t, size_t wide, int hour, int day) const
   {
      S o;
      size_t leftW = 0, fillAt = S::npos;
      for(size_t i = 0; i < t.size(); i++)
      {
         size_t e = t[i] == '{' ? t.find('}', i) : S::npos;
         if(e == S::npos) { o += t[i]; continue; }
         S k = t.substr(i + 1, e - i - 1);
         i = e;
         if(k.compare(0, 2, "c:") == 0) { o += color(k.substr(2)); continue; }
         size_t w = 0, c = k.find(':');
         if(c != S::npos) { w = size_t(atoi(k.c_str() + c + 1)); k.resize(c); }
         if(k == "left") { leftW = w; continue; }
         if(k == "right") { o = pad(o, leftW); continue; }
         if(k == "fill") { fillAt = o.size(); continue; }
         if(k == "rule") { o.append(wide, '\xC4'); continue; }
         S v = value(k, hour, day);
         if(w && width(v) > w - 1) { if(v.find('|') == S::npos) v.resize(w - 1); }
         o += w ? pad(v, w) : v;
      }
      if(fillAt != S::npos) { size_t n = width(o); if(n < wide) o.insert(fillAt, wide - n, ' '); }
      return o;
   }
};

/* |NN to ANSI */
static S ansi(const S& s)
{
   static const char PC[] = "04261537";
   S o;
   int fg = 7, bg = 0, af = -1, ab = -1;                   /* wanted, active */
   for(size_t i = 0; i < s.size(); i++)
   {
      if(s[i] == '|' && i + 2 < s.size() && isdigit((unsigned char)s[i + 1]) && isdigit((unsigned char)s[i + 2]))
      {
         int n = atoi(s.substr(i + 1, 2).c_str());
         if(n < 16) fg = n; else if(n < 24) bg = n - 16;
         i += 2;
         continue;
      }
      if((unsigned char)s[i] >= ' ' && ((s[i] != ' ' && fg != af) || bg != ab))
      {
         S c;
         auto add = [&](const S& x) { c += (c.empty() ? "" : ";") + x; };
         if(af < 0 || (af > 7 && fg < 8)) { add("0"); af = 7; ab = 0; }
         if(fg > 7 && af < 8) add("1");
         if((fg & 7) != (af & 7)) add(S("3") + PC[fg & 7]);
         if(bg != ab) add(S("4") + PC[bg]);
         if(!c.empty()) o += "\x1b[" + c + "m";
         af = fg; ab = bg;
      }
      if(s[i] == '\n') { o += "\r\n"; continue; }
      o += s[i];
   }
   if(fg != af || bg != ab) o += "\x1b[0m";
   return o;
}

static S render(const Report& r, const Map& scr, const S& tpl, S& plainBar)
{
   S out;
   size_t wide = 79;
   std::vector<S> L = split(tpl, '\n');
   if(!L.empty() && L.back().empty()) L.pop_back();
   size_t first = 0;
   const mj::Value& times = r.hr["time"];
   while(first < times.a.size() && times.a[first].s <= r.cur["time"].s) first++;
   for(size_t i = 0; i < L.size(); i++)
   {
      const S& l = L[i];
      if(!l.empty() && l[0] == ';') continue;
      if(l == "@bar")
      {
         std::vector<S> parts;
         for(i++; i < L.size(); i++) if(!L[i].empty() && L[i][0] != ';') parts.push_back(r.line(L[i], 0, 0, 0));
         size_t w = size_t(std::max(10, atoi(val(scr, "width", "79").c_str())));
         S sep = " " + r.color("sep") + "\xFA ", bar;
         for(;;)
         {
            bar.clear();
            for(auto& p : parts) bar += (bar.empty() ? "" : sep) + p;
            if(parts.size() <= 1 || width(bar) <= w) break;
            parts.pop_back();
         }
         bar = r.color("bg") + pad(bar, w) + "|07|16";
         plainBar = bar;
         int row = atoi(val(scr, "row", "0").c_str()), col = atoi(val(scr, "col", "1").c_str());
         return "\x05" + (row > 0 ? "\x1b[" + std::to_string(row) + ";" + std::to_string(col) + "H" : S()) + ansi(bar);      /* ^E: no "more" */
      }
      if(l.compare(0, 6, "@width") == 0) { wide = size_t(atoi(l.c_str() + 6)); continue; }
      if(l == "@clear") { out += "\f"; continue; }
      if(l.compare(0, 6, "@pause") == 0) { out += "|07" + S(size_t(std::max(0, atoi(l.c_str() + 6))), ' ') + "\x0B]006\x01"; continue; }
      if(l.compare(0, 6, "@hours") == 0)
      {
         S t = l.size() > 7 ? l.substr(7) : "";
         size_t b = t.find_first_not_of(' ');
         if(b == S::npos) continue;
         S o(b, ' ');
         for(int k = 0; k < 6; k++) o += r.line(t.substr(b), wide, int(first) + 2 * k, 0);
         while(!o.empty() && o.back() == ' ') o.pop_back();
         out += o + "\n";
         continue;
      }
      if(l.compare(0, 10, "@everyhour") == 0) { for(int k = 0; k < 6; k++) out += r.line(l.size() > 11 ? l.substr(11) : "", wide, int(first) + 2 * k, 0) + "\n"; continue; }
      if(l.compare(0, 6, "@days ") == 0)
      {
         size_t n = i + 1;
         while(n < L.size() && L[n].compare(0, 6, "@days+") == 0) n++;                  /* more lines for the same day */
         size_t days = std::min<size_t>(7, r.dy["time"].a.size());
         for(size_t d = 0; d < days; d++) for(size_t k = i; k < n; k++) out += r.line(L[k].size() > 7 - (k == i) ? L[k].substr(k == i ? 6 : 7) : "", wide, 0, int(d)) + "\n";
         i = n - 1;
         continue;
      }
      out += r.line(l, wide, 0, 0) + "\n";
   }
   return ansi(out + "|07|16");
}

static bool writeFile(const S& f, const S& t)
{
   S tmp = f + ".TMP";
   FILE *fp = fopen(tmp.c_str(), "wb");
   if(!fp) return false;
   bool ok = fwrite(t.data(), 1, t.size(), fp) == t.size();
   ok = fclose(fp) == 0 && ok;
#ifdef _WIN32
   ok = ok && MoveFileExA(tmp.c_str(), f.c_str(), MOVEFILE_REPLACE_EXISTING);
#else
   ok = ok && rename(tmp.c_str(), f.c_str()) == 0;
#endif
   if(!ok) remove(tmp.c_str());
   return ok;
}
static S native(S p)
{
   if(p.size() > 1 && p[1] != ':' && p[0] != '\\' && p[0] != '/') p = S(g_host->sys_dir) + p;
#ifndef _WIN32
   std::replace(p.begin(), p.end(), '\\', '/');
#endif
   return p;
}

/* the text without its ANSI sequences */
static S plain(const S& t)
{
   S o;
   for(size_t i = 0; i < t.size(); i++)
      if(t[i] == 27 && i + 1 < t.size() && t[i + 1] == '[') { i += 2; while(i < t.size() && !(t[i] >= '@' && t[i] <= '~')) i++; }
      else o += t[i];
   return o;
}

/* fetch and write everything; "" or what went wrong */
static int g_minutes = 30;
static S update(HttpCancel *cancel)
{
   Conf c;
   if(!c.load(g_dir + "WEATHER.INI")) return "no " + g_dir + "WEATHER.INI";
   Map w = c.get("weather");
   g_minutes = std::max(5, atoi(val(w, "minutes", "30").c_str()));
   S lat = val(w, "lat"), lon = val(w, "lon");
   if(lat.empty() || lon.empty()) return "set the town and its position in pbxcfg, Add-ons, WEATHER";
   bool metric = low(val(w, "units", "F"))[0] == 'c';
   S url = val(w, "apibase", "https://api.open-meteo.com/v1/forecast") + "?latitude=" + url_encode(lat) + "&longitude=" + url_encode(lon) +
      "&current=temperature_2m,apparent_temperature,relative_humidity_2m,dew_point_2m,weather_code,cloud_cover,pressure_msl,wind_speed_10m,wind_direction_10m,wind_gusts_10m,visibility,uv_index,precipitation,is_day"
      "&hourly=temperature_2m,weather_code,precipitation_probability"
      "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,precipitation_sum,wind_speed_10m_max,wind_direction_10m_dominant,sunrise,sunset,uv_index_max"
      "&forecast_days=7&timezone=auto" + (metric ? "&temperature_unit=celsius&wind_speed_unit=kmh&precipitation_unit=mm" : "&temperature_unit=fahrenheit&wind_speed_unit=mph&precipitation_unit=inch");
   int status = 0;
   S reply, err;
   if(!http_post(url, "", 30, status, reply, err, cancel)) return "no answer: " + err;
   mj::Value v;
   if(!mj::parse(reply, v) || !v.has("current") || v["daily"]["temperature_2m_max"].a.empty())
      return "Open-Meteo answered " + std::to_string(status) + (v.has("reason") ? ": " + v["reason"].s : "");
   int n = 0;
   S bad;
   for(auto& s : c.sec)
   {
      if(s.first.compare(0, 6, "screen") != 0 || val(s.second, "file").empty()) continue;
      S tpl, words;
      Report r = { v["current"], v["hourly"], v["daily"], v["current_units"], w, Map(), c.get("palette " + val(s.second, "palette", "Red")), metric, false };
      S lf = val(s.second, "language", "EN") + ".LNG", tf = val(s.second, "template", "REPORT80.TPL");
      if(!readFile(g_dir + lf, words)) { bad += " [" + s.first + "] no " + lf; continue; }
      if(!readFile(g_dir + tf, tpl)) { bad += " [" + s.first + "] no " + tf; continue; }
      for(const S& l : split(words, '\n')) if(!trim(l).empty() && trim(l)[0] != ';') keyValue(l, r.lng);
      r.h24 = val(r.lng, "clock", val(w, "clock", "12")) == "24";
      S bar;
      S name = native(val(s.second, "file")), text = render(r, s.second, tpl, bar);
      if(writeFile(name, text))
      {
         n++;
         /* 40 columns: without ANSI too, for a Commodore and plain terminals */
         if(name.size() > 8 && low(name.substr(name.size() - 8)) == ".c40.ans") writeFile(name.substr(0, name.size() - 4) + ".ASC", plain(text));
      }
      else bad += " [" + s.first + "] can't write " + val(s.second, "file");
   }
   if(!bad.empty()) return std::to_string(n) + " file(s) written;" + bad;
   return "";
}

/* ------------------------------------------------------- the service */
static std::thread g_thread;
static std::atomic<bool> g_stop { false };
static HttpCancel *g_cancel;
static std::mutex g_mx;
static std::condition_variable g_cv;

static void
service()
{
   S last = "-";
   while(!g_stop)
   {
      S e = update(g_cancel);
      if(g_stop) break;
      if(e != last) say(e.empty() ? "updated, every " + std::to_string(g_minutes) + " minutes" : e);    /* not every time */
      last = e;
      std::unique_lock<std::mutex> lk(g_mx);
      g_cv.wait_for(lk, std::chrono::minutes(e.compare(0, 9, "no answer") == 0 ? 5 : g_minutes), [] { return g_stop.load(); });
   }
}
static int PBX_ADDON_CALL load(const PbxHost *h) { g_host = h; g_dir = S(h->addon_dir) + "WEATHER" + (strchr(h->addon_dir, '\\') ? "\\" : "/"); return 0; }
static int PBX_ADDON_CALL start() { g_stop = false; g_cancel = http_cancel_new(); g_thread = std::thread(service); return 0; }
static void PBX_ADDON_CALL stop()
{
   { std::lock_guard<std::mutex> lk(g_mx); g_stop = true; }
   g_cv.notify_all();
   if(g_cancel) http_cancel(g_cancel);
   if(g_thread.joinable()) g_thread.join();
   if(g_cancel) http_cancel_free(g_cancel);
   g_cancel = NULL;
}
static int PBX_ADDON_CALL run(const char *) { S e = update(NULL); if(!e.empty()) say(e); return e.empty() ? 0 : 1; }

static const PbxAddon g_addon = { PBX_ADDON_API, sizeof(PbxAddon), "WEATHER", "1.1", "Weather bar and weather screen (Open-Meteo)", load, NULL, start, stop, NULL, run };
extern "C" PBX_ADDON_EXPORT const PbxAddon * PBX_ADDON_CALL pbx_addon_entry(void) { return &g_addon; }
