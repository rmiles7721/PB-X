// PB-X: debug log.  PBX.INI [Debug] Log = <file>  (".<node>" is added).
// Off when the key is missing.  Each line: time, then the text.
#include <cstdio>
#include <cstdarg>
#include <ctime>
#include <string>
#include "proboard.hpp"
#include "pbx_settings.hpp"
#include "pbx_platform.h"
#include <cstring>
#include <strings.h>

static FILE *dbg_file  = nullptr;
static bool  dbg_tried = false;

bool
pbx_debug_on()
{
   if(!dbg_tried)
   {
      dbg_tried = true;
      PbxSettings st;
      st.load(syspath);
      std::string f = st.get("Debug", "Log");
      if(!f.empty())
      {
         char host[1024];
         pbx_host_path((f + "." + std::to_string(node_number)).c_str(), host, sizeof host);
         dbg_file = fopen(host, "a");
      }
   }
   return dbg_file != nullptr;
}

void
pbx_debug(const char *fmt, ...)
{
   if(!pbx_debug_on()) return;
   time_t t = time(nullptr);
   char ts[32];
   strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", localtime(&t));
   fprintf(dbg_file, "%s ", ts);
   char line[4096];
   va_list a;
   va_start(a, fmt);
   vsnprintf(line, sizeof line, fmt, a);
   va_end(a);
   /* never a password: "pass=xxx", "pass:xxx", "password=xxx" -> "pass=***" */
   std::string tx = line;
   std::string u = tx;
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
   fputs(tx.c_str(), dbg_file);
   fputc('\n', dbg_file);
   fflush(dbg_file);
}

// every write of a user record (pb_lib _User::write)
const char *pbx_debug_where = "";     // set by callers that write the user

static void
user_write_logged(const char *name, const char *oldname, long record, bool append)
{
   bool clash = !append && oldname[0] && strcasecmp(name, oldname);
   pbx_debug("%suser write: \"%s\" -> record %ld (was \"%s\")%s, session user_recnr %d, menu %s, by %s",
             clash ? "*** " : "", name, record, oldname, append ? " new" : "", user_recnr,
             (char *)curmenu, pbx_debug_where[0] ? pbx_debug_where : "?");
   if(clash) LOG((char *)"PB-X: user write of \"%s\" over record %ld (\"%s\") - see debug log", name, record, oldname);
}

struct UserWriteHookInit
{
   UserWriteHookInit() { pbx_user_write_hook = user_write_logged; }
};
static UserWriteHookInit user_write_hook_init;
