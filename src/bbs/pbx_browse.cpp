/*
 * pbx_browse.cpp - PB-X: the art gallery (menu function 88, Mystic's GA) and
 * the text files library (function 90, Mystic's gfiles.mps by Darryl Perry)
 *
 *   88 <folder>            folders and files under <folder>, a viewer for each
 *                          theme: GALLERY.ANS / .INI, ANSIVIEW.ANS / .INI
 *   90 <folder> [;title]   the same with titles and authors
 *                          theme: GFMAIN, GFHI, GFLO, GFHELP(S), TEXTVIEW
 *                          (GFMAIN40, GFHI40 ... under 80 columns)
 * All are Mystic's own templates; without them PB-X draws a plain screen
 * (prompts 516-528).  Nobody gets above <folder>.  Nothing in the files is
 * read as a display code: they are drawn on a page here first, or sent with
 * only their ANSI colour and cursor codes.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <string>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <chrono>
#include <thread>
#include <map>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
#include "proboard.hpp"
#include "pbx_fit.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_codes.hpp"
#include "pbx_lang.hpp"
#include "pbx_msgc.hpp"
#include "pbx_msgc_ini.hpp"
#include "pbx_lightbar.hpp"
#include "pbx_browse.hpp"
#include "pbx_areaorder.hpp"

namespace fs = std::filesystem;

void pbx_edit_text(const std::string& file, int lineWidth);
bool pbx_view_archive(const char *path, char *areaname);

static std::string lower(std::string s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static std::string trim(const std::string& s)
{
   size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t\r\n");
   return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
#ifdef _WIN32
static const char SEP = '\\';
#else
static const char SEP = '/';
#endif

/* ------------------------------------------------------------- templates */
/* a small theme file (GFHI ...) as text, "" if no theme has it */
static std::string
theme_text(const std::string& name)
{
   std::vector<std::string> dirs = pbx_text_dirs;
   if(dirs.empty()) dirs.push_back(cfg.txtpath);
   for(const std::string& d : dirs)
      for(const char *ext : { ".ANS", ".ASC" })
      {
         std::string p = d;
         if(!p.empty() && p.back() != '\\' && p.back() != '/') p += '\\';
         p += name + ext;
         File f;
         if(!f.open(p.c_str(), fmode_read)) continue;
         std::string all;
         int c;
         while((c = f.readByte()) >= 0 && c != 26) all += char(c);
         while(!all.empty() && (all.back() == '\n' || all.back() == '\r')) all.pop_back();
         return all;
      }
   return "";
}

/* a value in a padded field ("|$R12|&4") is cut to the field: names longer
   than that would push the row over the frame */
void
pbx_show_fields(const std::string& t)
{
   for(size_t i = 0; i + 7 < t.size(); i++)
      if(t[i] == '|' && t[i + 1] == '$' && strchr("RLC", t[i + 2]) && isdigit((unsigned char)t[i + 3]) && isdigit((unsigned char)t[i + 4]) && t[i + 5] == '|' && t[i + 6] == '&')
      {
         size_t w = size_t((t[i + 3] - '0') * 10 + t[i + 4] - '0');
         int c = t[i + 7], n = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'E' ? c - 'A' + 10 : -1;
         if(n >= 0 && pbx_prompt_info[n].size() > w) pbx_prompt_info[n].resize(w);
      }
   io << (char *)t.c_str();
}

/* the message and mail lists' line on a screen narrower than 80 columns, as
   the .C40 screens have it: the subject (the first wide field) gets what is
   left beside eleven columns of the next field, the rest is left out.  At full
   length every line ran on into the row below */
std::string
pbx_narrow_line(const std::string& t)
{
   const int cols = pbx_mc_cols();
   if(cols >= 80) return t;
   std::string s = t;
   int wide = 0;                                         /* 1 past the subject, 2 past the field after it */
   for(size_t i = 0; i + 7 < s.size(); i++)
      if(s[i] == '|' && s[i + 1] == '$' && s[i + 2] == 'R' && isdigit((unsigned char)s[i + 3]) && isdigit((unsigned char)s[i + 4]) && s[i + 5] == '|' && s[i + 6] == '&')
      {
         int w = atoi(s.substr(i + 3, 2).c_str());
         if(!wide && w < 20) continue;
         w = wide ? 11 : std::max(1, cols - 20);
         s.replace(i + 3, 2, form("%02d", w));
         i += 7;
         if(++wide == 2) { s.resize(i + 1); break; }
      }
   return s;
}

/* Mystic's [Percent] bar */
void
PbxPercent::load(const PbxIni& ini, const char *sec, int x_, int y_, int len_)
{
   on = ini.flag(sec, "active", false);
   format = ini.num(sec, "bar_format", 1);
   len = ini.num(sec, "bar_length", len_);
   x = ini.num(sec, "location_x", x_);
   y = ini.num(sec, "location_y", y_);
   low = ini.num(sec, "low_char", 176);   lowA = ini.num(sec, "low_attr", 8);
   high = ini.num(sec, "high_char", 219); highA = ini.num(sec, "high_attr", 9);
}

void
PbxPercent::draw(int pos, int count) const
{
   if(!on || len < 1) return;
   int at = count <= 1 ? len - 1 : int(long(pos) * (len - 1) / (count - 1));
   for(int i = 0; i < len; i++)
   {
      bool h = format >= 2 ? i == at : i <= at;
      bool vert = format == 1 || format == 3;
      if(!vert && i) ; else pbx_mc_goto(x, y + (vert ? i : 0));
      io.fullcolor(byte(h ? highA : lowA));
      io << char(h ? high : low);
   }
}

/* ------------------------------------------------------------ the files */
namespace {
struct Entry
{
   std::string name;
   bool dir = false;
   bool looked = false;                       /* size, date and SAUCE read */
   long long size = 0;
   time_t when = 0;
   std::string title, author, group, font;
   int cols = 0, lines = 0;
};

struct Sauce { std::string title, author, group; int cols = 0, lines = 0; bool ok = false; };
}

static Sauce
read_sauce(FILE *f)
{
   Sauce s;
   unsigned char r[128];
   if(fseek(f, -128, SEEK_END) || fread(r, 1, 128, f) != 128 || memcmp(r, "SAUCE", 5)) return s;
   auto fld = [&](int o, int n) { std::string v((char *)r + o, size_t(n)); v = v.substr(0, v.find('\0')); return trim(v); };
   s.ok = true;
   s.title = fld(7, 35); s.author = fld(42, 20); s.group = fld(62, 20);
   if(r[94] == 1 && r[95] <= 2) { s.cols = r[96] | r[97] << 8; s.lines = r[98] | r[99] << 8; }
   if(r[94] == 5) s.cols = r[95] * 2;         /* binary text */
   return s;
}

static void
look(Entry& e, const std::string& dir)
{
   if(e.looked) return;
   e.looked = true;
   struct stat st;
   std::string p = dir + e.name;
   if(stat(p.c_str(), &st)) return;
   e.when = st.st_mtime;
   if(e.dir) return;
   e.size = st.st_size;
   if(FILE *f = fopen(p.c_str(), "rb"))
   {
      Sauce s = read_sauce(f);
      fclose(f);
      e.title = s.title; e.author = s.author; e.group = s.group; e.cols = s.cols; e.lines = s.lines;
   }
}

static bool
list_dir(const std::string& dir, std::vector<Entry>& out)
{
   out.clear();
   std::error_code ec;
   fs::directory_iterator it(fs::path(dir), ec), end;
   if(ec) return false;
   for(; it != end; it.increment(ec))
   {
      if(ec) break;
      Entry e;
      try { e.name = it->path().filename().string(); } catch(...) { continue; }   /* a name this code page can't write */
      std::string l = lower(e.name);
      if(l[0] == '.' || l == "gfiles.dat" || l == "gfmain.ans" || l == "gfhi.ans" || l == "gflo.ans" || l == "thumbs.db" || l == "desktop.ini") continue;
      std::error_code e2;
      e.dir = it->is_directory(e2);
      out.push_back(e);
   }
   std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
      if(a.dir != b.dir) return a.dir;
      return lower(a.name) < lower(b.name); });
   return true;
}

static std::string
size_text(long long n, const std::string& units)
{
   std::vector<std::string> u;                /* "gb mb kb b", Mystic's size_info */
   size_t a = 0;
   while(a < units.size()) { size_t b = units.find(' ', a); if(b == std::string::npos) b = units.size(); if(b > a) u.push_back(units.substr(a, b - a)); a = b + 1; }
   while(u.size() < 4) u.push_back("");
   char b[40];
   if(n >= 1LL << 30) snprintf(b, sizeof b, "%.2f%s", double(n) / (1LL << 30), u[0].c_str());
   else if(n >= 1 << 20) snprintf(b, sizeof b, "%.2f%s", double(n) / (1 << 20), u[1].c_str());
   else if(n >= 1024) snprintf(b, sizeof b, "%.0f%s", double(n) / 1024, u[2].c_str());
   else snprintf(b, sizeof b, "%lld%s", n, u[3].c_str());
   return b;
}

static std::string
date_text(time_t t)
{
   if(!t) return "";
   struct tm *m = localtime(&t);
   char b[24];
   snprintf(b, sizeof b, "%02d %s %d", m->tm_mday, months_short[m->tm_mon + 1], m->tm_year + 1900);
   return b;
}

/* ------------------------------------------------------------ the viewer */
namespace {
struct Page
{
   int cols = 80;
   std::vector<std::vector<unsigned short>> rows;    /* attr << 8 | char */
   int width = 0;                                     /* the longest line */
   std::vector<unsigned short>& row(int y)
   {
      while(int(rows.size()) <= y) rows.emplace_back();
      return rows[size_t(y)];
   }
   void put(int x, int y, int ch, int at)
   {
      auto& r = row(y);
      while(int(r.size()) <= x) r.push_back(0x0720);
      r[size_t(x)] = (unsigned short)((at << 8) | ch);
      if(x + 1 > width) width = x + 1;
   }
};

}

static const int MAX_ROWS = 20000;

/* draw a text or ANSI file on a page; wrap = columns (0 = lines as they are) */
static void
render(const std::string& d, Page& pg, int wrap)
{
   static const int ansi2pc[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };
   int x = 0, y = 0, sx = 0, sy = 0, fg = 7, bg = 0;
   bool bold = false, blink = false, rev = false;
   pg.cols = wrap ? wrap : 80;
   for(size_t i = 0; i < d.size() && y < MAX_ROWS; i++)
   {
      unsigned char c = (unsigned char)d[i];
      if(c == 26) break;
      if(c == 27)
      {
         if(i + 1 >= d.size() || d[i + 1] != '[') continue;
         size_t j = i + 2;
         std::vector<int> p;
         int n = -1;
         while(j < d.size() && (isdigit((unsigned char)d[j]) || strchr(";?=<> ", d[j])))
         {
            if(isdigit((unsigned char)d[j])) { if(n < 0) n = 0; if(n < 100000) n = n * 10 + d[j] - '0'; }
            else if(d[j] == ';') { p.push_back(n); n = -1; }
            j++;
         }
         p.push_back(n);
         if(j >= d.size()) break;
         auto arg = [&](size_t k, int def) { return k < p.size() && p[k] > 0 ? p[k] : def; };
         switch(d[j])
         {
            case 'A': y = std::max(0, y - arg(0, 1)); break;
            case 'B': y = std::min(MAX_ROWS - 1, y + arg(0, 1)); break;
            case 'C': x = std::min(pg.cols - 1, x + arg(0, 1)); break;
            case 'D': x = std::max(0, x - arg(0, 1)); break;
            case 'H': case 'f': y = std::min(MAX_ROWS, arg(0, 1)) - 1; x = std::min(pg.cols, arg(1, 1)) - 1; break;
            case 'J': if(arg(0, 0) == 2) { pg.rows.clear(); pg.width = 0; x = y = 0; } break;
            case 'K': { auto& r = pg.row(y); if(int(r.size()) > x) r.resize(size_t(x)); } break;
            case 's': sx = x; sy = y; break;
            case 'u': x = sx; y = sy; break;
            case 'm':
               for(int v : p)
               {
                  if(v <= 0) { fg = 7; bg = 0; bold = blink = rev = false; }
                  else if(v == 1) bold = true;
                  else if(v == 2 || v == 22) bold = false;
                  else if(v == 5 || v == 6) blink = true;
                  else if(v == 25) blink = false;
                  else if(v == 7) rev = true;
                  else if(v == 27) rev = false;
                  else if(v >= 30 && v <= 37) fg = ansi2pc[v - 30];
                  else if(v >= 40 && v <= 47) bg = ansi2pc[v - 40];
               }
               break;
         }
         i = j;
         continue;
      }
      if(c == '\r') { x = 0; continue; }
      if(c == '\n') { y++; x = 0; pg.row(std::min(y, MAX_ROWS)); continue; }
      if(c == '\t') { x = (x / 8 + 1) * 8; continue; }
      if(c < 32) c = ' ';                                    /* a control character would act on the terminal */
      int at = rev ? (fg << 4 | bg) : (bg << 4 | fg | (bold ? 8 : 0));
      if(blink) at |= 0x80;
      if(x >= 1000) continue;
      pg.put(x, y, c, at);
      x++;
      if(wrap && x >= wrap) { x = 0; y++; }
   }
   while(!pg.rows.empty() && pg.rows.back().empty()) pg.rows.pop_back();
}

static void
draw_row(const Page& pg, int row, int left, int x1, int y, int w, int fill)
{
   pbx_mc_goto(x1, y);
   int cur = -1;
   for(int k = 0; k < w; k++)
   {
      unsigned short c = (unsigned short)((fill << 8) | ' ');
      if(row < int(pg.rows.size()) && left + k < int(pg.rows[size_t(row)].size())) c = pg.rows[size_t(row)][size_t(left + k)];
      if((c >> 8) != cur) { cur = c >> 8; io.fullcolor(byte(cur)); }
      io << char(c & 0xFF);
   }
}

static std::string
read_all(const std::string& path, size_t max)
{
   std::string d;
   if(FILE *f = fopen(path.c_str(), "rb"))
   {
      char b[8192];
      size_t n;
      while(d.size() < max && (n = fread(b, 1, sizeof b, f)) > 0) d.append(b, n);
      fclose(f);
   }
   return d;
}

static bool
is_text(const std::string& d)
{
   size_t n = std::min<size_t>(d.size(), 4096), odd = 0, i;
   for(i = 0; i < n; i++)
   {
      unsigned char c = (unsigned char)d[i];
      if(c == 26) break;
      if(!c) return false;
      if(c < 32 && !strchr("\t\r\n\f\x1b\a\b", c)) odd++;
   }
   return odd <= i / 10;
}

/* full screen as it was made (animations too); only ESC [ codes go out.
   baud: 0 = as fast as it goes */
static void
play(const std::string& d, long baud)
{
   pbx_mc_cls();
   size_t sent = 0;
   auto start = std::chrono::steady_clock::now();
   bool stop = false;
   for(size_t i = 0; i < d.size() && !stop; i++)
   {
      unsigned char c = (unsigned char)d[i];
      if(c == 26) break;
      if(c == 27)
      {
         size_t j = i + 1;
         if(j >= d.size() || d[j] != '[') continue;
         for(j++; j < d.size() && j - i < 40 && (isdigit((unsigned char)d[j]) || strchr(";?=", d[j])); j++) ;
         if(j >= d.size()) break;
         if(strchr("ABCDHfJKmsu", d[j])) pbx_mc_raw(d.substr(i, j - i + 1));
         sent += j - i + 1;
         i = j;
      }
      else { if(c >= 32 || c == '\r' || c == '\n') io << char(c); sent++; }
      if(baud > 0 && (sent & 31) < 2)
      {
         auto due = start + std::chrono::microseconds((long long)(double(sent) * 10e6 / double(baud)));
         if(due > std::chrono::steady_clock::now()) { io.flush(); std::this_thread::sleep_until(due); }
      }
      if((i & 255) == 0) { io.flush(); byte k = io.readkey(); if(k == 27 || k == ' ' || k == 'q' || k == 'Q') stop = true; }
   }
   io.fullcolor(7);
   io.flush();
   pbx_mc_key();
}

static std::string
send_log()
{
   char log[1024];
   pbx_host_path((std::string(mypath) + "PBXDL.LOG").c_str(), log, sizeof log);
   return log;
}

/* download() writes there what the protocol says was sent */
bool
pbx_sent_last()
{
   struct stat st;
   return !stat(send_log().c_str(), &st) && st.st_size > 0;
}

bool
pbx_send_file(const std::string& host)
{
   /* through a list file: the name may have spaces */
   std::string list = "PBXDL.LST";
   char full[1024];
   snprintf(full, sizeof full, "%s", mypath);
   std::string dosList = std::string(full) + list;
   char h[1024];
   pbx_host_path(dosList.c_str(), h, sizeof h);
   std::string dos = host;
#ifndef _WIN32
   for(char& c : dos) if(c == '/') c = '\\';
#endif
   if(FILE *f = fopen(h, "wb")) { fprintf(f, "%s\r\n", dos.c_str()); fclose(f); }
   unlink(send_log().c_str());
   pbx_mc_cls();
   download((char *)("/F=@" + dosList + " /T /I /N /L=" + full + "PBXDL.LOG").c_str());
   unlink(h);
   bool sent = pbx_sent_last();
   unlink(send_log().c_str());
   return sent;
}

/* the viewer window.  gallery: ANSIVIEW template; else TEXTVIEW.  false =
   not text */
static bool
view(const std::string& path, const Entry& e, const std::string& title, bool gallery)
{
   std::string d = read_all(path, 4u << 20);
   {
      std::string id = d.substr(0, 7);
      if(id.compare(0, 4, "PK\x03\x04") == 0 || id.compare(0, 3, "Rar") == 0 || id.compare(0, 2, "\x60\xEA") == 0 || (id.size() > 4 && id.compare(2, 3, "-lh") == 0) || id.compare(0, 3, "ZOO") == 0)
      {
         char nm[80];
         snprintf(nm, sizeof nm, "%s", title.c_str());
         std::string dos = path;
#ifndef _WIN32
         for(char& c : dos) if(c == '/') c = '\\';
#endif
         pbx_mc_cls();
         return pbx_view_archive(dos.c_str(), nm);
      }
   }
   if(!is_text(d)) return false;
   LOG(2, "Read: %.150s", path.c_str());
   bool ansi = d.find("\x1b[") != std::string::npos;
   if(!ansi_mode && !avatar) { play(d, 0); return true; }

   PbxIni ini;
   bool haveIni = gallery && ini.load("ANSIVIEW.INI");
   long baud = haveIni ? ini.num("options", "baud", 0) : 0;
   int renderCols = e.cols >= 40 && e.cols <= 400 ? e.cols : haveIni ? ini.num("options", "columns", 80) : 80;
   int sw = pbx_mc_cols(), sh = pbx_mc_rows();
   int x1 = 1, y1 = 3, a1 = 7, x2 = sw - 1, y2 = sh - 2, a2 = 7;
   PbxPercent pv, ph;
   std::string screen;
   if(gallery)
   {
      screen = haveIni ? ini.get("options", "display_file", "ansiview") : "ansiview";
      if(haveIni) { ini.coord("coord1", x1, y1, a1); ini.coord("coord2", x2, y2, a2); }
      pv.load(ini, "percent", 50, 24, 20);
      ph.load(ini, "percent2", 5, 24, 25);
   }
   else screen = sw < 80 ? "TEXTVIEW40" : "TEXTVIEW";

   Page pg;
   /* ANSI is wrapped at its own width; plain text keeps its lines (narrow
      screens: wrapped to the window) */
   int textWrap = sw < 80 ? std::max(20, x2 - x1) : 0;
   render(d, pg, ansi || e.cols ? renderCols : textWrap);
   int top = 0, left = 0;
   bool tmpl = false;

   auto rows = [&]() { return std::max(1, y2 - y1 + 1); };
   auto wide = [&]() { return std::max(1, x2 - x1 + 1); };
   auto page = [&]()
   {
      int lines = int(pg.rows.size());
      top = std::max(0, std::min(top, lines - rows()));
      left = std::max(0, std::min(left, pg.width - wide()));
      for(int r = 0; r < rows(); r++) draw_row(pg, top + r, left, x1, y1 + r, wide(), a1);
      int maxtop = std::max(1, lines - rows() + 1);
      pv.draw(top, maxtop);
      ph.draw(left, std::max(1, pg.width - wide() + 1));
      int pct = lines <= rows() ? 100 : (top + rows()) * 100 / lines;
      if(haveIni) { pbx_mc_info({ std::to_string(pct) }); io << (char *)ini.get("prompts", "str3", "").c_str(); }
      else if(!tmpl)
      {
         pbx_mc_goto(1, sh);
         pbx_mc_info({ std::to_string(pct) });
         pbx_fit_line(S_FB_VIEW_FOOT);
      }
      pbx_mc_goto(sw, sh);
      io.flush();
   };
   auto full = [&]()
   {
      tmpl = (!gallery || haveIni) && pbx_mc_screen(screen.c_str());
      if(!tmpl) pbx_mc_cls();
      if(!gallery && tmpl && pbx_screen_info[1].set && pbx_screen_info[2].set)
      {
         x1 = pbx_screen_info[1].x; y1 = pbx_screen_info[1].y; a1 = pbx_screen_info[1].attr;
         x2 = pbx_screen_info[2].x - 1; y2 = pbx_screen_info[2].y;
         if(pbx_screen_info[3].set && pbx_screen_info[4].set)
         {
            PbxScreenInfo t = pbx_screen_info[3];
            int w = pbx_screen_info[4].x - t.x;
            std::string s = title.substr(0, size_t(std::max(0, w)));
            pbx_mc_goto(t.x + (w - int(s.size())) / 2, t.y);
            io.fullcolor(byte(t.attr));
            pbx_mc_raw(s);
         }
      }
      if(gallery && haveIni)
      {
         std::string un = ini.get("prompts", "str1", "Unknown");
         pbx_mc_info({ e.name, e.title.empty() ? un : e.title, e.author.empty() ? un : e.author, e.group.empty() ? un : e.group,
                       std::to_string(pg.rows.size()), std::to_string(pg.cols), std::to_string(baud) });
         pbx_show_fields(ini.get("prompts", "str2", ""));
      }
      if(!tmpl) { pbx_mc_goto(1, 1); pbx_mc_info({ title }); pbx_fit_line(S_FB_VIEW_HEAD); }
      page();
   };
   full();
   for(;;)
   {
      int k = pbx_mc_key();
      int otop = top, oleft = left;
      if(k < 0) return true;
      if(k == MK_ESC || k == 'q' || k == 'Q' || k == 'x' || k == 'X') return true;
      else if(k == MK_UP) top--;
      else if(k == MK_DOWN) top++;
      else if(k == MK_PGUP) top -= rows();
      else if(k == MK_PGDN || k == ' ') top += rows();
      else if(k == MK_HOME) { top = 0; left = 0; }
      else if(k == MK_END) top = int(pg.rows.size());
      else if(k == MK_LEFT) left -= 8;
      else if(k == MK_RIGHT) left += 8;
      else if(k == 13)
      {
         if(ansi || gallery) { play(d, baud); full(); continue; }
         top += rows();
      }
      else if(k == 'd' || k == 'D' || k == 4) { pbx_send_file(path); full(); continue; }
      else if(k == 26 || k == '?')
      {
         std::string h = haveIni ? ini.get("options", "help_file", "") : "";
         if(h.empty() || !pbx_mc_screen(h.c_str())) { pbx_mc_cls(); io << S_FB_VIEW_HELP; }
         pbx_mc_key();
         full();
         continue;
      }
      else continue;
      int max = std::max(0, int(pg.rows.size()) - rows());
      top = std::max(0, std::min(top, max));
      left = std::max(0, std::min(left, std::max(0, pg.width - wide())));
      if(top != otop || left != oleft) page();
   }
}

/* ------------------------------------------- titles and authors (function 90)
   DATA\GFILES.DAT: path <TAB> title <TAB> author */
static std::string
titles_file()
{
   const char *dd = pbx_data_dir();
   if(dd) return std::string(dd) + "GFILES.DAT";
   char h[1024];
   pbx_host_path(FileName(syspath, "GFILES.DAT"), h, sizeof h);
   return h;
}

typedef std::map<std::string, std::pair<std::string, std::string>> Titles;

static Titles
load_titles()
{
   Titles t;
   if(FILE *f = fopen(titles_file().c_str(), "rb"))
   {
      char b[2048];
      while(fgets(b, sizeof b, f))
      {
         std::string l = b;
         while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
         size_t a = l.find('\t'), c = a == std::string::npos ? a : l.find('\t', a + 1);
         if(c == std::string::npos) continue;
         t[l.substr(0, a)] = { l.substr(a + 1, c - a - 1), l.substr(c + 1) };
      }
      fclose(f);
   }
   return t;
}

static void
save_title(const std::string& key, const std::string& title, const std::string& author)
{
   Titles t = load_titles();
   if(title.empty() && author.empty()) t.erase(key); else t[key] = { title, author };
   std::string p = titles_file(), n = p + ".new";
   if(FILE *f = fopen(n.c_str(), "wb"))
   {
      for(auto& e : t) fprintf(f, "%s\t%s\t%s\r\n", e.first.c_str(), e.second.first.c_str(), e.second.second.c_str());
      if(fclose(f) == 0) { unlink(p.c_str()); rename(n.c_str(), p.c_str()); }
   }
}

static std::string
ago(time_t t)
{
   if(!t) return "";
   long d = long((time(NULL) - t) / 86400);
   if(d <= 0) return "Today";
   if(d == 1) return "Yesterday";
   long n = d;
   const char *u = "day";
   if(d > 365) { n = d / 365; u = "year"; }
   else if(d > 30) { n = d / 30; u = "month"; }
   else if(d > 7) { n = d / 7; u = "week"; }
   return std::to_string(n) + " " + u + (n > 1 ? "s" : "");
}

/* ----------------------------------------------------------- the browser */
namespace {
class Browser
{
public:
   Browser(const std::string& r, const std::string& t, bool g) : root(r), dir(r), heading(t), gallery(g)
   {
      sysop = user.level >= 255 || !stricmp(user.name, cfg.sysopname);
      cols = pbx_mc_cols();
      rowsScr = pbx_mc_rows();
      if(gallery)
      {
         ini.load("GALLERY.INI");
         screen = ini.get("options", "display_file", "gallery");
      }
      else
      {
         const char *n = cols < 80 ? "40" : "";
         screen = std::string("GFMAIN") + n;
         if(cols >= 132 && !theme_text("GFMAIN.C132").empty())      /* the wide list, unless the window is too low for it */
         {
            PbxIni size;
            size.load("GFMAIN.INI");
            as80 = size.file.find(".C132.") != std::string::npos && size.num("Screen", "Rows", 0) > pbx_term_rows();
            if(!as80) { hi = theme_text("GFHI.C132"); lo = theme_text("GFLO.C132"); }
         }
         if(hi.empty()) hi = theme_text(std::string("GFHI") + n);
         if(lo.empty()) lo = theme_text(std::string("GFLO") + n);
         titles = load_titles();
      }
   }
   void run();

private:
   std::string root, dir, heading, screen, hi, lo, search;
   bool gallery, sysop, tmpl = false, as80 = false;
   int cols, rowsScr, sel = 0, top = 0;
   int x1 = 2, y1 = 4, a1 = 7, x2 = 78, y2 = 20, a2 = 7, sx = 15, sy = 23, sa = 15;
   PbxIni ini;
   PbxPercent pct;
   Titles titles;
   std::vector<Entry> list;
   struct Place { std::string dir; int sel, top; std::string heading; };
   std::vector<Place> up;

   int rows() const { return std::max(1, y2 - y1 + 1); }
   std::string str(int n, const char *def) { return ini.get("prompts", (std::string("str") + std::to_string(n)).c_str(), def); }
   std::string shown() const                                    /* the folder, from the root down */
   {
      std::string s = dir.substr(root.size());
      if(!s.empty() && s.back() == SEP) s.pop_back();
      return s.empty() ? heading : heading + SEP + s;
   }
   std::string titleOf(const Entry& e)
   {
      auto t = titles.find(lower(dir + e.name));
      if(t != titles.end() && !t->second.first.empty()) return t->second.first;
      return e.dir ? "<" + e.name + ">" : e.name;
   }
   std::string ownerOf(const Entry& e)
   {
      auto t = titles.find(lower(dir + e.name));
      return t != titles.end() ? t->second.second : "";
   }
   void row(int r);
   void rowsAll() { for(int r = 0; r < rows(); r++) row(r); status(); }
   void status();
   void full();
   void place() { if(sel >= int(list.size())) sel = int(list.size()) - 1; if(sel < 0) sel = 0; if(sel < top) top = sel; if(sel >= top + rows()) top = sel - rows() + 1; if(top < 0) top = 0; }
   bool enter(Entry& e);
   bool find(int from);
};
}

void
Browser::row(int r)
{
   int i = top + r;
   pbx_mc_goto(x1, y1 + r);
   if(i >= int(list.size()))
   {
      io.fullcolor(byte(a1));
      pbx_mc_raw(std::string(size_t(std::max(0, x2 - x1 + 1)), ' '));
      return;
   }
   Entry& e = list[size_t(i)];
   bool on = i == sel;
   look(e, dir);
   if(gallery)
   {
      std::string units = ini.get("options", "size_info", "gb mb kb b");
      pbx_mc_info({ e.name, e.title, e.author, e.group, e.font, std::to_string(e.cols), std::to_string(e.lines),
                    std::to_string(e.size), size_text(e.size, units) });
      pbx_prompt_info[10] = date_text(e.when);                    /* |&A */
      int n = e.dir ? 5 : e.author.empty() && e.group.empty() && e.title.empty() ? 1 : 3;
      static const char *def[] = { "|07|16 |$R49|&1 |08|$L10|&8 |$R13|&A ", "|15|17 |$R49|&1 |$L10|&8 |$R13|&A |16",
         "|07|16 |$R49|&1 |08|$R12|&4 |$R12|&3 ", "|15|17 |$R49|&1 |$R12|&4 |$R12|&3 |16",
         "|15|16 |$R49|&1 |08<DIR>                    ", "|15|17 |$R49|&1 <DIR>                    |16" };
      pbx_show_fields(str(n + (on ? 1 : 0), def[n - 1 + (on ? 1 : 0)]));
   }
   else
   {
      struct tm *m = localtime(&e.when);
      char tm_[8];
      snprintf(tm_, sizeof tm_, "%02d:%02d", m ? m->tm_hour : 0, m ? m->tm_min : 0);
      pbx_mc_info({ titleOf(e), ago(e.when), date_text(e.when), tm_, e.dir ? "<DIR>" : std::to_string(e.size / 1024 + 1) + "Kb", e.name, ownerOf(e) });
      const std::string& t = on ? hi : lo;
      const char *def = on ? "|15|17 |$R50|&1 |$L07|&5 |$R12|&2|16" : "|07|16 |$R50|&1 |08|$L07|&5 |$R12|&2";
      if(cols < 80) def = on ? "|15|17 |$R27|&1 |$L07|&5|16" : "|07|16 |$R27|&1 |08|$L07|&5";
      pbx_show_fields(t.empty() ? def : t);
   }
}

void
Browser::status()
{
   if(gallery) pct.draw(sel, int(list.size()));
   if(gallery && !ini.data.empty())
   {
      io << (char *)str(search.empty() ? 8 : 9, "").c_str();
      if(!search.empty())
      {
         int n = ini.num("options", "search_size", 20);
         std::string s = int(search.size()) > n ? search.substr(search.size() - size_t(n)) : search;
         pbx_mc_goto(sx, sy);
         io.fullcolor(byte(sa));
         pbx_mc_raw(s);
      }
   }
   else if(!tmpl)
   {
      pbx_mc_goto(1, rowsScr);
      pbx_mc_info({ std::to_string(list.empty() ? 0 : sel + 1), std::to_string(list.size()), search });
      pbx_fit_line(gallery ? S_FB_GALLERY_FOOT : S_FB_TEXT_FOOT);
   }
   pbx_mc_goto(cols, rowsScr);
   io.flush();
}

void
Browser::full()
{
   x1 = 1; y1 = 4; x2 = cols - 1; y2 = rowsScr - 2; a1 = 7;
   /* GALLERY.INI says where things go on GALLERY.ANS: without it, a plain screen */
   pbx_as_80 = as80;
   tmpl = (!gallery || !ini.data.empty()) && pbx_mc_screen(screen.c_str());
   pbx_as_80 = false;
   if(!tmpl) pbx_mc_cls();
   if(gallery)
   {
      if(!ini.data.empty())
      {
         ini.coord("coord1", x1, y1, a1);
         ini.coord("coord2", x2, y2, a2);
         ini.coord("coord3", sx, sy, sa);
      }
      pct.load(ini, "percent", 79, 6, 17);
      int nd = 0;
      for(auto& e : list) if(e.dir) nd++;
      size_t n = size_t(std::max(10, ini.num("options", "path_size", 70)));
      std::string p = shown();
      if(p.size() > n) p = "..." + p.substr(p.size() - n + 3);
      pbx_mc_info({ p, std::to_string(list.size() - size_t(nd)), std::to_string(nd) });
      if(!ini.data.empty()) pbx_show_fields(str(7, ""));
   }
   else if(tmpl && pbx_screen_info[1].set && pbx_screen_info[2].set)
   {
      x1 = pbx_screen_info[1].x; y1 = pbx_screen_info[1].y; a1 = pbx_screen_info[1].attr;
      x2 = pbx_screen_info[2].x - 1; y2 = pbx_screen_info[2].y;
      if(pbx_screen_info[3].set && pbx_screen_info[4].set)
      {
         PbxScreenInfo t = pbx_screen_info[3];
         int w = pbx_screen_info[4].x - t.x;
         std::string s = shown();
         if(int(s.size()) > w) s = s.substr(0, size_t(std::max(0, w)));
         pbx_mc_goto(t.x + (w - int(s.size())) / 2, t.y);
         io.fullcolor(byte(t.attr));
         pbx_mc_raw(s);
      }
   }
   if(!tmpl)
   {
      pbx_mc_goto(1, 1);
      pbx_mc_info({ shown() });
      pbx_fit_line(S_FB_HEAD);
   }
   place();
   rowsAll();
}

bool
Browser::find(int from)
{
   std::string q = lower(search);
   size_t n = list.size();
   for(size_t k = 0; k < n; k++)
   {
      size_t i = (size_t(from) + k) % n;
      if(lower(list[i].name).find(q) != std::string::npos) { sel = int(i); return true; }
   }
   return false;
}

/* Enter; true = the whole screen has to be drawn again */
bool
Browser::enter(Entry& e)
{
   if(e.dir)
   {
      std::vector<Entry> l;
      std::string d = dir + e.name + SEP;
      if(!list_dir(d, l)) return false;
      up.push_back({ dir, sel, top, heading });
      dir = d;
      list.swap(l);
      sel = top = 0;
      search.clear();
      return true;
   }
   Entry copy = e;
   look(copy, dir);
   std::string path = dir + e.name, title = gallery ? e.name : titleOf(e);
   std::string ln = lower(e.name);
   if(!gallery && ln.size() > 4 && (ln.substr(ln.size() - 4) == ".ans" || ln.substr(ln.size() - 4) == ".asc"))
      play(read_all(path, 4u << 20), 0);                     /* as gfiles: shown as it is, then a key */
   else if(!view(path, copy, title, gallery))
   {
      pbx_mc_cls();
      pbx_mc_info({ e.name });
      io << S_FV_CANT_VIEW;
   }
   return true;
}

void
Browser::run()
{
   if(!list_dir(dir, list)) { io << S_FB_NO_FOLDER; LOG(1, "Folder not found: %.150s", dir.c_str()); return; }
   if(!ansi_mode && !avatar)                                  /* plain text: a numbered list */
   {
      for(;;)
      {
         pbx_mc_info({ shown() });
         io << "\r\n" << S_FB_HEAD;
         linecounter(4);
         for(size_t i = 0; i < list.size(); i++)
         {
            pbx_mc_info({ std::to_string(i + 1), gallery ? list[i].name : titleOf(list[i]), list[i].dir ? "<DIR>" : "" });
            io << S_FB_PLAIN_LINE;
            MoreNumber more;
            if(linecounter()) break;
         }
         std::string a = pbx_mc_ask(S_FB_PLAIN_ASK, 6, "");
         int n = atoi(a.c_str());
         if(n < 1 || n > int(list.size()))
         {
            if(up.empty()) return;
            dir = up.back().dir; up.pop_back();
            list_dir(dir, list);
            continue;
         }
         enter(list[size_t(n - 1)]);
      }
   }
   full();
   for(;;)
   {
      int k = pbx_mc_key();
      if(k < 0) return;
      int n = int(list.size()), osel = sel, otop = top;
      if(k == MK_UP) sel--;
      else if(k == MK_DOWN) sel++;
      else if(k == MK_PGUP || (k == MK_LEFT)) { sel -= rows(); top -= rows(); }
      else if(k == MK_PGDN || (k == MK_RIGHT)) { if(top + rows() < n) top += rows(); sel += rows(); }
      else if(k == MK_HOME) sel = 0;
      else if(k == MK_END) sel = n - 1;
      else if(k == 13) { if(n && enter(list[size_t(sel)])) full(); continue; }
      else if(k == MK_ESC || (!gallery && (k == 'x' || k == 'X' || k == 'q' || k == 'Q')))
      {
         if(!search.empty() && k == MK_ESC) { search.clear(); if(gallery) { full(); continue; } }
         if(up.empty() || (gallery && ini.flag("options", "escape_exit", false))) break;
         Place p = up.back();
         up.pop_back();
         dir = p.dir;
         list_dir(dir, list);
         sel = p.sel; top = p.top;
         full();
         continue;
      }
      else if(k == 26 || (!gallery && k == '?'))               /* help */
      {
         std::string h = gallery ? ini.get("options", "help_file", "") : cols < 80 ? "GFHELP40" : sysop ? "GFHELPS" : "GFHELP";
         bool shownHelp = false;
         if(!h.empty() && !theme_text(h).empty())
         {
            if(!gallery || !pbx_mc_screen(h.c_str())) { pbx_as_80 = as80; showansasc((char *)h.c_str()); pbx_as_80 = false; }   /* gfhelp is a box over the list */
            shownHelp = true;
         }
         if(!shownHelp) { pbx_mc_cls(); io << (gallery ? S_FB_GALLERY_HELP : S_FB_TEXT_HELP); }
         io.flush();
         pbx_mc_key();
         full();
         continue;
      }
      else if(k == 4 || (!gallery && (k == 'd' || k == 'D')))
      {
         if(n && !list[size_t(sel)].dir) { pbx_send_file(dir + list[size_t(sel)].name); full(); }
         continue;
      }
      else if(!gallery && sysop && n && (k == 'u' || k == 'U'))
      {
         Entry& e = list[size_t(sel)];
         pbx_mc_cls();
         std::string t = trim(pbx_mc_ask(S_GF_ASK_TITLE, 60, titleOf(e).c_str()));
         std::string o = trim(pbx_mc_ask(S_GF_ASK_AUTHOR, 30, ownerOf(e).c_str()));
         for(char& c : t) if(c == '\t') c = ' ';
         if(t == e.name || t == "<" + e.name + ">") t.clear();
         save_title(lower(dir + e.name), t, o);
         titles = load_titles();
         full();
         continue;
      }
      else if(!gallery && sysop && n && (k == 'e' || k == 'E'))
      {
         Entry& e = list[size_t(sel)];
         if(!e.dir && is_text(read_all(dir + e.name, 8192)))
         {
            std::string dos = dir + e.name;
#ifndef _WIN32
            for(char& c : dos) if(c == '/') c = '\\';
#endif
            pbx_edit_text(dos, 0);
            e.looked = false;
            full();
         }
         continue;
      }
      else if(!gallery && sysop && (k == 'c' || k == 'C'))      /* a new file */
      {
         pbx_mc_cls();
         std::string nm = trim(pbx_mc_ask(S_GF_ASK_NAME, 60, ""));
         for(char& c : nm) if(strchr("\\/:*?\"<>|", c)) c = '_';
         struct stat st;
         if(!nm.empty() && nm[0] != '.' && stat((dir + nm).c_str(), &st))
         {
            std::string dos = dir + nm;
#ifndef _WIN32
            for(char& c : dos) if(c == '/') c = '\\';
#endif
            pbx_edit_text(dos, 0);
            list_dir(dir, list);
            for(size_t i = 0; i < list.size(); i++) if(list[i].name == nm) sel = int(i);
         }
         full();
         continue;
      }
      else if(!gallery && sysop && n && (k == 'k' || k == 'K'))  /* delete one */
      {
         Entry e = list[size_t(sel)];
         if(e.dir) continue;
         pbx_mc_cls();
         pbx_mc_info({ e.name });
         io << S_GF_ASK_DELETE;
         if(io.ask(0))
         {
            if(unlink((dir + e.name).c_str()) == 0) { LOG(1, "Text file deleted: %.150s", (dir + e.name).c_str()); save_title(lower(dir + e.name), "", ""); }
            titles = load_titles();
            list_dir(dir, list);
         }
         full();
         continue;
      }
      else if(!gallery && n && (k == 's' || k == 'S' || k == 't' || k == 'T'))   /* by title / by author */
      {
         bool owner = toupper(k) == 'T';
         std::stable_sort(list.begin(), list.end(), [&](const Entry& a, const Entry& b) {
            if(a.dir != b.dir) return a.dir;
            return lower(owner ? ownerOf(a) : titleOf(a)) < lower(owner ? ownerOf(b) : titleOf(b)); });
         sel = top = 0;
         rowsAll();
         continue;
      }
      else if(gallery && k == 1) { if(!search.empty() && n) find(sel + 1); }
      else if(gallery && k == 25) search.clear();
      else if(gallery && (k == 8 || k == 127)) { if(!search.empty()) search.pop_back(); }
      else if(gallery && k >= 32 && k < 256) { if(search.size() < 60) search += char(k); if(n) find(sel); }
      else continue;
      if(top < 0) top = 0;
      place();
      if(top != otop) rowsAll();
      else
      {
         if(sel != osel) { row(osel - top); row(sel - top); }
         status();
      }
   }
   io.fullcolor(7);
   pbx_mc_cls();
}

static void
browse(const char *data, bool gallery)
{
   std::string d = data ? data : "", title;
   size_t sc = d.find(';');
   if(sc != std::string::npos) { title = trim(d.substr(sc + 1)); d.resize(sc); }
   d = trim(d);
   if(d.empty()) { LOG(1, "Menu function %d: no folder in the menu item", gallery ? 88 : 90); io << S_FB_NO_FOLDER; return; }
   char h[1024];
   pbx_host_path(d.c_str(), h, sizeof h);
#ifndef _WIN32
   pbx_resolve_case(h, sizeof h);
#endif
   std::string root = h;
   while(root.size() > 1 && (root.back() == '\\' || root.back() == '/')) root.pop_back();
   if(title.empty()) { size_t s = root.find_last_of("\\/"); title = s == std::string::npos ? root : root.substr(s + 1); }
   root += SEP;
   word saved = user.uFlags;
   user.uFlags &= ~UFLAG_PAUSE;
   if(!ansi_mode && !avatar) user.uFlags = saved;
   Browser b(root, title, gallery);
   b.run();
   user.uFlags = word((user.uFlags & ~UFLAG_PAUSE) | (saved & UFLAG_PAUSE));
}

void pbx_gallery(char *data)   { browse(data, true); }
void pbx_textfiles(char *data) { browse(data, false); }
