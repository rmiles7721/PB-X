/*
 * pbxmsp.cpp - PB-X: instant messages between BBSes (see pbxmsp.hpp)
 *
 * A message for someone who is on goes to DATA\NODEMSG\<node>.TXT and is
 * shown at that caller's next menu.  Callers write with menu function 93.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "pbxmsp.hpp"
#include "pbx_public.hpp"
#include "pbx_settings.hpp"
#include "pbx_netaddr.hpp"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#define closesock closesocket
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#define closesock close
#endif

namespace {
std::mutex g_mx;
std::vector<std::string> g_log;
std::vector<MspUser> g_users;
std::atomic<bool> g_stop{ false };
std::thread g_thread;
std::string g_data, g_bbs;

void say(const char *fmt, ...)
{
   char b[600];
   va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
   std::lock_guard<std::mutex> l(g_mx);
   g_log.push_back(b);
}
std::string clean(const std::string& s, size_t max)
{
   std::string o;
   for(char c : s) { if((unsigned char)c >= 32 && c != 127) o += c; else if(c == '\n' || c == '\t') o += ' '; if(o.size() >= max) break; }
   return o;
}
/* as Synchronet's systat service: the instant-message programs read these columns */
std::string activeUsers()
{
   std::lock_guard<std::mutex> l(g_mx);
   char b[200];
   std::string o;
   if(g_users.empty()) return "\r\nNo active users.\r\n";
   snprintf(b, sizeof b, "%-25.25s %-31.31s %8s %3s\r\n", "User", "Action", "Time", "Nod"); o += b;
   o += std::string(25, '-') + " " + std::string(31, '-') + " " + std::string(8, '-') + " ---\r\n";
   time_t now = time(nullptr);
   for(const MspUser& u : g_users)
   {
      long s = u.since ? long(now - u.since) : 0;
      snprintf(b, sizeof b, "%-25.25s %-31.31s %2ld:%02ld:%02ld %3d\r\n", u.name.c_str(), u.action.c_str(), s / 3600, s / 60 % 60, s % 60, u.node);
      o += b;
   }
   return o;
}

/* the answer to one message: "+..." or "-..." */
std::string message(const std::string& in, const std::string& peer)
{
   if(in.empty() || in[0] != 'B') return std::string("-Message Send Protocol 2 only") + '\0';
   std::vector<std::string> p;
   size_t a = 1;
   while(p.size() < 7) { size_t e = in.find('\0', a); if(e == std::string::npos) break; p.push_back(in.substr(a, e - a)); a = e + 1; }
   if(p.size() < 3) return std::string("-Message cut short") + '\0';
   p.resize(7);
   static std::map<std::string, std::vector<time_t>> seen;        /* 6 a minute from one address */
   time_t now = time(nullptr);
   if(seen.size() > 500) seen.clear();
   std::vector<time_t>& t = seen[pbx_ip_group(peer)];
   while(!t.empty() && now - t.front() > 60) t.erase(t.begin());
   if(t.size() >= 6) return std::string("-Too many messages, wait a minute") + '\0';
   t.push_back(now);

   std::string to = clean(p[0], 40), from = clean(p[3], 35), text = clean(p[2], 400);
   for(char& c : to) if(c == '.' || c == '_') c = ' ';
   if(from.empty()) from = "?";
   /* the signature says name@bbs; the address it came from is what is sure */
   std::string at = clean(p[6], 60);
   size_t sg = at.rfind('@');
   at = (sg == std::string::npos ? std::string() : at.substr(sg + 1) + " ") + peer;
   int node = atoi(p[1].c_str()), hit = 0;
   std::lock_guard<std::mutex> l(g_mx);
   for(const MspUser& u : g_users)
   {
      std::string n = u.name;
      for(char& c : n) if(c == '.' || c == '_') c = ' ';
      if(!to.empty() && u.name == PBX_NO_HANDLE) continue;            /* only by node */
      if(to.empty() ? u.node != node : strcasecmp(n.c_str(), to.c_str()) != 0) continue;
      std::string fn = g_data + "NODEMSG/" + std::to_string(u.node) + ".TXT";
      if(FILE *f = fopen(fn.c_str(), "ab"))
      {
         fprintf(f, "M\t%s\t%s\t%s\n", from.c_str(), at.c_str(), text.c_str());
         fclose(f);
         hit++;
      }
   }
   char b[300];
   snprintf(b, sizeof b, "Message from %s at %s to %s: %s", from.c_str(), at.c_str(), to.c_str(), hit ? "delivered" : "not on");
   g_log.push_back(b);
   return (hit ? std::string("+Message delivered") : std::string("-That user isn't on")) + '\0';
}

int openPort(int family, int type, int port)
{
   int s = int(socket(family, type, 0));
   if(s < 0) return -1;
   struct sockaddr_storage a;
   memset(&a, 0, sizeof a);
   if(family == AF_INET6) { auto *p = (struct sockaddr_in6 *)&a; p->sin6_family = AF_INET6; p->sin6_port = htons((unsigned short)port); }
   else { auto *p = (struct sockaddr_in *)&a; p->sin_family = AF_INET; p->sin_port = htons((unsigned short)port); }
#ifdef _WIN32
   SetHandleInformation((HANDLE)(intptr_t)s, HANDLE_FLAG_INHERIT, 0);
#else
   int one = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
   fcntl(s, F_SETFD, FD_CLOEXEC);
#endif
   if(family == AF_INET6) { int only = 1; setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&only, sizeof only); }
   if(bind(s, (struct sockaddr *)&a, family == AF_INET6 ? sizeof(struct sockaddr_in6) : sizeof(struct sockaddr_in)) != 0 || (type == SOCK_STREAM && listen(s, 8) != 0))
   {
      say("MSP: port %d (%s, %s) can't be opened", port, type == SOCK_STREAM ? "TCP" : "UDP", family == AF_INET6 ? "IPv6" : "IPv4");
      closesock(s);
      return -1;
   }
   return s;
}
std::string addressOf(const struct sockaddr_storage& a, socklen_t n)
{
   char b[80] = "";
   if(getnameinfo((const struct sockaddr *)&a, n, b, sizeof b, nullptr, 0, NI_NUMERICHOST)) return "?";
   std::string s = b;
   size_t z = s.find('%');                                      /* fe80::1%4 */
   if(z != std::string::npos) s.resize(z);
   return s;
}
struct Con { int s; std::string in, peer; time_t at; };

void run(int mspPort, int sysPort)
{
   /* even: TCP, odd: UDP; i % 4 > 1: active users; from 4 on: IPv6 */
   int s[8];
   for(int i = 0; i < 8; i++) s[i] = openPort(i < 4 ? AF_INET : AF_INET6, i % 2 ? SOCK_DGRAM : SOCK_STREAM, i % 4 > 1 ? sysPort : mspPort);
   std::vector<Con> cons;
   std::map<std::string, std::pair<time_t, int>> udp;             /* answers to one address a minute (it may be forged) */
   while(!g_stop)
   {
      fd_set r; FD_ZERO(&r); int top = -1;
      for(int x : s) if(x >= 0) { FD_SET((unsigned)x, &r); if(x > top) top = x; }
      for(Con& c : cons) { FD_SET((unsigned)c.s, &r); if(c.s > top) top = c.s; }
      if(top < 0) return;
      struct timeval tv = { 0, 300000 };
      int n = select(top + 1, &r, nullptr, nullptr, &tv);
      time_t now = time(nullptr);
      auto end = [](Con& c, const std::string& a) { if(!a.empty()) send(c.s, a.data(), int(a.size()), 0); shutdown(c.s, 1); closesock(c.s); c.s = -1; };
      if(n > 0)
      {
         for(Con& c : cons)
         {
            if(!FD_ISSET((unsigned)c.s, &r)) continue;
            char b[2048];
            int k = int(recv(c.s, b, sizeof b, 0));
            if(k > 0) c.in.append(b, size_t(k));
            int zeros = 0;
            for(char ch : c.in) if(!ch) zeros++;
            if(zeros >= 7 || (k <= 0 && !c.in.empty()) || c.in.size() > 4096) end(c, message(c.in, c.peer));
            else if(k <= 0) end(c, "");
         }
         for(int i = 0; i < 8; i++)
         {
            if(s[i] < 0 || !FD_ISSET((unsigned)s[i], &r)) continue;
            struct sockaddr_storage a; socklen_t al = sizeof a;
            if(i % 2 == 0)
            {
               int c = int(accept(s[i], (struct sockaddr *)&a, &al));
               if(c < 0) continue;
#ifdef _WIN32
               SetHandleInformation((HANDLE)(intptr_t)c, HANDLE_FLAG_INHERIT, 0);
#else
               fcntl(c, F_SETFD, FD_CLOEXEC);
#endif
               Con k{ c, "", addressOf(a, al), now };
               if(i % 4 == 2) end(k, activeUsers());
               else if(cons.size() >= 20) end(k, "");
               else cons.push_back(k);
            }
            else
            {
               char b[2048];
               int k = int(recvfrom(s[i], b, sizeof b, 0, (struct sockaddr *)&a, &al));
               if(k < 0) continue;
               std::string from = addressOf(a, al);
               if(udp.size() > 500) udp.clear();
               auto& q = udp[pbx_ip_group(from)];
               if(now - q.first > 60) q = { now, 0 };
               if(++q.second > 10) continue;
               std::string o = i % 4 == 3 ? activeUsers() : message(std::string(b, size_t(k)), from);
               if(o.size() > 1200) o.resize(1200);
               sendto(s[i], o.data(), int(o.size()), 0, (struct sockaddr *)&a, al);
            }
         }
      }
      for(Con& c : cons) if(c.s >= 0 && now - c.at > 15) end(c, "");
      for(size_t i = 0; i < cons.size(); ) if(cons[i].s < 0) cons.erase(cons.begin() + long(i)); else i++;
   }
   for(Con& c : cons) closesock(c.s);
   for(int x : s) if(x >= 0) closesock(x);
}
}

std::vector<std::string> msp_take_log() { std::lock_guard<std::mutex> l(g_mx); std::vector<std::string> v; v.swap(g_log); return v; }
void msp_users(const std::vector<MspUser>& v) { std::lock_guard<std::mutex> l(g_mx); g_users = v; }

void msp_start(const std::string& sysDir, const std::string& dataDir)
{
   PbxSettings st;
   st.load(sysDir.c_str());
   std::string on = st.get("MSP", "Enabled");
   if(on.empty() || !strchr("YyTt1", on[0])) return;
   g_data = dataDir;
   if(!g_data.empty() && g_data.back() != '/' && g_data.back() != '\\') g_data += '/';
   int p = atoi(st.get("MSP", "Port", "18").c_str()), q = atoi(st.get("MSP", "ActiveUsersPort", "11").c_str());
   g_stop = false;
   say("MSP: instant messages on port %d, active users on port %d", p, q);
   g_thread = std::thread([p, q] { try { run(p, q); } catch(const std::exception& e) { say("MSP: stopped after an error: %s", e.what()); } });
}
void msp_stop() { g_stop = true; if(g_thread.joinable()) g_thread.join(); }
