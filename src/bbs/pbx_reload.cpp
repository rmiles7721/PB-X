/*
 * pbx_reload.cpp - PB-X: settings saved in pbxcfg count for callers who are
 * on, too (pbx_reload.hpp, docs/SETTINGS.md)
 */
#include <algorithm>
#include <vector>
#include <proboard.hpp>
#include "pbx_reload.hpp"
#include "pbx_dbglog.hpp"
#include "pbx_platform.h"
#include "pbx_watch.hpp"
#undef min
#undef max

extern int num_limits;
static PbxWatch g_watch;
enum { W_CONFIG, W_LIMITS };

static std::string
hostOf(const char *name)
{
   char h[1024];
   pbx_host_path((char *)FileName(syspath, name), h, sizeof h);
#ifndef _WIN32
   pbx_resolve_case(h, sizeof h);
#endif
   return h;
}

bool
pbx_reload_config()
{
   File f;
   if(!f.open(FileName(syspath, "CONFIG.PRO"))) return false;
   const bool whole = f.len() == long(sizeof cfg);      /* readconfig() ends the program on any other size */
   f.close();
   if(whole) readconfig();
   return whole;
}

void
pbx_read_limits()
{
   File f;
   if(!f.open(FileName(syspath, "LIMITS.PRO"))) return;
   std::vector<limits> v(50);
   const int n = int(f.read(v.data(), int(v.size() * sizeof(limits))) / int(sizeof(limits)));
   f.close();
   if(n < 1) return;
   std::copy(v.begin(), v.begin() + n, limit);
   num_limits = n;
}

void
pbx_reload_start()
{
   g_watch.add(hostOf("CONFIG.PRO"));
   g_watch.add(hostOf("LIMITS.PRO"));
}

void
pbx_reload_tick(bool loggedIn)
{
   const unsigned w = g_watch.poll();
   if(w & (1u << W_CONFIG))
   {
      if(pbx_reload_config()) LOG("New settings (CONFIG.PRO)");
      g_watch.still(W_CONFIG);
   }
   if((w & (1u << W_LIMITS)) && loggedIn)
   {
      const int left = timer.left();
      pbx_read_limits();
      adjust_limits();
      /* less time now: nobody is cut off in the middle of something */
      if(timer.left() < 5) timer.changeleft(std::min(left, 5));
      LOG("New limits (LIMITS.PRO): %d minutes left", int(timer.left()));
      g_watch.still(W_LIMITS);
   }
}
