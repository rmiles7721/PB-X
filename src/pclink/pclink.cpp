/*
 * pclink.cpp - lets Claude (the desktop app on one Windows computer) work on
 * another computer in the same network: run commands, read, write and search
 * files.  One program, three uses:
 *
 *   pclink            on the computer to work on: waits for the other one
 *   pclink mcp        started by the Claude desktop app (an MCP server on stdio)
 *   pclink test       on the computer with Claude: is the other one there?
 *   pclink config     what goes into claude_desktop_config.json
 *
 * Both computers have the same PCLINK.INI with the same key.  The connection is
 * TLS with that key (ECDHE-PSK): without it nobody can connect or read along.
 * Every command and changed file is in PCLINK.LOG.  docs/PCLINK.md
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <sys/stat.h>
#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#  include <fcntl.h>
#  include <io.h>
   typedef SOCKET sock_t;
#  define CLOSE closesocket
   static const char SEP = '\\';
#else
#  include <arpa/inet.h>
#  include <dirent.h>
#  include <limits.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <signal.h>
#  include <strings.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <sys/wait.h>
#  include <unistd.h>
#  include <fcntl.h>
   typedef int sock_t;
#  define CLOSE close
#  define INVALID_SOCKET (-1)
   static const char SEP = '/';
#endif
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/sha256.h"
#include "mbedtls/ssl.h"
#include "psa/crypto.h"
#include "minijson.hpp"

static const char *VERSION = "1.1";
typedef std::string S;
typedef std::vector<S> Msg;
typedef long long ll;

/* ------------------------------------------------------------------ */
/* small things                                                        */
/* ------------------------------------------------------------------ */

static S trim(S s) { size_t a = s.find_first_not_of(" \t\r\n"); if(a == S::npos) return ""; return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1); }
static S lower(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static std::vector<S> split(const S& s, const char *at)
{
   std::vector<S> v; size_t i = 0;
   while(i <= s.size()) { size_t e = s.find_first_of(at, i); if(e == S::npos) e = s.size(); S x = trim(s.substr(i, e - i)); if(!x.empty()) v.push_back(x); i = e + 1; }
   return v;
}
static S form(const char *f, ...) { char b[1200]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }

static struct
{
   S file, host, bind, log, key;
   int port = 6023;
   std::vector<S> allow, folders, never;
   bool commands = true, change = true;
} g;

static S myFolder()
{
#ifdef _WIN32
   char b[1024]; DWORD n = GetModuleFileNameA(NULL, b, sizeof b);
   S s(b, n);
#else
   char b[4096]; ssize_t n = readlink("/proc/self/exe", b, sizeof b);
   S s(b, n > 0 ? size_t(n) : 0);
#endif
   return s.substr(0, s.find_last_of("/\\") + 1);
}

static bool randomBytes(unsigned char *p, size_t n) { return psa_generate_random(p, n) == PSA_SUCCESS; }

static bool settings(bool create)
{
   const char *e = getenv("PCLINK_INI");
   g.file = e ? S(e) : myFolder() + "PCLINK.INI";
   std::ifstream f(g.file);
   if(!f)
   {
      if(!create) return false;
      unsigned char k[32];
      if(!randomBytes(k, sizeof k)) return false;
      S hex; for(unsigned char c : k) hex += form("%02x", c);
      std::ofstream o(g.file);
      o << "; PCLINK.INI - the same file on both computers.  Who has the key can run\n"
           "; programs on the computer in [Server]: keep it off shared folders and the web.\n"
           "[Link]\n"
           "Key  = " << hex << "\n"
           "Port = 6023\n\n"
           "[Client]\n"
           "; the computer to work on\n"
           "Host = 192.168.1.10\n\n"
           "[Server]\n"
           "; only these addresses may connect (the computer with Claude)\n"
           "Allow = 127.0.0.1\n"
           "; files may be changed only in these folders\n"
           "Folders = C:\\PB; C:\\PBX64; C:\\BBS; C:\\MYSTIC\n"
           "; No = nothing can be changed\n"
           "Change = Yes\n"
           "; running commands.  A command can do whatever this Windows user can, in any folder\n"
           "Commands = Yes\n"
           "; never shown or changed\n"
           "Never = C:\\MYSTIC\\emailgw\\emailgw.ini\n"
           "Log = PCLINK.LOG\n";
      o.close();
      f.open(g.file);
      if(!f) return false;
      printf("Made %s with a new key.\n", g.file.c_str());
   }
   S l, sec;
   while(std::getline(f, l))
   {
      l = trim(l);
      if(l.empty() || l[0] == ';') continue;
      if(l[0] == '[') { sec = lower(l.substr(1, l.find(']') - 1)); continue; }
      size_t q = l.find('='); if(q == S::npos) continue;
      S k = sec + "." + lower(trim(l.substr(0, q))), v = trim(l.substr(q + 1));
      auto add = [](std::vector<S>& to, const std::vector<S>& more) { to.insert(to.end(), more.begin(), more.end()); };
      auto yes = [&] { return !v.empty() && strchr("YyTt1", v[0]); };
      if(k == "link.key") { for(size_t i = 0; i + 1 < v.size(); i += 2) g.key += char(strtol(v.substr(i, 2).c_str(), nullptr, 16)); }
      else if(k == "link.port") g.port = atoi(v.c_str());
      else if(k == "client.host") g.host = v;
      else if(k == "server.allow") add(g.allow, split(v, ",; "));        /* several lines add up */
      else if(k == "server.folders") add(g.folders, split(v, ";"));
      else if(k == "server.never") add(g.never, split(v, ";"));
      else if(k == "server.change") g.change = yes();
      else if(k == "server.commands") g.commands = yes();
      else if(k == "server.log") g.log = v;
   }
   if(g.log.empty()) g.log = "PCLINK.LOG";
   if(g.log.find_first_of("/\\") == S::npos) g.log = g.file.substr(0, g.file.find_last_of("/\\") + 1) + g.log;
   return g.key.size() >= 16;
}

static void note(const S& s)
{
   static std::mutex m; std::lock_guard<std::mutex> l(m);
   char t[32]; time_t n = time(nullptr); strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S", localtime(&n));
   S x = s; for(char& c : x) if((unsigned char)c < 32) c = ' ';
   if(x.size() > 500) x = x.substr(0, 500) + " ...";
   printf("%s  %s\n", t, x.c_str()); fflush(stdout);
   if(FILE *f = fopen(g.log.c_str(), "ab")) { fprintf(f, "%s  %s\r\n", t, x.c_str()); fclose(f); }
}

/* ------------------------------------------------------------------ */
/* the connection                                                      */
/* ------------------------------------------------------------------ */

static mbedtls_entropy_context g_ent;
static mbedtls_ctr_drbg_context g_rng;

class Link
{
public:
   explicit Link(sock_t s, bool server) : sock(s)
   {
      mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&conf);
      static const int suites[] = { MBEDTLS_TLS_ECDHE_PSK_WITH_CHACHA20_POLY1305_SHA256, MBEDTLS_TLS_ECDHE_PSK_WITH_AES_128_CBC_SHA256, 0 };
      ok = !mbedtls_ssl_config_defaults(&conf, server ? MBEDTLS_SSL_IS_SERVER : MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
      mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &g_rng);
      mbedtls_ssl_conf_min_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
      mbedtls_ssl_conf_max_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_2);
      mbedtls_ssl_conf_ciphersuites(&conf, suites);
      ok = ok && !mbedtls_ssl_conf_psk(&conf, (const unsigned char *)g.key.data(), g.key.size(), (const unsigned char *)"pclink", 6);
      ok = ok && !mbedtls_ssl_setup(&ssl, &conf);
      mbedtls_ssl_set_bio(&ssl, this, sendCb, recvCb, NULL);
#ifdef _WIN32
      DWORD ms = 90000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&ms, sizeof ms); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&ms, sizeof ms);
#else
      timeval tv = { 90, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
      int one = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
      int r = MBEDTLS_ERR_SSL_WANT_READ;
      while(ok && (r = mbedtls_ssl_handshake(&ssl)) != 0) if(r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE) ok = false;
   }
   ~Link() { if(ok) mbedtls_ssl_close_notify(&ssl); mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&conf); CLOSE(sock); }
   bool good() const { return ok; }
   bool send(const Msg& m)
   {
      S b; u32(b, uint32_t(m.size()));
      for(const S& x : m) { u32(b, uint32_t(x.size())); b += x; }
      size_t i = 0;
      while(ok && i < b.size()) { int n = mbedtls_ssl_write(&ssl, (const unsigned char *)b.data() + i, b.size() - i); if(n > 0) i += size_t(n); else if(n != MBEDTLS_ERR_SSL_WANT_READ && n != MBEDTLS_ERR_SSL_WANT_WRITE) ok = false; }
      return ok;
   }
   bool get(Msg& m)
   {
      m.clear();
      uint32_t n = 0, all = 0;
      if(!u32(n) || n > 40) return ok = false;
      for(uint32_t i = 0; i < n; i++)
      {
         uint32_t k; S x;
         if(!u32(k) || (all += k) > 20000000 || k > 20000000) return ok = false;
         x.resize(k);
         if(k && !bytes(&x[0], k)) return ok = false;
         m.push_back(x);
      }
      return true;
   }
private:
   sock_t sock; mbedtls_ssl_context ssl; mbedtls_ssl_config conf; bool ok = false;
   static void u32(S& b, uint32_t v) { for(int i = 3; i >= 0; i--) b += char(v >> (8 * i)); }
   bool u32(uint32_t& v) { unsigned char b[4]; if(!bytes((char *)b, 4)) return false; v = uint32_t(b[0]) << 24 | uint32_t(b[1]) << 16 | uint32_t(b[2]) << 8 | b[3]; return true; }
   bool bytes(char *p, size_t n) { while(n) { int k = mbedtls_ssl_read(&ssl, (unsigned char *)p, n); if(k > 0) { p += k; n -= size_t(k); } else if(k != MBEDTLS_ERR_SSL_WANT_READ && k != MBEDTLS_ERR_SSL_WANT_WRITE) return false; } return true; }
   static int sendCb(void *c, const unsigned char *b, size_t n) { int k = int(::send(((Link *)c)->sock, (const char *)b, int(n), 0)); return k > 0 ? k : MBEDTLS_ERR_NET_SEND_FAILED; }
   static int recvCb(void *c, unsigned char *b, size_t n) { int k = int(::recv(((Link *)c)->sock, (char *)b, int(n), 0)); return k > 0 ? k : k == 0 ? 0 : MBEDTLS_ERR_NET_RECV_FAILED; }
};

/* ------------------------------------------------------------------ */
/* files (on the computer to work on)                                  */
/* ------------------------------------------------------------------ */

static S fullPath(const S& p)
{
   if(p.empty() || p.find('\0') != S::npos) return "";
#ifdef _WIN32
   char b[2048]; DWORD n = GetFullPathNameA(p.c_str(), sizeof b, b, NULL);
   if(!n || n >= sizeof b) return "";
   S s(b, n);
   char l[2048]; n = GetLongPathNameA(s.c_str(), l, sizeof l);          /* EMAILG~1.INI is emailgw.ini */
   if(n && n < sizeof l) s.assign(l, n);
   for(char& c : s) if(c == '/') c = '\\';
   while(s.size() > 3 && (s.back() == ' ' || s.back() == '.')) s.pop_back();
   if(s.find(':', 2) != S::npos || s.compare(0, 4, "\\\\?\\") == 0 || s.compare(0, 4, "\\\\.\\") == 0) return "";    /* streams, devices */
   return s;
#else
   char b[PATH_MAX];
   if(realpath(p.c_str(), b)) return b;
   size_t c = p.rfind('/');
   S d = c == S::npos ? "." : p.substr(0, c + 1);
   return realpath(d.c_str(), b) ? S(b) + "/" + p.substr(c == S::npos ? 0 : c + 1) : "";
#endif
}
static bool inside(const S& p, S dir)
{
   dir = fullPath(dir);
   if(dir.empty()) return false;
   while(dir.size() > 1 && (dir.back() == '\\' || dir.back() == '/')) dir.pop_back();
#ifdef _WIN32
   S a = lower(p), b = lower(dir);
#else
   S a = p, b = dir;
#endif
   return a == b || (a.compare(0, b.size(), b) == 0 && (a[b.size()] == '\\' || a[b.size()] == '/'));
}
static bool hidden(const S& p)
{
   if(inside(p, g.file)) return true;
   for(const S& n : g.never) if(inside(p, n)) return true;
   return false;
}
/* the path to use, or "" and why */
static S mayRead(const S& p, S& why) { S f = fullPath(p); if(f.empty()) why = "not a path: " + p; else if(hidden(f)) { why = "PCLINK.INI [Server] Never: " + f; return ""; } return f; }
static S mayWrite(const S& p, S& why)
{
   S f = mayRead(p, why);
   if(f.empty()) return "";
   if(!g.change) { why = "PCLINK.INI [Server] Change = No"; return ""; }
   for(const S& d : g.folders) if(inside(f, d)) return f;
   why = "not in a folder of PCLINK.INI [Server] Folders: " + f;
   return "";
}

struct Info { S name; bool dir = false; ll size = 0; time_t when = 0; };
static bool info(const S& p, Info& i)
{
#ifdef _WIN32
   struct _stati64 st; S q = p; if(q.size() > 3 && (q.back() == '\\')) q.pop_back();
   if(_stati64(q.c_str(), &st)) return false;
#else
   struct stat st; if(stat(p.c_str(), &st)) return false;
#endif
   i.dir = (st.st_mode & S_IFMT) == S_IFDIR; i.size = i.dir ? 0 : ll(st.st_size); i.when = st.st_mtime;
   return true;
}
static std::vector<Info> list(const S& dir, bool& ok)
{
   std::vector<Info> v; ok = true;
#ifdef _WIN32
   WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA((dir + (dir.back() == '\\' ? "*" : "\\*")).c_str(), &fd);
   if(h == INVALID_HANDLE_VALUE) { ok = false; return v; }
   do
   {
      Info i; i.name = fd.cFileName; if(i.name == "." || i.name == "..") continue;
      i.dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
      i.size = i.dir ? 0 : (ll(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
      i.when = time_t((((ll(fd.ftLastWriteTime.dwHighDateTime) << 32) | fd.ftLastWriteTime.dwLowDateTime) - 116444736000000000LL) / 10000000);
      if(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) i.name += " ->";
      v.push_back(i);
   } while(FindNextFileA(h, &fd));
   FindClose(h);
#else
   DIR *d = opendir(dir.c_str()); if(!d) { ok = false; return v; }
   while(dirent *e = readdir(d)) { Info i; i.name = e->d_name; if(i.name == "." || i.name == "..") continue; info(dir + "/" + i.name, i); v.push_back(i); }
   closedir(d);
#endif
   std::sort(v.begin(), v.end(), [](const Info& a, const Info& b) { return a.dir != b.dir ? a.dir : lower(a.name) < lower(b.name); });
   return v;
}
static S when(time_t t) { char b[32]; struct tm *m = localtime(&t); if(!m) return "?"; strftime(b, sizeof b, "%Y-%m-%d %H:%M", m); return b; }
static bool glob(const char *p, const char *s)
{
   for(; *p; p++, s++)
   {
      if(*p == '*') { while(*p == '*') p++; if(!*p) return true; for(; *s; s++) if(glob(p, s)) return true; return false; }
      if(!*s || (*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*s))) return false;
   }
   return !*s;
}
static bool seekTo(FILE *f, ll at)
{
#ifdef _WIN32
   return !_fseeki64(f, at, SEEK_SET);
#else
   return !fseeko(f, off_t(at), SEEK_SET);
#endif
}

static void search(const S& dir, const std::vector<S>& names, const S& text, S& out, int& hits, int most, std::chrono::steady_clock::time_point stop, int depth)
{
   bool ok; if(depth > 40) return;
   for(const Info& i : list(dir, ok))
   {
      if(hits >= most || std::chrono::steady_clock::now() > stop) return;
      if(i.name.size() > 3 && i.name.compare(i.name.size() - 3, 3, " ->") == 0) continue;       /* links: no circles */
      S p = dir + (dir.back() == SEP ? S() : S(1, SEP)) + i.name;
      if(i.dir) { search(p, names, text, out, hits, most, stop, depth + 1); continue; }
      bool match = names.empty();
      for(const S& n : names) if(glob(n.c_str(), i.name.c_str())) match = true;
      if(!match || hidden(fullPath(p))) continue;
      if(text.empty()) { out += form("%s  %12lld  ", when(i.when).c_str(), i.size) + p + "\n"; hits++; continue; }
      if(i.size > 50000000) continue;
      FILE *f = fopen(p.c_str(), "rb"); if(!f) continue;
      S d; d.resize(size_t(i.size)); d.resize(fread(d.empty() ? nullptr : &d[0], 1, d.size(), f)); fclose(f);
      S low = lower(d); size_t at = 0; int here = 0, line = 1; size_t counted = 0;
      while((at = low.find(text, at)) != S::npos && here < 20 && hits < most)
      {
         line += int(std::count(d.begin() + ptrdiff_t(counted), d.begin() + ptrdiff_t(at), '\n')); counted = at;
         size_t b = d.rfind('\n', at); b = b == S::npos ? 0 : b + 1; if(at - b > 150) b = at - 150;
         size_t e = d.find('\n', at); if(e == S::npos) e = d.size(); if(e - at > 150) e = at + 150;
         S l = d.substr(b, e - b); for(char& c : l) if((unsigned char)c < 32) c = ' ';
         out += p + ":" + std::to_string(line) + ": " + trim(l) + "\n"; hits++; here++;
         at = d.find('\n', at); if(at == S::npos) break;
      }
   }
}

/* ------------------------------------------------------------------ */
/* commands                                                            */
/* ------------------------------------------------------------------ */

struct Job
{
   S cmd, out; std::mutex m; std::atomic<bool> done{false}, stop{false}; int code = -1; ll cut = 0;
   time_t began = time(nullptr);
};
static std::map<int, std::shared_ptr<Job>> g_jobs;
static std::mutex g_jobsMx;
static int g_nextJob = 1;

static void add(Job& j, const char *b, size_t n)
{
   std::lock_guard<std::mutex> l(j.m);
   j.out.append(b, n);
   if(j.out.size() > 4000000) { size_t k = j.out.size() - 3000000; j.out.erase(0, k); j.cut += ll(k); }
}

static bool start(std::shared_ptr<Job> j, const S& dir, S& why)
{
#ifdef _WIN32
   SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
   HANDLE rd, wr, nul = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
   if(!CreatePipe(&rd, &wr, &sa, 0)) { why = "no pipe"; return false; }
   SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
   STARTUPINFOA si; memset(&si, 0, sizeof si); si.cb = sizeof si;
   si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE; si.hStdInput = nul; si.hStdOutput = wr; si.hStdError = wr;
   PROCESS_INFORMATION pi; S line = "cmd.exe /d /s /c \"" + j->cmd + "\"";
   HANDLE job = CreateJobObjectA(NULL, NULL);
   JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; memset(&li, 0, sizeof li); li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_BREAKAWAY_OK;
   SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
   BOOL ok = CreateProcessA(NULL, &line[0], NULL, NULL, TRUE, CREATE_NEW_CONSOLE | CREATE_SUSPENDED, NULL, dir.empty() ? NULL : dir.c_str(), &si, &pi);
   DWORD err = GetLastError();
   CloseHandle(wr); CloseHandle(nul);
   if(!ok) { CloseHandle(rd); CloseHandle(job); why = form("Windows error %lu starting the command", (unsigned long)err); return false; }
   AssignProcessToJobObject(job, pi.hProcess);
   ResumeThread(pi.hThread); CloseHandle(pi.hThread);
   std::thread([j, rd, job, pi] {
      char b[8192];
      for(bool ended = false;;)
      {
         DWORD n = 0;
         if(j->stop) TerminateJobObject(job, 1);
         if(!PeekNamedPipe(rd, NULL, 0, NULL, &n, NULL)) break;
         if(n) { if(!ReadFile(rd, b, sizeof b, &n, NULL) || !n) break; add(*j, b, n); continue; }
         if(ended) break;                       /* a program it left running keeps the pipe: don't wait for that */
         ended = WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0;
      }
      WaitForSingleObject(pi.hProcess, INFINITE);
      DWORD c = 1; GetExitCodeProcess(pi.hProcess, &c);
      j->code = int(c); j->done = true;
      CloseHandle(rd); CloseHandle(pi.hProcess); CloseHandle(job);
   }).detach();
#else
   int p[2]; if(pipe(p)) { why = "no pipe"; return false; }
   pid_t k = fork();
   if(!k)
   {
      setsid(); int nul = open("/dev/null", O_RDONLY); dup2(nul, 0); dup2(p[1], 1); dup2(p[1], 2);
      for(int i = 3; i < 256; i++) close(i);
      if(!dir.empty() && chdir(dir.c_str())) _exit(126);
      execl("/bin/sh", "sh", "-c", j->cmd.c_str(), (char *)0); _exit(127);
   }
   close(p[1]);
   if(k < 0) { close(p[0]); why = "can't start"; return false; }
   std::thread([j, p0 = p[0], k] {
      char b[8192]; bool ended = false; int st = 0;
      for(;;)
      {
         if(j->stop) kill(-k, SIGKILL);
         fd_set fs; FD_ZERO(&fs); FD_SET(p0, &fs); timeval tv = { 0, 50000 };
         if(select(p0 + 1, &fs, 0, 0, &tv) > 0) { ssize_t n = read(p0, b, sizeof b); if(n <= 0) break; add(*j, b, size_t(n)); continue; }
         if(ended) break;
         ended = waitpid(k, &st, WNOHANG) == k;
      }
      close(p0); if(!ended) waitpid(k, &st, 0);
      j->code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st); j->done = true;
   }).detach();
#endif
   return true;
}

/* ------------------------------------------------------------------ */
/* the server: one question, one answer.  First field "ok" or "error"  */
/* ------------------------------------------------------------------ */

static Msg jobAnswer(int id, std::shared_ptr<Job> j, int wait, ll from)
{
   for(int i = 0; i < wait * 20 && !j->done; i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
   bool done = j->done;
   std::lock_guard<std::mutex> l(j->m);
   ll all = j->cut + ll(j->out.size()), at = std::max(from, j->cut);
   if(all - at > 200000 && !from) at = all - 200000;                    /* a lot: the end of it */
   return { "ok", std::to_string(id), done ? "ended" : "running", std::to_string(j->code), std::to_string(at), std::to_string(all), at < all ? j->out.substr(size_t(at - j->cut), 1000000) : S() };
}

static Msg answer(const Msg& q, const S& peer)
{
   auto a = [&](size_t i) { return i < q.size() ? q[i] : S(); };
   const S op = a(0); S why;
   if(op == "hello")
   {
      char n[256] = ""; gethostname(n, sizeof n);
      S f; for(const S& x : g.folders) f += (f.empty() ? "" : "; ") + x;
      return { "ok", VERSION, n, g.commands ? "yes" : "no", g.change ? f : "" };
   }
   if(op == "run")
   {
      if(!g.commands) return { "error", "PCLINK.INI [Server] Commands = No" };
      auto j = std::make_shared<Job>(); j->cmd = a(1);
      S dir = a(2).empty() ? S() : fullPath(a(2)); Info i;
      if(!a(2).empty() && (dir.empty() || !info(dir, i) || !i.dir)) return { "error", "no such folder: " + a(2) };
      if(j->cmd.empty() || j->cmd.size() > 8000) return { "error", "no command, or too long (8000)" };
      note(peer + ": run " + (dir.empty() ? "" : "[" + dir + "] ") + j->cmd);
      if(!start(j, dir, why)) return { "error", why };
      int id;
      {
         std::lock_guard<std::mutex> l(g_jobsMx);
         id = g_nextJob++; g_jobs[id] = j;
         for(auto x = g_jobs.begin(); x != g_jobs.end() && g_jobs.size() > 50;) if(x->second->done) x = g_jobs.erase(x); else ++x;
      }
      return jobAnswer(id, j, std::min(80, atoi(a(3).c_str())), 0);
   }
   if(op == "job" || op == "stop")
   {
      std::shared_ptr<Job> j; int id = atoi(a(1).c_str());
      { std::lock_guard<std::mutex> l(g_jobsMx); auto i = g_jobs.find(id); if(i != g_jobs.end()) j = i->second; }
      if(!j) return { "error", "no such job" };
      if(op == "stop") { note(peer + ": stop job " + a(1) + ": " + j->cmd); j->stop = true; return jobAnswer(id, j, 5, 0); }
      return jobAnswer(id, j, std::min(80, atoi(a(2).c_str())), atoll(a(3).c_str()));
   }
   if(op == "list")
   {
      S p = mayRead(a(1), why); if(p.empty()) return { "error", why };
      bool ok; std::vector<Info> v = list(p, ok); if(!ok) return { "error", "can't read the folder " + p };
      S names = a(2), o; int n = 0; ll bytes = 0;
      for(const Info& i : v)
      {
         if(!names.empty() && !glob(names.c_str(), i.name.c_str())) continue;
         n++; bytes += i.size;
         if(n <= 3000) o += when(i.when) + (i.dir ? "         <DIR>  " : form("  %12lld  ", i.size)) + i.name + "\n";
      }
      return { "ok", o + form("%d entries, %lld bytes%s\n", n, bytes, n > 3000 ? " (the first 3000 shown)" : "") };
   }
   if(op == "stat")
   {
      S p = mayRead(a(1), why); Info i; if(p.empty()) return { "error", why };
      if(!info(p, i)) return { "error", "there is no " + p };
      S sum;
      if(a(2) == "sum" && !i.dir)
      {
         FILE *f = fopen(p.c_str(), "rb"); if(!f) return { "error", "can't open " + p };
         mbedtls_sha256_context c; mbedtls_sha256_init(&c); mbedtls_sha256_starts(&c, 0); std::vector<unsigned char> b(1 << 20); size_t n;
         while((n = fread(b.data(), 1, b.size(), f)) > 0) mbedtls_sha256_update(&c, b.data(), n);
         fclose(f); unsigned char h[32]; mbedtls_sha256_finish(&c, h); mbedtls_sha256_free(&c); for(unsigned char x : h) sum += form("%02x", x);
      }
      return { "ok", p, i.dir ? "folder" : "file", std::to_string(i.size), std::to_string(ll(i.when)), when(i.when), sum };
   }
   if(op == "read")
   {
      S p = mayRead(a(1), why); Info i; if(p.empty()) return { "error", why };
      if(!info(p, i) || i.dir) return { "error", "there is no file " + p };
      ll at = atoll(a(2).c_str()), n = std::min(4000000LL, std::max(0LL, atoll(a(3).c_str()))); if(at < 0) at = std::max(0LL, i.size + at);
      FILE *f = fopen(p.c_str(), "rb"); if(!f) return { "error", "can't open " + p };
      S d; d.resize(size_t(n)); if(!seekTo(f, at)) d.clear(); else d.resize(n ? fread(&d[0], 1, d.size(), f) : 0); fclose(f);
      return { "ok", std::to_string(i.size), std::to_string(at), d };
   }
   if(op == "write")                      /* path, data, how: new | append | replace; "" | backup ending */
   {
      S p = mayWrite(a(1), why); Info i; if(p.empty()) return { "error", why };
      bool there = info(p, i); S how = a(3), backup = a(4);
      if(there && i.dir) return { "error", "that is a folder: " + p };
      if(how == "append")
      {
         FILE *f = fopen(p.c_str(), "ab"); bool ok = f && fwrite(a(2).data(), 1, a(2).size(), f) == a(2).size(); if(f && fclose(f)) ok = false;
         if(a(5) != "quiet") note(peer + ": append " + p);
         return ok ? Msg{ "ok", p } : Msg{ "error", "can't write " + p };
      }
      if(there && how != "replace") return { "error", "it exists already: " + p };
      S part = p + ".pclink"; FILE *f = fopen(part.c_str(), "wb"); bool ok = f && fwrite(a(2).data(), 1, a(2).size(), f) == a(2).size(); if(f && fclose(f)) ok = false;
      if(!ok) { remove(part.c_str()); return { "error", "can't write " + p }; }
      Msg mv = { "move", part, p, how, backup }; Msg r = answer(mv, peer); if(r[0] != "ok") remove(part.c_str());
      return r;
   }
   if(op == "move")                       /* a finished .pclink file takes the name's place */
   {
      S from = mayWrite(a(1), why), p = from.empty() ? S() : mayWrite(a(2), why); Info i; if(p.empty()) return { "error", why };
      S old;
      if(info(p, i))
      {
         if(a(3) != "replace" || i.dir) return { "error", "it exists already: " + p };
         if(!a(4).empty()) { old = p + a(4); for(int n = 2; info(old, i); n++) old = p + a(4) + "-" + std::to_string(n); if(rename(p.c_str(), old.c_str())) return { "error", "can't rename the old " + p + " (in use?)" }; }
#ifdef _WIN32
         else if(!DeleteFileA(p.c_str())) return { "error", "can't replace " + p + " (in use?)" };
#endif
      }
      if(rename(from.c_str(), p.c_str())) { if(!old.empty()) rename(old.c_str(), p.c_str()); return { "error", "can't rename to " + p }; }
      note(peer + ": write " + p + (old.empty() ? "" : " (old one: " + old + ")"));
      return { "ok", p, old };
   }
   if(op == "mkdir")
   {
      S p = mayWrite(a(1), why); if(p.empty()) return { "error", why };
      note(peer + ": new folder " + p);
#ifdef _WIN32
      bool ok = CreateDirectoryA(p.c_str(), NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
#else
      bool ok = !mkdir(p.c_str(), 0755) || errno == EEXIST;
#endif
      return ok ? Msg{ "ok", p } : Msg{ "error", "can't make " + p };
   }
   if(op == "search")
   {
      S p = mayRead(a(1), why); if(p.empty()) return { "error", why };
      S o; int hits = 0, most = std::min(1000, std::max(1, atoi(a(4).c_str())));
      auto stop = std::chrono::steady_clock::now() + std::chrono::seconds(45);
      search(p, split(a(2), ";"), lower(a(3)), o, hits, most, stop, 0);
      return { "ok", o + form("%d found%s\n", hits, hits >= most ? " (stopped there: more can follow)" : std::chrono::steady_clock::now() > stop ? " (stopped after 45 seconds: look in a smaller folder)" : "") };
   }
   return { "error", "unknown question " + op };
}

static int serve()
{
   if(!settings(true)) { fprintf(stderr, "PCLINK.INI can't be made or has no key.\n"); return 2; }
   sock_t ls = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in sa; memset(&sa, 0, sizeof sa);
   sa.sin_family = AF_INET; sa.sin_addr.s_addr = htonl(INADDR_ANY); sa.sin_port = htons((unsigned short)g.port);
#ifndef _WIN32
   int one = 1; setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#else
   int one = 1; setsockopt(ls, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);
#endif
   if(bind(ls, (sockaddr *)&sa, sizeof sa) || listen(ls, 20)) { fprintf(stderr, "Port %d is in use (is pclink running already?).\n", g.port); return 3; }
   S al; for(const S& x : g.allow) al += " " + x;
   note(form("pclink %s waits on port %d for:%s", VERSION, g.port, al.c_str()));
   printf("Close this window (or press Ctrl-C) to stop.\n");
   static std::atomic<int> busy(0);
   for(;;)
   {
      sockaddr_in from; socklen_t n = sizeof from;
      sock_t s = accept(ls, (sockaddr *)&from, &n);
      if(s == INVALID_SOCKET) { std::this_thread::sleep_for(std::chrono::milliseconds(200)); continue; }
      S peer = inet_ntoa(from.sin_addr);
      if(std::find(g.allow.begin(), g.allow.end(), peer) == g.allow.end())
      {
         static std::set<S> told; if(told.size() < 100 && told.insert(peer).second) note(peer + " refused: not in PCLINK.INI [Server] Allow");
         CLOSE(s); continue;
      }
      if(busy >= 20) { CLOSE(s); continue; }
      busy++;
      std::thread([s, peer] {
         {
            Link k(s, true); Msg q;
            if(!k.good()) note(peer + ": wrong key, or not pclink");
            else while(k.get(q) && k.send(answer(q, peer))) {}
         }
         busy--;
      }).detach();
   }
}

/* ------------------------------------------------------------------ */
/* the side with Claude                                                */
/* ------------------------------------------------------------------ */

static bool ask(const Msg& q, Msg& r, S& why)
{
   static std::unique_ptr<Link> k;                       /* kept open between questions */
   static time_t used = 0;                               /* the other side hangs up after 90 quiet seconds */
   if(k && time(nullptr) - used > 60) k.reset();
   used = time(nullptr);
   for(int again = 0; again < 2; again++)
   {
      bool fresh = !k;
      if(!k)
      {
         addrinfo h, *ai = nullptr; memset(&h, 0, sizeof h); h.ai_family = AF_INET; h.ai_socktype = SOCK_STREAM;
         if(getaddrinfo(g.host.c_str(), std::to_string(g.port).c_str(), &h, &ai) || !ai) { why = "PCLINK.INI [Client] Host: can't find " + g.host; return false; }
         sock_t s = socket(AF_INET, SOCK_STREAM, 0);
#ifdef _WIN32
         u_long on = 1, off = 0; ioctlsocket(s, FIONBIO, &on);
#else
         int fl = fcntl(s, F_GETFL); fcntl(s, F_SETFL, fl | O_NONBLOCK);
#endif
         connect(s, ai->ai_addr, socklen_t(ai->ai_addrlen)); freeaddrinfo(ai);
         fd_set w, x; FD_ZERO(&w); FD_ZERO(&x); FD_SET(s, &w); FD_SET(s, &x); timeval tv = { 6, 0 };
         int err = 1; socklen_t el = sizeof err;
         if(select(int(s) + 1, NULL, &w, &x, &tv) > 0 && FD_ISSET(s, &w)) getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&err, &el);
#ifdef _WIN32
         ioctlsocket(s, FIONBIO, &off);
#else
         fcntl(s, F_SETFL, fl);
#endif
         if(err) { CLOSE(s); why = form("%s port %d doesn't answer. Is pclink running there, and does its firewall let it through?", g.host.c_str(), g.port); return false; }
         k.reset(new Link(s, false));
         if(!k->good()) { k.reset(); why = "The other computer refused the connection: PCLINK.INI there needs the same Key, and this computer's address in Allow."; return false; }
      }
      if(k->send(q) && k->get(r) && !r.empty())
      {
         used = time(nullptr);
         if(r[0] == "ok") return true;
         why = r.size() > 1 ? r[1] : "error"; return false;
      }
      k.reset();
      /* the line was gone since last time: once more, but nothing that may have happened already */
      if(fresh || q[0] == "run" || q[0] == "write" || q[0] == "move") { why = "The connection broke during \"" + q[0] + "\". It may have been done: look before doing it again."; return false; }
   }
   why = "no connection"; return false;
}

static const unsigned short HI[128] = {
   0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xA2,0xA3,0xA5,0x20A7,0x192,
   0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0x2310,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,0x2555,0x2563,0x2551,0x2557,0x255D,0x255C,0x255B,0x2510,
   0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0x255E,0x255F,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0x2567,0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256B,0x256A,0x2518,0x250C,0x2588,0x2584,0x258C,0x2590,0x2580,
   0x3B1,0xDF,0x393,0x3C0,0x3A3,0x3C3,0xB5,0x3C4,0x3A6,0x398,0x3A9,0x3B4,0x221E,0x3C6,0x3B5,0x2229,0x2261,0xB1,0x2265,0x2264,0x2320,0x2321,0xF7,0x2248,0xB0,0x2219,0xB7,0x221A,0x207F,0xB2,0x25A0,0xA0 };
static void put(S& o, unsigned c) { if(c < 0x80) o += char(c); else if(c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); } else { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); } }
static bool isUtf8(const S& s)
{
   for(size_t i = 0; i < s.size(); i++)
   {
      unsigned char c = (unsigned char)s[i]; if(c < 0x80) continue;
      int n = c >= 0xF0 && c < 0xF5 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : -1; if(n < 0) return false;
      if(i + size_t(n) >= s.size()) return true;            /* cut in the middle of a character */
      while(n--) if(((unsigned char)s[++i] & 0xC0) != 0x80) return false;
   }
   return true;
}
/* what came from the other computer as text Claude can read */
static S show(const S& s, const S& enc)
{
   S o; bool u = enc == "utf8" || (enc != "cp437" && isUtf8(s));
   if(u) { for(char c : s) if(c != '\r') o += c ? c : ' '; size_t i = o.size(); while(i > 0 && i + 4 > o.size() && ((unsigned char)o[i - 1] & 0xC0) == 0x80) i--; if(i > 0 && (unsigned char)o[i - 1] >= 0xC0 && !isUtf8(o.substr(i - 1) + "\x01")) o.resize(i - 1); return isUtf8(o) ? o : show(s, "cp437"); }
   for(unsigned char c : s) if(c != '\r') put(o, c >= 128 ? HI[c - 128] : c ? c : ' ');
   return o;
}
/* and the way back; false: a character code page 437 doesn't have */
static bool toCp437(const S& s, S& o, S& bad)
{
   for(size_t i = 0; i < s.size(); i++)
   {
      unsigned c = (unsigned char)s[i];
      if(c < 0x80) { o += char(c); continue; }
      int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1; size_t at = i; c &= 0x3Fu >> n; while(n-- && i + 1 < s.size()) c = c << 6 | ((unsigned char)s[++i] & 63);
      int k = 0; while(k < 128 && HI[k] != c) k++;
      if(k == 128) { bad = s.substr(at, i - at + 1); return false; }
      o += char(128 + k);
   }
   return true;
}

static S tool(const S& name, const mj::Value& v, bool& err)
{
   Msg r; S why; err = true;
   auto s = [&](const char *k, const char *d = "") { return v.has(k) ? v[k].str() : S(d); };
   auto jobText = [&] { S o = r[2] == "running" ? "[job " + r[1] + " is still running; ask with job_output, from " + r[5] + "]\n" : "[exit code " + r[3] + "]\n"; if(atoll(r[4].c_str()) > 0 && name == "run_command") o += "[only the end of the output]\n"; return o + show(r[6], ""); };
   if(name == "about") { if(!ask({ "hello" }, r, why)) return why; err = false; return "Connected to " + r[2] + " (" + g.host + "), pclink " + r[1] + ".\nCommands: " + r[3] + "\nFiles can be changed in: " + (r[4].empty() ? S("nowhere") : r[4]) + "\n"; }
   if(name == "run_command") { if(!ask({ "run", s("command"), s("folder"), s("wait", "45") }, r, why)) return why; err = r[2] == "ended" && r[3] != "0"; return jobText(); }
   if(name == "job_output") { if(!ask({ "job", s("job"), s("wait", "0"), s("from", "0") }, r, why)) return why; err = false; return jobText(); }
   if(name == "stop_job") { if(!ask({ "stop", s("job") }, r, why)) return why; err = false; return jobText(); }
   if(name == "list_folder") { if(!ask({ "list", s("path"), s("names") }, r, why)) return why; err = false; return show(r[1], ""); }
   if(name == "search_files") { if(!ask({ "search", s("path"), s("names"), s("text"), s("most", "200") }, r, why)) return why; err = false; return show(r[1], ""); }
   if(name == "file_info") { if(!ask({ "stat", s("path"), v["sha256"].truthy() ? "sum" : "" }, r, why)) return why; err = false; return r[1] + "\n" + r[2] + ", " + r[3] + " bytes, " + r[5] + (r[6].empty() ? "" : "\nsha256 " + r[6]) + "\n"; }
   if(name == "make_folder") { if(!ask({ "mkdir", s("path") }, r, why)) return why; err = false; return "made " + r[1]; }
   if(name == "read_file")
   {
      if(!ask({ "read", s("path"), s("offset", "0"), std::to_string(std::min(200000LL, std::max(1LL, atoll(s("length", "60000").c_str())))) }, r, why)) return why;
      err = false; ll end = atoll(r[2].c_str()) + ll(r[3].size()), all = atoll(r[1].c_str());
      S head = end < all || r[2] != "0" ? "[bytes " + r[2] + " to " + std::to_string(end) + " of " + r[1] + "]\n" : S();
      if(s("encoding") == "hex") { S o; for(size_t i = 0; i < r[3].size() && i < 20000; i++) o += form("%02x%s", (unsigned char)r[3][i], i % 32 == 31 ? "\n" : ""); return head + o; }
      return head + show(r[3], s("encoding"));
   }
   if(name == "write_file")
   {
      S d = s("content"), o, bad, enc = s("encoding", "cp437"), le = s("line_ends", "crlf");
      if(enc == "utf8") o = d; else if(!toCp437(d, o, bad)) return "This character isn't in code page 437: " + bad + ". Leave it out, or use encoding utf8.";
      d.clear(); for(size_t i = 0; i < o.size(); i++) { if(o[i] == '\r' && i + 1 < o.size() && o[i + 1] == '\n') continue; if(o[i] == '\n' && le != "lf") d += '\r'; d += o[i]; }
      S how = v["append"].truthy() ? "append" : v["replace"].truthy() ? "replace" : "new";
      if(!ask({ "write", s("path"), d, how, how == "replace" ? s("backup", ".bak") : S() }, r, why)) return why + (how == "new" && why.find("exists already") != S::npos ? ". Use replace: true (the old one is kept)." : "");
      err = false; return "wrote " + r[1] + (r.size() > 2 && !r[2].empty() ? "\nthe old one is " + r[2] : "") + "\n";
   }
   if(name == "send_file")                /* this computer -> the other one, any size */
   {
      FILE *f = fopen(s("from").c_str(), "rb"); if(!f) return "can't open " + s("from") + " on this computer";
      S to = s("to"), part = to + ".pclink", b; ll all = 0; bool first = true;
      Msg st; if(!v["replace"].truthy() && ask({ "stat", to }, st, why)) { fclose(f); return "it exists already: " + to + ". Use replace: true (the old one is kept)."; }
      for(;;)
      {
         b.resize(4000000); b.resize(fread(&b[0], 1, b.size(), f));
         if(b.empty() && !first) break;
         if(first && ask({ "stat", part }, st, why)) { fclose(f); return "left over from a broken copy, take it away first: " + part; }
         if(!ask({ "write", part, b, "append", "", "quiet" }, r, why)) { fclose(f); return why; }
         all += ll(b.size()); first = false; if(b.size() < 4000000) break;
      }
      fclose(f);
      if(!ask({ "move", part, to, v["replace"].truthy() ? "replace" : "new", s("backup", ".bak") }, r, why)) return why;
      err = false; return form("sent %lld bytes to ", all) + r[1] + (r[2].empty() ? "" : "\nthe old one is " + r[2]) + "\n";
   }
   if(name == "fetch_file")
   {
      S to = s("to"); FILE *t = fopen(to.c_str(), "rb"); if(t) { fclose(t); return "it exists already on this computer: " + to; }
      FILE *f = nullptr; ll at = 0;
      for(;;)
      {
         if(!ask({ "read", s("from"), std::to_string(at), "4000000" }, r, why)) { if(f) { fclose(f); remove(to.c_str()); } return why; }
         if(!f && !(f = fopen(to.c_str(), "wb"))) return "can't write " + to + " on this computer";
         if(fwrite(r[3].data(), 1, r[3].size(), f) != r[3].size()) { fclose(f); remove(to.c_str()); return "the disk of this computer is full?"; }
         at += ll(r[3].size()); if(r[3].empty() || at >= atoll(r[1].c_str())) break;
      }
      if(fclose(f)) return "can't write " + to; err = false; return form("fetched %lld bytes to ", at) + to + "\n";
   }
   return "there is no tool " + name;
}

static const char *TOOLS = R"J([
{"name":"about","description":"Is the other computer (the BBS computer) there, and what is allowed on it?","inputSchema":{"type":"object","properties":{}},"annotations":{"readOnlyHint":true}},
{"name":"run_command","description":"Run a Windows command line (cmd.exe) on the other computer and return its output. It runs without a window and without keyboard input. A command still running after 'wait' seconds goes on as a job: use job_output.","inputSchema":{"type":"object","properties":{"command":{"type":"string"},"folder":{"type":"string","description":"folder to start in"},"wait":{"type":"integer","description":"seconds to wait for the end, 0 to 80 (45)"}},"required":["command"]},"annotations":{"destructiveHint":true}},
{"name":"job_output","description":"Output of a command started with run_command, also after it ended.","inputSchema":{"type":"object","properties":{"job":{"type":"integer"},"from":{"type":"integer","description":"byte to start at: the number given before, for only what is new"},"wait":{"type":"integer","description":"seconds to wait for the end, 0 to 80"}},"required":["job"]},"annotations":{"readOnlyHint":true}},
{"name":"stop_job","description":"Stop a command started with run_command, with the programs it started.","inputSchema":{"type":"object","properties":{"job":{"type":"integer"}},"required":["job"]},"annotations":{"destructiveHint":true}},
{"name":"list_folder","description":"The files and folders in a folder of the other computer, with date and size.","inputSchema":{"type":"object","properties":{"path":{"type":"string"},"names":{"type":"string","description":"only names like this, e.g. *.INI"}},"required":["path"]},"annotations":{"readOnlyHint":true}},
{"name":"search_files","description":"Search a folder of the other computer and everything under it, by file name, by text in the files, or both. Much faster than over a shared folder.","inputSchema":{"type":"object","properties":{"path":{"type":"string"},"names":{"type":"string","description":"e.g. *.BAT;*.CMD"},"text":{"type":"string","description":"text to find; upper and lower case are the same"},"most":{"type":"integer","description":"stop after so many (200)"}},"required":["path"]},"annotations":{"readOnlyHint":true}},
{"name":"file_info","description":"Size, date and, if asked, the SHA-256 of a file on the other computer.","inputSchema":{"type":"object","properties":{"path":{"type":"string"},"sha256":{"type":"boolean"}},"required":["path"]},"annotations":{"readOnlyHint":true}},
{"name":"read_file","description":"Read a text file on the other computer. Text in code page 437 (BBS files, ANSI) is recognised.","inputSchema":{"type":"object","properties":{"path":{"type":"string"},"offset":{"type":"integer","description":"byte to start at; negative = from the end"},"length":{"type":"integer","description":"bytes, up to 200000 (60000)"},"encoding":{"type":"string","enum":["auto","cp437","utf8","hex"]}},"required":["path"]},"annotations":{"readOnlyHint":true}},
{"name":"write_file","description":"Write a text file on the other computer. An existing file is only replaced with replace: true, and is kept as .bak.","inputSchema":{"type":"object","properties":{"path":{"type":"string"},"content":{"type":"string"},"replace":{"type":"boolean"},"append":{"type":"boolean"},"backup":{"type":"string","description":"ending for the old file (.bak); empty = don't keep it"},"encoding":{"type":"string","enum":["cp437","utf8"]},"line_ends":{"type":"string","enum":["crlf","lf"]}},"required":["path","content"]},"annotations":{"destructiveHint":true}},
{"name":"make_folder","description":"Make a folder on the other computer.","inputSchema":{"type":"object","properties":{"path":{"type":"string"}},"required":["path"]}},
{"name":"send_file","description":"Copy a file of any kind and size from this computer to the other one.","inputSchema":{"type":"object","properties":{"from":{"type":"string","description":"path on this computer"},"to":{"type":"string","description":"path on the other computer"},"replace":{"type":"boolean"},"backup":{"type":"string"}},"required":["from","to"]},"annotations":{"destructiveHint":true}},
{"name":"fetch_file","description":"Copy a file of any kind and size from the other computer to this one.","inputSchema":{"type":"object","properties":{"from":{"type":"string","description":"path on the other computer"},"to":{"type":"string","description":"path on this computer; may not exist yet"}},"required":["from","to"]}}
])J";

static int mcp()
{
#ifdef _WIN32
   _setmode(_fileno(stdin), _O_BINARY); _setmode(_fileno(stdout), _O_BINARY);
#endif
   bool have = settings(false);
   S tools; for(const char *p = TOOLS; *p; p++) if(*p != '\n') tools += *p;
   S l; int c;
   auto say = [](const S& s) { fwrite(s.data(), 1, s.size(), stdout); fputc('\n', stdout); fflush(stdout); };
   while((c = getchar()) != EOF)
   {
      if(c != '\n') { if(l.size() < 30000000) l += char(c); continue; }
      mj::Value q; S line; line.swap(l);
      if(trim(line).empty()) continue;
      if(!mj::parse(line, q)) { say(R"({"jsonrpc":"2.0","id":null,"error":{"code":-32700,"message":"not JSON"}})"); continue; }
      if(!q.has("id")) continue;                                        /* a notification */
      S id = q["id"].type == mj::Value::String ? mj::quote(q["id"].s) : q["id"].str(), m = q["method"].str(), head = "{\"jsonrpc\":\"2.0\",\"id\":" + (id.empty() ? S("null") : id) + ",";
      if(m == "initialize")
      {
         S pv = q["params"]["protocolVersion"].str(); if(pv.empty()) pv = "2024-11-05";
         say(head + "\"result\":{\"protocolVersion\":" + mj::quote(pv) + ",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"pclink\",\"version\":\"" + VERSION + "\"},\"instructions\":"
             "\"These tools work on another Windows computer in the home network, the one that runs the BBS. Paths are that computer's own paths (C:\\\\...). Ask before stopping programs or changing settings the user didn't ask for.\"}}");
      }
      else if(m == "ping") say(head + "\"result\":{}}");
      else if(m == "tools/list") say(head + "\"result\":{\"tools\":" + tools + "}}");
      else if(m == "tools/call")
      {
         bool err = true;
         S t = have ? tool(q["params"]["name"].str(), q["params"]["arguments"], err) : "There is no " + g.file + " with a key. Copy it from the other computer (docs/PCLINK.md).";
         if(!isUtf8(t)) t = show(t, "cp437");
         say(head + "\"result\":{\"content\":[{\"type\":\"text\",\"text\":" + mj::quote(t.empty() ? S("(nothing)") : t) + "}],\"isError\":" + (err ? "true" : "false") + "}}");
      }
      else say(head + "\"error\":{\"code\":-32601,\"message\":\"unknown method\"}}");
   }
   return 0;
}

int main(int argc, char **argv)
{
#ifdef _WIN32
   WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
#else
   signal(SIGPIPE, SIG_IGN);
#endif
   psa_crypto_init();
   mbedtls_entropy_init(&g_ent); mbedtls_ctr_drbg_init(&g_rng);
   if(mbedtls_ctr_drbg_seed(&g_rng, mbedtls_entropy_func, &g_ent, (const unsigned char *)"pclink", 6)) { fprintf(stderr, "no random numbers\n"); return 2; }
   S a = argc > 1 ? argv[1] : "";
   if(a.empty()) return serve();
   if(a == "mcp") return mcp();
   if(a == "config")
   {
      S exe = myFolder() + "pclink.exe", e; for(char c : exe) { if(c == '\\') e += '\\'; e += c; }
      printf("In claude_desktop_config.json, inside \"mcpServers\": { ... } (a comma between entries):\n\n    \"bbs-pc\": {\n      \"command\": \"%s\",\n      \"args\": [\"mcp\"]\n    }\n", e.c_str());
      return 0;
   }
   if(a == "test")
   {
      if(!settings(false)) { fprintf(stderr, "There is no PCLINK.INI with a key next to pclink.exe. Copy it from the other computer.\n"); return 2; }
      bool err; mj::Value none; S t = tool("about", none, err); printf("%s\n", t.c_str()); return err ? 1 : 0;
   }
   printf("pclink %s - lets Claude work on another computer in the home network\n"
          "  pclink          on the computer to work on\n  pclink test     on the computer with Claude: is the other one there?\n"
          "  pclink config   what goes into claude_desktop_config.json\n  pclink mcp      used by the Claude desktop app\n", VERSION);
   return a == "-?" || a == "help" ? 0 : 2;
}
