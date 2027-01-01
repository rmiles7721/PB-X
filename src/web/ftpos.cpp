/* ftpos.cpp - see ftpos.hpp.  Copyright (C) 2026 PB-X contributors.  GPL 3. */
#include <algorithm>
#include <cstring>
#include <random>
#include "ftpos.hpp"
#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
   typedef SOCKET sock_t;
#else
#  include <arpa/inet.h>
#  include <dirent.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <signal.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
   typedef int sock_t;
#endif
typedef std::string S;

void ftpos_close(long long s)
{
#ifdef _WIN32
   closesocket((sock_t)s);
#else
   close((int)s);
#endif
}

static S text(const sockaddr_storage& sa)
{
   char h[64] = "?";
   if(sa.ss_family == AF_INET) inet_ntop(AF_INET, (void *)&((sockaddr_in *)&sa)->sin_addr, h, sizeof h);
   else if(sa.ss_family == AF_INET6) inet_ntop(AF_INET6, (void *)&((sockaddr_in6 *)&sa)->sin6_addr, h, sizeof h);
   return h;
}

static long long listenOn(const sockaddr *a, int len, int family, int queue, int *inUse = nullptr)
{
   sock_t s = socket(family, SOCK_STREAM, 0);
#ifdef _WIN32
   if(s == INVALID_SOCKET) return -1;
   int one = 1;
   setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);
#else
   if(s < 0) return -1;
   int one = 1;
   setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
#endif
   if(family == AF_INET6) setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&one, sizeof one);
   if(bind(s, a, len) || listen(s, queue))
   {
#ifdef _WIN32
      const int e = WSAGetLastError();
      if(inUse && (e == WSAEADDRINUSE || e == WSAEACCES)) ++*inUse;
#else
      if(inUse && (errno == EADDRINUSE || errno == EACCES)) ++*inUse;
#endif
      ftpos_close((long long)s);
      return -1;
   }
   return (long long)s;
}

std::vector<long long> ftpos_listen_all(int port, int *inUse)
{
#ifndef _WIN32
   signal(SIGPIPE, SIG_IGN);
#endif
   std::vector<long long> v;
   sockaddr_in a; memset(&a, 0, sizeof a);
   a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port);
   long long s = listenOn((sockaddr *)&a, sizeof a, AF_INET, 16, inUse);
   if(s >= 0) v.push_back(s);
   sockaddr_in6 b; memset(&b, 0, sizeof b);
   b.sin6_family = AF_INET6; b.sin6_port = htons((unsigned short)port);
   s = listenOn((sockaddr *)&b, sizeof b, AF_INET6, 16, inUse);
   if(s >= 0) v.push_back(s);
   return v;
}

long long ftpos_accept_any(const std::vector<long long>& ls, int ms, S& ip)
{
   fd_set fs; FD_ZERO(&fs);
   long long mx = 0;
   for(long long s : ls) { FD_SET((sock_t)s, &fs); mx = std::max(mx, s); }
   timeval tv = { ms / 1000, (ms % 1000) * 1000 };
   if(select(int(mx) + 1, &fs, NULL, NULL, &tv) <= 0) return -1;
   for(long long s : ls)
      if(FD_ISSET((sock_t)s, &fs))
      {
         sockaddr_storage sa; socklen_t n = sizeof sa;
         sock_t c = accept((sock_t)s, (sockaddr *)&sa, &n);
#ifdef _WIN32
         if(c == INVALID_SOCKET) continue;
#else
         if(c < 0) continue;
#endif
         ip = text(sa);
         return (long long)c;
      }
   return -1;
}

long long ftpos_accept(long long ls, int ms, S& ip) { return ftpos_accept_any({ ls }, ms, ip); }

long long ftpos_listen_range(const S& ip, int from, int to, int& port)
{
   static std::random_device rd;
   int n = to - from + 1, start = int(rd() % unsigned(n));
   for(int i = 0; i < n; i++)
   {
      port = from + (start + i) % n;
      long long s;
      if(ip.find(':') != S::npos)
      {
         sockaddr_in6 b; memset(&b, 0, sizeof b);
         b.sin6_family = AF_INET6; b.sin6_port = htons((unsigned short)port);           /* any: link-local ones need a scope */
         s = listenOn((sockaddr *)&b, sizeof b, AF_INET6, 2);
      }
      else
      {
         sockaddr_in a; memset(&a, 0, sizeof a);
         a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port);
         inet_pton(AF_INET, ip.c_str(), &a.sin_addr);
         s = listenOn((sockaddr *)&a, sizeof a, AF_INET, 2);
      }
      if(s >= 0) return s;
   }
   return -1;
}

long long ftpos_connect(const S& ip, int port, int seconds)
{
   sockaddr_storage sa; memset(&sa, 0, sizeof sa);
   socklen_t n;
   if(ip.find(':') != S::npos) { auto *a = (sockaddr_in6 *)&sa; a->sin6_family = AF_INET6; a->sin6_port = htons((unsigned short)port); if(inet_pton(AF_INET6, ip.c_str(), &a->sin6_addr) != 1) return -1; n = sizeof *a; }
   else { auto *a = (sockaddr_in *)&sa; a->sin_family = AF_INET; a->sin_port = htons((unsigned short)port); if(inet_pton(AF_INET, ip.c_str(), &a->sin_addr) != 1) return -1; n = sizeof *a; }
   sock_t s = socket(sa.ss_family, SOCK_STREAM, 0);
#ifdef _WIN32
   if(s == INVALID_SOCKET) return -1;
   u_long on = 1; ioctlsocket(s, FIONBIO, &on);
#else
   if(s < 0) return -1;
   int fl = fcntl(s, F_GETFL); fcntl(s, F_SETFL, fl | O_NONBLOCK);
#endif
   int r = connect(s, (sockaddr *)&sa, n);
   if(r)
   {
      fd_set w, e; FD_ZERO(&w); FD_ZERO(&e); FD_SET(s, &w); FD_SET(s, &e);
      timeval tv = { seconds, 0 };
      int err = 0; socklen_t el = sizeof err;
      if(select(int(s) + 1, NULL, &w, &e, &tv) <= 0 || !FD_ISSET(s, &w) || getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&err, &el) || err) { ftpos_close((long long)s); return -1; }
   }
#ifdef _WIN32
   on = 0; ioctlsocket(s, FIONBIO, &on);
#else
   fcntl(s, F_SETFL, fl);
#endif
   return (long long)s;
}

S ftpos_local(long long s)
{
   sockaddr_storage sa; socklen_t n = sizeof sa;
   return getsockname((sock_t)s, (sockaddr *)&sa, &n) ? S("0.0.0.0") : text(sa);
}

S ftpos_resolve4(const S& name)
{
   addrinfo h, *r = nullptr; memset(&h, 0, sizeof h);
   h.ai_family = AF_INET; h.ai_socktype = SOCK_STREAM;
   if(getaddrinfo(name.c_str(), NULL, &h, &r) || !r) return "";
   sockaddr_storage sa; memset(&sa, 0, sizeof sa);
   memcpy(&sa, r->ai_addr, r->ai_addrlen);
   freeaddrinfo(r);
   return text(sa);
}

int ftpos_seek(FILE *f, long long at)
{
#ifdef _WIN32
   return _fseeki64(f, at, SEEK_SET);
#else
   return fseeko(f, (off_t)at, SEEK_SET);
#endif
}

std::vector<S> ftpos_files(const S& dir)
{
   std::vector<S> v;
#ifdef _WIN32
   S d = dir; if(!d.empty() && d.back() != '\\' && d.back() != '/') d += '\\';
   WIN32_FIND_DATAA fd;
   HANDLE h = FindFirstFileA((d + "*").c_str(), &fd);
   if(h != INVALID_HANDLE_VALUE) { do if(!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) v.push_back(fd.cFileName); while(FindNextFileA(h, &fd)); FindClose(h); }
#else
   if(DIR *d = opendir(dir.c_str())) { while(dirent *e = readdir(d)) if(e->d_name[0] != '.') v.push_back(e->d_name); closedir(d); }
#endif
   std::sort(v.begin(), v.end());
   return v;
}
