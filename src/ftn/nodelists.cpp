/*
 * nodelists.cpp - PB-X: "pbxtoss nodelists": new nodelists into the nodelist
 * folder, the old ones of the same name out
 *
 * Looked at: the file areas of the file echoes (FILEECHO.BBS), the inbound and
 * the folders of FTN.INI [FTN] NodelistFrom ("C:\ONE;C:\TWO").  A nodelist is
 * NAME.ddd (ddd: the day of the year), plain or as the only such file in a zip
 * (NAME.Zdd, NAME.ZIP ...); what it says inside counts, not only its name: a
 * NODEDIFF is left alone.  Only a list newer than the one in the folder is
 * taken.  Files are copied; the file area keeps its own.
 */
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include "proboard.hpp"
#include "nodelists.hpp"
#include "ftnarc.hpp"

namespace fs = std::filesystem;
typedef std::string S;

static S up(S s) { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }

static bool
dayName(const S& n, S& stem, int& day)
{
   size_t d = n.rfind('.');
   if(d == S::npos || d == 0 || n.size() - d != 4) return false;
   for(size_t i = d + 1; i < n.size(); i++) if(!isdigit((unsigned char)n[i])) return false;
   stem = up(n.substr(0, d));
   day = atoi(n.c_str() + d + 1);
   return day >= 1 && day <= 366;
}

/* year * 1000 + day; 0: not a nodelist.  The year is in the first line
   ("... for Friday, December 25, 2026 -- Day number 359 : 12345"), else from
   the date of the file. */
static long
stamp(const S& path, int day)
{
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return 0;
   char b[2048];
   long year = 0;
   bool nodes = false, first = true, diff = false;
   for(int n = 0; n < 3000 && fgets(b, sizeof b, f); n++)
   {
      if(first)
      {
         for(const char *p = b; *p; p++)
            if((p == b || !isdigit((unsigned char)p[-1])) && (p[0] == '1' || p[0] == '2') && isdigit((unsigned char)p[1]) &&
               isdigit((unsigned char)p[2]) && isdigit((unsigned char)p[3]) && !isdigit((unsigned char)p[4]))
            {
               long y = atol(p);
               if(y >= 1984 && y < 2100) year = y;
            }
         first = false;
         continue;
      }
      S u = up(b);
      if(u.compare(0, 5, "ZONE,") == 0 || u.compare(0, 7, "REGION,") == 0 || u.compare(0, 5, "HOST,") == 0) nodes = true;
      if((b[0] == 'A' || b[0] == 'C' || b[0] == 'D') && isdigit((unsigned char)b[1]) && u.find(',') == S::npos) { diff = true; break; }
   }
   fclose(f);
   if(!nodes || diff) return 0;
   if(!year)
   {
      std::error_code ec;
      auto t = fs::last_write_time(path, ec);
      time_t w = ec ? time(NULL) : time(NULL) + std::chrono::duration_cast<std::chrono::seconds>(t - fs::file_time_type::clock::now()).count();
      struct tm *tm = localtime(&w);
      year = tm->tm_year + 1900;
      if(day > tm->tm_yday + 1 + 14) year--;              // a list of late December, copied in January
   }
   return year * 1000 + day;
}

struct Found { S path, name; long when = 0; };

static void
look(const S& dir, const S& tmp, std::map<S, Found>& best, int depth)
{
   for(const S& n : ftn_list_dir(dir))
   {
      S p = dir + "/" + n, stem;
      int day;
      if(dayName(n, stem, day))
      {
         long w = stamp(p, day);
         if(w > best[stem].when) best[stem] = { p, n, w };
         continue;
      }
      S u = up(n);
      size_t d = u.rfind('.');
      if(depth || d == S::npos || u.size() - d != 4 || ftn_file_size(p) > 20000000) continue;
      if(!(u.substr(d) == ".ZIP" ? u.find("NODELIST") != S::npos || u.find("NET") != S::npos || u.find("NODES") != S::npos
                                 : isalpha((unsigned char)u[d + 1]) && isdigit((unsigned char)u[d + 2]) && isdigit((unsigned char)u[d + 3]))) continue;
      if(!ftn_is_zip(p)) continue;
      S t = tmp + "/" + std::to_string(std::hash<S>()(p));
      ftn_mkdirs(t);
      std::vector<S> got;
      S err;
      if(ftn_unzip(p, t, got, err)) look(t, tmp, best, 1);
   }
}

int
ftn_nodelists(FtnConfig& c, const std::function<void(const std::string&)>& log)
{
   char h[1024];
   S dos = cfg.nodelistdir, to;
   if(dos.empty()) to = c.nodelists;
   else { pbx_host_path(dos.c_str(), h, sizeof h); to = h; }
   while(to.size() > 1 && (to.back() == '/' || to.back() == '\\')) to.pop_back();
   if(to.empty()) { log("!no nodelist folder (pbxcfg, Options, Paths)"); return -1; }
   ftn_mkdirs(to);

   std::vector<S> dirs = { c.inbound };
   for(const FtnEcho& e : c.fileEchoes)
   {
      FileArea fa;
      if(!e.area || !fa.read(e.area)) continue;
      pbx_host_path(fa.filepath, h, sizeof h);
#ifndef _WIN32
      pbx_resolve_case(h, sizeof h);
#endif
      dirs.push_back(h);
   }
   S from = c.ini.get("FTN", "NodelistFrom");
   for(size_t a = 0; a < from.size(); )
   {
      size_t e = from.find(';', a);
      if(e == S::npos) e = from.size();
      S d = from.substr(a, e - a);
      while(!d.empty() && d[0] == ' ') d.erase(0, 1);
      while(!d.empty() && d.back() == ' ') d.pop_back();
      if(!d.empty()) dirs.push_back(ftn_host(c, d));
      a = e + 1;
   }
   S tmp = c.temp + "/NODELIST";
   std::error_code ec;
   fs::remove_all(tmp, ec);
   ftn_mkdirs(tmp);
   std::map<S, Found> best, have;
   for(S d : dirs)
   {
      while(d.size() > 1 && (d.back() == '/' || d.back() == '\\')) d.pop_back();
      std::error_code e2;
      if(!d.empty() && !fs::equivalent(d, to, e2)) look(d, tmp, best, 0);
   }
   look(to, tmp, have, 1);
   int done = 0;
   for(auto& b : best)
   {
      if(b.second.when == 0 || b.second.when <= have[b.first].when) continue;
      S name = up(b.second.name), dst = to + "/" + name, part = dst + ".new";
      /* complete first, then the old one goes */
      if(!fs::copy_file(b.second.path, part, fs::copy_options::overwrite_existing, ec) || ec) { log("!can't copy " + name + " into " + to); fs::remove(part, ec); continue; }
      fs::remove(dst, ec);
      fs::rename(part, dst, ec);
      if(ec) { log("!can't put " + name + " in " + to); continue; }
      S gone;
      for(const S& n : ftn_list_dir(to))
      {
         S stem; int day;
         if(dayName(n, stem, day) && stem == b.first && up(n) != name && fs::remove(to + "/" + n, ec)) gone += " " + n;
      }
      log("nodelist " + name + " installed" + (gone.empty() ? "" : ", removed" + gone));
      done++;
   }
   fs::remove_all(tmp, ec);
   return done;
}
