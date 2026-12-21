/*
 * pbx - one PB-X node: ProBoard 2.22 running for one caller
 *
 *   pbx [PB-X options] [ProBoard options]
 *
 * PB-X options
 *   -D<dir>     ProBoard's system directory (CONFIG.PRO, MSGBASE ...);
 *               default: the PROBOARD environment variable, else the
 *               current directory
 *   -S<path>    the DOS path ProBoard's files use for that directory,
 *               default C:\PB\  (its drive is mapped so that it lands on
 *               -D: with -DE:\PB, C: becomes E:\ - the real C: is
 *               never touched)
 *   -M<X>=<dir> map DOS drive X: to <dir> yourself (may be repeated)
 *   -H<n>       the caller is on socket <n> (telnet); without it the
 *               caller is this console window (a local logon)
 *   -U<path>    DOS path of the node's door drop file directory, '#' =
 *               node number (default <syspath>NODE#\).  -UC:\MYSTIC\TEMP#
 *               suits doors already set up for Mystic.  *U on a door's
 *               command line gives this directory.
 *
 * ProBoard options (as PROBOARD.EXE): -N<node>  -B<baud>  -L<level>
 *   -T<min>  -I (ignore carrier)  -Q (quiet) ...
 *
 * The exit code is ProBoard's errorlevel.
 */
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "connection.h"
#include "pbx_platform.h"
#include "pex_host.h"

#ifdef _WIN32
#  include <direct.h>
#  include <windows.h>
#  define chdir _chdir
#else
#  include <unistd.h>
#endif

#include "dropfile.hpp"

int pbx_node_main(int argc, char *argv[]);

static std::string
upper(std::string s)
{
   for(char& c : s) c = char(toupper((unsigned char)c));
   return s;
}

static std::string
fullPath(const std::string& p)
{
   char full[4096];
#ifdef _WIN32
   if(_fullpath(full, p.c_str(), sizeof full)) return full;
#else
   if(realpath(p.c_str(), full)) return full;
#endif
   return p;
}

/* Map the drive of 'dos' (C:\PB\) so that it lands on 'dir' (E:\PB) */
static bool
mapSystemDrive(const std::string& dir, const std::string& dos)
{
   if(dos.size() < 2 || dos[1] != ':') return true;

   std::string d = dir, tail = dos.substr(2);
   for(char& c : d)    if(c == '\\') c = '/';
   for(char& c : tail) if(c == '\\') c = '/';
   while(d.size() > 1 && d.back() == '/') d.pop_back();
   while(!tail.empty() && tail.back() == '/') tail.pop_back();

   if(tail.empty() || d.size() <= tail.size() || upper(d.substr(d.size() - tail.size())) != upper(tail))
   {
      fprintf(stderr, "pbx: %s doesn't end in %s; use -M%c=<dir> to map drive %c:\n",
              dir.c_str(), dos.c_str(), dos[0], dos[0]);
      return false;
   }
   std::string root = d.substr(0, d.size() - tail.size());
   if(root.empty() || root.back() == ':') root += "/";
   pbx_map_drive(dos[0], root.c_str());
   return true;
}

int
main(int argc, char **argv)
{
   std::string sysDir, sysDos = "C:\\PB\\";
   long sock = -1;
   bool mapped[26] = { false };
   std::vector<char *> pbArgs;            /* what ProBoard's main() sees */

   pbArgs.push_back(argv[0]);
   for(int i = 1; i < argc; i++)
   {
      const char *a = argv[i];
      if((a[0] == '-' || a[0] == '/') && a[1])
      {
         switch(toupper((unsigned char)a[1]))
         {
            case 'D': sysDir = a + 2; continue;
            case 'S': sysDos = a + 2; continue;
            case 'H': sock = atol(a + 2); continue;
            case 'U': pbx_drop_template = a + 2; continue;    /* drop file dir, # = node */
            case 'M':
               if(a[2] && a[3] == '=')
               {
                  pbx_map_drive(a[2], a + 4);
                  mapped[toupper((unsigned char)a[2]) - 'A'] = true;
                  continue;
               }
               break;
         }
      }
      pbArgs.push_back(argv[i]);
   }

   if(sysDir.empty())
      sysDir = getenv("PROBOARD") ? getenv("PROBOARD") : ".";
   sysDir = fullPath(sysDir);
   if(sysDos.empty() || sysDos.back() != '\\') sysDos += '\\';

   if(sysDos.size() >= 2 && sysDos[1] == ':' && isalpha((unsigned char)sysDos[0]) &&
      !mapped[toupper((unsigned char)sysDos[0]) - 'A'] && !mapSystemDrive(sysDir, sysDos))
      return 2;

   if(chdir(sysDir.c_str()) != 0)
   {
      fprintf(stderr, "pbx: can't change to %s\n", sysDir.c_str());
      return 2;
   }

   /* ProBoard finds its system directory in PROBOARD= */
   std::string env = "PROBOARD=" + sysDos;
   putenv((char *)strdup(env.c_str()));

   /* the caller's connection */
   std::unique_ptr<PbxConsole> conn;
   if(sock >= 0)
   {
      auto *t = new TelnetConnection(sock);
      t->negotiate();
      conn.reset(t);
      pbArgs.push_back((char *)"-B38400");
   }
   else
   {
      conn.reset(new TerminalConnection);
      /* a local logon still goes through the connection: this console
         is the caller's terminal */
      pbArgs.push_back((char *)"-B38400");
   }
   pbx_session_console = conn.get();
   pbx_run_pex = pbx_pex_run;

   pbArgs.push_back(nullptr);
   int level = pbx_node_main(int(pbArgs.size() - 1), pbArgs.data());

   conn->flush();
   pbx_session_console = nullptr;
   return level;
}
