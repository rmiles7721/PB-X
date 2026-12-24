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
struct Setup { sock_t caller; std::string peer; time_t start; bool done = false, given = false; sock_t node = (sock_t)-1; };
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
void sec_give_node(int id, intptr_t relayEnd)
{
   std::lock_guard<std::mutex> l(g_setMx);
   auto it = g_set.find(id);
   if(it == g_set.end()) { if(relayEnd >= 0) closeSock((sock_t)relayEnd); return; }
   it->second.node = (sock_t)relayEnd; it->second.given = true;
   g_setCv.notify_all();
}
static void setupFailed(int id) { std::lock_guard<std::mutex> l(g_setMx); g_set.erase(id); }
static bool waitNode(int id, sock_t& node)
{
   std::unique_lock<std::mutex> l(g_setMx);
   g_set[id].done = true;
   g_setCv.wait_for(l, std::chrono::seconds(20), [&] { return g_set[id].given; });
   bool ok = g_set[id].given && (intptr_t)g_set[id].node >= 0;
   node = g_set[id].node;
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

bool sec_ssh_ready() { return !g_hostKey.empty(); }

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

static void relaySsh(sock_t caller, int id, std::string peer)
{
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
               ssh_message_channel_request_reply_success(m);
            else ssh_message_reply_default(m);
         }
         else ssh_message_reply_default(m);
         ssh_message_free(m);
      }
      ok = shell;
   } while(false);

   if(!ok) setupFailed(id);
   else if(!waitNode(id, node)) { ok = false; ssh_channel_write(chan, BUSY, sizeof BUSY - 1); }
   if(ok)
   {
      slog("ssh: %s connected (SSH user \"%s\")", peer.c_str(), user.c_str());
      char buf[8192];
      for(;;)
      {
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
