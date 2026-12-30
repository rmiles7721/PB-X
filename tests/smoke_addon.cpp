/*
 * smoke_addon.cpp - loads add-ons through PB-X's own loader (PBX.INI
 * [Addons]) the way pbxd and pbx do, and drives them:
 *
 *   smoke_addon <system folder> start <seconds>     pbxd: start(), wait, stop
 *   smoke_addon <system folder> event <name> <arg> [handle]  node: event()
 *   smoke_addon <system folder> run <name> <args>   node: run()
 *
 * Prints the host log lines.  Exit 0 if every named add-on loaded.
 */
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include "pbx_addons.hpp"
#include "pbx_settings.hpp"

static PbxSettings g_st;

static void PBX_ADDON_CALL h_log(const char *t) { printf("log: %s\n", t); fflush(stdout); }
static int PBX_ADDON_CALL
h_setting(const char *sec, const char *key, char *out, int size)
{
   std::string v = g_st.get(sec, key, "\x01");
   if(v == "\x01") { out[0] = 0; return -1; }
   snprintf(out, size, "%s", v.c_str());
   return (int)v.size();
}
static std::string g_handle;
static int PBX_ADDON_CALL
h_user_text(const char *what, char *out, int size)
{
   std::string v = !strcmp(what, "alias") ? g_handle : "";
   snprintf(out, size, "%s", v.c_str());
   return (int)v.size();
}
static void PBX_ADDON_CALL h_write(const char *t) { printf("caller: %s", t); }

int
main(int argc, char **argv)
{
   if(argc < 3) { fprintf(stderr, "usage: smoke_addon <dir> start|event|run ...\n"); return 2; }
   std::string dir = argv[1];
   if(dir.back() != '/') dir += '/';
   g_st.load(dir.c_str());
   PbxHost h {};
   h.sys_dir = dir.c_str();
   h.data_dir = dir.c_str();
   std::string what = argv[2];
   h.node = what == "start" ? 0 : 1;
   h.program = what == "start" ? "pbxd" : "pbx";
   h.log = h_log;
   h.setting = h_setting;
   if(what != "start") { h.write = h_write; h.user_text = h_user_text; }
   if(what == "event" && argc > 5) g_handle = argv[5];
   h.api = PBX_ADDON_API;
   h.size = sizeof h;

   PbxAddons a;
   a.loadAll(g_st, h);
   printf("loaded: %zu\n", a.count());
   if(!a.count()) return 1;

   if(what == "start")
   {
      a.startAll();
      int secs = argc > 3 ? atoi(argv[3]) : 5;
      std::this_thread::sleep_for(std::chrono::seconds(secs));
      auto t0 = std::chrono::steady_clock::now();
      a.stopAll();
      double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      printf("stopped in %.1f s\n", took);
      if(took > 5) { a.unloadAll(); return 3; }       /* the long poll must be cancelled */
   }
   else if(what == "event" && argc > 4) a.event(argv[3], argv[4]);
   else if(what == "run" && argc > 4)
   {
      std::string args;
      for(int i = 4; i < argc; i++) { if(!args.empty()) args += ' '; args += argv[i]; }
      printf("run = %d\n", a.run(argv[3], args.c_str()));
   }
   a.unloadAll();
   return 0;
}
