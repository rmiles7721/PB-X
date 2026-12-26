/*
 * doorparty.cpp - PB-X add-on: the DoorParty door network (menu function 87)
 *
 *   data: [door code] (sent as the rlogin terminal type; empty = DoorParty's menu)
 *       PBX.INI [DoorParty] Username, Password, BbsTag (from DoorParty),
 *       Host (dp.throwbackbbs.com), SshPort (2022), RloginPort (513),
 *       CallerPassword: DoorParty keeps the first password it gets for each
 *       caller and refuses another one later.  Set it to what the board
 *       always sent (Mystic: /PASS=); empty = the caller's name
 *       The BBS logs in to DoorParty's SSH server and tunnels an rlogin
 *       connection through it (as DoorParty's own connector does):
 *       <0>caller password<0>[BbsTag]user<0>term<0>.
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "../common/addontext.hpp"
#include "sshtunnel.hpp"
#include <ctime>

static int
doorparty(const char *data)
{
   std::string term = data ? data : "";
   while(!term.empty() && term[0] == ' ') term.erase(0, 1);
   while(!term.empty() && term.back() == ' ') term.pop_back();
   std::string user_ = addon_setting("DoorParty", "Username"), pass = addon_setting("DoorParty", "Password"), tag = addon_setting("DoorParty", "BbsTag");
   std::string host = addon_setting("DoorParty", "Host", "dp.throwbackbbs.com");
   int sshPort = atoi(addon_setting("DoorParty", "SshPort", "2022").c_str());
   int rlPort = atoi(addon_setting("DoorParty", "RloginPort", "513").c_str());
   if(user_.empty() || pass.empty() || tag.empty())
   {
      addon_log("DoorParty: PBX.INI [DoorParty] Username / Password / BbsTag is missing");
      addon_prompt(PROMPT_NET_NOT_SET_UP, { "DoorParty" }); addon_prompt(PROMPT_PRESS_ENTER);
      return 1;
   }
   addon_prompt(PROMPT_NET_CONNECTING, { "DoorParty" });
   H->write("");

   std::string err;
   PbxSshTunnel *t = pbx_ssh_tunnel_open(host, sshPort, user_, pass, host, rlPort, err);   /* to DoorParty's rlogin server, through the tunnel */
   if(!t)
   {
      addon_log("DoorParty: " + err);
      addon_prompt(PROMPT_NET_FAILED); addon_prompt(PROMPT_PRESS_ENTER);
      return 1;
   }
   char me[80] = "";
   H->user_text("name", me, sizeof me);
   std::string name = me;
   for(char& ch2 : name) if(ch2 == ' ') ch2 = '_';
   std::string hs;
   std::string cpw = addon_setting("DoorParty", "CallerPassword");
   hs += char(0); hs += cpw.empty() ? name : cpw;
   hs += char(0); hs += "[" + tag + "]" + name;
   hs += char(0); hs += term.empty() ? "ansi" : term;
   hs += char(0);
   pbx_ssh_tunnel_write(t, hs.data(), hs.size());
   addon_log("DoorParty" + (term.empty() ? S() : ": " + term));

   time_t start = time(NULL);
   for(;;)
   {
      char k[256];
      int m = H->link_read(k, sizeof k, 0);
      if(m < 0 || (m > 0 && !pbx_ssh_tunnel_write(t, k, size_t(m)))) break;
      char b[4096];
      int n = pbx_ssh_tunnel_read(t, b, sizeof b, 20);
      if(n < 0) break;
      if(n > 0 && H->link_write(b, n) < 0) break;
   }
   pbx_ssh_tunnel_close(t);
   addon_log("DoorParty ended after " + std::to_string(long(time(NULL) - start) / 60) + " minutes");
   addon_prompt(PROMPT_NET_CLOSED);
   return 0;
}

static int PBX_ADDON_CALL
a_run(const char *args)
{
   if(!H->write) return 1;
   try { return doorparty(args); }
   catch(...) { addon_log("DOORPARTY: ended by an error"); return 1; }
}
static int PBX_ADDON_CALL a_load(const PbxHost *h) { ADDON_NEEDS_NEW("DOORPARTY") H = h; return 0; }
static const PbxAddon g_addon = { PBX_ADDON_API, sizeof(PbxAddon), "DOORPARTY", "1.0", "DoorParty door network (function 87)", a_load, NULL, NULL, NULL, NULL, a_run };
extern "C" PBX_ADDON_EXPORT const PbxAddon * PBX_ADDON_CALL pbx_addon_entry(void) { return &g_addon; }
