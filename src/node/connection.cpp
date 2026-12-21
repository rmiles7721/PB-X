/*
 * connection.cpp - the caller's connection for a PB-X node
 */
#include "connection.h"

#include <cstdio>
#include <cstring>

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#  include <conio.h>
#  include <io.h>
   typedef int socklen_t;
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <poll.h>
#  include <sys/socket.h>
#  include <termios.h>
#  include <unistd.h>
#endif

bool
pbx_sockets_init()
{
#ifdef _WIN32
   static bool done = false;
   if(!done)
   {
      WSADATA w;
      if(WSAStartup(MAKEWORD(2, 2), &w) != 0) return false;
      done = true;
   }
#endif
   return true;
}

/* ================================================================== */
/* TerminalConnection                                                  */
/* ================================================================== */

TerminalConnection::TerminalConnection()
{
#ifdef _WIN32
   /* ANSI colours and CP437 line drawing in the console */
   HANDLE ho = GetStdHandle(STD_OUTPUT_HANDLE);
   DWORD mode;
   if(GetConsoleMode(ho, &mode)) SetConsoleMode(ho, mode | 0x0004 /* VT processing */);
   SetConsoleOutputCP(437);
   _setmode(_fileno(stdout), 0x8000 /* _O_BINARY */);
#else
   static_assert(sizeof(struct termios) <= sizeof saved, "termios buffer");
   struct termios t;
   if(isatty(0) && tcgetattr(0, &t) == 0)
   {
      memcpy(saved, &t, sizeof t);
      t.c_lflag &= ~(ICANON | ECHO | ISIG);
      t.c_iflag &= ~(ICRNL | IXON);
      t.c_cc[VMIN] = 1; t.c_cc[VTIME] = 0;
      tcsetattr(0, TCSANOW, &t);
      rawMode = true;
   }
#endif
}

TerminalConnection::~TerminalConnection()
{
   flush();
#ifndef _WIN32
   if(rawMode) tcsetattr(0, TCSANOW, (struct termios *)saved);
#endif
}

void
TerminalConnection::out(const std::string& s)
{
   fwrite(s.data(), 1, s.size(), stdout);
}

void TerminalConnection::flush() { fflush(stdout); }

void
TerminalConnection::log(int level, const char *text)
{
   (void)level; (void)text;     /* ProBoard writes PROBOARD.LOG itself */
}

bool
TerminalConnection::poll(int timeoutMs)
{
   if(!pending.empty()) return true;
   if(closed) return false;
   flush();
#ifdef _WIN32
   HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
   if(GetFileType(h) == FILE_TYPE_CHAR)
   {
      for(int waited = 0; ; waited += 10)
      {
         if(_kbhit())
         {
            int c = _getch();
            if(c == 0 || c == 0xE0)          /* extended key: arrows etc. as ANSI */
            {
               int k = _getch();
               const char *seq = k == 72 ? "\x1b[A" : k == 80 ? "\x1b[B" : k == 77 ? "\x1b[C" :
                                 k == 75 ? "\x1b[D" : k == 71 ? "\x1b[H" : k == 79 ? "\x1b[K" : "";
               for(; *seq; seq++) pending.push_back((unsigned char)*seq);
               if(pending.empty()) continue;
            }
            else pending.push_back(c);
            return true;
         }
         if(timeoutMs >= 0 && waited >= timeoutMs) return false;
         Sleep(10);
      }
   }
   /* a pipe or file */
   DWORD avail = 0;
   if(GetFileType(h) == FILE_TYPE_PIPE && timeoutMs == 0)
      if(!PeekNamedPipe(h, NULL, 0, NULL, &avail, NULL) || !avail) return false;
   unsigned char c;
   DWORD got = 0;
   if(!ReadFile(h, &c, 1, &got, NULL) || got != 1) { closed = true; return false; }
   pending.push_back(c == '\n' ? '\r' : c);
   return true;
#else
   struct pollfd p = { 0, POLLIN, 0 };
   if(::poll(&p, 1, timeoutMs) <= 0) return false;
   unsigned char buf[256];
   ssize_t n = ::read(0, buf, sizeof buf);
   if(n <= 0) { closed = true; return false; }
   for(ssize_t i = 0; i < n; i++) pending.push_back(buf[i] == '\n' ? '\r' : buf[i]);
   return true;
#endif
}

bool
TerminalConnection::keyReady()
{
   return poll(0);
}

int
TerminalConnection::readKey()
{
   while(pending.empty())
      if(!poll(-1) && closed) return -1;
   int c = pending.front();
   pending.pop_front();
   return c;
}

/* ================================================================== */
/* TelnetConnection                                                    */
/* ================================================================== */

enum : unsigned char {
   IAC = 255, DONT = 254, DO = 253, WONT = 252, WILL = 251, SB = 250, SE = 240,
   OPT_BINARY = 0, OPT_ECHO = 1, OPT_SGA = 3, OPT_TTYPE = 24, OPT_NAWS = 31
};

TelnetConnection::TelnetConnection(intptr_t s) : sock(s)
{
   pbx_sockets_init();

   struct sockaddr_storage a;
   socklen_t len = sizeof a;
   char host[64] = "?";
   if(getpeername((int)sock, (struct sockaddr *)&a, &len) == 0)
   {
      if(a.ss_family == AF_INET)
         inet_ntop(AF_INET, &((struct sockaddr_in *)&a)->sin_addr, host, sizeof host);
      else if(a.ss_family == AF_INET6)
         inet_ntop(AF_INET6, &((struct sockaddr_in6 *)&a)->sin6_addr, host, sizeof host);
   }
   peerName = host;

   int one = 1;
   setsockopt((int)sock, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
}

TelnetConnection::~TelnetConnection()
{
   flush();
   hangUp();
}

void
TelnetConnection::hangUp()
{
   if(sock < 0) return;
#ifdef _WIN32
   closesocket((SOCKET)sock);
#else
   ::close((int)sock);
#endif
   sock = -1;
   closed = true;
}

void
TelnetConnection::negotiate()
{
   const unsigned char hello[] = {
      IAC, WILL, OPT_ECHO, IAC, WILL, OPT_SGA, IAC, DO, OPT_SGA,
      IAC, WILL, OPT_BINARY, IAC, DO, OPT_BINARY, IAC, DO, OPT_NAWS };
   send((const char *)hello, sizeof hello);
   /* give the client a moment to answer (window size, binary) */
   fill(300);
   while(fill(50)) {}
}

void
TelnetConnection::send(const char *p, size_t n)
{
   while(n && !closed)
   {
      int k = ::send((int)sock, p, (int)n, 0);
      if(k <= 0) { closed = true; return; }
      p += k; n -= size_t(k);
   }
}

void
TelnetConnection::out(const std::string& s)
{
   for(char c : s)
   {
      obuf += c;
      if((unsigned char)c == IAC) obuf += char(IAC);       /* escape 255 */
   }
   if(obuf.size() > 4096) flush();
}

void
TelnetConnection::flush()
{
   if(!obuf.empty()) { send(obuf.data(), obuf.size()); obuf.clear(); }
}

void
TelnetConnection::log(int, const char *) {}

bool
TelnetConnection::fill(int timeoutMs)
{
   if(closed) return false;
   flush();
#ifdef _WIN32
   fd_set rs; FD_ZERO(&rs); FD_SET((SOCKET)sock, &rs);
   struct timeval tv = { timeoutMs / 1000, (timeoutMs % 1000) * 1000 };
   int r = select(0, &rs, NULL, NULL, timeoutMs < 0 ? NULL : &tv);
#else
   struct pollfd p = { (int)sock, POLLIN, 0 };
   int r = ::poll(&p, 1, timeoutMs);
#endif
   if(r <= 0) return false;
   unsigned char buf[512];
   int n = ::recv((int)sock, (char *)buf, sizeof buf, 0);
   if(n <= 0) { closed = true; return false; }
   for(int i = 0; i < n; i++) feed(buf[i]);
   return true;
}

void
TelnetConnection::feed(unsigned char c)
{
   switch(tstate)
   {
      case T_DATA:
         if(c == IAC) { tstate = T_IAC; return; }
         /* CR LF and CR NUL are one Enter */
         if(lastCR && (c == '\n' || c == 0)) { lastCR = false; return; }
         lastCR = (c == '\r');
         keys.push_back(c == '\n' ? '\r' : c);
         return;

      case T_IAC:
         if(c == IAC) { keys.push_back(IAC); tstate = T_DATA; return; }
         if(c == SB)  { sb.clear(); tstate = T_SB; return; }
         if(c == WILL || c == WONT || c == DO || c == DONT) { tcmd = c; tstate = T_OPT; return; }
         tstate = T_DATA;                                     /* NOP, GA, AYT ... */
         return;

      case T_OPT:
      {
         tstate = T_DATA;
         /* refuse what we didn't offer; accept what we asked for */
         bool ours = (c == OPT_ECHO || c == OPT_SGA || c == OPT_BINARY || c == OPT_NAWS);
         if(tcmd == DO && !ours)
         {
            const unsigned char r[] = { IAC, WONT, c };
            send((const char *)r, 3);
         }
         else if(tcmd == WILL && !ours)
         {
            const unsigned char r[] = { IAC, DONT, c };
            send((const char *)r, 3);
         }
         return;
      }

      case T_SB:
         if(c == IAC) { tstate = T_SBIAC; return; }
         sb += char(c);
         return;

      case T_SBIAC:
         if(c == SE)
         {
            tstate = T_DATA;
            if(sb.size() >= 5 && (unsigned char)sb[0] == OPT_NAWS)
            {
               cols = ((unsigned char)sb[1] << 8) | (unsigned char)sb[2];
               rows = ((unsigned char)sb[3] << 8) | (unsigned char)sb[4];
            }
            return;
         }
         sb += char(c);
         tstate = T_SB;
         return;
   }
}

bool
TelnetConnection::keyReady()
{
   if(!keys.empty()) return true;
   while(fill(0)) if(!keys.empty()) return true;
   return !keys.empty();
}

int
TelnetConnection::readKey()
{
   while(keys.empty())
      if(!fill(-1) && closed) return -1;
   int c = keys.front();
   keys.pop_front();
   return c;
}
