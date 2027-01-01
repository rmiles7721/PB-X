/*
 * connection.cpp - the caller's connection for a PB-X node
 */
#include "connection.h"
#include "pbx_platform.h"

#include <cstdio>
#include <cstring>
#include <cerrno>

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
#  include <sys/select.h>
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
   OPT_BINARY = 0, OPT_ECHO = 1, OPT_SGA = 3, OPT_LOCATION = 23, OPT_TTYPE = 24, OPT_NAWS = 31, OPT_SPEED = 32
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
   /* an IPv4 caller on pbxd's dual-stack socket: ::ffff:1.2.3.4 -> 1.2.3.4 */
   if(peerName.compare(0, 7, "::ffff:") == 0 && peerName.find('.') != std::string::npos)
      peerName = peerName.substr(7);

   int one = 1;
   setsockopt((int)sock, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
   /* a small send buffer: a long screen goes out about as fast as the caller
      takes it instead of all at once, so S / the space bar can still stop it */
   int sndbuf = 16384;
   setsockopt((int)sock, SOL_SOCKET, SO_SNDBUF, (const char *)&sndbuf, sizeof sndbuf);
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

bool
TelnetConnection::thisComputer() const { return peerName.compare(0, 4, "127.") == 0 || peerName == "::1"; }

static const unsigned short cp437_hi[128] = {
   0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7,
   0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
   0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,
   0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
   0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,
   0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
   0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
   0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
   0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
   0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
   0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
   0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
   0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4,
   0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
   0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248,
   0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0

};

/* A door or SEXYZ that had the caller's socket may leave it non-blocking (the
   setting belongs to the socket, not to the program): "would block" is then
   not a hang-up.  extprog.cpp also puts it back to blocking after each program. */
static bool
wouldBlock()
{
#ifdef _WIN32
   return WSAGetLastError() == WSAEWOULDBLOCK;
#else
   return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
#endif
}

/* wait until the caller takes more (30 s without a byte = gone) */
static bool
waitWritable(int s)
{
   fd_set ws; FD_ZERO(&ws); FD_SET(s, &ws);
   struct timeval tv = { 30, 0 };
   return select(s + 1, NULL, &ws, NULL, &tv) > 0;
}

bool
TelnetConnection::rloginHandshake()
{
   rlogin = true;
   /* read the four strings straight off the socket (they aren't keys) */
   std::string fields[4];
   int got = 0;
   uint32_t start = pbx_ticks();
   while(got < 4 && !closed && pbx_ticks() - start < 5000)
   {
#ifdef _WIN32
      fd_set rs; FD_ZERO(&rs); FD_SET((SOCKET)sock, &rs);
      struct timeval tv = { 0, 200000 };
      if(select(0, &rs, NULL, NULL, &tv) <= 0) continue;
#else
      struct pollfd p = { (int)sock, POLLIN, 0 };
      if(::poll(&p, 1, 200) <= 0) continue;
#endif
      char c;
      int n = ::recv((int)sock, &c, 1, 0);
      if(n <= 0) { closed = true; return false; }
      if(c == 0) { got++; continue; }
      if(got >= 1 && got <= 3 && fields[got].size() < 64) fields[got] += c;
   }
   if(got < 4) return false;
   rClient = fields[1];
   rUser   = fields[2];
   rTerm = fields[3];
   const char zero = 0;
   send(&zero, 1);
   /* RFC 1282: 0x80 as urgent data asks for the window size.  A client that
      doesn't know it drops it, and keeps 80 x 25 */
   const char ask = char(0x80);
   ::send((int)sock, &ask, 1, MSG_OOB);
   start = pbx_ticks();
   while(!gotSize && !closed && pbx_ticks() - start < 500) fill(50);
   return true;
}

void
TelnetConnection::setSize(int c, int r)
{
   if(c < 1 || c > 1000 || r < 1 || r > 1000) return;    /* 0 x 0: the client doesn't know */
   cols = c; rows = r;
}

/* looked at twice a second at most; no file = nothing new */
void
TelnetConnection::readSizeFile()
{
   if(pbx_ticks() - sizeTicks < 500) return;
   sizeTicks = pbx_ticks();
   FILE *f = fopen(sizeFile.c_str(), "rb");
   if(!f) return;
   int c = 0, r = 0;
   char end = 0;
   if(fscanf(f, "%d %d%c", &c, &r, &end) == 3 && end == '\n') setSize(c, r);      /* whole, not half written */
   fclose(f);
}

void
TelnetConnection::setCharset(int mode)
{
   if(mode != 2) { utf8 = (mode == 1); return; }

   /* the test: home the cursor on this line, one UTF-8 character (a box
      line, 3 bytes), then ask where the cursor is */
   const char probe[] = "\r\xE2\x94\x80\x1B[6n";
   send(probe, sizeof probe - 1);

   for(int tries = 0; tries < 20; tries++)          /* up to about 1 s */
   {
      /* look for ESC [ row ; col R in what came in */
      for(size_t i = 0; i < keys.size(); i++)
      {
         if(keys[i] != 27 || i + 1 >= keys.size() || keys[i+1] != '[') continue;
         size_t j = i + 2; int row = 0, col = 0; bool semi = false;
         for(; j < keys.size(); j++)
         {
            int c = keys[j];
            if(c >= '0' && c <= '9') { if(semi) col = col*10 + c-'0'; else row = row*10 + c-'0'; }
            else if(c == ';' && !semi) semi = true;
            else break;
         }
         if(j < keys.size() && keys[j] == 'R' && semi)
         {
            keys.erase(keys.begin() + i, keys.begin() + j + 1);
            utf8 = (col == 2);
            const char wipe[] = "\r\x1B[K";
            send(wipe, sizeof wipe - 1);
            return;
         }
      }
      if(!fill(50) && closed) return;
   }
   /* no answer: not an ANSI terminal, so CP437 (wipe the 3 characters) */
   const char wipe[] = "\r   \r";
   send(wipe, sizeof wipe - 1);
}

void
TelnetConnection::send(const char *p, size_t n)
{
   while(n && !closed)
   {
      int k = ::send((int)sock, p, (int)n, 0);
      if(k < 0 && wouldBlock() && waitWritable((int)sock)) continue;
      if(k <= 0) { closed = true; return; }
      p += k; n -= size_t(k);
   }
}

void
TelnetConnection::setPetscii(int columns)
{
   pet = true;
   cols = columns;
   rows = 25;
   utf8 = false;
   petOut.init(cols, rows);
   const char lower[] = "\x0E\x93";             /* lower-case set, clear screen */
   send(lower, sizeof lower - 1);
}

void
TelnetConnection::outRaw(const std::string& s0)
{
   const std::string s = pet ? petOut.raw(s0) : s0;
   for(char c : s) { obuf += c; if((unsigned char)c == IAC && !rlogin) obuf += char(IAC); }
   if(obuf.size() > 4096) flush();
}

void
TelnetConnection::out(const std::string& s)
{
   if(pet)
   {
      for(char c : petOut.text(s)) { obuf += c; if((unsigned char)c == IAC && !rlogin) obuf += char(IAC); }
      for(char c : petOut.answers) keys.push_back((unsigned char)c);      /* a door asked where the cursor is */
      petOut.answers.clear();
      if(obuf.size() > 4096) flush();
      return;
   }
   for(char c : s)
   {
      unsigned char u = (unsigned char)c;
      if(utf8 && u >= 128)                                 /* PB-X: CP437 -> UTF-8 */
      {
         unsigned cp = cp437_hi[u - 128];
         if(cp < 0x800) { obuf += char(0xC0 | (cp >> 6)); }
         else { obuf += char(0xE0 | (cp >> 12)); obuf += char(0x80 | ((cp >> 6) & 0x3F)); }
         obuf += char(0x80 | (cp & 0x3F));
         continue;
      }
      obuf += c;
      if(u == IAC && !rlogin) obuf += char(IAC);           /* escape 255 */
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
   if(!sizeFile.empty()) readSizeFile();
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
   if(n < 0 && wouldBlock()) return false;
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
         if(c == IAC && !rlogin) { tstate = T_IAC; return; }
         /* an rlogin client's window size: FF FF 's' 's', then rows, columns
            and the size in pixels, two bytes each */
         if(rlogin && proto.empty() && !pet && (c == 0xFF || !winMsg.empty()))
         {
            static const unsigned char head[] = { 0xFF, 0xFF, 's', 's' };
            winMsg += char(c);
            if(winMsg.size() <= 4 && c != head[winMsg.size() - 1])      /* something else: typed after all */
            {
               std::string t;
               t.swap(winMsg);
               for(char x : t) { lastCR = false; key((unsigned char)x); }
               return;
            }
            if(winMsg.size() < 12) return;
            auto n = [&](int i) { return ((unsigned char)winMsg[i] << 8) | (unsigned char)winMsg[i + 1]; };
            setSize(n(6), n(4));
            gotSize = true;
            winMsg.clear();
            return;
         }
         /* CR LF and CR NUL are one Enter */
         if(lastCR && (c == '\n' || c == 0)) { lastCR = false; return; }
         lastCR = (c == '\r');
         key(c == '\n' ? '\r' : c);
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
         /* a program on this computer that answers a modem (the DIALUP
            add-on, SEXPOTS) says the caller's speed and caller ID */
         if(tcmd == WILL && (c == OPT_SPEED || c == OPT_LOCATION) && thisComputer())
         {
            const unsigned char r[] = { IAC, DO, c, IAC, SB, OPT_SPEED, 1, IAC, SE };
            send((const char *)r, c == OPT_SPEED ? 9 : 3);
            return;
         }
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
         if(sb.size() < 256) sb += char(c);
         return;

      case T_SBIAC:
         if(c == SE)
         {
            tstate = T_DATA;
            if(sb.size() >= 5 && (unsigned char)sb[0] == OPT_NAWS && !pet)
            {
               cols = ((unsigned char)sb[1] << 8) | (unsigned char)sb[2];
               rows = ((unsigned char)sb[3] << 8) | (unsigned char)sb[4];
            }
            if(sb.size() > 2 && (unsigned char)sb[0] == OPT_SPEED && sb[1] == 0 && thisComputer())
            {
               long n = atol(sb.c_str() + 2);
               if(n >= 75 && n <= 115200) dialSpeed = n;
            }
            if(sb.size() > 1 && (unsigned char)sb[0] == OPT_LOCATION && thisComputer())
            {
               dialId.clear();
               for(size_t i = 1; i < sb.size() && dialId.size() < 60; i++) if((unsigned char)sb[i] >= ' ') dialId += sb[i];
            }
            return;
         }
         sb += char(c);
         tstate = T_SB;
         return;
   }
}

/* PB-X: typed characters.  On a UTF-8 terminal a character from the
   CP437 set comes back as its CP437 byte, anything else as '?' */
void
TelnetConnection::key(int c)
{
   if(pet)                                     /* PB-X: PETSCII keys -> ASCII */
   {
      if(c >= 0x41 && c <= 0x5A) c = c - 0x41 + 'a';
      else if(c >= 0xC1 && c <= 0xDA) c = c - 0xC1 + 'A';
      else if(c >= 0x61 && c <= 0x7A) c = c - 0x61 + 'A';
      else if(c == 0x14) c = 8;                /* DEL */
      else if(c == 0x5F) c = 27;               /* the left-arrow key is Esc: a C64 has none */
      else if(c == 0xA4) c = '_';
      else if(c == 0xA0) c = ' ';              /* shift-space, shift-Return */
      else if(c == 0x8D) c = 13;
      else if(c == 0x13) { keys.push_back(27); keys.push_back('['); c = 'H'; }
      else if(c == 0x5C) c = 156;              /* pound */
      else if(c >= 0x80 && c != 0x91 && c != 0x9D) return;
      else if(c == 0x91 || c == 0x11 || c == 0x1D || c == 0x9D)
      {
         keys.push_back(27); keys.push_back('[');
         c = c == 0x91 ? 'A' : c == 0x11 ? 'B' : c == 0x1D ? 'C' : 'D';
      }
      else if(c == 0x0A) return;
      keys.push_back(c);
      return;
   }
   if(!utf8 || c < 128) { u8need = 0; keys.push_back(c); return; }
   if(u8need)
   {
      if((c & 0xC0) != 0x80) { u8need = 0; keys.push_back('?'); key(c); return; }
      u8cp = (u8cp << 6) | (c & 0x3F);
      if(--u8need) return;
      int out = '?';
      for(int i = 0; i < 128; i++) if(cp437_hi[i] == u8cp) { out = 128 + i; break; }
      keys.push_back(out);
      return;
   }
   if((c & 0xE0) == 0xC0)      { u8need = 1; u8cp = c & 0x1F; }
   else if((c & 0xF0) == 0xE0) { u8need = 2; u8cp = c & 0x0F; }
   else if((c & 0xF8) == 0xF0) { u8need = 3; u8cp = c & 0x07; }
   else keys.push_back('?');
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
