/* pbx_jsplat.cpp - PB-X: system calls for the JavaScript engine (see .hpp) */
#include <cstring>
#include <cstdio>
#include <algorithm>
#include "pbx_jsplat.hpp"
#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
typedef SOCKET sock_t;
#  define sockClose closesocket
#else
#  include <unistd.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <dirent.h>
#  include <fnmatch.h>
#  include <sys/stat.h>
#  include <sys/socket.h>
#  include <sys/select.h>
typedef int sock_t;
#  define sockClose ::close
#endif

static int waitSock(sock_t s, bool write, int ms)
{
   fd_set fs; FD_ZERO(&fs); FD_SET(s, &fs);
   timeval tv = { ms / 1000, (ms % 1000) * 1000 };
   return select(int(s) + 1, write ? NULL : &fs, write ? &fs : NULL, NULL, ms < 0 ? NULL : &tv);
}

intptr_t jsplat_connect(const char *host, int port, int timeoutMs, int *error)
{
   addrinfo hints, *res = nullptr;
   memset(&hints, 0, sizeof hints);
   hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;
   char ps[16]; snprintf(ps, sizeof ps, "%d", port);
   if(getaddrinfo(host, ps, &hints, &res) || !res) { if(error) *error = -1; return -1; }
   intptr_t out = -1;
   for(addrinfo *a = res; a && out < 0; a = a->ai_next)
   {
      sock_t s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
#ifdef _WIN32
      if(s == INVALID_SOCKET) continue;
      u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
#else
      if(s < 0) continue;
      int fl = fcntl(s, F_GETFL, 0); fcntl(s, F_SETFL, fl | O_NONBLOCK);
#endif
      connect(s, a->ai_addr, (int)a->ai_addrlen);
      bool ok = false;
      if(waitSock(s, true, timeoutMs) > 0)
      {
         int err = 0; socklen_t el = sizeof err;
         getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&err, &el);
         if(!err) ok = true; else if(error) *error = err;
      }
#ifdef _WIN32
      nb = 0; ioctlsocket(s, FIONBIO, &nb);
#else
      fcntl(s, F_SETFL, fl);
#endif
      if(ok) out = (intptr_t)s; else sockClose(s);
   }
   freeaddrinfo(res);
   return out;
}

bool jsplat_send(intptr_t s, const char *data, size_t n)
{
   size_t off = 0;
   while(off < n)
   {
      int k = (int)send((sock_t)s, data + off, int(n - off), 0);
      if(k <= 0) return false;
      off += size_t(k);
   }
   return true;
}

int jsplat_recv(intptr_t s, char *buf, size_t n, int timeoutMs)
{
   if(waitSock((sock_t)s, false, timeoutMs) <= 0) return 0;
   int k = (int)recv((sock_t)s, buf, int(n), 0);
   return k <= 0 ? -1 : k;
}

int jsplat_wait(intptr_t s, int timeoutMs) { return waitSock((sock_t)s, false, timeoutMs) > 0 ? 1 : 0; }
void jsplat_close(intptr_t s) { sockClose((sock_t)s); }

std::vector<std::string> jsplat_dir(const std::string& pat)
{
   std::vector<std::string> v;
   size_t cut = pat.find_last_of("/\\");
   std::string dir = cut == std::string::npos ? "" : pat.substr(0, cut + 1);
   std::string mask = cut == std::string::npos ? pat : pat.substr(cut + 1);
#ifdef _WIN32
   WIN32_FIND_DATAA fd;
   HANDLE h = FindFirstFileA(pat.c_str(), &fd);
   if(h != INVALID_HANDLE_VALUE)
   {
      do
      {
         if(!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
         std::string p = dir + fd.cFileName;
         if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) p += '\\';
         v.push_back(p);
      } while(FindNextFileA(h, &fd));
      FindClose(h);
   }
#else
   DIR *d = opendir(dir.empty() ? "." : dir.c_str());
   if(d)
   {
      struct dirent *e;
      while((e = readdir(d)))
      {
         if(!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
         if(fnmatch(mask.c_str(), e->d_name, FNM_CASEFOLD)) continue;
         std::string p = dir + e->d_name;
         struct stat st;
         if(!stat(p.c_str(), &st) && (st.st_mode & S_IFDIR)) p += '/';
         v.push_back(p);
      }
      closedir(d);
   }
#endif
   std::sort(v.begin(), v.end());
   return v;
}
