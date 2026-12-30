/*
 * pbxmrc.hpp - PB-X: the board's one connection to a Multi Relay Chat hub.
 *
 * pbxd keeps it (PBX.INI [MRC]); the nodes in the chat (menu function 92,
 * src/bbs/pbx_mrc.cpp) talk to pbxd over 127.0.0.1:LocalPort.  Hub packets
 * go to every one of them; theirs go to the hub with this board's name.
 */
#pragma once
#include <string>
#include <vector>
void mrc_start(const std::string& sysDir);
void mrc_stop();
std::vector<std::string> mrc_take_log();

/* How long to wait before calling the hub again.  Each try that fails, and each
   connection that ends within STEADY seconds, doubles the wait: the hub may
   be refusing us, and other programs here can share our Internet address. */
struct MrcRetry
{
   enum { FIRST = 5, LONGEST = 900, STEADY = 600 };
   int next = FIRST;
   int failed() { int w = next; next = next * 2 > LONGEST ? int(LONGEST) : next * 2; return w; }
   int ended(long long lasted) { if(lasted >= STEADY) next = FIRST; return failed(); }
};
