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
   va_list a;
   va_start(a, fmt);
   vfprintf(dbg_file, fmt, a);
   va_end(a);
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
