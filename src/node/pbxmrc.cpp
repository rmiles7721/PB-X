/*
 * pbxmrc.cpp - PB-X: Multi Relay Chat hub connection (see pbxmrc.hpp)
 *
 * The protocol is that of the Mystic client (mrc_client.py 1.3 by
 * StackFault / Phenom Productions, after Gryphon's): one line a packet,
 *    FromUser~FromBBS~FromRoom~ToUser~MsgExt~ToRoom~Text~
 * after "BBSNAME~PLATFORM/OS.CPU/VERSION".  Written for PB-X.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "pbxmrc.hpp"
#include "netconn.hpp"
#include "pbx_settings.hpp"
#include "pbx_dbglog.hpp"
#include "pbx_version.h"
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstring>
#include <ctime>
#include <memory>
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
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#define closesock close
#endif

namespace {                                  /* pbxd.cpp has a Node of its own */
std::mutex g_mx;
std::vector<std::string> g_lines;
std::atomic<bool> g_stop{ false };
std::thread g_thread;

static void say(const char *fmt, ...)
{
   char b[600];
   va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
   std::lock_guard<std::mutex> l(g_mx);
   g_lines.push_back(b);
}
}
std::vector<std::string> mrc_take_log()
{
   std::lock_guard<std::mutex> l(g_mx);
   std::vector<std::string> v;
   v.swap(g_lines);
   return v;
}

namespace {
struct Node                                  /* a caller in the chat */
{
   long long   s = -1;
   std::string in, user;
   time_t      last = 0;
};

struct Cfg
{
   std::string name, host, web, telnet, ssh, sysop, desc, ca;
   int  port = 5001, local = 5005;
   bool tls = true, verify = true;
};

static std::vector<std::string> fields(const std::string& l)
{
   std::vector<std::string> v;
   size_t a = 0;
   for(;;)
   {
      size_t e = l.find('~', a);
      if(e == std::string::npos) { v.push_back(l.substr(a)); break; }
      v.push_back(l.substr(a, e - a));
      a = e + 1;
   }
   return v;
}
static std::string clean(std::string s)      /* no field or line ends in a field */
{
   s.erase(std::remove_if(s.begin(), s.end(), [](char c) { return c == '~' || (unsigned char)c < 32; }), s.end());
   return s;
}

static void toNode(Node& n, const std::string& line)
{
   std::string o = line + "\n";
   if(send(int(n.s), o.data(), int(o.size()), 0) != int(o.size())) { closesock(int(n.s)); n.s = -1; }
}

static void run(Cfg c)
{
   int ls = int(socket(AF_INET, SOCK_STREAM, 0));
   struct sockaddr_in a;
   memset(&a, 0, sizeof a);
   a.sin_family = AF_INET;
   a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
   a.sin_port = htons((unsigned short)c.local);
#ifndef _WIN32
   int one = 1; setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
   fcntl(ls, F_SETFD, FD_CLOEXEC);
#else
   SetHandleInformation((HANDLE)(intptr_t)ls, HANDLE_FLAG_INHERIT, 0);
#endif
   if(bind(ls, (struct sockaddr *)&a, sizeof a) != 0 || listen(ls, 16) != 0)
   {
      say("MRC: port %d on this computer is in use - chat is off ([MRC] LocalPort)", c.local);
      closesock(ls);
      return;
   }
   std::vector<Node> nodes;
   std::unique_ptr<NetConn> hub;
   time_t nextTry = 0, lastIn = 0, lastStats = 0;
   int wait = 5;
   std::string stats = "0 0 0 0";
   long long sentAt = 0;
   std::string sentLine;
   int latency = 0;
   auto ms = [] { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; };
   auto toHub = [&](const std::string& l) {
      if(!hub) return;
      sentLine = l; sentAt = ms();
      if(!hub->writeAll(l + "\n")) { say("MRC: connection lost"); hub.reset(); nextTry = time(nullptr) + wait; }
      pbx_dbg("mrc > %s", l.c_str());
   };
   auto server = [&](const std::string& t, const char *to = "", const std::string& ext = "") {
      toHub("CLIENT~" + c.name + "~~SERVER~" + to + "~" + ext + "~" + t + "~");
   };
   auto all = [&](const std::string& l) { for(Node& n : nodes) if(n.s >= 0) toNode(n, l); };
   auto client = [&](Node& n, const std::string& t) { toNode(n, "SERVER~~~CLIENT~" + c.name + "~~" + t + "~"); };

   while(!g_stop)
   {
      time_t now = time(nullptr);
      if(!hub && now >= nextTry)
      {
         auto h = std::make_unique<NetConn>();
         h->setMaxLine(65536);
         if(h->open(c.host, c.port, c.tls, 10, c.tls && c.verify && !c.ca.empty(), c.ca))
         {
            hub = std::move(h);
            wait = 5;
            lastIn = now;
            lastStats = 0;
            say("MRC: connected to %s port %d%s", c.host.c_str(), c.port, c.tls ? " (TLS)" : "");
#ifdef _WIN32
            const char *os = sizeof(void *) == 8 ? "Windows.x64" : "Windows.x86";
#else
            const char *os = sizeof(void *) == 8 ? "Linux.x64" : "Linux.x86";
#endif
            toHub(c.name + "~PB-X/" + os + "/" PBX_VERSION);
            if(!c.web.empty())    server("INFOWEB:" + c.web, "ALL");
            if(!c.telnet.empty()) server("INFOTEL:" + c.telnet, "ALL");
            if(!c.ssh.empty())    server("INFOSSH:" + c.ssh, "ALL");
            if(!c.sysop.empty())  server("INFOSYS:" + c.sysop, "ALL");
            if(!c.desc.empty())   server("INFODSC:" + c.desc, "ALL");
            server("IMALIVE:" + c.name);
            server("CAPABILITIES:MCI CTCP SSL");
            all("SERVER~~~CLIENT~~~PBXHUB:1~");      /* who is chatting says so again */
         }
         else
         {
            if(wait == 5 || wait >= 300) say("MRC: can't reach %s port %d: %s", c.host.c_str(), c.port, h->error().c_str());
            nextTry = now + wait;
            wait = std::min(300, wait * 2);
         }
      }

      /* callers coming in, and what they send */
      fd_set rs;
      FD_ZERO(&rs);
      FD_SET((unsigned)ls, &rs);
      int top = ls;
      for(Node& n : nodes) if(n.s >= 0) { FD_SET((unsigned)n.s, &rs); if(n.s > top) top = int(n.s); }
      struct timeval tv = { 0, 40000 };
      if(select(top + 1, &rs, nullptr, nullptr, &tv) > 0)
      {
         if(FD_ISSET(ls, &rs))
         {
            int s = int(accept(ls, nullptr, nullptr));
            if(s >= 0)
            {
#ifdef _WIN32
               SetHandleInformation((HANDLE)(intptr_t)s, HANDLE_FLAG_INHERIT, 0);
#else
               fcntl(s, F_SETFD, FD_CLOEXEC);
#endif
               Node n; n.s = s; n.last = now;
               nodes.push_back(n);
               client(nodes.back(), std::string("PBXHUB:") + (hub ? "1" : "0"));
               client(nodes.back(), "STATS:" + stats);
            }
         }
         for(size_t i = 0; i < nodes.size(); i++)
         {
            Node& n = nodes[i];
            if(n.s < 0 || !FD_ISSET((unsigned)n.s, &rs)) continue;
            char b[4096];
            int r = int(recv(int(n.s), b, sizeof b, 0));
            if(r <= 0 || n.in.size() > 65536)
            {
               closesock(int(n.s)); n.s = -1;
               continue;
            }
            n.in.append(b, size_t(r));
            size_t e;
            while(n.s >= 0 && (e = n.in.find('\n')) != std::string::npos)
            {
               std::string l = n.in.substr(0, e);
               n.in.erase(0, e + 1);
               std::vector<std::string> f = fields(l);
               if(f.size() < 7) continue;
               for(std::string& x : f) x = clean(x);
               if(f[0].empty() || f[0] == "SERVER" || f[0] == "CLIENT") continue;
               if(n.user.empty()) n.user = f[0];
               if(strcasecmp(n.user.c_str(), f[0].c_str())) continue;     /* one name for each caller */
               if(f[3] == "CLIENT" && f[6] == "LATENCY") { client(n, "LATENCY:" + std::to_string(latency)); continue; }
               if(f[3] == "CLIENT" && f[6] == "STATS")   { client(n, "STATS:" + stats); continue; }
               toHub(f[0] + "~" + c.name + "~" + f[2] + "~" + f[3] + "~" + f[4] + "~" + f[5] + "~" + f[6] + "~");
               if(f[3] == "SERVER" && f[6] == "LOGOFF") n.user = "\1gone";
            }
         }
      }
      for(size_t i = 0; i < nodes.size(); )
         if(nodes[i].s < 0)
         {
            /* hung up in the chat: tell the hub */
            if(!nodes[i].user.empty() && nodes[i].user[0] != 1) toHub(nodes[i].user + "~" + c.name + "~~SERVER~" + c.name + "~~LOGOFF~");
            nodes.erase(nodes.begin() + long(i));
         }
         else i++;

      /* the hub */
      while(hub && hub->readable(0))
      {
         std::string l;
         hub->setTimeout(5);
         if(!hub->readLine(l))
         {
            say("MRC: connection to the hub ended (%s)", hub->error().c_str());
            hub.reset();
            nextTry = time(nullptr) + 5;
            all("SERVER~~~CLIENT~~~PBXHUB:0~");
            break;
         }
         lastIn = time(nullptr);
         pbx_dbg("mrc < %s", l.c_str());
         if(l == sentLine && sentAt) { latency = int(std::min(9999LL, ms() - sentAt)); sentAt = 0; all("SERVER~~~CLIENT~~~LATENCY:" + std::to_string(latency) + "~"); }
         std::vector<std::string> f = fields(l);
         if(f.size() < 7) continue;
         if(f[0] == "SERVER")
         {
            const std::string& m = f[6];
            if(!strcasecmp(m.c_str(), "ping")) { server("IMALIVE:" + c.name); continue; }
            if(!m.compare(0, 6, "STATS:")) stats = m.substr(6);
            if(!m.compare(0, 11, "OLDVERSION:")) say("MRC: the hub says this client version is too old (%s)", m.c_str() + 11);
            if(!m.compare(0, 10, "NEWUPDATE:")) continue;
         }
         all(l);
      }
      if(hub && now - lastStats >= 20) { lastStats = now; server("STATS"); }
      if(hub && now - lastIn > 180) { say("MRC: nothing from the hub for 3 minutes - connecting again"); hub.reset(); nextTry = now; }
   }
   if(hub) server("SHUTDOWN");
   for(Node& n : nodes) if(n.s >= 0) closesock(int(n.s));
   closesock(ls);
}

}

void mrc_start(const std::string& sysDir)
{
   PbxSettings st;
   st.load(sysDir.c_str());
   const char *M = "MRC";
   std::string on = st.get(M, "Enabled");
   if(on.empty() || !strchr("YyTt1", on[0])) return;
   Cfg c;
   c.name = clean(st.get(M, "BBSName"));
   for(char& ch : c.name) if(ch == ' ') ch = '_';
   if(c.name.empty()) { say("MRC: [MRC] BBSName is empty - chat is off"); return; }
   c.host = st.get(M, "Host", "mrc.bottomlessabyss.net");
   std::string v = st.get(M, "TLS");
   c.tls = v.empty() || strchr("YyTt1", v[0]);
   v = st.get(M, "Port");       c.port = v.empty() ? (c.tls ? 5001 : 5000) : atoi(v.c_str());
   v = st.get(M, "LocalPort");  if(!v.empty()) c.local = atoi(v.c_str());
   v = st.get(M, "VerifyCert"); c.verify = v.empty() || strchr("YyTt1", v[0]);
   c.ca = st.get(M, "CAFile");
   c.web = clean(st.get(M, "InfoWeb")); c.telnet = clean(st.get(M, "InfoTelnet")); c.ssh = clean(st.get(M, "InfoSSH"));
   c.sysop = clean(st.get(M, "InfoSysop")); c.desc = clean(st.get(M, "InfoText"));
   netconn_startup();
   g_stop = false;
   g_thread = std::thread([c] {
      try { run(c); }
      catch(const std::exception& e) { say("MRC: stopped after an error: %s", e.what()); }
   });
}

void mrc_stop()
{
   g_stop = true;
   if(g_thread.joinable()) g_thread.join();
}
