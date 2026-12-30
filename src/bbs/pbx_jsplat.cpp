/* pbx_jsplat.cpp - PB-X: system calls for the JavaScript engine (see .hpp) */
#include <cstring>
#include <cstdio>
#include <algorithm>
#include "pbx_jsplat.hpp"
#include <map>
#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
typedef SOCKET sock_t;
#  define sockClose closesocket
#else
#  include <unistd.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <dirent.h>
#  include <fnmatch.h>
#  include <sys/stat.h>
#  include <sys/socket.h>
#  include <sys/select.h>
#  include <netinet/in.h>
#  include <arpa/inet.h>
typedef int sock_t;
#  define sockClose ::close
#endif

/* Windows sockets must be started once per program.  pbx.exe has done it by
   the time a door runs; pbxjs (background scripts) had not, so every name
   lookup failed: "Error: -1 connecting to TCP port 10088 on server localhost" */
static void netUp()
{
#ifdef _WIN32
   static bool started = false;
   if(!started) { WSADATA w; started = WSAStartup(MAKEWORD(2, 2), &w) == 0; }
#endif
}

static int waitSock(sock_t s, bool write, int ms)
{
   fd_set fs; FD_ZERO(&fs); FD_SET(s, &fs);
   timeval tv = { ms / 1000, (ms % 1000) * 1000 };
   fd_set ex; FD_ZERO(&ex); FD_SET(s, &ex);         /* Windows tells a refused connection only here */
   return select(int(s) + 1, write ? NULL : &fs, write ? &fs : NULL, write ? &ex : NULL, ms < 0 ? NULL : &tv);
}

intptr_t jsplat_connect(const char *host, int port, int timeoutMs, int *error)
{
   netUp();
   addrinfo hints, *res = nullptr;
   memset(&hints, 0, sizeof hints);
   hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;
   char ps[16]; snprintf(ps, sizeof ps, "%d", port);
   if(getaddrinfo(host, ps, &hints, &res) || !res) { if(error) *error = -1; return -1; }
   intptr_t out = -1;
   /* this computer: 127.0.0.1 before ::1.  Few of the local programs listen on
      ::1, and Windows takes two seconds to say no (the JSON doors, 12-24) */
   std::vector<addrinfo *> list;
   for(addrinfo *a = res; a; a = a->ai_next) list.push_back(a);
#ifdef _WIN32
   if(!_stricmp(host, "localhost"))
#else
   if(!strcasecmp(host, "localhost"))
#endif
      std::stable_sort(list.begin(), list.end(), [](addrinfo *x, addrinfo *y) { return x->ai_family == AF_INET && y->ai_family != AF_INET; });
   for(addrinfo *a : list)
   {
      if(out >= 0) break;
      sock_t s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
#ifdef _WIN32
      if(s == INVALID_SOCKET) continue;
      u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
#else
      if(s < 0) continue;
      int fl = fcntl(s, F_GETFL, 0); fcntl(s, F_SETFL, fl | O_NONBLOCK);
#endif
      connect(s, a->ai_addr, (int)a->ai_addrlen);
      bool ok = false;
      if(waitSock(s, true, timeoutMs) > 0)
      {
         int err = 0; socklen_t el = sizeof err;
         getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&err, &el);
         if(!err) ok = true; else if(error) *error = err;
      }
#ifdef _WIN32
      nb = 0; ioctlsocket(s, FIONBIO, &nb);
#else
      fcntl(s, F_SETFL, fl);
#endif
      if(ok) out = (intptr_t)s; else sockClose(s);
   }
   freeaddrinfo(res);
   return out;
}

/* TLS (Socket.connectTLS / acceptTLS): Mbed TLS on top of the socket */
struct TlsConn
{
   mbedtls_ssl_context ssl;
   mbedtls_ssl_config conf;
   mbedtls_entropy_context ent;
   mbedtls_ctr_drbg_context drbg;
};
static std::map<intptr_t, TlsConn *> g_tls;

static int bioSend(void *c, const unsigned char *b, size_t n)
{
   int k = (int)send((sock_t)(intptr_t)c, (const char *)b, int(n), 0);
   return k < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : k;
}
static int bioRecv(void *c, unsigned char *b, size_t n)
{
   int k = (int)recv((sock_t)(intptr_t)c, (char *)b, int(n), 0);
   if(k == 0) return MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY;
   return k < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : k;
}

bool jsplat_tls_start(intptr_t s, const char *host)
{
   if(g_tls.count(s)) return true;
   TlsConn *t = new TlsConn;
   mbedtls_ssl_init(&t->ssl); mbedtls_ssl_config_init(&t->conf);
   mbedtls_entropy_init(&t->ent); mbedtls_ctr_drbg_init(&t->drbg);
   bool ok = mbedtls_ctr_drbg_seed(&t->drbg, mbedtls_entropy_func, &t->ent, (const unsigned char *)"pbx-js", 6) == 0
          && mbedtls_ssl_config_defaults(&t->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT) == 0;
   if(ok)
   {
      mbedtls_ssl_conf_authmode(&t->conf, MBEDTLS_SSL_VERIFY_NONE);
      mbedtls_ssl_conf_rng(&t->conf, mbedtls_ctr_drbg_random, &t->drbg);
      ok = mbedtls_ssl_setup(&t->ssl, &t->conf) == 0;
   }
   if(ok)
   {
      if(host && *host) mbedtls_ssl_set_hostname(&t->ssl, host);
      mbedtls_ssl_set_bio(&t->ssl, (void *)s, bioSend, bioRecv, NULL);
      int r;
      while((r = mbedtls_ssl_handshake(&t->ssl)) == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {}
      ok = r == 0;
   }
   if(!ok)
   {
      mbedtls_ssl_free(&t->ssl); mbedtls_ssl_config_free(&t->conf);
      mbedtls_ctr_drbg_free(&t->drbg); mbedtls_entropy_free(&t->ent);
      delete t;
      return false;
   }
   g_tls[s] = t;
   return true;
}

static void tlsEnd(intptr_t s)
{
   auto it = g_tls.find(s);
   if(it == g_tls.end()) return;
   TlsConn *t = it->second;
   mbedtls_ssl_close_notify(&t->ssl);
   mbedtls_ssl_free(&t->ssl); mbedtls_ssl_config_free(&t->conf);
   mbedtls_ctr_drbg_free(&t->drbg); mbedtls_entropy_free(&t->ent);
   delete t;
   g_tls.erase(it);
}

bool jsplat_send(intptr_t s, const char *data, size_t n)
{
   auto it = g_tls.find(s);
   size_t off = 0;
   while(off < n)
   {
      int k = it != g_tls.end() ? mbedtls_ssl_write(&it->second->ssl, (const unsigned char *)data + off, n - off)
                                : (int)send((sock_t)s, data + off, int(n - off), 0);
      if(k == MBEDTLS_ERR_SSL_WANT_WRITE || k == MBEDTLS_ERR_SSL_WANT_READ) continue;
      if(k <= 0) return false;
      off += size_t(k);
   }
   return true;
}

int jsplat_recv(intptr_t s, char *buf, size_t n, int timeoutMs)
{
   auto it = g_tls.find(s);
   if(it != g_tls.end())
   {
      if(!mbedtls_ssl_get_bytes_avail(&it->second->ssl) && waitSock((sock_t)s, false, timeoutMs) <= 0) return 0;
      int k = mbedtls_ssl_read(&it->second->ssl, (unsigned char *)buf, n);
      if(k == MBEDTLS_ERR_SSL_WANT_READ || k == MBEDTLS_ERR_SSL_WANT_WRITE) return 0;
      return k <= 0 ? -1 : k;
   }
   if(waitSock((sock_t)s, false, timeoutMs) <= 0) return 0;
   int k = (int)recv((sock_t)s, buf, int(n), 0);
   return k <= 0 ? -1 : k;
}

int jsplat_wait(intptr_t s, int timeoutMs)
{
   auto it = g_tls.find(s);
   if(it != g_tls.end() && mbedtls_ssl_get_bytes_avail(&it->second->ssl)) return 1;
   return waitSock((sock_t)s, false, timeoutMs) > 0 ? 1 : 0;
}
void jsplat_close(intptr_t s) { tlsEnd(s); sockClose((sock_t)s); }

/* a listening socket (Socket.bind + listen); -1 = failed */
intptr_t jsplat_listen(const char *addr, int port, int backlog, int *boundPort)
{
   netUp();
   sockaddr_in a;
   memset(&a, 0, sizeof a);
   a.sin_family = AF_INET;
   a.sin_port = htons((unsigned short)port);
   a.sin_addr.s_addr = (!addr || !*addr) ? htonl(INADDR_ANY) : inet_addr(addr);
   sock_t s = socket(AF_INET, SOCK_STREAM, 0);
#ifdef _WIN32
   if(s == INVALID_SOCKET) return -1;
   SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);
   int one = 1;
   setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);
#else
   if(s < 0) return -1;
   fcntl(s, F_SETFD, FD_CLOEXEC);
   int one = 1;
   setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
#endif
   if(bind(s, (sockaddr *)&a, sizeof a) != 0 || listen(s, backlog > 0 ? backlog : 5) != 0) { sockClose(s); return -1; }
   if(boundPort) { socklen_t l = sizeof a; getsockname(s, (sockaddr *)&a, &l); *boundPort = ntohs(a.sin_port); }
   return (intptr_t)s;
}

intptr_t jsplat_accept(intptr_t ls, int timeoutMs, std::string *peer, int *peerPort)
{
   if(waitSock((sock_t)ls, false, timeoutMs) <= 0) return -1;
   sockaddr_storage a;
   socklen_t l = sizeof a;
   sock_t s = accept((sock_t)ls, (sockaddr *)&a, &l);
#ifdef _WIN32
   if(s == INVALID_SOCKET) return -1;
#else
   if(s < 0) return -1;
#endif
   char h[64] = "", p[16] = "";
   getnameinfo((sockaddr *)&a, l, h, sizeof h, p, sizeof p, NI_NUMERICHOST | NI_NUMERICSERV);
   if(peer) *peer = h;
   if(peerPort) *peerPort = atoi(p);
   return (intptr_t)s;
}

bool jsplat_peer(intptr_t s, bool local, std::string& host, int& port)
{
   sockaddr_storage a;
   socklen_t l = sizeof a;
   if((local ? getsockname((sock_t)s, (sockaddr *)&a, &l) : getpeername((sock_t)s, (sockaddr *)&a, &l)) != 0) return false;
   char h[64] = "", p[16] = "";
   getnameinfo((sockaddr *)&a, l, h, sizeof h, p, sizeof p, NI_NUMERICHOST | NI_NUMERICSERV);
   host = h;
   port = atoi(p);
   return true;
}

std::string jsplat_resolve(const std::string& host, int *error)
{
   netUp();
   addrinfo hints, *res = nullptr;
   memset(&hints, 0, sizeof hints);
   hints.ai_family = AF_UNSPEC;
   if(getaddrinfo(host.c_str(), NULL, &hints, &res) || !res) { if(error) *error = -1; return ""; }
   char h[64] = "";
   getnameinfo(res->ai_addr, (socklen_t)res->ai_addrlen, h, sizeof h, NULL, 0, NI_NUMERICHOST);
   freeaddrinfo(res);
   return h;
}

std::string jsplat_reverse(const std::string& ip)
{
   netUp();
   addrinfo hints, *res = nullptr;
   memset(&hints, 0, sizeof hints);
   hints.ai_flags = AI_NUMERICHOST;
   if(getaddrinfo(ip.c_str(), NULL, &hints, &res) || !res) return "";
   char h[256] = "";
   bool ok = getnameinfo(res->ai_addr, (socklen_t)res->ai_addrlen, h, sizeof h, NULL, 0, NI_NAMEREQD) == 0;
   freeaddrinfo(res);
   return ok ? h : "";
}

std::vector<std::string> jsplat_dir(const std::string& pat)
{
   std::vector<std::string> v;
   size_t cut = pat.find_last_of("/\\");
   std::string dir = cut == std::string::npos ? "" : pat.substr(0, cut + 1);
   std::string mask = cut == std::string::npos ? pat : pat.substr(cut + 1);
#ifdef _WIN32
   WIN32_FIND_DATAA fd;
   HANDLE h = FindFirstFileA(pat.c_str(), &fd);
   if(h != INVALID_HANDLE_VALUE)
   {
      do
      {
         if(!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
         std::string p = dir + fd.cFileName;
         if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) p += '\\';
         v.push_back(p);
      } while(FindNextFileA(h, &fd));
      FindClose(h);
   }
#else
   DIR *d = opendir(dir.empty() ? "." : dir.c_str());
   if(d)
   {
      struct dirent *e;
      while((e = readdir(d)))
      {
         if(!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
         if(fnmatch(mask.c_str(), e->d_name, FNM_CASEFOLD)) continue;
         std::string p = dir + e->d_name;
         struct stat st;
         if(!stat(p.c_str(), &st) && (st.st_mode & S_IFDIR)) p += '/';
         v.push_back(p);
      }
      closedir(d);
   }
#endif
   std::sort(v.begin(), v.end());
   return v;
}

#ifdef _WIN32
double jsplat_disk_free(const char *dir)
{
   ULARGE_INTEGER fr;
   if(GetDiskFreeSpaceExA(dir, &fr, NULL, NULL)) return double(fr.QuadPart);
   return -1;
}
bool jsplat_pid_alive(long pid)
{
   HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid));
   if(!h) return false;
   DWORD code = 0;
   bool alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
   CloseHandle(h);
   return alive;
}
bool jsplat_pid_kill(long pid)
{
   HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, DWORD(pid));
   if(!h) return false;
   bool ok = TerminateProcess(h, 1) != 0;
   CloseHandle(h);
   return ok;
}
#endif
