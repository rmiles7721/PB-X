/*
 * session.hpp - PB-X: run ported ProBoard 2.22 code inside a host
 *
 * Fill cfg (and user / user_recnr) first, then call pbx_session_start()
 * with ProBoard's system directory (with a trailing slash).  Output from
 * the 2.22 code goes to pbx_session_console.
 */
#ifndef PBX_SESSION__HPP
#define PBX_SESSION__HPP

#include <stdexcept>
#include <string>
#include <cstdint>

/* The caller's connection.  The 2.22 I/O code (io.cpp) talks to it
   through the FOSSIL functions (fossil.cpp): every byte ProBoard sends,
   with its ANSI/Avatar codes already made, goes to out(); keys come from
   keyReady()/readKey(). */
class PbxConsole
{
public:
   virtual ~PbxConsole() {}
   virtual void out(const std::string& s)   = 0;
   virtual void flush()                     {}
   virtual bool keyReady()                  { return false; }
   virtual int  readKey()                   { return -1; }   /* waits; -1 = gone */
   virtual bool carrier()                   { return true; }
   virtual void log(int level, const char *text) { (void)level; (void)text; }

   /* PB-X: for doors - the caller's socket (-1: none, e.g. local), how
      the caller connected, and the terminal size the caller reported */
   virtual intptr_t    socketHandle()   { return -1; }
   virtual const char *protocol()       { return "local"; }
   virtual std::string peerAddress()    { return ""; }
   /* PB-X: an rlogin caller's two user names (RFC 1282 client-user and
      server-user); empty for other callers */
   virtual std::string rloginClientUser() { return ""; }
   virtual std::string rloginServerUser() { return ""; }
   /* PB-X: the rlogin terminal/speed field ("ansi/38400", "xtrn=LORD") */
   virtual std::string rloginTerminal()   { return ""; }
   /* PB-X: rlogin from a trusted host (PBX.INI [RLogin] TrustedHosts):
      a known user name logs in without a password */
   virtual bool        rloginTrusted()    { return false; }
   /* PB-X: a dial-up caller's caller ID (number and name), if known */
   virtual std::string dialupId()         { return ""; }
   virtual int         termCols()       { return 80; }
   virtual int         termRows()       { return 24; }
   /* PB-X: a PETSCII (Commodore) caller - text is turned into PETSCII on
      the way out; outRaw() sends bytes as they are (.SEQ screens) */
   virtual bool        petscii()        { return false; }
   virtual void        outRaw(const std::string& s) { out(s); }
};

/* ProBoard called exit() / fatalerror(); PB-X throws instead */
struct PbxExit  { int level; explicit PbxExit(int l) : level(l) {} };
struct PbxFatal : std::runtime_error { explicit PbxFatal(const char *s) : std::runtime_error(s) {} };

/* main() of a program without a caller: a file ProBoard can't do without that
   can't be opened (fatalerror) ends it with a line and code 2.  What is open and
   locked is closed and unlocked on the way out.  tell: the program's own log,
   none = stderr. */
int pbx_tool_main(const char *program, int (*run)(int, char **), int argc, char **argv, void (*tell)(const std::string&) = nullptr);

extern PbxConsole *pbx_session_console;

/* PB-X add-ons on this node (pbx_addon_node.cpp, src/addon/pbx_addon.h) */
int  pbx_addon_run(const char *name, const char *args);    /* -1: none */
void pbx_addon_event(const char *name, const char *arg);
void pbx_addon_shutdown();

/* A buffer ProBoard hands to a PEX by address (LOGIN.CPP gives _LOGIN.PEX
   its user-name buffer).  Returns the 16-bit far pointer the PEX should
   use; the PEX host copies the buffer in before the PEX runs and back
   after.  Without a PEX host it returns 0. */
const unsigned long PBX_PEX_SHARED_FARPTR = 0x60005800UL;   /* 6000:5800 */
const int           PBX_PEX_SHARED_MAX    = 0x0800;
unsigned long pbx_share_with_pex(char *buf, int size);
extern char *pbx_shared_buf;
extern int   pbx_shared_size;

/* sysPath: ProBoard's directory (DOS or native, trailing '\\').
   baud: 0 = local session (output only to the local screen), otherwise
   output goes to pbx_session_console as well. */
void pbx_session_start(const char *sysPath, long baud = 38400L);

/* true once a session is set up - by pbx_session_start() or by the node
   program (pbxmain.cpp), which does ProBoard's own start-up */
extern bool pbx_session_active;

/* Run a PEX in the current session (the PEX host installs this as
   run_sdkfile()'s pbx_run_pex) */
extern int (*pbx_run_pex)(const char *pexFile, int argc, char *argv[]);
void pbx_normalize_config();   /* trailing '\' on paths etc., as 2.22 readconfig() */
void pbx_session_end();

#endif
