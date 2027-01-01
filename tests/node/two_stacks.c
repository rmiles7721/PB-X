/*
 * two_stacks.c - LD_PRELOAD for run_reload_safe_test.py: IPv6 on a machine
 * that has none.  Port n of [::] is port n + 1 of 127.0.0.1 and 0.0.0.0, so a
 * test can take a port for one of the two alone.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>

int
socket(int family, int type, int protocol)
{
   int (*real)(int, int, int) = (int (*)(int, int, int))dlsym(RTLD_NEXT, "socket");
   return real(family == AF_INET6 ? AF_INET : family, type, protocol);
}

int
setsockopt(int s, int level, int name, const void *v, socklen_t n)
{
   int (*real)(int, int, int, const void *, socklen_t) = (int (*)(int, int, int, const void *, socklen_t))dlsym(RTLD_NEXT, "setsockopt");
   return level == IPPROTO_IPV6 ? 0 : real(s, level, name, v, n);
}

int
bind(int s, const struct sockaddr *a, socklen_t n)
{
   int (*real)(int, const struct sockaddr *, socklen_t) = (int (*)(int, const struct sockaddr *, socklen_t))dlsym(RTLD_NEXT, "bind");
   struct sockaddr_in v4;
   if(a->sa_family != AF_INET6) return real(s, a, n);
   memset(&v4, 0, sizeof v4);
   v4.sin_family = AF_INET;
   v4.sin_port = htons((unsigned short)(ntohs(((const struct sockaddr_in6 *)a)->sin6_port) + 1));
   return real(s, (struct sockaddr *)&v4, sizeof v4);
}
