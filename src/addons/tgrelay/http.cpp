/*
 * http.cpp - see http.hpp
 */
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include "http.hpp"

std::string
url_encode(const std::string& s)
{
   static const char hex[] = "0123456789ABCDEF";
   std::string o;
   for(unsigned char c : s)
   {
      if((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
         c == '-' || c == '_' || c == '.' || c == '~')
         o += char(c);
      else if(c == ' ')
         o += '+';
      else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
   }
   return o;
}

#ifdef _WIN32
/* ------------------------------------------------------------------ */
#include <windows.h>
#include <winhttp.h>

#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_1
#  define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_1 0x00000200
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2
#  define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 0x00000800
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
#  define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#endif

struct HttpCancel
{
   std::mutex     mx;
   HINTERNET      session = NULL;
   bool           cancelled = false;
};

HttpCancel *http_cancel_new() { return new HttpCancel; }
void http_cancel_free(HttpCancel *c) { delete c; }

void
http_cancel(HttpCancel *c)
{
   if(!c) return;
   std::lock_guard<std::mutex> lk(c->mx);
   c->cancelled = true;
   if(c->session) { WinHttpCloseHandle(c->session); c->session = NULL; }   /* aborts the request */
}

static std::wstring
wide(const std::string& s)
{
   int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
   std::wstring w(n, L'\0');
   MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
   return w;
}

static std::string
lastError(const char *what)
{
   char buf[160];
   snprintf(buf, sizeof buf, "%s failed (Windows error %lu)", what, (unsigned long)GetLastError());
   return buf;
}

bool
http_post(const std::string& url, const std::string& body, int timeoutSec,
          int& status, std::string& reply, std::string& err, HttpCancel *cancel, const std::vector<std::string> *headers)
{
   status = 0; reply.clear(); err.clear();
   std::wstring wurl = wide(url);
   URL_COMPONENTS uc;
   memset(&uc, 0, sizeof uc);
   uc.dwStructSize = sizeof uc;
   wchar_t host[256], path[2048];
   uc.lpszHostName = host; uc.dwHostNameLength = 256;
   uc.lpszUrlPath = path;  uc.dwUrlPathLength = 2048;
   if(!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) { err = lastError("WinHttpCrackUrl"); return false; }
   bool tls = uc.nScheme == INTERNET_SCHEME_HTTPS;

   HINTERNET ses = WinHttpOpen(L"PB-X add-on", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
   if(!ses) { err = lastError("WinHttpOpen"); return false; }
   /* Telegram wants TLS 1.2+; Windows 7 only offers it when asked */
   DWORD prot = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_1 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
   if(!WinHttpSetOption(ses, WINHTTP_OPTION_SECURE_PROTOCOLS, &prot, sizeof prot))
   {
      prot = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
      WinHttpSetOption(ses, WINHTTP_OPTION_SECURE_PROTOCOLS, &prot, sizeof prot);
   }
   int ms = timeoutSec * 1000;
   WinHttpSetTimeouts(ses, ms, ms, ms, ms);
   if(cancel)
   {
      std::lock_guard<std::mutex> lk(cancel->mx);
      if(cancel->cancelled) { WinHttpCloseHandle(ses); err = "cancelled"; return false; }
      cancel->session = ses;
   }

   bool ok = false;
   HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
   HINTERNET req = con ? WinHttpOpenRequest(con, body.empty() ? L"GET" : L"POST", path, NULL, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, tls ? WINHTTP_FLAG_SECURE : 0) : NULL;
   std::wstring hs = L"Content-Type: application/x-www-form-urlencoded\r\n";
   if(headers)
   {
      hs.clear();
      for(const std::string& h : *headers) hs += wide(h) + L"\r\n";
      DWORD off = WINHTTP_DISABLE_REDIRECTS;
      if(req) WinHttpSetOption(req, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
   }
   const wchar_t *hdr = hs.c_str();
   if(!con) err = lastError("WinHttpConnect");
   else if(!req) err = lastError("WinHttpOpenRequest");
   else if(!WinHttpSendRequest(req, hdr, (DWORD)-1L, (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0))
      err = lastError("WinHttpSendRequest");
   else if(!WinHttpReceiveResponse(req, NULL))
      err = lastError("WinHttpReceiveResponse");
   else
   {
      DWORD code = 0, len = sizeof code;
      WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                          WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX);
      status = (int)code;
      ok = true;
      for(;;)
      {
         DWORD avail = 0;
         if(!WinHttpQueryDataAvailable(req, &avail)) { ok = false; err = lastError("reading the reply"); break; }
         if(!avail) break;
         std::string chunk(avail, '\0');
         DWORD got = 0;
         if(!WinHttpReadData(req, &chunk[0], avail, &got)) { ok = false; err = lastError("reading the reply"); break; }
         reply.append(chunk, 0, got);
         if(!got) break;
      }
   }
   if(req) WinHttpCloseHandle(req);
   if(con) WinHttpCloseHandle(con);
   if(cancel)
   {
      std::lock_guard<std::mutex> lk(cancel->mx);
      if(cancel->session) { WinHttpCloseHandle(cancel->session); cancel->session = NULL; }
      if(cancel->cancelled && !ok) err = "cancelled";
   }
   else
      WinHttpCloseHandle(ses);
   return ok;
}

#else
/* ------------------------------------------------------------------ */
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

struct HttpCancel
{
   std::mutex mx;
   pid_t      pid = 0;
   bool       cancelled = false;
};

HttpCancel *http_cancel_new() { return new HttpCancel; }
void http_cancel_free(HttpCancel *c) { delete c; }

void
http_cancel(HttpCancel *c)
{
   if(!c) return;
   std::lock_guard<std::mutex> lk(c->mx);
   c->cancelled = true;
   if(c->pid > 0) kill(c->pid, SIGTERM);
}

bool
http_post(const std::string& url, const std::string& body, int timeoutSec,
          int& status, std::string& reply, std::string& err, HttpCancel *cancel, const std::vector<std::string> *headers)
{
   status = 0; reply.clear(); err.clear();
   int in[2], out[2];
   if(pipe(in) || pipe(out)) { err = "pipe failed"; return false; }
   char tmo[16];
   snprintf(tmo, sizeof tmo, "%d", timeoutSec);
   pid_t pid = fork();
   if(pid < 0) { err = "fork failed"; return false; }
   if(pid == 0)
   {
      dup2(in[0], 0); dup2(out[1], 1);
      int dn = open("/dev/null", O_WRONLY); if(dn >= 0) dup2(dn, 2);
      close(in[0]); close(in[1]); close(out[0]); close(out[1]);
      /* the URL holds the bot token: give it to curl on stdin's config, not argv */
      if(headers) execlp("curl", "curl", "-s", "-m", tmo, "-K", "-", "-w", "\n%{http_code}", (char *)NULL);
      execlp("curl", "curl", "-s", "-L", "--proto-redir", "=https", "-m", tmo, "-K", "-", "-w", "\n%{http_code}", (char *)NULL);
      _exit(127);
   }
   if(cancel)
   {
      std::lock_guard<std::mutex> lk(cancel->mx);
      cancel->pid = pid;
      if(cancel->cancelled) kill(pid, SIGTERM);
   }
   close(in[0]); close(out[1]);
   /* curl config on stdin: url + data (both quoted for curl's config syntax) */
   auto q = [](const std::string& s) {
      std::string o = "\"";
      for(char c : s) { if(c == '"' || c == '\\') o += '\\'; o += c; }
      return o + "\"";
   };
   std::string conf = "url = " + q(url) + "\n" +
                      (headers ? std::string() : std::string("header = \"Content-Type: application/x-www-form-urlencoded\"\n")) +
                      (body.empty() ? std::string() : "data-binary = " + q(body) + "\n");      /* nothing to send: GET */
   if(headers) for(const std::string& h : *headers) conf += "header = " + q(h) + "\n";
   const char *pp = conf.data(); size_t left = conf.size();
   while(left) { ssize_t w = write(in[1], pp, left); if(w <= 0) break; pp += w; left -= w; }
   close(in[1]);
   std::string all;
   char buf[4096];
   ssize_t n;
   while((n = read(out[0], buf, sizeof buf)) > 0) all.append(buf, n);
   close(out[0]);
   int st = 0;
   waitpid(pid, &st, 0);
   bool wasCancelled = false;
   if(cancel)
   {
      std::lock_guard<std::mutex> lk(cancel->mx);
      cancel->pid = 0;
      wasCancelled = cancel->cancelled;
   }
   size_t nl = all.rfind('\n');
   int code = nl == std::string::npos ? 0 : atoi(all.c_str() + nl + 1);
   if(!WIFEXITED(st) || WEXITSTATUS(st) != 0 || code == 0)
   {
      err = wasCancelled ? "cancelled" :
            (WIFEXITED(st) && WEXITSTATUS(st) == 127) ? "curl not found" :
            "no answer (curl exit " + std::to_string(WIFEXITED(st) ? WEXITSTATUS(st) : -1) + ")";
      return false;
   }
   status = code;
   reply = all.substr(0, nl);
   return true;
}
#endif
