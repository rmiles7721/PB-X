/*
 * extprog.hpp - PB-X: running doors and other external programs
 */
#ifndef PBX_EXTPROG_HPP
#define PBX_EXTPROG_HPP
#include <stdint.h>

enum
{
   PBX_RUN_STDIO  = 0,     /* program's stdin/stdout are the caller's terminal */
   PBX_RUN_SOCKET = 1,     /* DOOR32: the program gets the caller's socket */
   PBX_RUN_LOCAL  = 2      /* nothing connected */
};

/* runs cmd through the system shell in dir (NULL: current directory);
   returns its exit code, or -1 if it could not be started */
int pbx_run_program(const char *cmd, int mode, const char *dir);

/* The socket a door gets (DOOR32.SYS, *K): the caller's own one, or, for a
   caller on IPv6, one end of an IPv4 loopback connection that PB-X relays
   to the caller while the door runs (DOSBox's socket inheritance, and other
   door tools, only understand IPv4 sockets).  -1: no socket (local). */
intptr_t pbx_door_socket();

#endif
