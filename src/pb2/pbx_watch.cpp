/*
 * pbx_watch.cpp - PB-X: has a settings file changed?  (pbx_watch.hpp)
 */
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include "pbx_watch.hpp"

/* 0 = not there, or it can't be read now */
static uint64_t
contentOf(const std::string& path)
{
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return 0;
   uint64_t h = 1469598103934665603ULL;
   unsigned char b[8192];
   size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0)
      for(size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ULL;
   fclose(f);
   return h ? h : 1;
}

void
PbxWatch::add(const std::string& hostPath)
{
   Item i;
   i.path = hostPath;
   i.known = contentOf(hostPath);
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
      const uint64_t h = contentOf(i.path);
      if(!h) { i.waiting = true; continue; }
      if(h == i.known) { i.waiting = false; continue; }
      if(!fresh || (i.waiting && h == i.seen))                        /* the same twice: the writing is done */
      {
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
