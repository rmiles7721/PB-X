/*
 * pbxwan.hpp - PB-X: this computer's addresses for the monitor's Network page
 *
 * The internal ones come from the network adapters.  The WAN ones (what the
 * internet sees; behind a router the computer doesn't know them) are asked from
 * a web page that answers with the caller's address: PBX.INI [Network].
 */
#pragma once
#include <ctime>
#include <string>
#include <vector>

struct NetAddress
{
   std::string adapter, ip;
   bool v6 = false;
   bool temporary = false;        /* IPv6 privacy address: for outgoing calls, changes */
   bool local = false;            /* fe80:: and 169.254.x: this network only */
};
struct WanState
{
   std::string ip4, ip6;          /* "" = none */
   std::string err4, err6;        /* why not */
   time_t checked = 0;            /* 0 = not yet */
   bool   busy = false;
   int    minutes = 30;           /* 0 = off */
};

std::vector<NetAddress> net_addresses();

void wan_start(const std::string& sysDir);
void wan_check_now();
WanState wan_state();
std::vector<std::string> wan_take_log();
