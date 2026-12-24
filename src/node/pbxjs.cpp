/*
 * pbxjs.cpp - PB-X: a JavaScript that runs without a caller
 *
 *   pbxjs [-D<system folder>] [-S<DOS name of it>] [-r] script.js [arguments]
 *
 * For the background scripts of Synchronet doors (their service.js), started
 * by pbxd: PBX.INI [Services] Run = C:\PB\pbxjs.exe -r C:\...\service.js C:\...\
 * -r: started again when it ends (its database may not be up yet).
 * load(true, "x.js", ...) in a script starts another pbxjs beside it.
 * docs/JAVASCRIPT.md
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <thread>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_codes.hpp"
#ifdef _WIN32
#  include <direct.h>
#  define SEP '\\'
#else
#  include <unistd.h>
#  define SEP '/'
#endif

struct NoConsole : PbxConsole
{
   void out(const std::string&) override {}
};

void readconfig();
extern bool pbx_fatal_throws;
void pbx_own_msgtmp();

int main(int argc, char **argv)
{
   std::string sys, dos, script;
   bool again = false;
   int a = 1;
   for(; a < argc && argv[a][0] == '-'; a++)
   {
      char o = char(toupper((unsigned char)argv[a][1]));
      if(o == 'D') sys = argv[a] + 2;
      else if(o == 'S') dos = argv[a] + 2;
      else if(o == 'R') again = true;
      else { a = argc; break; }
   }
   if(a >= argc)
   {
      fprintf(stderr, "pbxjs %s: runs a JavaScript without a caller\n"
                      "usage: pbxjs [-D<system folder>] [-r] script.js [arguments]\n"
                      "  -r  start it again when it ends\n", PBX_VERSION);
      return 2;
   }
   for(int i = a; i < argc; i++) script += std::string(i > a ? " " : "") + '"' + argv[i] + '"';

   char b[1024];
   if(!sys.empty() && chdir(sys.c_str()) != 0) { fprintf(stderr, "pbxjs: can't change to %s\n", sys.c_str()); return 2; }
   if(getcwd(b, sizeof b)) sys = b;
   if(sys.empty() || (sys.back() != '/' && sys.back() != '\\')) sys += SEP;
#ifdef _WIN32
   if(dos.empty()) dos = sys;
#else
   if(dos.empty()) dos = "C:\\PB\\";
   { std::string d = dos; if(d.back() == '\\') d.pop_back(); pbx_map_dir(d.c_str(), sys.c_str()); }
#endif
   if(dos.back() != '\\') dos += '\\';

   try
   {
      static NoConsole console;
      pbx_set_data_dir(dos.c_str());
      pbx_session_console = &console;
      strcpy(syspath, dos.c_str());
      pbx_fatal_throws = true;
      pbx_own_msgtmp();
      node_number = 0;
      readconfig();
      pbx_session_start(dos.c_str(), 0);
      strcpy(user.name, cfg.sysopname);
      pbx_js_background = true;
      int wait = 5, rc;
      for(;;)
      {
         time_t t0 = time(nullptr);
         rc = pbx_js_run(script.c_str());
         if(!again) break;
         wait = time(nullptr) - t0 > 60 ? 5 : std::min(60, wait * 2);
         std::this_thread::sleep_for(std::chrono::seconds(wait));
      }
      pbx_session_end();
      return rc;
   }
   catch(PbxExit& e)           { return e.level; }
   catch(std::exception& e)    { fprintf(stderr, "pbxjs: %s\n", e.what()); return 1; }
}
