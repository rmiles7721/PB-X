// PB-X: debug log.  PBX.INI [Debug] Log = <file>  (".<node>" is added).
// Off when the key is missing.  Each line: time, then the text.
#include <cstdio>
#include <cstdarg>
#include <ctime>
#include <string>
#include "proboard.hpp"
#include "pbx_settings.hpp"
#include "pbx_dbglog.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include <cstring>
#include <strings.h>

// PB-X: the node's log: LOGS\PBX<node>.json ([Logging], docs/LOGGING.md) and
// the older plain debug log ([Debug] Log = <file>, ".<node>" added)
static void
start_log()
{
   static bool tried = false;
   if(tried || !syspath[0]) return;
   tried = true;
   std::string n = std::to_string(node_number);
   pbx_dbg_init(syspath, ("PBX" + n).c_str(), n.c_str());
   pbx_log_field("node", n.c_str());
   if(pbx_session_console) pbx_log_field("address", pbx_session_console->peerAddress().c_str());
   pbx_log_env();                                 /* pbxdos and other programs of ours a door runs */
}

bool
pbx_debug_on()
{
   start_log();
   return pbx_dbg_on();
}

void
pbx_debug(const char *fmt, ...)
{
   if(!pbx_debug_on()) return;
   char line[4096];
   va_list a;
   va_start(a, fmt);
   vsnprintf(line, sizeof line, fmt, a);
   va_end(a);
   pbx_dbg("%s", line);
}

/* a PROBOARD.LOG line; ProBoard's levels: 0 and 1 always worth it, 2 and 3 detail */
void
pbx_log_line(int pbLevel, const char *text)
{
   start_log();
   pbx_logf(pbLevel >= 2 ? PBXL_VERBOSE : pbx_log_guess(text), "%s", text);
}

// every write of a user record (pb_lib _User::write)
std::string pbx_typed_password;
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
