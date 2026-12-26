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
 *   -M<X>:\<dosdir>=<dir>  map one DOS directory to <dir> (may be repeated)
 *               When -D's name doesn't end in -S's path (-DC:\PBX with the
 *               default -SC:\PB\), C:\PB is mapped to -D this way and the
 *               rest of C: is left alone.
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
#include "pbx_dbglog.hpp"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "connection.h"
#include "pbx_settings.hpp"
#include "pbx_python.hpp"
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
      /* a differently named directory (C:\PBX for C:\PB\): map just that
         directory, the rest of the drive stays as it is */
      pbx_map_dir(dos.c_str(), dir.c_str());
      return true;
   }
   std::string root = d.substr(0, d.size() - tail.size());
   if(root.empty() || root.back() == ':') root += "/";
#ifdef _WIN32
   /* C:\BBS\PB: C: must stay C:, or whole paths (C:\BBS\PB\DATA) are mapped twice */
   if(root.size() > 3) { pbx_map_dir(dos.c_str(), dir.c_str()); return true; }
#endif
   pbx_map_drive(dos[0], root.c_str());
   return true;
}

extern std::string pbx_host_sysdir, pbx_node_workdir_dos;   /* bbs/session.cpp */
extern bool pbx_petscii;                                    /* bbs/session.cpp */

int
main(int argc, char **argv)
{
   pbx_log_args(argc, argv);                          /* PB-X: --log=<level> */
   std::string sysDir, sysDos = "C:\\PB\\";
   long sock = -1;
   bool rloginCall = false;
   std::string rawProto, peerAddr, viaProto;   /* PB-X: -RAW<proto>, -PEER<addr>, -VIA<proto> (pbxd relays) */
   int rawCols = 0, rawRows = 0;
   int  petCols = 0;                       /* PB-X: -PETSCII40 / -PETSCII80 */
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
            case 'R':                                          /* PB-X: -RLOGIN: the socket is an rlogin caller */
               if(!strcasecmp(a + 1, "RLOGIN")) { rloginCall = true; continue; }
               if(!strncasecmp(a + 1, "RAW", 3))                 /* PB-X: -RAWssh[:cols:rows] raw bytes, no telnet */
               {
                  rawProto = a + 4;
                  size_t c = rawProto.find(':');
                  if(c != std::string::npos)
                  {
                     sscanf(rawProto.c_str() + c + 1, "%d:%d", &rawCols, &rawRows);
                     rawProto.resize(c);
                  }
                  if(rawProto.empty()) rawProto = "raw";
                  continue;
               }
               break;
            case 'V':
               if(!strncasecmp(a + 1, "VIA", 3)) { viaProto = a + 4; continue; }   /* PB-X: -VIAtelnet-tls */
               break;
            case 'P':
               if(!strncasecmp(a + 1, "PEER", 4)) { peerAddr = a + 5; continue; }   /* PB-X: the caller's real address */
               if(!strcasecmp(a + 1, "PETSCII40")) { petCols = 40; continue; }
               if(!strcasecmp(a + 1, "PETSCII80")) { petCols = 80; continue; }
               break;
            case 'U': pbx_drop_template = a + 2; continue;    /* drop file dir, # = node */
            case 'M':
               if(a[2] && a[3] == ':' && strchr(a + 4, '='))    /* -MC:\DOS\DIR=host dir */
               {
                  std::string m = a + 2;
                  size_t eq = m.find('=');
                  pbx_map_dir(m.substr(0, eq).c_str(), m.substr(eq + 1).c_str());
                  continue;
               }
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
      t->setPeer(peerAddr);
      if(!viaProto.empty()) t->setProtocol(viaProto);
      if(!rawProto.empty())
         t->setRaw(rawProto, rawCols, rawRows);
      else if(rloginCall)
      {
         if(!t->rloginHandshake()) { delete t; return 1; }
      }
      else
         t->negotiate();
      {
         /* PB-X: character set from PBX.INI (Auto unless set) */
         pbx_set_data_dir(sysDir.c_str());
         pbx_use_python(sysDir.c_str());
         PbxSettings st;
         st.load(sysDir.c_str());
         if(petCols) { t->setPetscii(petCols); pbx_petscii = true; }
         else t->setCharset(st.charset);
         /* PB-X: rlogin from a TrustedHosts address: no password */
         if(rloginCall && !st.rloginTrusted.empty())
         {
            std::string list = st.rloginTrusted, peer = t->peerAddress();
            for(char& c : list) if(c == ',' || c == ';') c = ' ';
            size_t p = 0;
            while(p < list.size())
            {
               size_t e = list.find(' ', p); if(e == std::string::npos) e = list.size();
               if(e > p && list.compare(p, e - p, peer) == 0) t->setRloginTrusted(true);
               p = e + 1;
            }
            if(!t->rloginTrusted())
               fprintf(stderr, "pbx: rlogin from %s - not in TrustedHosts\n", peer.c_str());
         }
      }
      static std::string bps = "-B" + std::to_string(t->dialupSpeed() ? t->dialupSpeed() : 38400);
      conn.reset(t);
      pbArgs.push_back((char *)bps.c_str());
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

   /* PB-X: each node works in its own directory <system>\NODE<n>\, as
      ProBoard nodes were started from their own directories: MSGTMP,
      MSGINF, EXITINFO.BBS, DOOR.SYS and DORINFOx.DEF are per node there.
      Two nodes in one directory shared those files, and a door's
      EXITINFO.BBS from one node was read back as the user of another. */
   {
      int node = 0;
      for(size_t i = 1; i < pbArgs.size(); i++)
         if((pbArgs[i][0] == '-' || pbArgs[i][0] == '/') && toupper((unsigned char)pbArgs[i][1]) == 'N')
            node = atoi(pbArgs[i] + 2);
      pbx_host_sysdir = sysDir;
      if(pbx_host_sysdir.back() != '/' && pbx_host_sysdir.back() != '\\') {
#ifdef _WIN32
         pbx_host_sysdir += '\\';
#else
         pbx_host_sysdir += '/';
#endif
      }
      if(node > 0)
      {
         std::string nd = pbx_host_sysdir + "NODE" + std::to_string(node);
         pbx_mkdir(nd.c_str());
         if(chdir(nd.c_str()) == 0)
            pbx_node_workdir_dos = sysDos + "NODE" + std::to_string(node) + "\\";
         else
            fprintf(stderr, "pbx: can't change to %s - node works in %s\n", nd.c_str(), sysDir.c_str());
      }
   }

   pbArgs.push_back(nullptr);
   int level = pbx_node_main(int(pbArgs.size() - 1), pbArgs.data());

   conn->flush();
   pbx_session_console = nullptr;
   return level;
}
