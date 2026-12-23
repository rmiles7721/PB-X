/*
 * pbx_rlogin.cpp - PB-X: rlogin callers go straight to the game or app they
 * ask for (sysop 2026-12-23), as Synchronet / DoorParty do: the rlogin
 * terminal field is "xtrn=CODE" (anything after a '/' is the speed).
 *
 * Nothing to set up: xtrn= names a menu item or a menu (below).
 * docs/RLOGIN-DOORS.md.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <string>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_lang.hpp"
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

/* xtrn=TARGET (sysop 2026-12-23: PB-X holds no code list):
     <MENU>_<KEY>  the item with that hotkey in that menu (the codes the
                   JavaScript xtrn_area gives, e.g. doors_l), run with the
                   caller's access; the call ends when it returns
     <MENU>        start in that menu (no login sequence)
   no code, an unknown one or no access: the call ends (logged) */
static std::string g_startMenu;

static bool readItem(const std::string& menu, int key, _MenuItem& out)
{
   std::string dir = cfg.mnupath;
   if(!dir.empty() && dir.back() != '\\') dir += '\\';
   std::string pbm = pbx_menu_file(dir.c_str(), menu.c_str());
   File f;
   if(!f.open(pbm.c_str(), fmode_read)) return false;
   if(key < 0) { f.close(); return true; }                 /* the menu exists */
   _MenuFile mf;
   if(f.read(&mf, sizeof mf) != sizeof mf) return false;
   _MenuItem it;
   while(f.read(&it, sizeof it) == sizeof it)
      if(it.function && tolower(it.hotKey) == tolower(key)) { out = it; return true; }
   return false;
}

bool pbx_rlogin_run_door()
{
   std::string code = doorCode();
   if(code.empty())
   {
      LOG("rlogin: no xtrn= in the terminal field - call ended");
      return true;
   }
   _MenuItem it;
   size_t us = code.rfind('_');
   if(us != std::string::npos && us + 2 == code.size() && readItem(code.substr(0, us), (unsigned char)code[us + 1], it))
   {
      if(!check_access(it.access.minLevel, it.access.flags, it.access.flagsNot))
      {
         LOG("rlogin: xtrn=%s - no access, call ended", code.c_str());
         return true;
      }
      if(it.function >= num_menufunctions || !menufunctions[it.function]) { LOG("rlogin: xtrn=%s - function %d unknown", code.c_str(), int(it.function)); return true; }
      it.data[sizeof it.data - 1] = 0;
      LOG(1, "rlogin: xtrn=%s (function %d %s)", code.c_str(), int(it.function), it.data);
      menufunctions[it.function](it.data);
      return true;
   }
   if(readItem(code, -1, it))
   {
      LOG(1, "rlogin: xtrn=%s (menu)", code.c_str());
      g_startMenu = code;
      for(char& c : g_startMenu) c = char(toupper((unsigned char)c));
      return false;                        /* the caller starts in that menu */
   }
   LOG("rlogin: xtrn=%s - no such door or menu, call ended", code.c_str());
   return true;
}

const char *pbx_rlogin_start_menu()
{
   if(!pbx_rlogin_session() || g_startMenu.empty()) return "TOP";
   return g_startMenu.c_str();
}
