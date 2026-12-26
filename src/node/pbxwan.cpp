/*
 * pbxwan.cpp - PB-X: this computer's addresses (see pbxwan.hpp)
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#ifdef _WIN32
#  ifndef _WIN32_WINNT
#    define _WIN32_WINNT 0x0600
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <iphlpapi.h>
#else
#  include <arpa/inet.h>
#  include <ifaddrs.h>
#  include <net/if.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#endif
#include "pbxwan.hpp"
#include "netconn.hpp"
#include "pbx_netaddr.hpp"
#include "pbx_settings.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <chrono>

static void
addAddress(std::vector<NetAddress>& v, const std::string& adapter, const struct sockaddr *sa, bool temporary)
{
   char b[80] = "";
   NetAddress a;
   a.adapter = adapter;
   if(sa->sa_family == AF_INET) inet_ntop(AF_INET, (void *)&((const struct sockaddr_in *)sa)->sin_addr, b, sizeof b);
   else if(sa->sa_family == AF_INET6) { a.v6 = true; inet_ntop(AF_INET6, (void *)&((const struct sockaddr_in6 *)sa)->sin6_addr, b, sizeof b); }
   if(!b[0]) return;
   a.ip = b;
   a.temporary = temporary;
   a.local = a.v6 ? a.ip.compare(0, 4, "fe80") == 0 : a.ip.compare(0, 8, "169.254.") == 0;
   v.push_back(a);
}

std::vector<NetAddress>
net_addresses()
{
   std::vector<NetAddress> v;
#ifdef _WIN32
   netconn_startup();
   ULONG size = 20000;
   std::vector<char> buf;
   ULONG rc = ERROR_BUFFER_OVERFLOW;
   for(int i = 0; i < 4 && rc == ERROR_BUFFER_OVERFLOW; i++)
   {
      buf.resize(size);
      rc = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, NULL,
                                (IP_ADAPTER_ADDRESSES *)&buf[0], &size);
   }
   if(rc != NO_ERROR) return v;
   for(IP_ADAPTER_ADDRESSES *a = (IP_ADAPTER_ADDRESSES *)&buf[0]; a; a = a->Next)
   {
      if(a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
      char name[80] = "";
      WideCharToMultiByte(437, 0, a->FriendlyName, -1, name, sizeof name - 1, NULL, NULL);
      for(IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress; u; u = u->Next)
      {
         if(u->DadState != IpDadStatePreferred && u->DadState != IpDadStateDeprecated) continue;
         addAddress(v, name, u->Address.lpSockaddr, u->SuffixOrigin == IpSuffixOriginRandom);
      }
   }
#else
   /* /proc/net/if_inet6: address index prefix scope flags name; flag 1 = temporary */
   std::map<std::string, int> flags;
   if(FILE *f = fopen("/proc/net/if_inet6", "r"))
   {
      char hex[40], name[40]; unsigned idx, pre, scope, fl;
      while(fscanf(f, "%39s %x %x %x %x %39s", hex, &idx, &pre, &scope, &fl, name) == 6) flags[hex] = int(fl);
      fclose(f);
   }
   struct ifaddrs *list = nullptr;
   if(getifaddrs(&list) != 0) return v;
   for(struct ifaddrs *a = list; a; a = a->ifa_next)
   {
      if(!a->ifa_addr || !(a->ifa_flags & IFF_UP) || (a->ifa_flags & IFF_LOOPBACK)) continue;
      bool temp = false;
      if(a->ifa_addr->sa_family == AF_INET6)
      {
         const unsigned char *p = ((struct sockaddr_in6 *)a->ifa_addr)->sin6_addr.s6_addr;
         char hex[40];
         for(int i = 0; i < 16; i++) snprintf(hex + i * 2, 3, "%02x", p[i]);
         temp = (flags[hex] & 1) != 0;
      }
      addAddress(v, a->ifa_name, a->ifa_addr, temp);
   }
   freeifaddrs(list);
#endif
   /* an adapter's addresses together: IPv4, IPv6, temporary ones, fe80:: last */
   std::vector<std::string> order;
   for(auto& a : v) if(std::find(order.begin(), order.end(), a.adapter) == order.end()) order.push_back(a.adapter);
   auto rank = [&](const NetAddress& a) {
      return long(std::find(order.begin(), order.end(), a.adapter) - order.begin()) * 10 + (a.v6 ? 4 : 0) + (a.temporary ? 1 : 0) + (a.local ? 2 : 0); };
   std::stable_sort(v.begin(), v.end(), [&](const NetAddress& a, const NetAddress& b) { return rank(a) < rank(b); });
   return v;
}

/* never freed: the thread may still be asking when pbxd ends */
struct Wan
{
   std::mutex mx;
   WanState   st;
   bool       now = true;
   std::vector<std::string> log;
   std::string sysDir;
};
static Wan& W() { static Wan *w = new Wan; return *w; }

/* what the page says, when it is an address of that kind */
static bool
ask(const std::string& url, int family, std::string& ip, std::string& err)
{
   ip.clear(); err.clear();
   std::string u = url;
   bool tls = u.compare(0, 8, "https://") == 0;
   if(tls) u.erase(0, 8);
   else if(u.compare(0, 7, "http://") == 0) u.erase(0, 7);
   size_t slash = u.find('/');
   std::string path = slash == std::string::npos ? "/" : u.substr(slash), at = u.substr(0, slash), host;
   int port = tls ? 443 : 80;
   pbx_split_host(at, host, port);
   if(host.empty()) { err = "not asked (no address in PBX.INI)"; return false; }
   NetConn c;
   if(!c.open(host, port, tls, 15)) { err = c.error(); return false; }
   if(!c.writeAll("GET " + path + " HTTP/1.0\r\nHost: " + at + "\r\nUser-Agent: PB-X\r\nConnection: close\r\n\r\n")) { err = c.error(); return false; }
   std::string all;
   c.readAll(all);                                     /* until the other side hangs up */
   size_t b = all.find("\r\n\r\n");
   std::string l = b == std::string::npos ? "" : all.substr(b + 4);
   while(!l.empty() && isspace((unsigned char)l.back())) l.pop_back();
   while(!l.empty() && isspace((unsigned char)l.front())) l.erase(0, 1);
   unsigned char bin[16];
   if(!l.empty() && l.size() < 60 && inet_pton(family, l.c_str(), bin) == 1) { ip = l; return true; }
   err = host + " gave no address";
   return false;
}

static void
loop()
{
   Wan& w = W();
   for(;;)
   {
      PbxSettings s;
      s.load(w.sysDir.c_str());
      const int minutes = std::max(0, atoi(s.get("Network", "WanMinutes", "30").c_str()));
      bool go;
      {
         std::lock_guard<std::mutex> l(w.mx);
         w.st.minutes = minutes;
         go = minutes > 0 && (w.now || time(nullptr) - w.st.checked >= minutes * 60);
         w.now = false;
         w.st.busy = go;
      }
      if(go)
      {
         std::string ip4, ip6, e4, e6;
         ask(s.get("Network", "WanIPv4", "https://api.ipify.org"), AF_INET, ip4, e4);
         ask(s.get("Network", "WanIPv6", "https://api6.ipify.org"), AF_INET6, ip6, e6);
         std::lock_guard<std::mutex> l(w.mx);
         auto changed = [&](const char *what, const std::string& was, const std::string& is) {
            if(!is.empty() && is != was) w.log.push_back(std::string(what) + " address outside: " + is + (was.empty() ? "" : " (was " + was + ")")); };
         changed("IPv4", w.st.ip4, ip4);
         changed("IPv6", w.st.ip6, ip6);
         w.st.ip4 = ip4; w.st.ip6 = ip6; w.st.err4 = e4; w.st.err6 = e6;
         w.st.checked = time(nullptr);
         w.st.busy = false;
      }
      for(int i = 0; i < 20; i++)
      {
         std::this_thread::sleep_for(std::chrono::milliseconds(500));
         std::lock_guard<std::mutex> l(w.mx);
         if(w.now) break;
      }
   }
}

void
wan_start(const std::string& sysDir)
{
   netconn_startup();
   W().sysDir = sysDir;
   std::thread([] { try { loop(); } catch(...) {} }).detach();
}
void wan_check_now() { std::lock_guard<std::mutex> l(W().mx); W().now = true; }
WanState wan_state() { std::lock_guard<std::mutex> l(W().mx); return W().st; }
std::vector<std::string> wan_take_log() { std::lock_guard<std::mutex> l(W().mx); std::vector<std::string> v; v.swap(W().log); return v; }
