/*
 * netconn.hpp - a TCP client connection (IPv4 or IPv6), optionally TLS
 * (Mbed TLS), with line reading - for pbxnews (NNTP).
 */
#pragma once
#include <string>
#include <vector>
#include <cstdint>

class NetConn
{
public:
   NetConn();
   ~NetConn();

   /* connect to host:port (any address family); tls: negotiate TLS
      right away (NNTPS, port 563).  verify: check the server's
      certificate against caFile (PEM; empty = don't check, as
      Synchronet's NewsLink).  false + error() if it fails. */
   bool open(const std::string& host, int port, bool tls, int timeoutSec,
             bool verify = false, const std::string& caFile = "");
   void close();
   /* PB-X mail: TLS on an open connection (STARTTLS / STLS);
      client side: as open()'s; server side: our certificate and key (PEM) */
   bool startTls(const std::string& host, bool verify = false, const std::string& caFile = "");
   bool startServerTls(const std::string& certFile, const std::string& keyFile);
   /* take over an accepted socket (server side) */
   void attach(long long s, int timeoutSec);
   bool isTls() const { return tls != nullptr; }
   /* PB-X mail (DANE, RFC 7672): does a TLSA record (usage 2 or 3,
      selector 0/1, matching type 0/1/2) match the server's certificate?
      usage 3: the server's own certificate; usage 2: a certificate in the
      chain it sent, which must have signed the server's one for `host` */
   bool daneMatch(int usage, int selector, int mtype, const std::vector<uint8_t>& data, const std::string& host);
   const std::string& peer() const { return peerAddr; }
   void setPeer(const std::string& p) { peerAddr = p; }
   bool isOpen() const { return sock >= 0; }

   bool writeAll(const std::string& s);
   bool writeLine(const std::string& s) { dbgLine('>', s); return writeAll(s + "\r\n"); }
   /* PB-X debug log: protocol lines (credentials never written); quiet
      while message text is being sent */
   void setDebugQuiet(bool q) { dbgQuiet = q; }
   void dbgLine(char dir, const std::string& s);
   /* one line without its CR LF; false on timeout / closed */
   bool readLine(std::string& line);
   /* exactly n bytes (an IMAP literal) */
   bool readBytes(size_t n, std::string& out);
   /* everything until the other side closes (an FTP data connection) */
   bool readAll(std::string& out);
   /* what there is, 1..n bytes; 0 = the other side closed it, -1 = error */
   int readSome(char *p, int n);
   void setTimeout(int sec) { timeout = sec; }
   /* something to read within ms? (buffered or on the socket) */
   bool readable(int ms);
   /* a longer line ends the connection: nobody can fill the memory with one */
   void setMaxLine(size_t n) { maxLine = n; }
   bool timedOut() const { return err.compare(0, 9, "timed out") == 0; }
   void clearError() { err.clear(); }

   const std::string& error() const { return err; }

private:
   long long   sock;
   int         timeout;
   bool        useTls;
   std::string err;
   std::string peerAddr;
   bool        dbgQuiet = false;
   bool        dbgHideNext = false;
   char        dbgChallengeDir = 0;   /* the other side was just asked for a SASL answer (334 / +) */
   std::string buf;
   size_t      bufPos;
   size_t      maxLine = 4 * 1024 * 1024;
   struct Tls;
   Tls        *tls;

   int  rawRecv(char *p, int n);
   int  rawSend(const char *p, int n);
   int  recvSome(char *p, int n);
   friend int netconn_send_cb(void *, const unsigned char *, size_t);
   friend int netconn_recv_cb(void *, unsigned char *, size_t, unsigned int);
};

void netconn_startup();     /* WSAStartup on Windows */
