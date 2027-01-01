/*
 * pbxsecure.cpp - PB-X: SSH, telnet over TLS and WebSocket callers (task 18)
 *
 * See pbxsecure.hpp.  TLS: Mbed TLS (src/ext/mbedtls), the same PEM
 * certificate and key the mail server uses unless PBX.INI says others.
 * SSH: libssh (src/ext/libssh, LGPL 2.1) on Mbed TLS; any user name and
 * password is accepted at the SSH level - the caller then logs on to the
 * BBS as usual (as Mystic does).  WebSocket: RFC 6455, binary frames both
 * ways (fTelnet / xterm.js style web terminals), plain or over TLS.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <map>
#include <memory>
#include <thread>
#include <algorithm>
#include <atomic>
#include <deque>
#include "pbx_netaddr.hpp"
#include "pbxsecure.hpp"

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
typedef SOCKET sock_t;
#  define closeSock closesocket
#else
#  include <unistd.h>
#  include <fcntl.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <arpa/inet.h>
#  include <sys/socket.h>
#  include <sys/select.h>
#  include <sys/stat.h>
typedef int sock_t;
#  define closeSock ::close
#endif

#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/pk.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/sha1.h"
#include "mbedtls/base64.h"
#include "mbedtls/error.h"
#include "psa/crypto.h"
#ifndef MBEDTLS_ERR_NET_CONN_RESET
#  define MBEDTLS_ERR_NET_CONN_RESET -0x0050
#endif

#include <libssh/libssh.h>
#include <libssh/server.h>

/* ------------------------------------------------------------------ */
/* log lines from the threads                                          */
/* ------------------------------------------------------------------ */

static std::mutex               g_logMx;
static std::vector<std::string> g_log;

static void slog(const char *fmt, ...)
{
   char b[600];
   va_list va;
   va_start(va, fmt);
   vsnprintf(b, sizeof b, fmt, va);
   va_end(va);
   std::lock_guard<std::mutex> l(g_logMx);
   g_log.push_back(b);
}

std::vector<std::string> sec_take_log()
{
   std::lock_guard<std::mutex> l(g_logMx);
   std::vector<std::string> v;
   v.swap(g_log);
   return v;
}

void sec_no_inherit(intptr_t s)
{
#ifdef _WIN32
   SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);
#else
   int f = fcntl((int)s, F_GETFD);
   if(f >= 0) fcntl((int)s, F_SETFD, f | FD_CLOEXEC);
#endif
}

/* ------------------------------------------------------------------ */
/* socket helpers                                                      */
/* ------------------------------------------------------------------ */

static int waitRead(sock_t s, int ms)
{
   fd_set fs; FD_ZERO(&fs); FD_SET(s, &fs);
   timeval tv = { ms / 1000, (ms % 1000) * 1000 };
   return select(int(s) + 1, &fs, NULL, NULL, ms < 0 ? NULL : &tv);
}

static bool sendAll(sock_t s, const char *p, size_t n)
{
   while(n)
   {
      int k = (int)send(s, p, int(n), 0);
      if(k <= 0) return false;
      p += k; n -= size_t(k);
   }
   return true;
}

bool sec_make_pair(intptr_t& relayEnd, intptr_t& nodeEnd)
{
   sock_t l = socket(AF_INET, SOCK_STREAM, 0);
#ifdef _WIN32
   if(l == INVALID_SOCKET) return false;
#else
   if(l < 0) return false;
#endif
   sockaddr_in a; memset(&a, 0, sizeof a);
   a.sin_family = AF_INET;
   a.sin_addr.s_addr = htonl(0x7F000001);
   a.sin_port = 0;
   socklen_t al = sizeof a;
   if(bind(l, (sockaddr *)&a, sizeof a) || listen(l, 1) || getsockname(l, (sockaddr *)&a, &al))
   { closeSock(l); return false; }
   sock_t c = socket(AF_INET, SOCK_STREAM, 0);
   if(connect(c, (sockaddr *)&a, sizeof a)) { closeSock(c); closeSock(l); return false; }
   sock_t n = accept(l, NULL, NULL);
   closeSock(l);
#ifdef _WIN32
   if(n == INVALID_SOCKET) { closeSock(c); return false; }
#else
   if(n < 0) { closeSock(c); return false; }
#endif
   int one = 1;
   setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
   setsockopt(n, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
   relayEnd = (intptr_t)c;
   nodeEnd = (intptr_t)n;
   sec_no_inherit(relayEnd);
   return true;
}

/* ------------------------------------------------------------------ */
/* TLS                                                                 */
/* ------------------------------------------------------------------ */

/* the loaded certificate; a reload makes a new one, callers already on
   keep the one they started with */
struct TlsBundle
{
   mbedtls_ssl_config conf;
   mbedtls_x509_crt   cert;
   mbedtls_pk_context key;
   TlsBundle()  { mbedtls_ssl_config_init(&conf); mbedtls_x509_crt_init(&cert); mbedtls_pk_init(&key); }
   ~TlsBundle() { mbedtls_ssl_config_free(&conf); mbedtls_x509_crt_free(&cert); mbedtls_pk_free(&key); }
};
static std::shared_ptr<TlsBundle> g_tls;
static std::mutex               g_tlsMx;
static mbedtls_entropy_context  g_entropy;
static mbedtls_ctr_drbg_context g_drbg;
static std::mutex               g_rngMx;

static int lockedRng(void *, unsigned char *out, size_t n)
{
   std::lock_guard<std::mutex> l(g_rngMx);
   return mbedtls_ctr_drbg_random(&g_drbg, out, n);
}

bool sec_tls_ready() { std::lock_guard<std::mutex> l(g_tlsMx); return g_tls != nullptr; }

bool sec_tls_load(const std::string& certFile, const std::string& keyFile, std::string& why)
{
   static bool once = false;
   if(!once)
   {
      once = true;
      psa_crypto_init();
      mbedtls_entropy_init(&g_entropy);
      mbedtls_ctr_drbg_init(&g_drbg);
      const char *pers = "pbxd-tls";
      if(mbedtls_ctr_drbg_seed(&g_drbg, mbedtls_entropy_func, &g_entropy, (const unsigned char *)pers, strlen(pers)))
      { why = "random number generator"; return false; }
   }
   auto t = std::make_shared<TlsBundle>();
   char eb[200];
   int rc = mbedtls_x509_crt_parse_file(&t->cert, certFile.c_str());
   if(rc < 0) { mbedtls_strerror(rc, eb, sizeof eb); why = "certificate " + certFile + ": " + eb; return false; }
   rc = mbedtls_pk_parse_keyfile(&t->key, keyFile.c_str(), NULL, lockedRng, NULL);
   if(rc) { mbedtls_strerror(rc, eb, sizeof eb); why = "key " + keyFile + ": " + eb; return false; }
   if(mbedtls_ssl_config_defaults(&t->conf, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT))
   { why = "TLS setup"; return false; }
   mbedtls_ssl_conf_rng(&t->conf, lockedRng, NULL);
   rc = mbedtls_ssl_conf_own_cert(&t->conf, &t->cert, &t->key);
   if(rc) { mbedtls_strerror(rc, eb, sizeof eb); why = std::string("certificate and key don't match: ") + eb; return false; }
   std::lock_guard<std::mutex> l(g_tlsMx);
   g_tls = t;
   return true;
}

int sec_cert_days_left()
{
   std::shared_ptr<TlsBundle> b;
   { std::lock_guard<std::mutex> l(g_tlsMx); b = g_tls; }
   if(!b) return -1;
   const mbedtls_x509_time& t = b->cert.valid_to;
   struct tm tmv; memset(&tmv, 0, sizeof tmv);
   tmv.tm_year = t.year - 1900; tmv.tm_mon = t.mon - 1; tmv.tm_mday = t.day;
   tmv.tm_hour = t.hour; tmv.tm_min = t.min; tmv.tm_sec = t.sec;
#ifdef _WIN32
   time_t end = _mkgmtime(&tmv);
#else
   time_t end = timegm(&tmv);
#endif
   double d = difftime(end, time(nullptr)) / 86400.0;
   return d < 0 ? 0 : int(d);
}

static int bioSend(void *ctx, const unsigned char *b, size_t n)
{
   sock_t s = *(sock_t *)ctx;
   int k = (int)send(s, (const char *)b, int(n), 0);
   return k <= 0 ? MBEDTLS_ERR_NET_CONN_RESET : k;
}

static int bioRecv(void *ctx, unsigned char *b, size_t n)
{
   sock_t s = *(sock_t *)ctx;
   int k = (int)recv(s, (char *)b, int(n), 0);
   return k <= 0 ? MBEDTLS_ERR_NET_CONN_RESET : k;
}


/* a caller's stream: plain socket or TLS on top of it */
struct Stream
{
   sock_t s;
   bool tls = false;
   mbedtls_ssl_context ssl;
   std::shared_ptr<TlsBundle> bundle;

   explicit Stream(sock_t so) : s(so) {}
   ~Stream() { if(tls) { mbedtls_ssl_close_notify(&ssl); mbedtls_ssl_free(&ssl); } }

   bool startTls()
   {
      { std::lock_guard<std::mutex> l(g_tlsMx); bundle = g_tls; }
      if(!bundle) return false;
      mbedtls_ssl_init(&ssl);
      tls = true;
      if(mbedtls_ssl_setup(&ssl, &bundle->conf)) return false;
      mbedtls_ssl_set_bio(&ssl, &s, bioSend, bioRecv, NULL);
      tls = true;
      time_t start = time(nullptr);
      for(;;)
      {
         int rc = mbedtls_ssl_handshake(&ssl);
         if(!rc) return true;
         if(rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) return false;
         if(time(nullptr) - start > 30) return false;
      }
   }
   /* bytes waiting (TLS may hold some already decoded) */
   bool pending() { return tls && mbedtls_ssl_get_bytes_avail(&ssl) > 0; }
   int read(char *b, size_t n)              /* >0, or -1 closed */
   {
      if(!tls) { int k = (int)recv(s, b, int(n), 0); return k <= 0 ? -1 : k; }
      for(;;)
      {
         int k = mbedtls_ssl_read(&ssl, (unsigned char *)b, n);
         if(k > 0) return k;
         if(k == MBEDTLS_ERR_SSL_WANT_READ || k == MBEDTLS_ERR_SSL_WANT_WRITE) { if(waitRead(s, 1000) < 0) return -1; continue; }
#ifdef MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET
         if(k == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue;
#endif
         return -1;
      }
   }
   bool write(const char *b, size_t n)
   {
      if(!tls) return sendAll(s, b, n);
      while(n)
      {
         int k = mbedtls_ssl_write(&ssl, (const unsigned char *)b, n);
         if(k == MBEDTLS_ERR_SSL_WANT_READ || k == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
         if(k <= 0) return false;
         b += k; n -= size_t(k);
      }
      return true;
   }
};

/* ------------------------------------------------------------------ */
/* WebSocket                                                           */
/* ------------------------------------------------------------------ */

static std::string lowerStr(std::string s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }

static std::string trimStr(const std::string& s)
{
   size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
   return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

/* read the HTTP upgrade request and answer it; false = not a WebSocket */
static bool wsHandshake(Stream& st, std::string& leftover)
{
   std::string req;
   char buf[2048];
   time_t start = time(nullptr);
   while(req.find("\r\n\r\n") == std::string::npos)
   {
      if(req.size() > 16384 || time(nullptr) - start > 30) return false;
      if(!st.pending() && waitRead(st.s, 1000) <= 0) continue;
      int k = st.read(buf, sizeof buf);
      if(k <= 0) return false;
      req.append(buf, size_t(k));
   }
   size_t end = req.find("\r\n\r\n");
   leftover = req.substr(end + 4);
   req.resize(end);
   std::string key, protos, upgrade;
   size_t p = req.find("\r\n");
   while(p != std::string::npos && p < req.size())
   {
      size_t e = req.find("\r\n", p + 2);
      std::string line = req.substr(p + 2, (e == std::string::npos ? req.size() : e) - p - 2);
      size_t c = line.find(':');
      if(c != std::string::npos)
      {
         std::string n = lowerStr(trimStr(line.substr(0, c))), v = trimStr(line.substr(c + 1));
         if(n == "sec-websocket-key") key = v;
         else if(n == "sec-websocket-protocol") protos = v;
         else if(n == "upgrade") upgrade = lowerStr(v);
      }
      p = e;
   }
   if(key.empty() || upgrade != "websocket")
   {
      const char *r = "HTTP/1.1 400 Bad Request\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\n"
                      "This is a BBS WebSocket port: connect with a web terminal.\r\n";
      st.write(r, strlen(r));
      return false;
   }
   std::string src = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
   unsigned char sha[20];
   mbedtls_sha1((const unsigned char *)src.data(), src.size(), sha);
   unsigned char b64[64]; size_t bl = 0;
   mbedtls_base64_encode(b64, sizeof b64, &bl, sha, sizeof sha);
   std::string resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                      "Sec-WebSocket-Accept: " + std::string((char *)b64, bl) + "\r\n";
   /* a sub-protocol the client asked for: binary / telnet / plain - echo the first we know */
   if(!protos.empty())
   {
      std::string pick;
      size_t q = 0;
      while(q <= protos.size() && pick.empty())
      {
         size_t e = protos.find(',', q); if(e == std::string::npos) e = protos.size();
         std::string one = trimStr(protos.substr(q, e - q));
         std::string l = lowerStr(one);
         if(l == "binary" || l == "telnet" || l == "plain" || l == "base64") pick = one;
         q = e + 1;
      }
      if(pick.empty()) { size_t e = protos.find(','); pick = trimStr(protos.substr(0, e)); }
      resp += "Sec-WebSocket-Protocol: " + pick + "\r\n";
   }
   resp += "\r\n";
   return st.write(resp.data(), resp.size());
}

static bool wsSend(Stream& st, const char *p, size_t n, int opcode = 2)
{
   std::string f;
   f += char(0x80 | opcode);
   if(n < 126) f += char(n);
   else if(n < 65536) { f += char(126); f += char(n >> 8); f += char(n & 0xFF); }
   else { f += char(127); for(int i = 7; i >= 0; i--) f += char((uint64_t(n) >> (8 * i)) & 0xFF); }
   f.append(p, n);
   return st.write(f.data(), f.size());
}

/* parse frames out of buf; payload of data frames -> out; false = close */
static bool wsParse(Stream& st, std::string& buf, std::string& out)
{
   for(;;)
   {
      if(buf.size() < 2) return true;
      unsigned char b0 = (unsigned char)buf[0], b1 = (unsigned char)buf[1];
      int op = b0 & 0x0F;
      bool masked = b1 & 0x80;
      uint64_t len = b1 & 0x7F;
      size_t h = 2;
      if(len == 126) { if(buf.size() < 4) return true; len = ((unsigned char)buf[2] << 8) | (unsigned char)buf[3]; h = 4; }
      else if(len == 127) { if(buf.size() < 10) return true; len = 0; for(int i = 0; i < 8; i++) len = (len << 8) | (unsigned char)buf[2 + i]; h = 10; }
      if(len > 1 << 20) return false;
      size_t need = h + (masked ? 4 : 0) + size_t(len);
      if(buf.size() < need) return true;
      std::string pl = buf.substr(h + (masked ? 4 : 0), size_t(len));
      if(masked) for(size_t i = 0; i < pl.size(); i++) pl[i] = char(pl[i] ^ buf[h + (i & 3)]);
      buf.erase(0, need);
      if(op == 8) { wsSend(st, pl.data(), pl.size() > 2 ? 2 : pl.size(), 8); return false; }
      if(op == 9) { wsSend(st, pl.data(), pl.size(), 10); continue; }
      if(op == 10) continue;
      out += pl;                                    /* 0 continuation, 1 text, 2 binary */
   }
}

/* ------------------------------------------------------------------ */
/* the relays                                                          */
/* ------------------------------------------------------------------ */

/* 12-24: a caller gets a node only after its TLS / SSH / WebSocket setup is
   done, and has 30 seconds for that: a silent connection can't hold a node.
   pbxd's main loop takes the finished ones (sec_take_ready), starts a node
   and gives the thread the node's socket (sec_give_node). */
struct Setup { sock_t caller; std::string peer; time_t start; bool done = false, given = false; sock_t node = (sock_t)-1; int cols = 0, rows = 0; std::string sizeFile; };
static std::mutex              g_setMx;
static std::condition_variable g_setCv;
static std::map<int, Setup>    g_set;
static int                     g_setNext = 1;

int sec_pending() { std::lock_guard<std::mutex> l(g_setMx); return int(g_set.size()); }
std::vector<std::pair<int, std::string>> sec_take_ready()
{
   std::vector<std::pair<int, std::string>> v;
   std::lock_guard<std::mutex> l(g_setMx);
   for(auto& x : g_set)
      if(x.second.done) { if(!x.second.given) v.push_back({ x.first, x.second.peer }); }
      else if(time(nullptr) - x.second.start > 30 && x.second.start)
      {
         shutdown(x.second.caller, 2);                /* wakes the thread, which closes it */
         x.second.start = 0;
         slog("%s: no complete connection in 30 seconds - hung up", x.second.peer.c_str());
      }
   return v;
}
void sec_size(int id, int& cols, int& rows)
{
   std::lock_guard<std::mutex> l(g_setMx);
   auto it = g_set.find(id);
   cols = it == g_set.end() ? 0 : it->second.cols;
   rows = it == g_set.end() ? 0 : it->second.rows;
}
void sec_give_node(int id, intptr_t relayEnd, const std::string& sizeFile)
{
   std::lock_guard<std::mutex> l(g_setMx);
   auto it = g_set.find(id);
   if(it == g_set.end()) { if(relayEnd >= 0) closeSock((sock_t)relayEnd); return; }
   it->second.node = (sock_t)relayEnd; it->second.given = true; it->second.sizeFile = sizeFile;
   g_setCv.notify_all();
}
static void setupFailed(int id) { std::lock_guard<std::mutex> l(g_setMx); g_set.erase(id); }
struct TermSize { int cols = 0, rows = 0; std::string file; };
static bool waitNode(int id, sock_t& node, TermSize *size = nullptr)
{
   std::unique_lock<std::mutex> l(g_setMx);
   if(size) { g_set[id].cols = size->cols; g_set[id].rows = size->rows; }
   g_set[id].done = true;
   g_setCv.wait_for(l, std::chrono::seconds(20), [&] { return g_set[id].given; });
   bool ok = g_set[id].given && (intptr_t)g_set[id].node >= 0;
   node = g_set[id].node;
   if(size) size->file = g_set[id].sizeFile;
   g_set.erase(id);
   return ok;
}
static const char BUSY[] = "\r\nAll nodes are busy - please call back later.\r\n";

static void relayStream(SecKind kind, sock_t caller, int id, std::string peer)
{
   sock_t node;
   Stream st(caller);
   const char *what = kind == SEC_TLS ? "telnet-tls" : kind == SEC_WSS ? "wss" : "websocket";
   if((kind == SEC_TLS || kind == SEC_WSS) && !st.startTls())
   {
      slog("%s: %s - TLS handshake failed", what, peer.c_str());
      setupFailed(id); closeSock(caller);
      return;
   }
   std::string wsBuf;
   bool ws = kind == SEC_WS || kind == SEC_WSS;
   if(ws && !wsHandshake(st, wsBuf))
   {
      slog("%s: %s - not a WebSocket request", what, peer.c_str());
      setupFailed(id); closeSock(caller);
      return;
   }
   if(!waitNode(id, node))
   {
      if(ws) wsSend(st, BUSY, sizeof BUSY - 1); else st.write(BUSY, sizeof BUSY - 1);
      closeSock(caller);
      return;
   }
   char buf[8192];
   for(;;)
   {
      if(ws && !wsBuf.empty())
      {
         std::string data;
         if(!wsParse(st, wsBuf, data)) break;
         if(!data.empty() && !sendAll(node, data.data(), data.size())) break;
      }
      if(!st.pending())
      {
         fd_set fs; FD_ZERO(&fs); FD_SET(caller, &fs); FD_SET(node, &fs);
         timeval tv = { 1, 0 };
         int mx = int(std::max(caller, node)) + 1;
         if(select(mx, &fs, NULL, NULL, &tv) < 0) break;
         if(FD_ISSET(node, &fs))
         {
            int k = (int)recv(node, buf, sizeof buf, 0);
            if(k <= 0) break;                                   /* the node ended */
            if(!(ws ? wsSend(st, buf, size_t(k)) : st.write(buf, size_t(k)))) break;
         }
         if(!FD_ISSET(caller, &fs)) continue;
      }
      int k = st.read(buf, sizeof buf);
      if(k <= 0) break;                                         /* the caller hung up */
      if(ws) wsBuf.append(buf, size_t(k));
      else if(!sendAll(node, buf, size_t(k))) break;
   }
   closeSock(node);
   closeSock(caller);
}

static std::string g_hostKey;
static std::mutex  g_sshMx;          /* key exchange setup, one at a time */

bool sec_ssh_load(const std::string& hostKeyFile, std::string& why)
{
   static bool once = false;
   if(!once) { once = true; ssh_init(); }
   FILE *f = fopen(hostKeyFile.c_str(), "rb");
   if(f) fclose(f);
   else
   {
      ssh_key key = nullptr;
      if(ssh_pki_generate(SSH_KEYTYPE_RSA, 3072, &key) != SSH_OK || !key) { why = "can't make an SSH host key"; return false; }
      int rc = ssh_pki_export_privkey_file(key, NULL, NULL, NULL, hostKeyFile.c_str());
      ssh_key_free(key);
      if(rc != SSH_OK) { why = "can't write " + hostKeyFile; return false; }
      slog("SSH: made a new host key %s", hostKeyFile.c_str());
   }
   g_hostKey = hostKeyFile;
   return true;
}

/* a window of 0 x 0 (no terminal) or nonsense: as if nothing was said */
static bool setSize(TermSize& t, int cols, int rows)
{
   if(cols < 1 || cols > 1000 || rows < 1 || rows > 1000) return false;
   t.cols = cols; t.rows = rows;
   return true;
}
static void requestSize(ssh_message m, TermSize& t)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
   int st = ssh_message_subtype(m);
   if(st == SSH_CHANNEL_REQUEST_PTY || st == SSH_CHANNEL_REQUEST_WINDOW_CHANGE) setSize(t, ssh_message_channel_request_pty_width(m), ssh_message_channel_request_pty_height(m));
#pragma GCC diagnostic pop
}
/* what an SSH caller asks for while he is on: a new window size is taken, the rest refused (1) */
static int sshRequest(ssh_session, ssh_message m, void *t)
{
   if(ssh_message_type(m) != SSH_REQUEST_CHANNEL || ssh_message_subtype(m) != SSH_CHANNEL_REQUEST_WINDOW_CHANGE) return 1;
   requestSize(m, *(TermSize *)t);
   return 0;
}
static bool writeSize(const TermSize& t)
{
   FILE *f = fopen(t.file.c_str(), "wb");
   if(!f) return false;
   bool ok = fprintf(f, "%d %d\n", t.cols, t.rows) > 0;
   return fclose(f) == 0 && ok;
}

static void relaySsh(sock_t caller, int id, std::string peer)
{
   TermSize size;
   sock_t node = (sock_t)-1;
   ssh_bind b = ssh_bind_new();
   ssh_session s = ssh_new();
   ssh_channel chan = nullptr;
   bool ok = false;
   std::string user;
   do
   {
      {
         std::lock_guard<std::mutex> l(g_sshMx);
         ssh_bind_options_set(b, SSH_BIND_OPTIONS_HOSTKEY, g_hostKey.c_str());
         if(ssh_bind_accept_fd(b, s, (socket_t)caller) != SSH_OK) { slog("ssh: %s - %s", peer.c_str(), ssh_get_error(b)); break; }
      }
      long tmo = 60;
      ssh_options_set(s, SSH_OPTIONS_TIMEOUT, &tmo);
      if(ssh_handle_key_exchange(s) != SSH_OK) { slog("ssh: %s - key exchange failed: %s", peer.c_str(), ssh_get_error(s)); break; }
      ssh_set_auth_methods(s, SSH_AUTH_METHOD_NONE | SSH_AUTH_METHOD_PASSWORD | SSH_AUTH_METHOD_INTERACTIVE);
      /* any user name / password: the caller logs on to the BBS itself */
      bool authed = false;
      ssh_message m;
      while(!authed && (m = ssh_message_get(s)))
      {
         if(ssh_message_type(m) == SSH_REQUEST_AUTH)
         {
            const char *u = ssh_message_auth_user(m);
            if(u) user = u;
            ssh_message_auth_reply_success(m, 0);
            authed = true;
         }
         else ssh_message_reply_default(m);
         ssh_message_free(m);
      }
      if(!authed) break;
      while(!chan && (m = ssh_message_get(s)))
      {
         if(ssh_message_type(m) == SSH_REQUEST_CHANNEL_OPEN && ssh_message_subtype(m) == SSH_CHANNEL_SESSION)
            chan = ssh_message_channel_request_open_reply_accept(m);
         else ssh_message_reply_default(m);
         ssh_message_free(m);
      }
      if(!chan) break;
      bool shell = false;
      while(!shell && (m = ssh_message_get(s)))
      {
         if(ssh_message_type(m) == SSH_REQUEST_CHANNEL)
         {
            int st = ssh_message_subtype(m);
            if(st == SSH_CHANNEL_REQUEST_SHELL) { ssh_message_channel_request_reply_success(m); shell = true; }
            else if(st == SSH_CHANNEL_REQUEST_PTY || st == SSH_CHANNEL_REQUEST_ENV || st == SSH_CHANNEL_REQUEST_WINDOW_CHANGE)
            {
               requestSize(m, size);
               ssh_message_channel_request_reply_success(m);
            }
            else ssh_message_reply_default(m);
         }
         else ssh_message_reply_default(m);
         ssh_message_free(m);
      }
      ok = shell;
      if(ok)
      {
         ssh_set_message_callback(s, sshRequest, &size);
         ssh_execute_message_callbacks(s);                      /* those that came with the shell request */
      }
   } while(false);

   if(!ok) setupFailed(id);
   else if(!waitNode(id, node, &size)) { ok = false; ssh_channel_write(chan, BUSY, sizeof BUSY - 1); }
   if(ok)
   {
      slog("ssh: %s connected (SSH user \"%s\")", peer.c_str(), user.c_str());
      char buf[8192];
      int cols = size.cols, rows = size.rows;                   /* what the node knows */
      for(;;)
      {
         if((size.cols != cols || size.rows != rows) && writeSize(size)) { cols = size.cols; rows = size.rows; }
         int n = ssh_channel_read_nonblocking(chan, buf, sizeof buf, 0);
         if(n == SSH_ERROR || (n == 0 && (ssh_channel_is_eof(chan) || ssh_channel_is_closed(chan)))) break;
         if(n > 0 && !sendAll(node, buf, size_t(n))) break;
         if(n > 0) continue;
         if(waitRead(node, 20) > 0)
         {
            int k = (int)recv(node, buf, sizeof buf, 0);
            if(k <= 0) break;
            if(ssh_channel_write(chan, buf, uint32_t(k)) == SSH_ERROR) break;
         }
      }
   }
   if(chan) { ssh_channel_send_eof(chan); ssh_channel_close(chan); ssh_channel_free(chan); }
   ssh_disconnect(s);
   ssh_free(s);
   ssh_bind_free(b);
   if((intptr_t)node >= 0) closeSock(node);
   closeSock(caller);
}

int sec_start_relay(SecKind kind, intptr_t caller, const std::string& peer)
{
   sec_no_inherit(caller);
   int id;
   {
      std::lock_guard<std::mutex> l(g_setMx);
      int same = 0;
      for(auto& x : g_set) if(x.second.peer == peer) same++;
      if(same >= 5 || g_set.size() >= 60) return 0;
      id = g_setNext++;
      Setup u; u.caller = (sock_t)caller; u.peer = peer; u.start = time(nullptr);
      g_set[id] = u;
   }
   if(kind == SEC_SSH) std::thread(relaySsh, (sock_t)caller, id, peer).detach();
   else std::thread(relayStream, kind, (sock_t)caller, id, peer).detach();
   return id;
}

/* ------------------------------------------------------------------ */
/* port 80: Let's Encrypt's http-01 check (nothing else is served)     */
/* ------------------------------------------------------------------ */

static void httpAnswer(sock_t c, std::string dir, std::string peer)
{
   std::string req;
   char buf[2048];
   time_t start = time(nullptr);
   while(req.find("\r\n") == std::string::npos && req.size() < 4096 && time(nullptr) - start < 10)
   {
      if(waitRead(c, 1000) <= 0) continue;
      int k = (int)recv(c, buf, sizeof buf, 0);
      if(k <= 0) break;
      req.append(buf, size_t(k));
   }
   std::string line = req.substr(0, req.find("\r\n"));
   const std::string pre = "GET /.well-known/acme-challenge/";
   std::string body, status = "404 Not Found";
   if(line.compare(0, pre.size(), pre) == 0)
   {
      std::string tok = line.substr(pre.size());
      tok = tok.substr(0, tok.find(' '));
      bool ok = !tok.empty() && tok.size() < 200;
      for(char ch : tok) if(!(isalnum((unsigned char)ch) || ch == '-' || ch == '_')) ok = false;
      if(ok)
      {
         FILE *f = fopen((dir + tok).c_str(), "rb");
         if(f)
         {
            size_t n;
            while((n = fread(buf, 1, sizeof buf, f)) > 0) body.append(buf, n);
            fclose(f);
            status = "200 OK";
            slog("certificate: answered Let's Encrypt's check from %s", peer.c_str());
         }
      }
   }
   if(body.empty()) body = "PB-X\r\n";
   std::string r = "HTTP/1.1 " + status + "\r\nContent-Type: text/plain\r\nContent-Length: " +
                   std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
   sendAll(c, r.data(), r.size());
   closeSock(c);
}

void sec_start_http(intptr_t caller, const std::string& challengeDir, const std::string& peer)
{
   sec_no_inherit(caller);
   std::thread(httpAnswer, (sock_t)caller, challengeDir, peer).detach();
}

/* ------------------------------------------------------------------ */
/* the web server: https, the web terminal, everything else -> pbxweb  */
/* ------------------------------------------------------------------ */

/* The threads of the callers read it all the time, so new settings are a new
   object and the old ones stay (a few hundred bytes for each change). */
static std::atomic<const WebCfg *> g_webCfg{ new WebCfg };
static const WebCfg& webCfg() { return *g_webCfg; }
static std::mutex g_webMx;                 /* the tables below */
struct WebCaller { int cols, rows; std::string peer; std::shared_ptr<std::atomic<bool>> in; };
static std::map<int, WebCaller>                     g_webCallers;     /* waiting or on */
static std::map<std::string, int>                   g_webOpen;        /* terminal sessions of an address */
static std::map<std::string, std::deque<time_t>>    g_webCalls, g_webFails;
static std::map<std::string, std::pair<time_t, int>> g_webReqs, g_webTlsFail;
static std::map<std::string, std::pair<time_t, std::string>> g_webBans;
static time_t g_webBansRead = 0;
static std::map<std::string, int> g_webConns;
static int g_webTotal = 0, g_webThreads = 0;

void web_config(const WebCfg& c) { g_webCfg = new WebCfg(c); }
bool web_caller(int id, int& cols, int& rows)
{
   std::lock_guard<std::mutex> l(g_webMx);
   auto it = g_webCallers.find(id);
   if(it == g_webCallers.end()) return false;
   cols = it->second.cols; rows = it->second.rows;
   return true;
}
void web_logged_in(int id)
{
   std::lock_guard<std::mutex> l(g_webMx);
   auto it = g_webCallers.find(id);
   if(it != g_webCallers.end()) *it->second.in = true;
}

/* WEBBANS.TXT: "address until reason" lines; edits count at once (g_webMx held) */
static time_t fileTime(const std::string& p)
{
#ifdef _WIN32
   WIN32_FILE_ATTRIBUTE_DATA d;
   if(!GetFileAttributesExA(p.c_str(), GetFileExInfoStandard, &d)) return 0;
   return time_t(((uint64_t(d.ftLastWriteTime.dwHighDateTime) << 32) | d.ftLastWriteTime.dwLowDateTime) / 1000);
#else
   struct stat st;
   return stat(p.c_str(), &st) ? 0 : st.st_mtime * 1000 + st.st_mtim.tv_nsec / 1000000;
#endif
}
static void bansLoad()
{
   time_t t = fileTime(webCfg().bansFile);
   if(t == g_webBansRead) return;
   g_webBansRead = t;
   g_webBans.clear();
   FILE *f = fopen(webCfg().bansFile.c_str(), "rb");
   if(!f) return;
   char b[400], ip[80];
   long long until;
   int n;
   while(fgets(b, sizeof b, f))
      if(b[0] != '#' && b[0] != ';' && sscanf(b, "%79s %lld %n", ip, &until, &n) >= 2 && until > (long long)time(nullptr))
         g_webBans[ip] = { time_t(until), trimStr(b + n) };
   fclose(f);
}
static void bansSave()
{
   FILE *f = fopen(webCfg().bansFile.c_str(), "wb");
   if(!f) return;
   fprintf(f, "# address  until  reason   (temporary web bans - take a line out to end one)\r\n");
   for(auto& b : g_webBans) if(b.second.first > time(nullptr)) fprintf(f, "%s %lld %s\r\n", b.first.c_str(), (long long)b.second.first, b.second.second.c_str());
   fclose(f);
   g_webBansRead = fileTime(webCfg().bansFile);
}
static bool webBanned(const std::string& ip)
{
   std::lock_guard<std::mutex> l(g_webMx);
   bansLoad();
   auto it = g_webBans.find(ip);
   if(it == g_webBans.end()) it = g_webBans.find(pbx_ip_group(ip));
   return it != g_webBans.end() && it->second.first > time(nullptr);
}
static void webBan(const std::string& ip, bool trusted, const std::string& why)      /* g_webMx held */
{
   if(trusted) { slog("web: %s would be banned (%s) but is in ALLOWLIST.TXT", ip.c_str(), why.c_str()); return; }
   if(webCfg().banMinutes < 1) return;
   bansLoad();
   const std::string group = pbx_ip_group(ip);                /* an IPv6 caller: his /64 */
   g_webBans[group] = { time(nullptr) + webCfg().banMinutes * 60, why };
   bansSave();
   slog("web: %s BANNED for %d min: %s", group.c_str(), webCfg().banMinutes, why.c_str());
   if(webCfg().toDenyList)
      if(FILE *f = fopen(webCfg().denyFile.c_str(), "ab"))
      {
         time_t now = time(nullptr); char t[32];
         strftime(t, sizeof t, "%Y-%m-%d %H:%M", localtime(&now));
         fprintf(f, "%s ; PB-X web ban %s (%s)\r\n", group.c_str(), t, why.c_str());
         fclose(f);
      }
}
void web_failed(const std::string& ip, bool trusted, const char *what)
{
   std::lock_guard<std::mutex> l(g_webMx);
   if(webCfg().failedLogins < 1) return;
   std::deque<time_t>& q = g_webFails[pbx_ip_group(ip)];
   time_t now = time(nullptr);
   q.push_back(now);
   while(!q.empty() && now - q.front() > webCfg().windowMinutes * 60) q.pop_front();
   if(int(q.size()) >= webCfg().failedLogins)
   {
      q.clear();
      webBan(ip, trusted, std::to_string(webCfg().failedLogins) + " " + what + " in " + std::to_string(webCfg().windowMinutes) + " min");
   }
   if(g_webFails.size() > 5000) g_webFails.clear();
}

std::vector<std::string> web_frame_sites(const std::string& typed, std::vector<std::string>& bad)
{
   std::vector<std::string> v;
   std::string one;
   for(char c : typed + " ")
   {
      if(!strchr(" ,;\t", c)) { one += c; continue; }
      if(one.empty()) continue;
      std::string s = lowerStr(one), scheme = "https://";
      if(s.compare(0, 8, "https://") == 0) s.erase(0, 8);
      else if(s.compare(0, 7, "http://") == 0) { s.erase(0, 7); scheme = "http://"; }
      s = s.substr(0, s.find('/'));                          /* a page's address: its site */
      /* it goes in a header, and * would be everybody: letters, digits, . - and a port only */
      size_t colon = s.find(':');
      std::string name = s.substr(0, colon), port = colon == std::string::npos ? "0" : s.substr(colon + 1);
      bool ok = !name.empty() && isalnum((unsigned char)name[0]) && !port.empty() && port.size() < 6;
      for(char ch : name) if(!isalnum((unsigned char)ch) && ch != '.' && ch != '-') ok = false;
      for(char ch : port) if(!isdigit((unsigned char)ch)) ok = false;
      if(ok) v.push_back(scheme + s); else bad.push_back(one);
      one.clear();
   }
   return v;
}

/* no page may be shown inside another site's page, except the terminal and the watch page by the sites under FrameSites */
static std::string webHeaders(bool tls, const std::string& target = "")
{
   std::string by;
   const std::string page = target.substr(0, target.find('?'));
   if(page == "/terminal" || page == "/watch") for(const std::string& x : webCfg().frameSites) by += " " + x;
   std::string h = std::string("X-Content-Type-Options: nosniff\r\n") + (by.empty() ? "X-Frame-Options: DENY\r\n" : "") + "Referrer-Policy: same-origin\r\n"
                   "Permissions-Policy: camera=(), microphone=(), geolocation=()\r\n";
   if(tls && webCfg().hsts) h += "Strict-Transport-Security: max-age=31536000\r\n";
   h += "Content-Security-Policy: default-src 'self'; img-src 'self' data: blob:; style-src 'self' 'unsafe-inline'; "
        "script-src 'self' 'wasm-unsafe-eval'; connect-src 'self'" + (webCfg().host.empty() ? std::string() : (tls ? " wss://" : " ws://") + webCfg().host) +
        "; media-src 'self' data: blob:; frame-ancestors" + (by.empty() ? " 'none'" : by) + "; base-uri 'none'; form-action 'self'\r\n";
   return h;
}

static bool webAnswer(Stream& st, bool tls, const char *status, const std::string& body, const std::string& extra = "")
{
   std::string r = std::string("HTTP/1.1 ") + status + "\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) +
                   "\r\n" + webHeaders(tls) + extra + "Connection: close\r\n\r\n" + body;
   return st.write(r.data(), r.size());
}

struct WebReq { std::string method, target, version, head; std::map<std::string, std::string> h; };

static std::string hostOnly(std::string h)                 /* "Name:443" -> "name" */
{
   h = lowerStr(h);
   size_t c = h.rfind(':');
   if(c != std::string::npos && h.find(']', c) == std::string::npos) h.resize(c);
   return h;
}

static bool webParse(const std::string& head, WebReq& q)
{
   size_t e = head.find("\r\n");
   std::string l = head.substr(0, e);
   size_t a = l.find(' '), b = l.rfind(' ');
   if(a == std::string::npos || b <= a) return false;
   q.method = l.substr(0, a); q.target = l.substr(a + 1, b - a - 1); q.version = l.substr(b + 1);
   if(q.version.compare(0, 7, "HTTP/1.") != 0 || q.target.empty() || q.target[0] != '/' || q.target.find_first_of(" \t") != std::string::npos) return false;
   while(e != std::string::npos && e + 2 < head.size())
   {
      size_t n = head.find("\r\n", e + 2);
      std::string line = head.substr(e + 2, (n == std::string::npos ? head.size() : n) - e - 2);
      size_t c = line.find(':');
      if(c != std::string::npos && c > 0 && line.find_first_of("\r\n") == std::string::npos)
      {
         std::string k = lowerStr(line.substr(0, c));
         if(q.h.count(k) && (k == "content-length" || k == "host" || k == "transfer-encoding")) return false;    /* two of them: no guessing */
         q.h[k] = trimStr(line.substr(c + 1));
      }
      e = n;
   }
   return true;
}

/* the web terminal: a WebSocket on /bbs */
static void webTerminal(Stream& st, sock_t caller, const WebReq& q, bool tls, const std::string& peer, bool trusted, std::string wsBuf)
{
   auto get = [&](const char *k) { auto i = q.h.find(k); return i == q.h.end() ? std::string() : i->second; };
   std::string origin = lowerStr(get("origin")), oh = origin.find("://") == std::string::npos ? "" : hostOnly(origin.substr(origin.find("://") + 3));
   bool good = !oh.empty() && (oh == hostOnly(get("host")) || (!webCfg().host.empty() && oh == webCfg().host));
   for(const std::string& x : webCfg().extraOrigins) if(!x.empty() && (origin == x || oh == x)) good = true;
   if(!good) { slog("web: %s refused: origin '%.80s'", peer.c_str(), origin.c_str()); webAnswer(st, tls, "403 Forbidden", "Forbidden\n"); return; }
   std::string key = get("sec-websocket-key");
   if(key.empty() || get("sec-websocket-version") != "13") { webAnswer(st, tls, "400 Bad Request", "Bad request\n"); return; }
   bool full = false, flood = false, many = false;
   {
      std::lock_guard<std::mutex> l(g_webMx);
      std::deque<time_t>& c = g_webCalls[pbx_ip_group(peer)];
      time_t now = time(nullptr);
      while(!c.empty() && now - c.front() > 60) c.pop_front();
      if(g_webTotal >= webCfg().maxSessions) full = true;
      else if(g_webOpen[pbx_ip_group(peer)] >= webCfg().perAddress) many = true;
      else if(int(c.size()) >= webCfg().perMinute) { flood = true; if(webCfg().floodBan) webBan(peer, trusted, "connection flood"); }
      else { c.push_back(now); g_webTotal++; g_webOpen[pbx_ip_group(peer)]++; }
      if(g_webCalls.size() > 5000) g_webCalls.clear();
   }
   if(full || flood || many)
   {
      const char *why = full ? "the board is full - try again in a bit" : many ? "too many sessions from your address" : "too many connections - slow down";
      slog("web: %s refused: %s", peer.c_str(), why);
      webAnswer(st, tls, "503 Busy", std::string(why) + "\n");
      return;
   }
   int cols = 80, rows = 25;
   {
      size_t p = q.target.find('?');
      std::string a = p == std::string::npos ? "" : "&" + q.target.substr(p + 1);
      size_t k;
      if((k = a.find("&cols=")) != std::string::npos) cols = std::min(160, std::max(40, atoi(a.c_str() + k + 6)));
      if((k = a.find("&rows=")) != std::string::npos) rows = std::min(60, std::max(20, atoi(a.c_str() + k + 6)));
   }
   std::string offered = "," + lowerStr(get("sec-websocket-protocol")) + ",";
   offered.erase(std::remove(offered.begin(), offered.end(), ' '), offered.end());
   bool binary = offered.find(",binary,") != std::string::npos, base64 = !binary && offered.find(",base64,") != std::string::npos;
   std::string src = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
   unsigned char sha[20], b64[64]; size_t bl = 0;
   mbedtls_sha1((const unsigned char *)src.data(), src.size(), sha);
   mbedtls_base64_encode(b64, sizeof b64, &bl, sha, sizeof sha);
   std::string resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + std::string((char *)b64, bl) + "\r\n";
   if(binary || base64) resp += std::string("Sec-WebSocket-Protocol: ") + (binary ? "binary" : "base64") + "\r\n";
   resp += "\r\n";
   auto send = [&](const char *p, size_t n) {
      if(!base64) return wsSend(st, p, n);
      std::string o(n * 4 / 3 + 8, 0); size_t ol = 0;
      mbedtls_base64_encode((unsigned char *)&o[0], o.size(), &ol, (const unsigned char *)p, n);
      return wsSend(st, o.data(), ol, 1);
   };

   auto in = std::make_shared<std::atomic<bool>>(false);
   int id;
   {
      std::lock_guard<std::mutex> l(g_setMx);
      id = g_setNext++;
      Setup u; u.caller = caller; u.peer = peer; u.start = time(nullptr);
      g_set[id] = u;
   }
   { std::lock_guard<std::mutex> l(g_webMx); g_webCallers[id] = { cols, rows, peer, in }; }
   sock_t node = (sock_t)-1;
   bool ok = st.write(resp.data(), resp.size());
   if(!ok) setupFailed(id);
   else if(!waitNode(id, node)) { send(BUSY, sizeof BUSY - 1); wsSend(st, "", 0, 8); ok = false; }
   if(ok)
   {
      FILE *cap = nullptr;
      if(webCfg().capture)
      {
         char t[40]; time_t now = time(nullptr);
         strftime(t, sizeof t, "%Y%m%d-%H%M%S-", localtime(&now));
         std::string n = peer; for(char& c : n) if(c == ':') c = '_';
         cap = fopen((webCfg().captureDir + t + n + ".bin").c_str(), "wb");
      }
      /* B = keys (only after the login: never a password), M = what the board sends */
      auto capture = [&](char tag, const char *p, size_t n) {
         if(!cap) return;
         double t = double(time(nullptr)); uint32_t len = uint32_t(n);
         fputc(tag, cap); fwrite(&t, 8, 1, cap); fwrite(&len, 4, 1, cap); fwrite(p, 1, n, cap); fflush(cap);
      };
      time_t start = time(nullptr), last = start;
      unsigned long long nIn = 0, nOut = 0;
      slog("web: %s terminal %dx%d", peer.c_str(), cols, rows);
      char buf[8192];
      for(;;)
      {
         if(!wsBuf.empty())
         {
            std::string data;
            bool go = wsParse(st, wsBuf, data);
            if(base64 && !data.empty())
            {
               std::string o(data.size(), 0); size_t ol = 0;
               if(mbedtls_base64_decode((unsigned char *)&o[0], o.size(), &ol, (const unsigned char *)data.data(), data.size())) ol = 0;
               o.resize(ol); data = o;
            }
            if(!data.empty())
            {
               nIn += data.size(); last = time(nullptr);
               if(*in) capture('B', data.data(), data.size());
               if(!sendAll(node, data.data(), data.size())) break;
            }
            if(!go) break;
         }
         if(!st.pending())
         {
            fd_set fs; FD_ZERO(&fs); FD_SET(caller, &fs); FD_SET(node, &fs);
            timeval tv = { 5, 0 };
            int k = select(int(std::max(caller, node)) + 1, &fs, NULL, NULL, &tv);
            if(k < 0) break;
            if(webCfg().idleMinutes > 0 && time(nullptr) - last > webCfg().idleMinutes * 60) { slog("web: %s idle for %d minutes - hung up", peer.c_str(), webCfg().idleMinutes); break; }
            if(!k) continue;
            if(FD_ISSET(node, &fs))
            {
               int n = (int)recv(node, buf, sizeof buf, 0);
               if(n <= 0) break;
               last = time(nullptr); nOut += unsigned(n);
               capture('M', buf, size_t(n));
               if(!send(buf, size_t(n))) break;
            }
            if(!FD_ISSET(caller, &fs)) continue;
         }
         int n = st.read(buf, sizeof buf);
         if(n <= 0) break;
         wsBuf.append(buf, size_t(n));
      }
      wsSend(st, "", 0, 8);
      if(cap) fclose(cap);
      slog("web: %s left after %ld min%s (%llu bytes in, %llu out)", peer.c_str(), long(time(nullptr) - start) / 60, *in ? "" : " - never logged in", nIn, nOut);
   }
   if((intptr_t)node >= 0) closeSock(node);
   std::lock_guard<std::mutex> l(g_webMx);
   g_webCallers.erase(id);
   g_webTotal--;
   if(--g_webOpen[pbx_ip_group(peer)] <= 0) g_webOpen.erase(pbx_ip_group(peer));
}

/* a page or file: pbxweb makes it.  false = the connection ends */
static bool webPass(Stream& st, const WebReq& q, bool tls, const std::string& peer, bool trusted, const std::string& body, bool keep, sock_t caller = sock_t(-1), long long more = 0)
{
   sock_t b = socket(AF_INET, SOCK_STREAM, 0);
   sockaddr_in a; memset(&a, 0, sizeof a);
   a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(0x7F000001); a.sin_port = htons((unsigned short)webCfg().backPort);
   sec_no_inherit((intptr_t)b);
   if(!webCfg().backPort || connect(b, (sockaddr *)&a, sizeof a)) { closeSock(b); webAnswer(st, tls, "503 Service Unavailable", "The web pages are starting. Try again in a few seconds.\n"); return false; }
   std::string h = q.method + " " + q.target + " HTTP/1.1\r\n";
   for(auto& x : q.h)
      if(x.first.compare(0, 6, "x-pbx-") != 0 && x.first != "connection" && x.first != "content-length" && x.first != "transfer-encoding" && x.first != "expect")
         h += x.first + ": " + x.second + "\r\n";
   h += "x-pbx-key: " + webCfg().backKey + "\r\nx-pbx-peer: " + peer + "\r\nx-pbx-tls: " + (tls ? "1" : "0") + "\r\ncontent-length: " + std::to_string((long long)body.size() + more) + "\r\n\r\n";
   const bool upload = q.target == "/files/upload";
   std::string r;
   char buf[16384];
   bool ok = sendAll(b, h.data(), h.size()) && sendAll(b, body.data(), body.size());
   /* the rest of an upload goes through as it comes, never all in memory.  pbxweb
      may answer before the end (not logged in, too big): then the rest is dropped */
   bool early = false;
   for(time_t seen = time(nullptr); ok && more > 0;)
   {
      if(!early && waitRead(b, 0) > 0) { early = true; keep = false; }
      if(time(nullptr) - seen > 60) { closeSock(b); return false; }
      if(!st.pending() && waitRead(caller, 1000) <= 0) continue;
      int n = st.read(buf, int(std::min<long long>(more, (long long)sizeof buf)));
      if(n <= 0) { closeSock(b); return false; }
      seen = time(nullptr);
      more -= n;
      if(!early && !sendAll(b, buf, size_t(n))) { early = true; keep = false; }
   }
   size_t end = std::string::npos;
   time_t start = time(nullptr);
   while(ok && (end = r.find("\r\n\r\n")) == std::string::npos)
   {
      if(r.size() > 65536 || time(nullptr) - start > (upload ? 300 : 60)) break;       /* a virus scan takes a while */
      if(waitRead(b, 1000) <= 0) continue;
      int n = (int)recv(b, buf, sizeof buf, 0);
      if(n <= 0) break;
      r.append(buf, size_t(n));
   }
   if(end == std::string::npos) { closeSock(b); webAnswer(st, tls, "502 Bad Gateway", "The web pages don't answer.\n"); return false; }
   std::string out, rest = r.substr(end + 4);
   long long len = -1;
   bool bad = false;
   size_t p = 0;
   while(p < end)
   {
      size_t e = r.find("\r\n", p); if(e == std::string::npos || e > end) e = end;
      std::string l = r.substr(p, e - p), k = lowerStr(l.substr(0, l.find(':')));
      p = e + 2;
      if(k == "x-pbx-login-failed") { bad = true; continue; }
      if(k == "connection") continue;
      if(k == "content-length") len = atoll(l.c_str() + 15);
      out += l + "\r\n";
   }
   bool nobody = q.method == "HEAD" || r.compare(9, 3, "304") == 0;
   if(len < 0 && !nobody) keep = false;
   out += webHeaders(tls, q.target) + (keep ? "Connection: keep-alive\r\n\r\n" : "Connection: close\r\n\r\n");
   ok = st.write(out.data(), out.size());
   if(!nobody)
   {
      long long left = len < 0 ? (1LL << 60) : len;
      if((long long)rest.size() > left) rest.resize(size_t(left));
      if(ok && !rest.empty()) { ok = st.write(rest.data(), rest.size()); left -= (long long)rest.size(); }
      while(ok && left > 0)
      {
         int n = (int)recv(b, buf, int(std::min<long long>(left, (long long)sizeof buf)), 0);
         if(n <= 0) { ok = len < 0; break; }
         ok = st.write(buf, size_t(n));
         left -= n;
      }
   }
   closeSock(b);
   if(bad) web_failed(peer, trusted, "wrong logins");
   return ok && keep;
}

static void webConnection(sock_t caller, bool tls, std::string peer, bool trusted)
{
   {
      Stream st(caller);
      do
      {
         if(!trusted && webBanned(peer)) { if(!tls) webAnswer(st, false, "403 Forbidden", "Forbidden\n"); break; }
#ifdef _WIN32
         DWORD ms = 60000;
         setsockopt(caller, SOL_SOCKET, SO_SNDTIMEO, (const char *)&ms, sizeof ms);
         DWORD hs = 20000;
         setsockopt(caller, SOL_SOCKET, SO_RCVTIMEO, (const char *)&hs, sizeof hs);
#else
         timeval ms = { 60, 0 }, hs = { 20, 0 };
         setsockopt(caller, SOL_SOCKET, SO_SNDTIMEO, &ms, sizeof ms);
         setsockopt(caller, SOL_SOCKET, SO_RCVTIMEO, &hs, sizeof hs);
#endif
         if(tls && !st.startTls())
         {
            /* scanners hit https all day: once per address every few minutes */
            std::lock_guard<std::mutex> l(g_webMx);
            auto& f = g_webTlsFail[pbx_ip_group(peer)];
            if(time(nullptr) - f.first >= webCfg().tlsFailMinutes * 60)
            {
               slog("web: %s TLS handshake failed%s", peer.c_str(), f.second ? (" (+" + std::to_string(f.second) + " more since last logged)").c_str() : "");
               f = { time(nullptr), 0 };
            }
            else f.second++;
            if(g_webTlsFail.size() > 5000) g_webTlsFail.clear();
            break;
         }
         std::string buf;
         for(int n = 0; n < 200; n++)
         {
            time_t start = time(nullptr);
            char b[8192];
            size_t end;
            bool gone = false;
            while((end = buf.find("\r\n\r\n")) == std::string::npos)
            {
               if(buf.size() > 16384 || time(nullptr) - start > 20) { gone = true; break; }
               if(!st.pending() && waitRead(caller, 1000) <= 0) continue;
               int k = st.read(b, sizeof b);
               if(k <= 0) { gone = true; break; }
               buf.append(b, size_t(k));
               if(!tls && n == 0 && buf[0] == 0x16) { slog("web: %s sent https to the http port", peer.c_str()); gone = true; break; }
            }
            if(gone) break;
            WebReq q;
            if(!webParse(buf.substr(0, end), q)) { webAnswer(st, tls, "400 Bad Request", "Bad request\n"); break; }
            buf.erase(0, end + 4);
            auto get = [&](const char *k) { auto i = q.h.find(k); return i == q.h.end() ? std::string() : i->second; };
            {
               std::lock_guard<std::mutex> l(g_webMx);
               auto& c = g_webReqs[pbx_ip_group(peer)];
               time_t m = time(nullptr) / 60;
               if(c.first != m) c = { m, 0 };
               if(++c.second > webCfg().requestsPerMinute && webCfg().requestsPerMinute > 0) gone = true;
               if(g_webReqs.size() > 5000) g_webReqs.clear();
            }
            if(gone) { webAnswer(st, tls, "429 Too Many Requests", "Slow down.\n"); break; }
            std::string host = hostOnly(get("host"));

            const std::string acme = "/.well-known/acme-challenge/";
            if(!tls && q.target.compare(0, acme.size(), acme) == 0)
            {
               std::string tok = q.target.substr(acme.size()), body;
               bool ok = !tok.empty() && tok.size() < 200;
               for(char ch : tok) if(!(isalnum((unsigned char)ch) || ch == '-' || ch == '_')) ok = false;
               FILE *f = ok ? fopen((webCfg().challengeDir + tok).c_str(), "rb") : nullptr;
               if(f) { size_t k; while((k = fread(b, 1, sizeof b, f)) > 0) body.append(b, k); fclose(f); slog("certificate: answered Let's Encrypt's check from %s", peer.c_str()); }
               webAnswer(st, false, body.empty() ? "404 Not Found" : "200 OK", body.empty() ? "Not found\n" : body);
               break;
            }
            bool known = webCfg().host.empty() || host == webCfg().host || host.empty();
            for(const std::string& x : webCfg().extraOrigins) if(host == x || (x.find("://") != std::string::npos && host == hostOnly(x.substr(x.find("://") + 3)))) known = true;
            for(char ch : host) if(!(isalnum((unsigned char)ch) || strchr(".-[]:", ch))) { known = true; host.clear(); }
            bool toTls = !tls && webCfg().tlsPort && webCfg().redirect && sec_tls_ready();
            if((toTls || !known) && !(host.empty() && webCfg().host.empty()))
            {
               std::string to = (tls || toTls ? "https://" : "http://") + (known && !host.empty() ? host : webCfg().host);
               if((tls || toTls) && webCfg().tlsPort != 443) to += ":" + std::to_string(webCfg().tlsPort);
               webAnswer(st, tls, "301 Moved Permanently", "", "Location: " + to + (known ? q.target : "/") + "\r\n");
               break;
            }
            if(lowerStr(get("upgrade")) == "websocket")
            {
#ifdef _WIN32
               DWORD none = 0;
               setsockopt(caller, SOL_SOCKET, SO_RCVTIMEO, (const char *)&none, sizeof none);
#else
               timeval none = { 0, 0 };
               setsockopt(caller, SOL_SOCKET, SO_RCVTIMEO, &none, sizeof none);
#endif
               if(q.target.compare(0, 4, "/bbs") != 0) { webAnswer(st, tls, "404 Not Found", "Not found\n"); break; }
               webTerminal(st, caller, q, tls, peer, trusted, buf);
               break;
            }
            if(!get("transfer-encoding").empty()) { webAnswer(st, tls, "411 Length Required", "Length required\n"); break; }
            size_t len = size_t(strtoul(get("content-length").c_str(), nullptr, 10));
            const bool upload = q.method == "POST" && q.target == "/files/upload" && len > 300000;
            if(len > 300000 && !(upload && (long long)len <= webCfg().maxUpload + 300000)) { webAnswer(st, tls, "413 Payload Too Large", "Too big\n"); break; }
            start = time(nullptr);
            while(!upload && buf.size() < len)
            {
               if(time(nullptr) - start > 60) { gone = true; break; }
               if(!st.pending() && waitRead(caller, 1000) <= 0) continue;
               int k = st.read(b, sizeof b);
               if(k <= 0) { gone = true; break; }
               buf.append(b, size_t(k));
            }
            if(gone) break;
            std::string body = buf.substr(0, len);
            buf.erase(0, len);
            bool keep = q.version == "HTTP/1.1" && lowerStr(get("connection")).find("close") == std::string::npos;
            if(!webPass(st, q, tls, peer, trusted, body, keep, caller, (long long)(len - body.size()))) break;
         }
      } while(false);
   }
   closeSock(caller);
   std::lock_guard<std::mutex> l(g_webMx);
   g_webThreads--;
   if(--g_webConns[pbx_ip_group(peer)] <= 0) g_webConns.erase(pbx_ip_group(peer));
}

void web_start(intptr_t caller, bool tls, const std::string& peer, bool trusted)
{
   sec_no_inherit(caller);
   {
      std::lock_guard<std::mutex> l(g_webMx);
      if(g_webThreads >= 250 || g_webConns[pbx_ip_group(peer)] >= 30) { if(g_webConns[pbx_ip_group(peer)] <= 0) g_webConns.erase(pbx_ip_group(peer)); closeSock((sock_t)caller); return; }
      g_webThreads++; g_webConns[pbx_ip_group(peer)]++;
   }
   std::thread(webConnection, (sock_t)caller, tls, peer, trusted).detach();
}
