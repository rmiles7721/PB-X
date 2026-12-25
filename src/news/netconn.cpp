/*
 * netconn.cpp - see netconn.hpp
 */
#include "pbx_dbglog.hpp"
#include <cstring>
#include <cstdio>
#include <string>
#include "netconn.hpp"

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
   typedef int socklen_t;
#  define CLOSESOCK closesocket
#else
#  include <sys/socket.h>
#  include <sys/time.h>
#  include <netdb.h>
#  include <unistd.h>
#  include <netinet/in.h>
#  define CLOSESOCK ::close
#endif

#include "mbedtls/ssl.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/error.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/pk.h"
#include "psa/crypto.h"
#include "mbedtls/sha256.h"
#include "mbedtls/sha512.h"
#include <vector>

void
netconn_startup()
{
#ifdef _WIN32
   static bool done = false;
   if(!done) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); done = true; }
#endif
}

struct NetConn::Tls
{
   mbedtls_ssl_context      ssl;
   mbedtls_ssl_config       conf;
   mbedtls_entropy_context  entropy;
   mbedtls_ctr_drbg_context drbg;
   mbedtls_x509_crt         ca;
   mbedtls_pk_context       key;
   Tls()
   {
      mbedtls_ssl_init(&ssl);
      mbedtls_ssl_config_init(&conf);
      mbedtls_entropy_init(&entropy);
      mbedtls_ctr_drbg_init(&drbg);
      mbedtls_x509_crt_init(&ca);
      mbedtls_pk_init(&key);
   }
   ~Tls()
   {
      mbedtls_ssl_free(&ssl);
      mbedtls_ssl_config_free(&conf);
      mbedtls_ctr_drbg_free(&drbg);
      mbedtls_entropy_free(&entropy);
      mbedtls_x509_crt_free(&ca);
      mbedtls_pk_free(&key);
   }
};

NetConn::NetConn() : sock(-1), timeout(60), useTls(false), bufPos(0), tls(nullptr) {}
NetConn::~NetConn() { close(); }

static std::string
tlsError(int r)
{
   char b[200];
   mbedtls_strerror(r, b, sizeof b);
   return std::string(b) + " (" + std::to_string(r) + ")";
}

int
netconn_send_cb(void *ctx, const unsigned char *p, size_t n)
{
   NetConn *c = (NetConn *)ctx;
   int r = c->rawSend((const char *)p, (int)n);
   return r < 0 ? MBEDTLS_ERR_NET_SEND_FAILED : r;
}

int
netconn_recv_cb(void *ctx, unsigned char *p, size_t n, unsigned int)
{
   NetConn *c = (NetConn *)ctx;
   int r = c->rawRecv((char *)p, (int)n);
   if(r == 0) return MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY;
   if(r == -2) return MBEDTLS_ERR_SSL_TIMEOUT;
   return r < 0 ? MBEDTLS_ERR_NET_RECV_FAILED : r;
}

/* -1 error, -2 timeout, 0 closed, else bytes */
int
NetConn::rawRecv(char *p, int n)
{
   fd_set rs;
   FD_ZERO(&rs);
   FD_SET((unsigned)sock, &rs);
   struct timeval tv = { timeout, 0 };
   int r = select(int(sock + 1), &rs, NULL, NULL, &tv);
   if(r == 0) return -2;
   if(r < 0) return -1;
   r = recv((int)sock, p, n, 0);
   return r < 0 ? -1 : r;
}

int
NetConn::rawSend(const char *p, int n)
{
   int r = send((int)sock, p, n, 0);
   return r < 0 ? -1 : r;
}

bool
NetConn::open(const std::string& host, int port, bool wantTls, int timeoutSec,
              bool verify, const std::string& caFile)
{
   close();
   netconn_startup();
   timeout = timeoutSec > 0 ? timeoutSec : 60;
   err.clear();

   struct addrinfo hints, *res = nullptr;
   memset(&hints, 0, sizeof hints);
   hints.ai_family = AF_UNSPEC;
   hints.ai_socktype = SOCK_STREAM;
   char ps[16];
   snprintf(ps, sizeof ps, "%d", port);
   if(getaddrinfo(host.c_str(), ps, &hints, &res) != 0 || !res)
   {
      err = "can't find " + host;
      return false;
   }
   for(struct addrinfo *a = res; a; a = a->ai_next)
   {
      long long s = (long long)socket(a->ai_family, a->ai_socktype, a->ai_protocol);
      if(s < 0) continue;
      if(connect((int)s, a->ai_addr, (socklen_t)a->ai_addrlen) == 0) { sock = s; break; }
      CLOSESOCK((int)s);
   }
   freeaddrinfo(res);
   if(sock < 0) { err = "can't connect to " + host + " port " + ps; return false; }

   useTls = wantTls;
   if(!useTls) return true;
   return startTls(host, verify, caFile);
}

void
NetConn::attach(long long s, int timeoutSec)
{
   close();
   netconn_startup();
   sock = s;
   timeout = timeoutSec > 0 ? timeoutSec : 60;
   err.clear();
}

bool
NetConn::startServerTls(const std::string& certFile, const std::string& keyFile)
{
   psa_crypto_init();
   tls = new Tls;
   const char *pers = "pbxmail";
   int r;
   if((r = mbedtls_ctr_drbg_seed(&tls->drbg, mbedtls_entropy_func, &tls->entropy,
                                 (const unsigned char *)pers, strlen(pers))) != 0 ||
      (r = mbedtls_x509_crt_parse_file(&tls->ca, certFile.c_str())) != 0 ||
      (r = mbedtls_pk_parse_keyfile(&tls->key, keyFile.c_str(), NULL, mbedtls_ctr_drbg_random, &tls->drbg)) != 0 ||
      (r = mbedtls_ssl_config_defaults(&tls->conf, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM,
                                       MBEDTLS_SSL_PRESET_DEFAULT)) != 0)
   {
      err = "TLS setup: " + tlsError(r);
      delete tls; tls = nullptr;
      return false;
   }
   mbedtls_ssl_conf_rng(&tls->conf, mbedtls_ctr_drbg_random, &tls->drbg);
   if((r = mbedtls_ssl_conf_own_cert(&tls->conf, &tls->ca, &tls->key)) != 0 ||
      (r = mbedtls_ssl_setup(&tls->ssl, &tls->conf)) != 0)
   {
      err = "TLS setup: " + tlsError(r);
      delete tls; tls = nullptr;
      return false;
   }
   mbedtls_ssl_set_bio(&tls->ssl, this, netconn_send_cb, NULL, netconn_recv_cb);
   while((r = mbedtls_ssl_handshake(&tls->ssl)) != 0)
   {
      if(r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
      err = "TLS handshake: " + tlsError(r);
      delete tls; tls = nullptr;
      return false;
   }
   buf.clear(); bufPos = 0;
   return true;
}

bool
NetConn::startTls(const std::string& host, bool verify, const std::string& caFile)
{
   psa_crypto_init();
   tls = new Tls;
   const char *pers = "pbxnews";
   int r;
   if((r = mbedtls_ctr_drbg_seed(&tls->drbg, mbedtls_entropy_func, &tls->entropy,
                                 (const unsigned char *)pers, strlen(pers))) != 0 ||
      (r = mbedtls_ssl_config_defaults(&tls->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                       MBEDTLS_SSL_PRESET_DEFAULT)) != 0)
   {
      err = "TLS setup: " + tlsError(r);
      close();
      return false;
   }
   mbedtls_ssl_conf_rng(&tls->conf, mbedtls_ctr_drbg_random, &tls->drbg);
   if(verify && !caFile.empty() && mbedtls_x509_crt_parse_file(&tls->ca, caFile.c_str()) >= 0)
   {
      mbedtls_ssl_conf_ca_chain(&tls->conf, &tls->ca, NULL);
      mbedtls_ssl_conf_authmode(&tls->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
   }
   else
      mbedtls_ssl_conf_authmode(&tls->conf, MBEDTLS_SSL_VERIFY_NONE);
   if((r = mbedtls_ssl_setup(&tls->ssl, &tls->conf)) != 0 ||
      (r = mbedtls_ssl_set_hostname(&tls->ssl, host.c_str())) != 0)
   {
      err = "TLS setup: " + tlsError(r);
      close();
      return false;
   }
   mbedtls_ssl_set_bio(&tls->ssl, this, netconn_send_cb, NULL, netconn_recv_cb);
   while((r = mbedtls_ssl_handshake(&tls->ssl)) != 0)
   {
      if(r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
      err = "TLS handshake with " + host + ": " + tlsError(r);
      close();
      return false;
   }
   buf.clear(); bufPos = 0;
   return true;
}

void
NetConn::close()
{
   if(tls)
   {
      if(sock >= 0) mbedtls_ssl_close_notify(&tls->ssl);
      delete tls;
      tls = nullptr;
   }
   if(sock >= 0) { CLOSESOCK((int)sock); sock = -1; }
   buf.clear();
   bufPos = 0;
}

int
NetConn::recvSome(char *p, int n)
{
   if(!tls) return rawRecv(p, n);
   for(;;)
   {
      int r = mbedtls_ssl_read(&tls->ssl, (unsigned char *)p, (size_t)n);
      if(r > 0) return r;
      if(r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
#ifdef MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET
      if(r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue;
#endif
      if(r == 0 || r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) return 0;
      if(r == MBEDTLS_ERR_SSL_TIMEOUT) return -2;
      err = "TLS read: " + tlsError(r);
      return -1;
   }
}

bool
NetConn::writeAll(const std::string& s)
{
   if(sock < 0) return false;
   size_t done = 0;
   while(done < s.size())
   {
      int r;
      if(tls)
      {
         r = mbedtls_ssl_write(&tls->ssl, (const unsigned char *)s.data() + done, s.size() - done);
         if(r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
      }
      else
         r = rawSend(s.data() + done, int(s.size() - done));
      if(r <= 0) { err = "connection lost while sending"; return false; }
      done += (size_t)r;
   }
   return true;
}

/* PB-X debug log: one protocol line.  A line that carries or may carry a
   password (AUTH, PASS, LOGIN, AUTHINFO, base64 answers) is cut to its
   command word. */
void
NetConn::dbgLine(char dir, const std::string& s)
{
   if(!pbx_dbg_on() || dbgQuiet) return;
   /* a SASL challenge (SMTP/POP3 "334 ...", IMAP "+ ...") going one way:
      the next line the other way is a user name or password */
   bool challenge = s.compare(0, 4, "334 ") == 0 || s == "334" || s.compare(0, 2, "+ ") == 0 || s == "+";
   bool hide = false;
   if(dbgHideNext && dir != dbgChallengeDir) { hide = true; dbgHideNext = false; }
   if(challenge) { dbgHideNext = true; dbgChallengeDir = dir; }

   std::string u;
   for(char ch : s.substr(0, 64)) u += char(toupper((unsigned char)ch));
   bool secret = hide || u.find("PASS") != std::string::npos || u.find("AUTH") != std::string::npos ||
                 u.find("LOGIN") != std::string::npos;
   std::string show = s;
   if(hide) show = "(answer to a login challenge - not logged)";
   else if(secret)
   {
      size_t sp = s.find(' ');
      if(sp != std::string::npos) { size_t sp2 = s.find(' ', sp + 1); if(sp2 != std::string::npos && sp < 12) sp = sp2; }
      show = (sp == std::string::npos ? std::string("") : s.substr(0, sp)) + " (rest not logged)";
   }
   if(show.size() > 200) show = show.substr(0, 200) + "...";
   pbx_dbg("%s %c %s", peerAddr.c_str(), dir, show.c_str());
}

bool
NetConn::readLine(std::string& line)
{
   line.clear();
   for(;;)
   {
      size_t nl = buf.find('\n', bufPos);
      if(nl != std::string::npos)
      {
         line = buf.substr(bufPos, nl - bufPos);
         bufPos = nl + 1;
         if(!line.empty() && line.back() == '\r') line.pop_back();
         if(bufPos > 65536) { buf.erase(0, bufPos); bufPos = 0; }
         dbgLine('<', line);
         return true;
      }
      char tmp[16384];
      int r = recvSome(tmp, sizeof tmp);
      if(r == -2) { err = "timed out waiting for the server"; return false; }
      if(r <= 0) { if(err.empty()) err = "connection closed by the server"; return false; }
      buf.append(tmp, r);
      if(buf.size() - bufPos > maxLine && buf.find('\n', bufPos) == std::string::npos) { err = "line too long"; return false; }
   }
}

bool
NetConn::readable(int ms)
{
   if(sock < 0) return false;
   if(bufPos < buf.size() && buf.find('\n', bufPos) != std::string::npos) return true;
   if(tls && mbedtls_ssl_get_bytes_avail(&tls->ssl) > 0) return true;
   fd_set rs;
   FD_ZERO(&rs);
   FD_SET((unsigned)sock, &rs);
   struct timeval tv = { ms / 1000, (ms % 1000) * 1000 };
   return select(int(sock + 1), &rs, NULL, NULL, &tv) != 0;
}

bool
NetConn::readAll(std::string& out)
{
   out = buf.substr(bufPos);
   buf.clear(); bufPos = 0;
   for(;;)
   {
      char tmp[16384];
      int r = recvSome(tmp, sizeof tmp);
      if(r == 0) return true;
      if(r == -2) { err = "timed out waiting for the server"; return false; }
      if(r < 0) return false;
      out.append(tmp, r);
   }
}

int
NetConn::readSome(char *p, int n)
{
   if(bufPos < buf.size())
   {
      int k = int(std::min(size_t(n), buf.size() - bufPos));
      memcpy(p, buf.data() + bufPos, size_t(k));
      bufPos += size_t(k);
      if(bufPos == buf.size()) { buf.clear(); bufPos = 0; }
      return k;
   }
   if(sock < 0) return -1;
   int r = recvSome(p, n);
   if(r == -2) err = "timed out waiting for the other side";
   return r < 0 ? -1 : r;
}

bool
NetConn::readBytes(size_t n, std::string& out)
{
   out.clear();
   while(buf.size() - bufPos < n)
   {
      char tmp[16384];
      int r = recvSome(tmp, sizeof tmp);
      if(r == -2) { err = "timed out waiting for the server"; return false; }
      if(r <= 0) { if(err.empty()) err = "connection closed by the server"; return false; }
      buf.append(tmp, r);
   }
   out = buf.substr(bufPos, n);
   bufPos += n;
   if(bufPos > 65536) { buf.erase(0, bufPos); bufPos = 0; }
   return true;
}

/* PB-X mail: DANE TLSA matching - see netconn.hpp */
static bool
tlsa_matches(const mbedtls_x509_crt *c, int selector, int mtype, const std::vector<uint8_t>& data)
{
   std::vector<uint8_t> what;
   if(selector == 0) what.assign(c->raw.p, c->raw.p + c->raw.len);
   else if(selector == 1)
   {
      unsigned char b[4096];
      int n = mbedtls_pk_write_pubkey_der((mbedtls_pk_context *)&c->pk, b, sizeof b);
      if(n <= 0) return false;
      what.assign(b + sizeof b - n, b + sizeof b);
   }
   else return false;
   if(mtype == 0) return what == data;
   if(mtype == 1)
   {
      unsigned char h[32];
      if(mbedtls_sha256(what.data(), what.size(), h, 0) != 0) return false;
      return data.size() == 32 && memcmp(h, data.data(), 32) == 0;
   }
   if(mtype == 2)
   {
      unsigned char h[64];
      if(mbedtls_sha512(what.data(), what.size(), h, 0) != 0) return false;
      return data.size() == 64 && memcmp(h, data.data(), 64) == 0;
   }
   return false;
}

bool
NetConn::daneMatch(int usage, int selector, int mtype, const std::vector<uint8_t>& data, const std::string& host)
{
   if(!tls) return false;
   const mbedtls_x509_crt *chain = mbedtls_ssl_get_peer_cert(&tls->ssl);
   if(!chain) return false;
   if(usage == 3) return tlsa_matches(chain, selector, mtype, data);   /* DANE-EE: names aren't checked (RFC 7672 3.1.1) */
   if(usage != 2) return false;                                        /* PKIX-TA / PKIX-EE aren't used for SMTP */
   for(const mbedtls_x509_crt *c = chain->next; c; c = c->next)
   {
      if(!tlsa_matches(c, selector, mtype, data)) continue;
      /* the trust anchor: does it vouch for the server's certificate and name? */
      mbedtls_x509_crt ta;
      mbedtls_x509_crt_init(&ta);
      bool ok = false;
      if(mbedtls_x509_crt_parse_der(&ta, c->raw.p, c->raw.len) == 0)
      {
         uint32_t flags = 0;
         int r = mbedtls_x509_crt_verify((mbedtls_x509_crt *)chain, &ta, NULL, host.c_str(), &flags, NULL, NULL);
         ok = r == 0;
      }
      mbedtls_x509_crt_free(&ta);
      if(ok) return true;
   }
   return false;
}
