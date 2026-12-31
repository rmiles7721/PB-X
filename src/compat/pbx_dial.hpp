/*
 * pbx_dial.hpp - PB-X: connect to the first address of a name that answers
 *
 * A name can have IPv6 and IPv4 addresses.  When one of the two networks is broken
 * a plain connect() waits 20 seconds or more before it says so; here every address
 * but the last gets 4 seconds.  The includer has the system's socket headers.
 * Returns the connected socket (blocking), or -1.
 */
#pragma once
#include <cstdint>
#include <cstring>
#ifndef _WIN32
#  include <errno.h>
#  include <fcntl.h>
#  include <sys/select.h>
#  include <unistd.h>
#endif

static inline intptr_t
pbx_dial(const struct addrinfo *list, int lastSeconds = 25)
{
   for(const struct addrinfo *a = list; a; a = a->ai_next)
   {
      intptr_t s = (intptr_t)socket(a->ai_family, a->ai_socktype, a->ai_protocol);
      if(s == -1) continue;
      /* not for programs started meanwhile: they would keep the connection open when this one closes it */
#ifdef _WIN32
      SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);
#else
      fcntl((int)s, F_SETFD, FD_CLOEXEC);
#endif
#ifdef _WIN32
      u_long on = 1; ioctlsocket((SOCKET)s, FIONBIO, &on);
      int r = connect((SOCKET)s, a->ai_addr, (int)a->ai_addrlen);
      bool wait = r != 0 && WSAGetLastError() == WSAEWOULDBLOCK;
#else
      int fl = fcntl((int)s, F_GETFL, 0); fcntl((int)s, F_SETFL, fl | O_NONBLOCK);
      int r = s < FD_SETSIZE ? connect((int)s, a->ai_addr, a->ai_addrlen) : -1;
      bool wait = r != 0 && s < FD_SETSIZE && errno == EINPROGRESS;
#endif
      if(wait)
      {
         fd_set w, e; FD_ZERO(&w); FD_ZERO(&e);
#ifdef _WIN32
         FD_SET((SOCKET)s, &w); FD_SET((SOCKET)s, &e);
#else
         FD_SET((int)s, &w); FD_SET((int)s, &e);
#endif
         struct timeval tv = { a->ai_next ? 4 : lastSeconds, 0 };
         if(select((int)s + 1, NULL, &w, &e, &tv) > 0)
         {
            int err = 0; socklen_t n = sizeof err;
#ifdef _WIN32
            if(!getsockopt((SOCKET)s, SOL_SOCKET, SO_ERROR, (char *)&err, &n) && !err && !FD_ISSET((SOCKET)s, &e)) r = 0;
#else
            if(!getsockopt((int)s, SOL_SOCKET, SO_ERROR, &err, &n) && !err) r = 0;
#endif
         }
      }
#ifdef _WIN32
      on = 0; ioctlsocket((SOCKET)s, FIONBIO, &on);
      if(r == 0) return s;
      closesocket((SOCKET)s);
#else
      fcntl((int)s, F_SETFL, fl);
      if(r == 0) return s;
      ::close((int)s);
#endif
   }
   return -1;
}
