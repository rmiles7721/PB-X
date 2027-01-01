/*
 * pbx_watch.cpp - PB-X: has a settings file changed?  (pbx_watch.hpp)
 */
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include "pbx_inifile.hpp"
#include "pbx_watch.hpp"

/* 0 = not there, or it can't be read now */
static uint64_t
contentOf(const std::string& path, std::string *text = nullptr)
{
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return 0;
   uint64_t h = 1469598103934665603ULL;
   unsigned char b[8192];
   size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0)
   {
      for(size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ULL;
      if(text) text->append((const char *)b, n);
   }
   fclose(f);
   return h ? h : 1;
}

/* the names in [ ], in capitals */
static std::set<std::string>
sectionsOf(const std::string& t)
{
   std::set<std::string> v;
   for(size_t p = 0; p < t.size(); )
   {
      size_t e = t.find('\n', p);
      if(e == std::string::npos) e = t.size();
      size_t a = t.find_first_not_of(" \t", p), z = a < e ? t.find(']', a) : e;
      if(a < e && t[a] == '[' && z < e)
      {
         std::string n = t.substr(a + 1, z - a - 1);
         for(char& c : n) c = char(toupper((unsigned char)c));
         v.insert(n);
      }
      p = e + 1;
   }
   return v;
}

/* PB-X's own end mark is the last line */
static bool
whole(const std::string& t)
{
   const size_t e = t.find_last_not_of("\r\n"), n = strlen(PBX_INI_END);
   return e != std::string::npos && e + 1 < t.size() && e + 1 >= n && !t.compare(e + 1 - n, n, PBX_INI_END);
}

std::string
PbxWatch::doubt()
{
   std::string s;
   s.swap(say);
   return s;
}

void
PbxWatch::add(const std::string& hostPath)
{
   Item i;
   i.path = hostPath;
   std::string t;
   i.known = contentOf(hostPath, &t);
   std::string e = hostPath.size() > 4 ? hostPath.substr(hostPath.size() - 4) : "";
   for(char& c : e) c = char(toupper((unsigned char)c));
   i.ini = e == ".INI";
   if(i.ini) i.sections = sectionsOf(t);
   items.push_back(i);
}

unsigned
PbxWatch::poll()
{
   const time_t now = time(nullptr);
   if(now == last) return 0;
   last = now;
   unsigned changed = 0;
   for(size_t n = 0; n < items.size(); n++)
   {
      Item& i = items[n];
      struct stat st;
      if(stat(i.path.c_str(), &st) || st.st_size == 0) continue;      /* gone, or just being written: what is known stays */
      /* file times are whole seconds: a file written just now can change again with the same time */
      const bool fresh = llabs((long long)now - (long long)st.st_mtime) < 3;
      const bool other = (long long)st.st_mtime != i.mtime || (long long)st.st_size != i.size;
      if(!other && !fresh && !i.waiting) continue;
      i.mtime = (long long)st.st_mtime;
      i.size = (long long)st.st_size;
      std::string text;
      const uint64_t h = contentOf(i.path, i.ini ? &text : nullptr);
      if(!h) { i.waiting = true; continue; }
      if(h == i.known) { i.waiting = false; i.doubted = 0; continue; }
      if(!fresh || (i.waiting && h == i.seen))                        /* the same twice: the writing is done */
      {
         if(i.ini)
         {
            const std::set<std::string> have = sectionsOf(text);
            std::string gone;
            for(const std::string& x : i.sections) if(!have.count(x)) gone += " [" + x + "]";
            if(!whole(text) && (!gone.empty() || text.back() != '\n'))
            {
               i.waiting = true;
               i.seen = h;
               if(i.doubted != h)
               {
                  i.doubted = h;
                  i.since = now;
                  const size_t sl = i.path.find_last_of("/\\");
                  say = i.path.substr(sl == std::string::npos ? 0 : sl + 1) + " looks cut off ("
                      + (gone.empty() ? std::string("no end of the last line") : "missing:" + gone.substr(0, 120)) + "), it counts if it stays so for 30 seconds";
               }
               if(now - i.since < 30) continue;
            }
            i.sections = have;
            i.doubted = 0;
         }
         i.known = h;
         i.waiting = false;
         changed |= 1u << n;
      }
      else { i.waiting = true; i.seen = h; }
   }
   return changed;
}

bool
PbxWatch::still(int n)
{
   Item& i = items[size_t(n)];
   if(contentOf(i.path) == i.known) return true;
   i.known = i.seen = 0;
   i.waiting = true;
   return false;
}
