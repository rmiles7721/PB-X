/*
 * pbx_netaddr.hpp - PB-X: network addresses as text, IPv4 and IPv6
 *
 *   pbx_split_host()   "host", "host:23", "2001:db8::5", "[2001:db8::5]:23"
 *   pbx_ip_group()     what limits and bans count as one caller: an IPv4 address,
 *                      or the first half of an IPv6 one ("2001:db8:1:2::/64", as
 *                      ALLOWLIST.TXT and DENYLIST.TXT take it).  One home has a
 *                      whole /64 and its computers change their addresses in it
 */
#pragma once
#include <cstdio>
#include <cstdlib>
#include <string>

/* port stays as it is when the text has none */
inline void pbx_split_host(const std::string& text, std::string& host, int& port)
{
   host = text;
   if(!host.empty() && host[0] == '[')
   {
      size_t e = host.find(']');
      if(e == std::string::npos) return;
      if(e + 2 < host.size() && host[e + 1] == ':') port = atoi(host.c_str() + e + 2);
      host = host.substr(1, e - 1);
      return;
   }
   size_t c = host.find(':');
   if(c != std::string::npos && host.find(':', c + 1) == std::string::npos) { port = atoi(host.c_str() + c + 1); host.resize(c); }
}

/* an address for a "host:port" text: IPv6 gets its [ ] */
inline std::string pbx_host_text(const std::string& host) { return host.find(':') == std::string::npos ? host : "[" + host + "]"; }

inline std::string pbx_ip_group(const std::string& ip)
{
   if(ip.find(':') == std::string::npos || ip.find('.') != std::string::npos || ip == "::1") return ip;
   /* the first four groups, with what :: stands for filled in */
   unsigned g[8] = { 0 };
   size_t dbl = ip.find("::");
   auto groups = [](const std::string& s, unsigned *to, int most) {
      int n = 0;
      for(size_t i = 0; i < s.size() && n < most; )
      {
         size_t e = s.find(':', i); if(e == std::string::npos) e = s.size();
         to[n++] = unsigned(strtoul(s.substr(i, e - i).c_str(), nullptr, 16)) & 0xFFFF;
         i = e + 1;
      }
      return n;
   };
   groups(ip.substr(0, dbl), g, 8);
   if(dbl != std::string::npos)
   {
      unsigned t[8] = { 0 };
      int n = groups(ip.substr(dbl + 2), t, 8);
      for(int i = 0; i < n; i++) g[8 - n + i] = t[i];
   }
   if((g[0] & 0xFFC0) == 0xFE80 || (g[0] & 0xFE00) == 0xFC00) return ip;      /* the home network: each computer by itself */
   char b[40];
   snprintf(b, sizeof b, "%x:%x:%x:%x::/64", g[0], g[1], g[2], g[3]);
   return b;
}
