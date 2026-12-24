/*
 * pbxpng - PB-X: ANSI screens as PNG pictures, for web pages
 *
 *   pbxpng <in.ans> <out.png> [options]     one screen
 *   pbxpng [-D<dir>]                        every picture in WEB\PBXPNG.INI
 *   pbxpng [-D<dir>] <name>                 one of them
 *
 *   -w<n> columns (default: the SAUCE record's, else 80)   -r<n> rows (0 = as needed)
 *   -x<n> size 1-4   -ice bright backgrounds   -nocodes leave |09 as it is
 *
 * Run it from Events (pbxcfg) or [Schedule], so the pictures stay up to date.
 * docs/WEB.md.  Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "ansiscreen.hpp"
#include "bbsdata.hpp"
#include "pbx_platform.h"

static bool writeFile(const std::string& p, const std::string& d)
{
   std::string t = p + ".new";                      /* a web page never gets half a picture */
   FILE *f = fopen(t.c_str(), "wb");
   if(!f) return false;
   bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
   if(fclose(f)) ok = false;
   if(ok) { remove(p.c_str()); ok = rename(t.c_str(), p.c_str()) == 0; }
   return ok;
}

static int sauceWidth(const std::string& d, bool& ice)
{
   if(d.size() < 128 || d.compare(d.size() - 128, 5, "SAUCE") != 0) return 0;
   const unsigned char *s = (const unsigned char *)d.data() + d.size() - 128;
   if(s[94] != 1) return 0;                            /* character file */
   if(s[105] & 1) ice = true;
   int w = s[96] | (s[97] << 8);
   return w >= 20 && w <= 320 ? w : 0;
}

/* |$R25 pad right, |$L05 pad left, |$C30 centre: the next field; |&1 .. |&9 */
static std::string fill(const std::string& line, const BbsRow& f)
{
   std::string o;
   char how = 0; size_t width = 0;
   for(size_t i = 0; i < line.size(); i++)
   {
      if(line[i] == '|' && i + 4 < line.size() && line[i + 1] == '$' && strchr("RLC", line[i + 2]) && isdigit((unsigned char)line[i + 3]) && isdigit((unsigned char)line[i + 4]))
      { how = line[i + 2]; width = size_t(atoi(line.substr(i + 3, 2).c_str())); i += 4; continue; }
      if(line[i] == '|' && i + 2 < line.size() && line[i + 1] == '&' && isdigit((unsigned char)line[i + 2]))
      {
         size_t n = size_t(line[i + 2] - '0');
         std::string v = n >= 1 && n <= f.size() ? f[n - 1] : "";
         for(char& c : v) if(c == '|' || (unsigned char)c < 32) c = ' ';
         if(how)
         {
            if(v.size() > width) v.resize(width);
            size_t pad = width - v.size(), l = how == 'L' ? pad : how == 'C' ? pad / 2 : 0;
            v = std::string(l, ' ') + v + std::string(pad - l, ' ');
            how = 0;
         }
         o += v; i += 2; continue;
      }
      o += line[i];
   }
   return o;
}

struct Job
{
   std::string name, type = "File", screen, line, empty, out;
   int columns = 0, rows = 0, scale = 1, max = 10, first = 1, col = 1, last = 0;
   bool ice = false, codes = true, crop = true;
};

/* the screen, with the lines put between |!1 and |!2 (or FirstRow, Rows) */
static bool draw(const Job& j, const std::string& screen, const std::vector<BbsRow> *rows, std::string& png)
{
   bool ice = j.ice;
   int w = j.columns ? j.columns : sauceWidth(screen, ice);
   if(!w) w = 80;
   AnsiScreen s(w, j.codes);
   s.ice(ice);
   int first = j.first, last = j.last;
   size_t i = 0;
   for(;;)
   {
      size_t e = screen.find("|!", i);
      s.feed(screen.substr(i, e == std::string::npos ? std::string::npos : e - i));
      if(e == std::string::npos) break;
      char c = e + 2 < screen.size() ? screen[e + 2] : 0;
      if(c == '1') first = s.cursorRow() + 1;
      else if(c == '2') last = s.cursorRow() + 1;
      i = e + 3;
      if(i > screen.size()) break;
   }
   if(rows)
   {
      int r = first;
      auto put = [&](const std::string& l) { s.feed("\x1b[" + std::to_string(r++) + ";" + std::to_string(j.col) + "H\x1b[0m" + l + "\x1b[0m"); };
      for(const BbsRow& row : *rows) { if(last && r > last) break; put(fill(j.line, row)); }
      if(rows->empty() && !j.empty.empty()) put(j.empty);
   }
   int h = j.rows ? j.rows : j.crop ? s.lastRow() : s.rows();
   png = s.png(0, h < 1 ? 1 : h, j.scale);
   return !png.empty();
}

static bool yes(const std::string& v, bool d) { return v.empty() ? d : strchr("YyTt1", v[0]) != nullptr; }

int main(int argc, char **argv)
{
   std::string sysDir, dosDir;
   std::vector<std::string> names;
   Job one;
   for(int i = 1; i < argc; i++)
   {
      std::string a = argv[i];
      if(a[0] == '-' && a.size() > 1)
      {
         if(a[1] == 'D') sysDir = a.substr(2);
         else if(a[1] == 'S') dosDir = a.substr(2);
         else if(a[1] == 'w') one.columns = atoi(a.c_str() + 2);
         else if(a[1] == 'r') one.rows = atoi(a.c_str() + 2);
         else if(a[1] == 'x') one.scale = atoi(a.c_str() + 2);
         else if(a == "-ice") one.ice = true;
         else if(a == "-nocodes") one.codes = false;
         else
         {
            printf("pbxpng - ANSI screens as PNG pictures\n"
                   "  pbxpng <in.ans> <out.png> [-w<columns>] [-r<rows>] [-x<size 1-4>] [-ice] [-nocodes]\n"
                   "  pbxpng [-D<dir>] [name]      the pictures in WEB\\PBXPNG.INI (docs/WEB.md)\n");
            return a == "-h" || a == "-?" ? 0 : 2;
         }
      }
      else names.push_back(a);
   }
   if(names.size() == 2)
   {
      std::string d, png;
      if(!bbs_read_file(names[0], d)) { fprintf(stderr, "pbxpng: can't read %s\n", names[0].c_str()); return 1; }
      if(!draw(one, d, nullptr, png) || !writeFile(names[1], png)) { fprintf(stderr, "pbxpng: can't write %s\n", names[1].c_str()); return 1; }
      return 0;
   }
   std::string why;
   if(!bbs_start(sysDir, dosDir, "PBXPNG", why)) { fprintf(stderr, "pbxpng: %s\n", why.c_str()); return 2; }
   std::string web = bbs_dos + "WEB\\", ini;
   if(!bbs_read_file(bbs_host(web + "PBXPNG.INI"), ini)) { fprintf(stderr, "pbxpng: no %sPBXPNG.INI\n", web.c_str()); return 1; }
   std::vector<Job> jobs;
   size_t i = 0;
   while(i < ini.size())
   {
      size_t e = ini.find('\n', i); if(e == std::string::npos) e = ini.size();
      std::string l = bbs_trim(ini.substr(i, e - i));
      i = e + 1;
      if(l.empty() || l[0] == ';') continue;
      if(l[0] == '[') { Job j; j.name = l.substr(1, l.find(']') - 1); jobs.push_back(j); continue; }
      size_t q = l.find('=');
      if(q == std::string::npos || jobs.empty()) continue;
      std::string k = bbs_trim(l.substr(0, q)), v = bbs_trim(l.substr(q + 1));
      if(v.size() > 1 && v[0] == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
      Job& j = jobs.back();
      for(char& c : k) c = char(tolower((unsigned char)c));
      if(k == "type") j.type = v; else if(k == "screen") j.screen = v; else if(k == "line") j.line = v;
      else if(k == "empty") j.empty = v; else if(k == "out") j.out = v; else if(k == "columns") j.columns = atoi(v.c_str());
      else if(k == "rows") j.rows = atoi(v.c_str()); else if(k == "size") j.scale = atoi(v.c_str());
      else if(k == "lines") j.max = atoi(v.c_str()); else if(k == "firstrow") j.first = std::max(1, atoi(v.c_str()));
      else if(k == "column") j.col = std::max(1, atoi(v.c_str())); else if(k == "ice") j.ice = yes(v, false);
      else if(k == "crop") j.crop = yes(v, true);
      else printf("%s: unknown setting %s\n", j.name.c_str(), k.c_str());
   }
   int bad = 0, done = 0;
   for(Job& j : jobs)
   {
      if(!names.empty() && strcasecmp(names[0].c_str(), j.name.c_str())) continue;
      done++;
      auto path = [&](const std::string& p, const std::string& base) { return p.find_first_of(":\\/") == std::string::npos || (p[0] != '\\' && p[0] != '/' && p.find(':') == std::string::npos) ? base + p : p; };
      std::string scr, png, t;
      for(char c : j.type) t += char(tolower((unsigned char)c));
      if(!j.screen.empty())
      {
         std::string p = path(j.screen, web + "SCREENS\\");
         if(!bbs_read_file(bbs_host(p), scr) && !bbs_read_file(bbs_host(path(j.screen, bbs_dos)), scr))
         { printf("%s: no screen %s\n", j.name.c_str(), p.c_str()); bad++; continue; }
      }
      std::vector<BbsRow> rows;
      bool list = true;
      if(t == "lastcallers") rows = bbs_last_callers(j.max);
      else if(t == "online") rows = bbs_online();
      else if(t == "topdoors") rows = bbs_top_doors(j.max);
      else if(t.compare(0, 3, "top") == 0) rows = bbs_top_users(t.substr(3), j.max);
      else if(t == "file") list = false;
      else { printf("%s: unknown Type %s\n", j.name.c_str(), j.type.c_str()); bad++; continue; }
      std::string out = bbs_host(path(j.out.empty() ? j.name + ".png" : j.out, web + "WWW\\PICTURES\\"));
      if(!draw(j, scr, list ? &rows : nullptr, png) || !writeFile(out, png)) { printf("%s: can't write %s\n", j.name.c_str(), out.c_str()); bad++; continue; }
      printf("%s: %s\n", j.name.c_str(), out.c_str());
   }
   if(!names.empty() && !done) { fprintf(stderr, "pbxpng: no [%s] in PBXPNG.INI\n", names[0].c_str()); return 1; }
   return bad ? 1 : 0;
}
