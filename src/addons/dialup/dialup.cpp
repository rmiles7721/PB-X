/*
 * dialup.cpp - PB-X add-on: callers with a modem (or a serial cable)
 *
 * PB-X itself only answers network calls.  This add-on runs in pbxd, looks
 * after the modems, answers them, and joins each call to PB-X's telnet port
 * on this computer, so a dial-up caller gets a node like everybody else.
 * One thread for each line; the settings are in ADDONS\DIALUP\DIALUP.INI.
 *
 * The idea (a program between the modem and the telnet port that passes the
 * speed and the caller ID on with the telnet options TERMINAL SPEED and SEND
 * LOCATION) is that of SEXPOTS by Rob Swindell, which does the same for
 * Synchronet: https://www.synchro.net.  The code here is PB-X's own.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  define NOMINMAX
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#  ifndef SETDTR
#    define SETDTR 5
#    define CLRDTR 6
#  endif
#else
#  include <arpa/inet.h>
#  include <errno.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <netinet/tcp.h>
#  include <poll.h>
#  include <sys/ioctl.h>
#  include <sys/socket.h>
#  include <termios.h>
#  include <unistd.h>
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include "pbx_addon.h"

typedef std::string S;
typedef std::map<S, S> Map;
static const PbxHost *g_host;
static std::atomic<bool> g_stop{false};
static std::vector<std::thread> g_threads;

static S trim(S s)
{
   while(!s.empty() && strchr(" \t\r\n", s.back())) s.pop_back();
   size_t a = s.find_first_not_of(" \t");
   return a == S::npos ? "" : s.substr(a);
}
static S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static S up(S s)  { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }
static void say(const S& s) { if(g_host && g_host->log) g_host->log(("dial-up: " + s).c_str()); }
static long long now_ms()
{
   return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
/* sleep, but not longer than pbxd wants to wait for us; false = stopping */
static bool rest(long long ms)
{
   for(long long end = now_ms() + ms; now_ms() < end && !g_stop; ) nap(int(std::min<long long>(50, end - now_ms() > 0 ? end - now_ms() : 0)));
   return !g_stop;
}

/* ------------------------------------------------------------ settings -- */
static std::map<S, Map> readIni(const S& file)
{
   std::map<S, Map> r;
   FILE *f = fopen(file.c_str(), "rb");
   if(!f) return r;
   char b[1024]; S sec;
   while(fgets(b, sizeof b, f))
   {
      S l = trim(b);
      if(l.empty() || l[0] == ';' || l[0] == '#') continue;
      if(l[0] == '[') { sec = low(trim(l.substr(1, l.find(']') - 1))); r[sec]; continue; }
      size_t e = l.find('=');
      if(e == S::npos) continue;
      S v = l.substr(e + 1);
      for(size_t i = 1; i < v.size(); i++)                  /* a comment: " ;" */
         if(v[i] == ';' && (v[i - 1] == ' ' || v[i - 1] == '\t')) { v.resize(i); break; }
      r[sec][low(trim(l.substr(0, e)))] = trim(v);
   }
   fclose(f);
   return r;
}

struct Line
{
   S    name, device, init, answer, hangup, down, host;
   long speed = 115200, minSpeed = 0;
   int  rings = 1, port = 0, answerWait = 60, reinit = 60, settle = 1000;
   bool modem = true, dcd = true, rtscts = true, telnet = true, callerId = false, debug = false;
};

/* ---------------------------------------------------------- serial port -- */
class Serial
{
public:
   ~Serial() { close(); }
#ifdef _WIN32
   bool open(const Line& l, S& why)
   {
      close();
      S dev = l.device; if(dev.compare(0, 2, "\\\\") != 0) dev = "\\\\.\\" + dev;
      h = CreateFileA(dev.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
      if(h == INVALID_HANDLE_VALUE)
      {
         DWORD e = GetLastError();
         why = e == ERROR_ACCESS_DENIED ? "another program has it open" : e == ERROR_FILE_NOT_FOUND ? "there is no such port" : "error " + std::to_string(e);
         return false;
      }
      SetupComm(h, 16384, 4096);
      DCB d; memset(&d, 0, sizeof d); d.DCBlength = sizeof d;
      if(!GetCommState(h, &d)) { why = "it is not a serial port"; close(); return false; }
      d.BaudRate = DWORD(l.speed); d.ByteSize = 8; d.Parity = NOPARITY; d.StopBits = ONESTOPBIT;
      d.fBinary = TRUE; d.fParity = FALSE; d.fNull = FALSE; d.fErrorChar = FALSE; d.fAbortOnError = FALSE;
      d.fOutX = d.fInX = FALSE; d.fOutxDsrFlow = FALSE; d.fDsrSensitivity = FALSE;
      d.fOutxCtsFlow = l.rtscts; d.fRtsControl = l.rtscts ? RTS_CONTROL_HANDSHAKE : RTS_CONTROL_ENABLE;
      d.fDtrControl = DTR_CONTROL_ENABLE;
      if(!SetCommState(h, &d)) { why = "it can't be set to " + std::to_string(l.speed) + " bps"; close(); return false; }
      COMMTIMEOUTS t = { MAXDWORD, 0, 0, 0, 250 };          /* reads: what is there; writes: at most 1/4 second */
      SetCommTimeouts(h, &t);
      return true;
   }
   void close() { if(h != INVALID_HANDLE_VALUE) CloseHandle(h); h = INVALID_HANDLE_VALUE; }
   int read(char *b, int n) { DWORD r = 0; if(!ReadFile(h, b, DWORD(n), &r, NULL)) return trouble() ? -1 : 0; return int(r); }
   int write(const char *b, int n) { DWORD r = 0; if(!WriteFile(h, b, DWORD(n), &r, NULL)) return trouble() ? -1 : int(r); return int(r); }
   /* 1 = carrier, 0 = none, -1 = this port can't tell */
   int carrier() { DWORD s = 0; return GetCommModemStatus(h, &s) ? (s & MS_RLSD_ON ? 1 : 0) : -1; }
   void dtr(bool on) { EscapeCommFunction(h, on ? SETDTR : CLRDTR); }
   /* bytes the port still has to send */
   int waiting() { COMSTAT s; DWORD e; return ClearCommError(h, &e, &s) ? int(s.cbOutQue) : 0; }
   void dropAll() { PurgeComm(h, PURGE_TXABORT | PURGE_TXCLEAR | PURGE_RXCLEAR); }
private:
   HANDLE h = INVALID_HANDLE_VALUE;
   /* a line error is cleared and forgotten; a port that is gone (USB modem unplugged) is trouble */
   bool trouble() { COMSTAT s; DWORD e; return !ClearCommError(h, &e, &s); }
#else
   bool open(const Line& l, S& why)
   {
      close();
      S dev = l.device; if(dev.find('/') == S::npos) dev = "/dev/" + dev;
      fd = ::open(dev.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
      if(fd < 0) { why = strerror(errno); return false; }
      struct termios t;
      if(tcgetattr(fd, &t) != 0) { why = "it is not a serial port"; close(); return false; }
      cfmakeraw(&t);
      t.c_cflag |= CLOCAL | CREAD; t.c_cflag &= ~CSTOPB;
      if(l.rtscts) t.c_cflag |= CRTSCTS; else t.c_cflag &= ~CRTSCTS;
      t.c_cc[VMIN] = 0; t.c_cc[VTIME] = 0;
      static const struct { long n; speed_t s; } R[] = { { 300, B300 }, { 1200, B1200 }, { 2400, B2400 }, { 4800, B4800 }, { 9600, B9600 },
         { 19200, B19200 }, { 38400, B38400 }, { 57600, B57600 }, { 115200, B115200 }, { 230400, B230400 } };
      bool ok = false;
      for(auto& r : R) if(r.n == l.speed) { cfsetispeed(&t, r.s); cfsetospeed(&t, r.s); ok = true; }
      if(!ok || tcsetattr(fd, TCSANOW, &t) != 0) { why = "it can't be set to " + std::to_string(l.speed) + " bps"; close(); return false; }
      return true;
   }
   void close() { if(fd >= 0) ::close(fd); fd = -1; }
   int read(char *b, int n) { ssize_t r = ::read(fd, b, size_t(n)); return r >= 0 ? int(r) : errno == EAGAIN || errno == EINTR ? 0 : -1; }
   int write(const char *b, int n)
   {
      struct pollfd p = { fd, POLLOUT, 0 };
      if(poll(&p, 1, 250) <= 0) return 0;
      ssize_t r = ::write(fd, b, size_t(n));
      return r >= 0 ? int(r) : errno == EAGAIN || errno == EINTR ? 0 : -1;
   }
   int carrier() { int m = 0; return ioctl(fd, TIOCMGET, &m) == 0 ? (m & TIOCM_CAR ? 1 : 0) : -1; }
   void dtr(bool on) { int m = TIOCM_DTR; ioctl(fd, on ? TIOCMBIS : TIOCMBIC, &m); }
   int waiting() { int n = 0; return ioctl(fd, TIOCOUTQ, &n) == 0 ? n : 0; }
   void dropAll() { tcflush(fd, TCIOFLUSH); }
private:
   int fd = -1;
#endif
};

/* -------------------------------------------------------------- network -- */
#ifdef _WIN32
typedef SOCKET sock_t;
static const sock_t NOSOCK = INVALID_SOCKET;
static void closeSock(sock_t s) { closesocket(s); }
static bool wouldBlock() { return WSAGetLastError() == WSAEWOULDBLOCK; }
static void noBlock(sock_t s) { u_long on = 1; ioctlsocket(s, FIONBIO, &on); }
#else
typedef int sock_t;
static const sock_t NOSOCK = -1;
static void closeSock(sock_t s) { ::close(s); }
static bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
static void noBlock(sock_t s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static sock_t dial(const S& host, int port)
{
   struct addrinfo hint, *list = NULL;
   memset(&hint, 0, sizeof hint); hint.ai_socktype = SOCK_STREAM; hint.ai_family = AF_UNSPEC;
   if(getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hint, &list) != 0) return NOSOCK;
   sock_t s = NOSOCK;
   for(struct addrinfo *a = list; a; a = a->ai_next)
   {
      s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
      if(s == NOSOCK) continue;
      /* a small buffer: the BBS should not be far ahead of a slow modem (Stop
         keys, and the timeouts of file transfers) */
      int n = 4096; setsockopt(s, SOL_SOCKET, SO_RCVBUF, (const char *)&n, sizeof n);
      int one = 1;  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
      if(connect(s, a->ai_addr, int(a->ai_addrlen)) == 0) break;
      closeSock(s); s = NOSOCK;
   }
   freeaddrinfo(list);
   if(s != NOSOCK) noBlock(s);
   return s;
}

/* ------------------------------------------------- telnet, client side -- */
enum : unsigned char { IAC = 255, DONT = 254, DO = 253, WONT = 252, WILL = 251, SB = 250, SE = 240,
                       O_BINARY_ = 0, O_ECHO = 1, O_SGA = 3, O_LOCATION = 23, O_SPEED = 32 };
class Telnet
{
public:
   Telnet(bool on, long bps, const S& who) : on(on), bps(bps), who(who) {}
   /* what is said first: the two things the BBS may want to know */
   S hello() { return on ? cmd(WILL, O_SPEED) + (who.empty() ? S() : cmd(WILL, O_LOCATION)) : S(); }
   S toBbs(const char *b, int n)
   {
      S o;
      for(int i = 0; i < n; i++) { o += b[i]; if(on && (unsigned char)b[i] == IAC) o += b[i]; }
      return o;
   }
   /* from the BBS: returns the caller's text, answers go to reply */
   S fromBbs(const char *b, int n, S& reply)
   {
      if(!on) return S(b, size_t(n));
      S o;
      for(int i = 0; i < n; i++)
      {
         unsigned char c = (unsigned char)b[i];
         switch(st)
         {
            case 0: if(c == IAC) st = 1; else o += char(c); break;
            case 1:
               if(c == IAC) { o += char(c); st = 0; }
               else if(c >= WILL) { verb = c; st = 2; }
               else if(c == SB) { sub.clear(); st = 3; }
               else st = 0;
               break;
            case 2: option(verb, c, reply); st = 0; break;
            case 3: if(c == IAC) st = 4; else if(sub.size() < 200) sub += char(c); break;
            case 4:
               if(c == SE)
               {
                  st = 0;
                  if(sub.size() >= 2 && (unsigned char)sub[0] == O_SPEED && sub[1] == 1)
                     reply += cmd(SB, O_SPEED) + S(1, '\0') + std::to_string(bps) + "," + std::to_string(bps) + char(IAC) + char(SE);
               }
               else st = 3;
               break;
         }
      }
      return o;
   }
private:
   bool on; long bps; S who;
   int st = 0; unsigned char verb = 0; S sub;
   bool mine[256] = {}, his[256] = {};
   static S cmd(unsigned char v, unsigned char o) { S s; s += char(IAC); s += char(v); s += char(o); return s; }
   void option(unsigned char v, unsigned char o, S& r)
   {
      if(v == WILL)
      {
         bool ok = o == O_ECHO || o == O_SGA || o == O_BINARY_;
         if(ok && his[o]) return;
         his[o] = ok; r += cmd(ok ? DO : DONT, o);
      }
      else if(v == DO)
      {
         if(o == O_LOCATION && !who.empty())
         {
            if(!mine[o]) { r += cmd(SB, o); r += who; r += char(IAC); r += char(SE); }
            mine[o] = true; return;
         }
         if(o == O_SPEED) { mine[o] = true; return; }        /* it was offered; the BBS asks with SB */
         bool ok = o == O_SGA || o == O_BINARY_;
         if(ok && mine[o]) return;
         mine[o] = ok; r += cmd(ok ? WILL : WONT, o);
      }
      else if(v == WONT) { if(his[o])  { his[o] = false;  r += cmd(DONT, o); } }
      else               { if(mine[o]) { mine[o] = false; r += cmd(WONT, o); } }
   }
};

/* ---------------------------------------------------------- the modem -- */
struct Call { long bps = 0; S number, name; };

class Modem
{
public:
   Modem(const Line& l) : L(l) {}
   void run()
   {
      S last;
      while(!g_stop)
      {
         S why;
         if(!port.open(L, why))
         {
            if(why != last) log("can't open " + L.device + ": " + why + " (tried again every 30 seconds)");
            last = why;
            if(!rest(30000)) break;
            continue;
         }
         last.clear();
         if(session()) continue;
         port.close();
         if(!g_stop) rest(10000);
      }
      if(up_ && L.modem) { port.dtr(false); nap(250); }
      port.close();
   }

private:
   Line L; Serial port; S lineBuf; bool up_ = false;
   void log(const S& s)   { say(L.name + ": " + s); }
   void debug(const S& s) { if(L.debug) log(s); }

   /* one line from the modem, or false when none came within ms (gone: the port is gone) */
   bool gone = false;
   bool getLine(S& out, long long ms)
   {
      for(long long end = now_ms() + ms; ; )
      {
         char c; int n = 0;
         while((n = port.read(&c, 1)) == 1)
         {
            if(c == '\r' || c == '\n')
            {
               out = trim(lineBuf); lineBuf.clear();
               if(!out.empty()) { debug("modem says: " + out); return true; }
            }
            else if((unsigned char)c >= ' ' && lineBuf.size() < 200) lineBuf += c;
         }
         if(n < 0) { gone = true; return false; }
         if(g_stop || now_ms() >= end) return false;
         nap(10);
      }
   }
   void put(const S& s)
   {
      for(size_t at = 0, tries = 0; at < s.size() && tries < 40 && !gone; )
      {
         int n = port.write(s.data() + at, int(s.size() - at));
         if(n < 0) gone = true; else if(n == 0) tries++; else at += size_t(n);
      }
   }
   /* a command string: ~ waits half a second, ^M is a control key */
   void sendCommand(const S& c)
   {
      debug("to the modem: " + c);
      for(size_t i = 0; i < c.size(); i++)
      {
         if(c[i] == '~') { rest(500); continue; }
         if(c[i] == '^' && i + 1 < c.size()) { i++; put(S(1, c[i] == '^' ? '^' : char(c[i] & 0x1F))); continue; }
         put(S(1, c[i]));
      }
      put("\r");
   }
   bool command(const S& c)
   {
      for(int tries = 0; tries < 3 && !gone && !g_stop; tries++)
      {
         lineBuf.clear();
         sendCommand(c);
         S r;
         for(long long end = now_ms() + 5000; getLine(r, end - now_ms()); )
         {
            S u = up(r);
            if(u == "OK" || u == "0") return true;
            if(u.find("ERROR") != S::npos || u == "4") { log("the modem doesn't know the command " + c); return false; }
         }
         port.dtr(false); rest(500); port.dtr(true); rest(500);
      }
      if(!gone && !g_stop) log("no answer from the modem to " + c);
      return false;
   }
   bool setUp()
   {
      port.dropAll(); port.dtr(false); rest(500); port.dtr(true); rest(300);
      S s = L.init;
      while(!s.empty())
      {
         size_t b = s.find('|'); S one = trim(s.substr(0, b)); s = b == S::npos ? "" : s.substr(b + 1);
         if(!one.empty() && !command(one)) return false;
      }
      return true;
   }

   static long number(const S& s) { size_t i = s.find_first_of("0123456789"); return i == S::npos ? 0 : atol(s.c_str() + i); }
   static S value(const S& s) { size_t e = s.find('='); return e == S::npos ? "" : trim(s.substr(e + 1)); }

   /* wait for a call and answer it: 1 = a caller, 0 = set the modem up again, -1 = trouble */
   int waitForCall(Call& c)
   {
      long long start = now_ms(), lastRing = 0, answered = 0; int rings = 0; long carrierRate = 0;
      bool told = false;
      while(!g_stop)
      {
         if(!L.modem)                                       /* a cable */
         {
            int cd = L.dcd ? port.carrier() : -1;
            if(cd == 1) return 1;
            char b[64]; int n = port.read(b, sizeof b);
            if(n < 0) return -1;
            if(n > 0 && cd < 0) return 1;                   /* no carrier signal: a key is the call */
            if(!rest(50)) return -1;
            continue;
         }
         S r;
         if(getLine(r, 250))
         {
            S u = up(r);
            if(u == "RING" || u == "2" || u.compare(0, 5, "RING ") == 0)
            {
               if(now_ms() - lastRing > 8000) { rings = 0; c = Call(); told = false; }
               lastRing = now_ms(); rings++;
               if(!told) { log("ringing"); told = true; }
               if(!answered && L.rings > 0 && rings >= L.rings && !L.answer.empty()) { answered = now_ms(); sendCommand(L.answer); }
            }
            else if(u.compare(0, 4, "NMBR") == 0) { if(c.number.empty()) c.number = value(r); }
            else if(u.compare(0, 4, "NAME") == 0) c.name = value(r);
            else if(u.compare(0, 7, "CARRIER") == 0) carrierRate = number(r);
            else if(u.compare(0, 7, "CONNECT") == 0)
            {
               c.bps = carrierRate ? carrierRate : number(r) ? number(r) : 300;
               return 1;
            }
            else if(answered && (u.compare(0, 10, "NO CARRIER") == 0 || u == "ERROR" || u == "BUSY" || u == "NO ANSWER"))
            {
               log("no connection (" + r + ")");
               return 0;
            }
            continue;
         }
         if(gone) return -1;
         if(answered && now_ms() - answered > L.answerWait * 1000LL) { log("no connection"); return 0; }
         if(!answered && L.reinit > 0 && now_ms() - start > L.reinit * 60000LL && now_ms() - lastRing > 10000) return 0;
      }
      return -1;
   }

   void hangUp()
   {
      port.dropAll();
      port.dtr(false); rest(L.modem ? 1000 : 500); port.dtr(true);
      if(!L.modem || !L.dcd) { if(L.modem) escape(); return; }
      for(int i = 0; i < 20 && port.carrier() == 1; i++) rest(100);
      if(port.carrier() == 1) escape();
   }
   void escape() { if(L.hangup.empty() || g_stop) return; rest(1100); put("+++"); rest(1100); put(L.hangup + "\r"); rest(1000); }

   /* the call: bytes both ways until one side ends it; returns why */
   S bridge(sock_t s, Call& c)
   {
      S who = trim(c.number + (c.name.empty() ? "" : " " + c.name));
      Telnet t(L.telnet, c.bps ? c.bps : L.speed, who);
      S toNet = t.hello(), toLine, tail;
      long long lastCd = 0, closedAt = 0; bool bbsDone = false; S why;
      int cdSeen = L.dcd ? port.carrier() : -1;
      long long start = now_ms();
      while(!g_stop)
      {
         bool idle = true; char b[4096]; int n;
         /* the caller */
         if(toNet.size() < 16384 && (n = port.read(b, sizeof b)) != 0)
         {
            if(n < 0) { gone = true; return "the port is gone"; }
            idle = false; toNet += t.toBbs(b, n);
            if(L.modem)                                     /* the modem's word that the call is over */
            {
               tail += S(b, size_t(n)); if(tail.size() > 40) tail.erase(0, tail.size() - 40);
               if(cdSeen < 0 && tail.size() >= 14 && tail.compare(tail.size() - 14, 14, "\r\nNO CARRIER\r\n") == 0) return "the caller hung up";
            }
         }
         if(!toNet.empty())
         {
            n = int(send(s, toNet.data(), toNet.size(), MSG_NOSIGNAL));
            if(n > 0) { toNet.erase(0, size_t(n)); idle = false; }
            else if(n < 0 && !wouldBlock()) bbsDone = true;
         }
         /* the BBS */
         if(!bbsDone && toLine.size() < 2048)
         {
            n = int(recv(s, b, 2048, 0));
            if(n > 0) { idle = false; toLine += t.fromBbs(b, n, toNet); }
            else if(n == 0 || !wouldBlock()) bbsDone = true;
         }
         if(!toLine.empty())
         {
            n = port.write(toLine.data(), int(std::min<size_t>(toLine.size(), 512)));
            if(n < 0) { gone = true; return "the port is gone"; }
            if(n > 0) { toLine.erase(0, size_t(n)); idle = false; }
         }
         else if(bbsDone)                                   /* the goodbye screen first, then the phone */
         {
            if(!closedAt) closedAt = now_ms();
            if((port.waiting() == 0 && now_ms() - closedAt > 1500) || now_ms() - closedAt > 30000) return "the BBS ended the call";
         }
         if(cdSeen >= 0 && now_ms() - lastCd > 200)
         {
            lastCd = now_ms();
            int cd = port.carrier();
            if(cd == 1) cdSeen = 1;
            else if(cd == 0 && (cdSeen == 1 || now_ms() - start > 10000)) return "the caller hung up";
         }
         if(idle) nap(5);
      }
      return "pbxd is ending";
   }

   /* false: the port has to be opened again */
   bool session()
   {
      gone = false; up_ = true;
      if(L.modem) { if(!setUp()) return false; }
      else { port.dtr(true); }
      if(!ready) { log("ready on " + L.device + (L.modem ? S(L.rings > 0 ? ", answers after " + std::to_string(L.rings) + (L.rings == 1 ? " ring" : " rings") : ", the modem answers by itself") : S(", cable"))); ready = true; }
      Call c;
      int r = waitForCall(c);
      if(g_stop || r < 0) { ready = false; return false; }
      if(r == 0) { if(L.modem) hangUp(); return !gone; }
      if(L.modem)                                           /* what comes now is the end of the modem's line, or noise */
      {
         rest(L.settle);
         char b[256]; while(port.read(b, sizeof b) > 0) {}
      }
      if(c.number == "P" || c.number == "O") c.number = c.number == "P" ? "private" : "out of area";
      if(c.name == "P" || c.name == "O") c.name.clear();
      S what = (L.modem ? "call at " + std::to_string(c.bps) + " bps" : S("caller")) + (c.number.empty() ? "" : " from " + c.number) + (c.name.empty() ? "" : " (" + c.name + ")");
      if(L.minSpeed && L.modem && c.bps < L.minSpeed)
      {
         log(what + ": slower than MinSpeed"); hangUp(); return !gone;
      }
      sock_t s = dial(L.host, L.port);
      if(s == NOSOCK)
      {
         log(what + ", but " + L.host + " port " + std::to_string(L.port) + " doesn't answer");
         if(!L.down.empty()) { put("\r\n" + L.down + "\r\n"); rest(2000); }
         hangUp(); return !gone;
      }
      log(what);
      long long t0 = now_ms();
      S why = bridge(s, c);
      closeSock(s);
      long long sec = (now_ms() - t0) / 1000;
      char m[40]; snprintf(m, sizeof m, "%lld:%02lld", sec / 60, sec % 60);
      log("end of the call after " + S(m) + ", " + why);
      if(!gone) hangUp();
      /* a cable without a carrier signal: what is typed now is the next call */
      return !gone;
   }
   bool ready = false;
};

/* ------------------------------------------------------------ add-on -- */
static S iniFile()
{
   S d = g_host->addon_dir ? g_host->addon_dir : "";
#ifdef _WIN32
   return d + "DIALUP\\DIALUP.INI";
#else
   return d + "DIALUP/DIALUP.INI";
#endif
}

static int hostPort()
{
   char b[32] = "";
   return g_host->setting && g_host->setting("Telnet", "Port", b, sizeof b) > 0 && atoi(b) > 0 ? atoi(b) : 23;
}

static bool on(const Map& m, const char *k, bool d)
{
   auto i = m.find(k); if(i == m.end() || i->second.empty()) return d;
   return strchr("yYtT1", i->second[0]) != NULL;
}
static S text(const Map& m, const char *k, const char *d) { auto i = m.find(k); return i == m.end() ? S(d) : i->second; }
static long num(const Map& m, const char *k, long d) { auto i = m.find(k); return i == m.end() || i->second.empty() ? d : atol(i->second.c_str()); }

static int PBX_ADDON_CALL a_start(void)
{
   std::map<S, Map> ini = readIni(iniFile());
   std::vector<std::pair<S, Map>> lines;
   Map base = ini["dialup"];
   if(base.empty()) { say("no settings: " + iniFile()); return 0; }
   if(!on(base, "enabled", false)) { say("off (Enabled = No in DIALUP.INI)"); return 0; }
   lines.push_back({ "line 1", base });
   for(auto& s : ini)
      if(s.first.compare(0, 5, "line ") == 0)
      {
         Map m = base;                                      /* what a line doesn't say is as in [Dialup] */
         m.erase("device");
         for(auto& v : s.second) m[v.first] = v.second;
         if(s.first == "line 1") lines[0].second = m; else lines.push_back({ s.first, m });
      }
   g_stop = false;
   std::vector<S> seen;
   for(auto& x : lines)
   {
      const Map& m = x.second; Line l;
      l.name = x.first; l.device = text(m, "device", "");
      if(l.device.empty() || !on(m, "enabled", true)) continue;
      if(std::find(seen.begin(), seen.end(), up(l.device)) != seen.end()) { say(l.name + ": " + l.device + " is used by another line"); continue; }
      seen.push_back(up(l.device));
      l.modem    = low(text(m, "type", "modem")).compare(0, 5, "cable") != 0;
      l.speed    = num(m, "speed", 115200);
      l.init     = text(m, "init", "AT&F|ATE0V1Q0S0=0&C1&D2");
      l.callerId = on(m, "callerid", false);
      if(l.callerId) { S c = text(m, "calleridinit", "AT+VCID=1"); if(!c.empty()) l.init += "|" + c; }
      l.answer   = text(m, "answer", "ATA");
      l.hangup   = text(m, "hangup", "ATH");
      l.rings    = int(num(m, "rings", l.callerId ? 2 : 1));
      if(l.callerId && l.rings == 1) l.rings = 2;           /* the number comes after the first ring */
      l.answerWait = int(std::max(10L, num(m, "answerwait", 60)));
      l.reinit   = int(num(m, "reinit", 60));
      l.settle   = int(num(m, "settle", 1000));
      l.minSpeed = num(m, "minspeed", 0);
      l.dcd      = on(m, "carrier", true);
      l.rtscts   = on(m, "rtscts", true);
      l.telnet   = on(m, "telnet", true);
      l.debug    = on(m, "debug", false);
      l.host     = text(m, "host", ""); if(l.host.empty()) l.host = "127.0.0.1";
      l.port     = int(num(m, "port", 0)); if(l.port <= 0) l.port = hostPort();
      l.down     = text(m, "downtext", "");
      g_threads.emplace_back([l] { try { Modem(l).run(); } catch(...) { say(l.name + ": ended by an error"); } });
   }
   if(g_threads.empty()) say("no Device in DIALUP.INI");
   return 0;
}

static void PBX_ADDON_CALL a_stop(void)
{
   g_stop = true;
   for(auto& t : g_threads) if(t.joinable()) t.join();
   g_threads.clear();
}

static int PBX_ADDON_CALL a_load(const PbxHost *h)
{
   if(!h || h->api < 1) return 1;
   g_host = h;
#ifdef _WIN32
   WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
#endif
   return 0;
}

static const PbxAddon g_addon = {
   PBX_ADDON_API, sizeof(PbxAddon), "DIALUP", "1.0",
   "Answers modems and serial cables",
   a_load, a_stop, a_start, a_stop, NULL, NULL
};

extern "C" PBX_ADDON_EXPORT const PbxAddon * PBX_ADDON_CALL pbx_addon_entry(void) { return &g_addon; }
