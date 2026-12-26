/*
 * qwkmenu.cpp - PB-X add-on: QWK mail packets for callers (menu function 98)
 *
 *   QWKMENU download    the new messages of the caller's areas (the combined /
 *                       new scan selection) as <BBSID>.QWK
 *   QWKMENU upload      a reply packet, <BBSID>.REP
 *
 * The packets are in qwkcaller.cpp; the words are the board's own prompts 759-764.
 * QWK.PEX, ProBoard's own, stays as it is.
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "../common/addontext.hpp"
#include "qwkcaller.hpp"
#include <sys/stat.h>
#ifdef _WIN32
#  include <direct.h>
#  include <io.h>
#else
#  include <dirent.h>
#  include <unistd.h>
#endif

enum { P_SCAN = 759, P_NOTHING, P_READY, P_SET_READ, P_NO_REP, P_POSTED };
static S config(const char *w) { char b[300]; H->config(w, b, sizeof b); return b; }

static std::vector<S>
files(const S& dir)
{
   std::vector<S> v;
#ifdef _WIN32
   struct _finddata_t d;
   intptr_t h = _findfirst((dir + "*.*").c_str(), &d);
   if(h != -1) { do if(!(d.attrib & _A_SUBDIR)) v.push_back(d.name); while(!_findnext(h, &d)); _findclose(h); }
#else
   if(DIR *d = opendir(dir.c_str())) { while(struct dirent *e = readdir(d)) if(e->d_name[0] != '.') v.push_back(e->d_name); closedir(d); }
#endif
   return v;
}

/* the node's own folder for packets, emptied; dos = as ProBoard names it */
static void
work_dir(S& dos, S& host)
{
   dos = config("nodedir") + "QWK\\";
   host = S(H->sys_dir) + "NODE" + std::to_string(H->node) + ADDON_SEP;
#ifdef _WIN32
   _mkdir(host.c_str()); host += "QWK\\"; _mkdir(host.c_str());
#else
   mkdir(host.c_str(), 0755); host += "QWK/"; mkdir(host.c_str(), 0755);
#endif
   for(auto& n : files(host)) remove((host + n).c_str());
}

static int
download()
{
   S dos, host, id = config("qwkid");
   work_dir(dos, host);
   S zip = host + id + ".QWK";
   PbxQwkMade made;
   H->write("\r\n");
   int r = qwk_make(H, zip, made, [](const S& nm, long here) { addon_prompt(P_SCAN, { nm, std::to_string(here) }); H->write(""); });
   if(!r) { addon_prompt(P_NOTHING); addon_prompt(PROMPT_PRESS_ENTER); return 0; }
   if(r < 0) return 1;
   addon_prompt(P_READY, { std::to_string(made.total), std::to_string(made.mine), id + ".QWK" });
   H->run_function(32, ("/F=" + dos + id + ".QWK /T /I /N /D").c_str());
   addon_prompt(P_SET_READ);
   if(H->ask(1) == 1) qwk_mark(H, made);
   remove(zip.c_str());
   return 0;
}

static int
upload()
{
   S dos, host, id = config("qwkid");
   work_dir(dos, host);
   H->run_function(33, (dos + " /D /N").c_str());
   long posted = 0, refused = 0;
   bool any = false;
   for(auto& n : files(host)) { if(qwk_take(H, host + n, posted, refused) > 0) any = true; remove((host + n).c_str()); }
   if(!any) { addon_prompt(P_NO_REP, { id }); return 0; }
   addon_prompt(P_POSTED, { std::to_string(posted), std::to_string(refused) });
   return 0;
}

static int PBX_ADDON_CALL
a_run(const char *args)
{
   S d = lower(trim(args ? args : ""));
   if(!H->write) return 1;
   try
   {
      if(d.compare(0, 6, "upload") == 0) return upload();
      if(d.empty() || d.compare(0, 8, "download") == 0) return download();
   }
   catch(...) { addon_log("QWKMENU: out of memory"); return 1; }
   addon_log("QWKMENU: \"" + d.substr(0, 40) + "\" is not download or upload");
   return 1;
}
static int PBX_ADDON_CALL a_load(const PbxHost *h) { ADDON_NEEDS_NEW("QWKMENU") H = h; return 0; }
static const PbxAddon g_addon = { PBX_ADDON_API, sizeof(PbxAddon), "QWKMENU", "1.0", "QWK mail packets for callers (function 98)", a_load, NULL, NULL, NULL, NULL, a_run };
extern "C" PBX_ADDON_EXPORT const PbxAddon * PBX_ADDON_CALL pbx_addon_entry(void) { return &g_addon; }
