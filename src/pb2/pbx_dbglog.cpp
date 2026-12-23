#include "pbx_dbglog.hpp"
#include "pbx_settings.hpp"
#include "pbx_platform.h"
#include <cstdio>
#include <cstdarg>
#include <ctime>
#include <mutex>
#include <string>

static FILE      *g_file = nullptr;
static std::mutex g_lock;

void
pbx_dbg_init(const char *sysDir, const char *program)
{
   if(g_file) return;
   PbxSettings st;
   st.load(sysDir);
   std::string f = st.get("Debug", "Log");
   if(f.empty()) return;
   f += ".";
   f += program;
   char host[1024];
   pbx_host_path(f.c_str(), host, sizeof host);
   g_file = fopen(host, "a");
   if(!g_file)                                  /* a DOS path this program can't map: the system folder */
   {
      size_t b = f.find_last_of("\\/:");
      std::string d = sysDir;
      if(!d.empty() && d.back() != '/' && d.back() != '\\') d += '/';
      g_file = fopen((d + (b == std::string::npos ? f : f.substr(b + 1))).c_str(), "a");
   }
}

bool
pbx_dbg_on()
{
   return g_file != nullptr;
}

void
pbx_dbg(const char *fmt, ...)
{
   if(!g_file) return;
   std::lock_guard<std::mutex> g(g_lock);
   time_t t = time(nullptr);
   char ts[32];
   strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", localtime(&t));
   fprintf(g_file, "%s ", ts);
   char line[4096];
   va_list a;
   va_start(a, fmt);
   vsnprintf(line, sizeof line, fmt, a);
   va_end(a);
   /* never a password: "pass=xxx", "pass:xxx", "password=xxx" -> "pass=***" */
   std::string tx = line, u = line;
   for(char& c : u) c = char(toupper((unsigned char)c));
   for(size_t p = u.find("PASS"); p != std::string::npos; p = u.find("PASS", p + 4))
   {
      size_t q = p + 4;
      if(u.compare(q, 4, "WORD") == 0) q += 4;
      if(q < u.size() && (u[q] == '=' || u[q] == ':'))
      {
         size_t e = q + 1;
         while(e < tx.size() && tx[e] != ' ' && tx[e] != '"' && tx[e] != '\'') e++;
         tx.replace(q + 1, e - q - 1, "***");
         u.replace(q + 1, e - q - 1, "***");
      }
   }
   fputs(tx.c_str(), g_file);
   fputc('\n', g_file);
   fflush(g_file);
}
