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

class PbxConsole
{
public:
   virtual ~PbxConsole() {}
   virtual void out(const std::string& s)   = 0;
   virtual void flush()                     {}
   virtual char waitKey()                   { return '\r'; }
   virtual void fullColor(unsigned char)    {}
   virtual void clrEol()                    {}
   virtual void gotoXY(int, int)            {}
   virtual void log(int level, const char *text) { (void)level; (void)text; }
};

/* ProBoard called exit() / fatalerror(); PB-X throws instead */
struct PbxExit  { int level; explicit PbxExit(int l) : level(l) {} };
struct PbxFatal : std::runtime_error { explicit PbxFatal(const char *s) : std::runtime_error(s) {} };

extern PbxConsole *pbx_session_console;

void pbx_session_start(const char *sysPath);
void pbx_normalize_config();   /* trailing '\' on paths etc., as 2.22 readconfig() */
void pbx_session_end();

#endif
