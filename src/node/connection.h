/*
 * connection.h - the caller's connection for a PB-X node
 *
 *   TerminalConnection  this console / terminal window (a local logon)
 *   TelnetConnection    a TCP socket speaking telnet (handed over by
 *                       pbxd, or any server that passes a socket handle
 *                       the way DOOR32.SYS does)
 *
 * Both are PbxConsole objects: ProBoard's I/O code (io.cpp, through the
 * FOSSIL layer in fossil.cpp) writes finished bytes to out() and reads
 * keys with keyReady()/readKey().
 */
#ifndef PBX_CONNECTION_H
#define PBX_CONNECTION_H

#include "petscii.hpp"
#include <cstdint>
#include <deque>
#include <string>

#include "session.hpp"

class TerminalConnection : public PbxConsole
{
public:
   TerminalConnection();
   ~TerminalConnection() override;

   void out(const std::string& s) override;
   void flush() override;
   bool keyReady() override;
   int  readKey() override;
   bool carrier() override { return !closed; }
   void log(int level, const char *text) override;

private:
   bool closed = false;
   std::deque<int> pending;
   bool poll(int timeoutMs);
#ifndef _WIN32
   bool rawMode = false;
   char saved[256];          /* struct termios, kept opaque here */
#endif
};

#define PBX_WINDOW_FILE "WINDOW.TXT"

class TelnetConnection : public PbxConsole
{
public:
   /* 'sock' is a connected socket (SOCKET on Windows, fd elsewhere) */
   explicit TelnetConnection(intptr_t sock);
   ~TelnetConnection() override;

   void out(const std::string& s) override;
   void flush() override;
   bool keyReady() override;
   int  readKey() override;
   bool carrier() override { return !closed; }
   void log(int level, const char *text) override;

   void hangUp();
   const std::string& peer() const { return peerName; }

   intptr_t    socketHandle() override { return sock; }
   const char *protocol()     override { return !proto.empty() ? proto.c_str() : rlogin ? "rlogin" : "telnet"; }
   std::string peerAddress()  override { return peerName; }
   std::string rloginClientUser() override { return rClient; }
   std::string rloginServerUser() override { return rUser; }
   std::string rloginTerminal()   override { return rTerm; }
   bool        rloginTrusted() override    { return rTrusted; }
   void        setRloginTrusted(bool t)    { rTrusted = t; }
   int         termCols()     override { return cols; }
   int         termRows()     override { return rows; }
   int  width()  const { return cols; }
   int  height() const { return rows; }

   /* the telnet negotiation PB-X opens with (echo, binary, NAWS ...) */
   void negotiate();

   /* PB-X: character set.  ProBoard works in CP437; a UTF-8 terminal
      gets each byte 128-255 as its UTF-8 character and its UTF-8 typing
      back as CP437.  mode: 0 = CP437, 1 = UTF-8, 2 = find out (a cursor
      position test: one UTF-8 character moves the cursor 1 column on a
      UTF-8 terminal and 3 on a CP437 one) */
   void setCharset(int mode);

   /* PB-X: a caller relayed by pbxd (SSH, TLS, WebSocket): the real
      address, and for SSH no telnet commands at all (raw bytes) */
   void setPeer(const std::string& a) { if(!a.empty()) peerName = a; }
   void setRaw(const std::string& name, int c, int r) { rlogin = true; proto = name; if(c > 0) cols = c; if(r > 0) rows = r; }
   /* PB-X: where pbxd writes an SSH caller's new window size (NODE<n>\WINDOW.TXT) */
   void setSizeFile(const std::string& f) { sizeFile = f; }
   void setProtocol(const std::string& name) { proto = name; }

   /* PB-X: a dial-up caller, joined to this port by the DIALUP add-on (or
      SEXPOTS) on this computer: the modem's speed, 0 = not one, and caller ID */
   long dialupSpeed() const { return dialSpeed; }
   std::string dialupId() override { return dialId; }

   /* PB-X: an rlogin caller (RFC 1282): no telnet commands; the client
      first sends \0 client-user \0 server-user \0 terminal/speed \0, and
      after it is asked (0x80, urgent) its window size, then each new one */
   bool rloginHandshake();
   const std::string& rloginUser() const { return rUser; }
   bool isUtf8() const { return utf8; }

   /* PB-X: a caller on a PETSCII port (40 or 80 columns): no telnet
      terminal tests; the lower-case character set is switched on at
      once (before the login, so typed passwords keep their case) */
   void setPetscii(int columns);
   bool petscii() override { return pet; }
   void outRaw(const std::string& s) override;

private:
   intptr_t    sock;
   bool        closed = false;
   std::string obuf;
   std::deque<int> keys;
   std::string peerName;
   int         cols = 80, rows = 25;
   bool        utf8 = false;
   bool        pet = false;
   PetsciiOut  petOut;            /* CP437 + ANSI -> PETSCII */
   bool        rlogin = false;      /* also set for raw (SSH) callers: no IAC handling */
   std::string proto;               /* "ssh", "telnet-tls", "websocket" (pbxd relays) */
   std::string rUser, rTerm, rClient;
   long        dialSpeed = 0;
   std::string dialId;
   bool thisComputer() const;
   bool rTrusted = false;
   int         u8need = 0;        /* UTF-8 typing: bytes still to come */
   unsigned    u8cp = 0;

   /* telnet input parser */
   enum { T_DATA, T_IAC, T_OPT, T_SB, T_SBIAC } tstate = T_DATA;
   int         tcmd = 0;
   std::string sb;
   bool        lastCR = false;
   std::string winMsg;               /* an rlogin window size message, as far as it is here */
   bool        gotSize = false;
   std::string sizeFile;
   uint32_t    sizeTicks = 0;
   void setSize(int c, int r);
   void readSizeFile();

   bool fill(int timeoutMs);          /* read from the socket */
   void feed(unsigned char c);        /* telnet protocol, keys -> 'keys' */
   void send(const char *p, size_t n);
   void key(int c);                   /* one typed character (UTF-8 aware) */
};

/* Socket library set-up (WSAStartup on Windows) */
bool pbx_sockets_init();

#endif
