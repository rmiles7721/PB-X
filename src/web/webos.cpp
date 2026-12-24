/* webos.cpp - see webos.hpp.  Copyright (C) 2026 PB-X contributors.  GPL 3. */
#include <algorithm>
#include <cstring>
#include "webos.hpp"
#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
   typedef SOCKET sock_t;
#else
#  include <dirent.h>
#  include <netinet/in.h>
#  include <signal.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
#  include <strings.h>
   typedef int sock_t;
#endif

long long webos_listen(int port)
{
   sock_t ls = socket(AF_INET, SOCK_STREAM, 0);
   sockaddr_in sa; memset(&sa, 0, sizeof sa);
   sa.sin_family = AF_INET; sa.sin_addr.s_addr = htonl(0x7F000001); sa.sin_port = htons((unsigned short)port);
#ifndef _WIN32
   signal(SIGPIPE, SIG_IGN);
   int one = 1; setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#endif
   if(bind(ls, (sockaddr *)&sa, sizeof sa) || listen(ls, 50)) { webos_close((long long)ls); return -1; }
   return (long long)ls;
}

long long webos_accept(long long ls, int ms)
{
   fd_set fs; FD_ZERO(&fs); FD_SET((sock_t)ls, &fs);
   timeval tv = { ms / 1000, (ms % 1000) * 1000 };
   if(select(int(ls) + 1, &fs, NULL, NULL, &tv) <= 0) return -1;
   return (long long)accept((sock_t)ls, NULL, NULL);
}

void webos_close(long long s)
{
#ifdef _WIN32
   closesocket((sock_t)s);
#else
   close((int)s);
#endif
}

std::vector<std::string> webos_files(const std::string& dir, const std::string& ext)
{
   std::vector<std::string> v;
#ifdef _WIN32
   WIN32_FIND_DATAA fd;
   HANDLE h = FindFirstFileA((dir + "\\*" + ext).c_str(), &fd);
   if(h != INVALID_HANDLE_VALUE) { do v.push_back(fd.cFileName); while(FindNextFileA(h, &fd)); FindClose(h); }
#else
   if(DIR *d = opendir(dir.c_str())) { while(dirent *e = readdir(d)) v.push_back(e->d_name); closedir(d); }
#endif
   v.erase(std::remove_if(v.begin(), v.end(), [&](const std::string& n) { return n.size() <= ext.size() || strcasecmp(n.c_str() + n.size() - ext.size(), ext.c_str()); }), v.end());
   std::sort(v.begin(), v.end());
   return v;
}
