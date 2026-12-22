/*
 * pbx_net.cpp - PB-X: small TCP client helpers (kept apart from
 * proboard.hpp, whose MSG clashes with <windows.h>)
 */
#include <cstdio>
#include <cstring>
#include "pbx_net.hpp"

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  define closesock closesocket
#else
#  include <sys/socket.h>
#  include <sys/select.h>
#  include <netdb.h>
#  include <unistd.h>
#  define closesock close
#endif

intptr_t
pbx_tcp_connect(const char *host, int port)
{
#ifdef _WIN32
   static bool started = false;
   if(!started) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); started = true; }
#endif
   struct addrinfo hints, *res = NULL;
   memset(&hints, 0, sizeof hints);
   hints.ai_family = AF_UNSPEC;
   hints.ai_socktype = SOCK_STREAM;
   char ps[16];
   snprintf(ps, sizeof ps, "%d", port);
   if(getaddrinfo(host, ps, &hints, &res) != 0) return -1;
   intptr_t s = -1;
   for(struct addrinfo *a = res; a; a = a->ai_next)
   {
      s = (intptr_t)socket(a->ai_family, a->ai_socktype, a->ai_protocol);
      if(s == -1) continue;
      if(connect(s, a->ai_addr, (int)a->ai_addrlen) == 0) break;
      closesock(s);
      s = -1;
   }
   freeaddrinfo(res);
   return s;
}

bool
pbx_tcp_send(intptr_t s, const char *buf, size_t n)
{
   size_t done = 0;
   while(done < n)
   {
      int r = send(s, buf + done, int(n - done), 0);
      if(r <= 0) return false;
      done += size_t(r);
   }
   return true;
}

int
pbx_tcp_recv(intptr_t s, char *buf, int size, int waitMs)
{
   fd_set rs;
   FD_ZERO(&rs);
   FD_SET(s, &rs);
   struct timeval tv = { waitMs / 1000, (waitMs % 1000) * 1000 };
   int r = select(int(s) + 1, &rs, NULL, NULL, &tv);
   if(r < 0) return -1;
   if(r == 0) return 0;
   int n = recv(s, buf, size, 0);
   return n <= 0 ? -1 : n;
}

void
pbx_tcp_close(intptr_t s)
{
   closesock(s);
}
