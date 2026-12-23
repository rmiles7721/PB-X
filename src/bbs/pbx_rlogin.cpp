/*
 * pbx_rlogin.cpp - PB-X: rlogin callers go straight to the game or app they
 * ask for (sysop 2026-12-23), as Synchronet / DoorParty do: the rlogin
 * terminal field is "xtrn=CODE" (anything after a '/' is the speed).
 *
 * PBX.INI
 *   [RLogin Door 1] .. [RLogin Door 20]
 *   Code = LORD   Function = 7   Data = *J C:\BBS\doors\lord\start.bat *#
 *   [RLogin]
 *   Menu = <menu>                      the first menu for rlogin callers with no
 *                                      code (empty: TOP)
 * pbxcfg: Shift-F7 PB-X Settings -> RLogin doors.  docs/RLOGIN-DOORS.md.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <string>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_settings.hpp"
#include "pbx_rlogin.hpp"

extern void (*menufunctions[])(char *);
extern int num_menufunctions;

bool pbx_rlogin_session()
{
   return pbx_session_console && !strcmp(pbx_session_console->protocol(), "rlogin");
}

static std::string lowerS(std::string s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }

/* the door code in the terminal field, or "" */
static std::string doorCode()
{
   if(!pbx_session_console) return "";
   std::string t = pbx_session_console->rloginTerminal();
   size_t sl = t.find('/');
   if(sl != std::string::npos) t.resize(sl);
   std::string l = lowerS(t);
   if(l.compare(0, 5, "xtrn=") != 0) return "";
   std::string c = t.substr(5);
   while(!c.empty() && c.back() == ' ') c.pop_back();
   return c;
}

bool pbx_rlogin_run_door()
{
   std::string code = doorCode();
   if(code.empty()) return false;
   PbxSettings st;
   st.load(syspath);
   int fn = -1;
   std::string data;
   for(int i = 1; i <= 20 && fn < 0; i++)
   {
      std::string sec = "RLogin Door " + std::to_string(i);
      if(lowerS(st.get(sec.c_str(), "Code")) != lowerS(code)) continue;
      fn = atoi(st.get(sec.c_str(), "Function", "7").c_str());
      data = st.get(sec.c_str(), "Data");
   }
   if(fn < 0)
   {
      LOG("rlogin: no door \"%s\" in [RLogin Door n]", code.c_str());
      return true;                         /* asked for one we don't have: hang up */
   }
   if(fn <= 0 || fn >= num_menufunctions || !menufunctions[fn])
   {
      LOG("rlogin: door \"%s\": function %d unknown", code.c_str(), fn);
      return true;
   }
   LOG(1, "rlogin: door %s (function %d %s)", code.c_str(), fn, data.c_str());
   char buf[256];
   strncpy(buf, data.c_str(), sizeof buf - 1);
   buf[sizeof buf - 1] = 0;
   menufunctions[fn](buf);
   return true;
}

const char *pbx_rlogin_start_menu()
{
   static std::string m;
   if(!pbx_rlogin_session()) return "TOP";
   PbxSettings st;
   st.load(syspath);
   m = st.get("RLogin", "Menu");
   return m.empty() ? "TOP" : m.c_str();
}
