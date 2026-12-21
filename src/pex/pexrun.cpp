/*
 * pexrun - run a ProBoard 2.x PEX on the console, for testing PB-X's
 *          PEX host without the rest of the BBS
 *
 *   pexrun [options] FILE.PEX [arguments...]
 *
 *   -d DIR    ProBoard system directory (CONFIG.PRO, USERS.BBS, ...)
 *             default: current directory
 *   -s PATH   the DOS path ProBoard had for DIR, default C:\PB\
 *   -u N      log in as user record N (0 = first), default 0
 *   -n N      node number, default 1
 *   -t        trace: print each function call the PEX makes
 *
 *   -m X=DIR  map DOS drive X: to DIR (may be repeated)
 *
 * DOS paths (in CONFIG.PRO, MESSAGES.PB, and those the PEX uses) go
 * through PB-X's drive mapping.  By default the drive of -s is mapped so
 * that -s lands on -d: with -d E:\PB and -s C:\PB\, drive C: becomes
 * E:\, so "C:\PB\MSGBASE\USERS.BBS" is E:\PB\MSGBASE\USERS.BBS and nothing
 * on the real C: drive is ever touched.  pexrun works in DIR, as
 * ProBoard works in its own directory.
 */
#include <cstdio>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

#include "pex_host.h"

#include "pbx_platform.h"
#include "../pb2/pb_lib.hpp"
#include "../pb2/pb2_sdk.h"

#ifdef _WIN32
#  include <windows.h>
#  include <direct.h>
#  include <conio.h>
#  include <io.h>
#  define chdir _chdir
#else
#  include <unistd.h>
#  include <poll.h>
#endif

using namespace pex;

static std::string sysDir = ".";
static std::string sysDos = "C:\\PB\\";

static std::string
upper(std::string s)
{
   for(char& c : s) c = char(toupper((unsigned char)c));
   return s;
}

class ConsoleBBS : public PexBBS
{
public:
   /* ProBoard's I/O code sends finished bytes: ANSI colours etc. */
   void out(const std::string& text) override
   {
      fwrite(text.data(), 1, text.size(), stdout);
   }
   void flush() override { fflush(stdout); }

   /* Keys come from stdin, read unbuffered so ProBoard can poll for a
      key without waiting.  When stdin runs out the "caller" has gone
      (carrier lost), so a PEX can't wait for input forever. */
   bool inputEnded = false;

   bool keyReady() override
   {
      if(inputEnded) return false;
      fflush(stdout);
#ifdef _WIN32
      HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
      DWORD n = 0;
      if(GetFileType(h) == FILE_TYPE_CHAR) return _kbhit() != 0;
      if(GetFileType(h) == FILE_TYPE_PIPE)
      {
         if(!PeekNamedPipe(h, NULL, 0, NULL, &n, NULL)) { inputEnded = true; return false; }
         return n > 0;
      }
      return true;                                   /* a file: never blocks */
#else
      struct pollfd p = { 0, POLLIN, 0 };
      return poll(&p, 1, 0) > 0;
#endif
   }

   int readKey() override
   {
      fflush(stdout);
      if(inputEnded) return -1;
#ifdef _WIN32
      if(GetFileType(GetStdHandle(STD_INPUT_HANDLE)) == FILE_TYPE_CHAR)
         return _getch();
#endif
      unsigned char c;
      if(::read(0, &c, 1) != 1) { inputEnded = true; return -1; }
      return c == '\n' ? '\r' : c;
   }

   bool carrier() override       { return !inputEnded; }
   bool stopRequested() override { return inputEnded; }

   void log(int level, const std::string& text) override
   {
      fprintf(stderr, "[log %d] %s\n", level, text.c_str());
   }

   void menuFunction(int func, const std::string& data) override
   {
      fprintf(stderr, "[menu function %d \"%s\"]\n", func, data.c_str());
   }

   /* Paths go through the PB-X drive mapping (set up in main), exactly
      like the ported ProBoard code's own file access */
   std::string mapPath(const std::string& dosPath) override
   {
      char buf[4096];
      pbx_host_path(dosPath.c_str(), buf, sizeof buf);
#ifndef _WIN32
      pbx_resolve_case(buf, sizeof buf);
#endif
      return buf;
   }

   bool readUser(long recno, uint8_t *rec) override
   {
      _User u;
      if(!u.read(recno)) return false;
      memcpy(rec, &u, 1331);
      return true;
   }

   void writeUser(const uint8_t *) override
   {
      fprintf(stderr, "[WriteUser ignored: pexrun never changes the user file]\n");
   }
};

int
main(int argc, char **argv)
{
   long userRec = 0;
   int  node = 1;
   int  i = 1;
   bool trace = false;
   bool mapped[26] = { false };

   for(; i < argc && argv[i][0] == '-' && argv[i][1]; i++)
   {
      std::string o = argv[i];
      if(o == "-d" && i + 1 < argc)      sysDir = argv[++i];
      else if(o == "-s" && i + 1 < argc) sysDos = argv[++i];
      else if(o == "-u" && i + 1 < argc) userRec = atol(argv[++i]);
      else if(o == "-n" && i + 1 < argc) node = atoi(argv[++i]);
      else if(o == "-t")                 trace = true;
      else if(o == "-m" && i + 1 < argc && argv[i + 1][0] && argv[i + 1][1] == '=')
      {
         pbx_map_drive(argv[i + 1][0], argv[i + 1] + 2);
         mapped[toupper((unsigned char)argv[i + 1][0]) - 'A'] = true;
         i++;
      }
      else { fprintf(stderr, "pexrun: unknown option %s\n", o.c_str()); return 2; }
   }
   if(i >= argc)
   {
      fprintf(stderr, "usage: pexrun [-d PBDIR] [-s C:\\PB\\] [-u USERREC] [-n NODE] FILE.PEX [args]\n");
      return 2;
   }
   if(sysDos.empty() || sysDos.back() != '\\') sysDos += '\\';

   {
      char full[4096];
#ifdef _WIN32
      if(_fullpath(full, sysDir.c_str(), sizeof full)) sysDir = full;
#else
      if(realpath(sysDir.c_str(), full)) sysDir = full;
#endif
   }

   /* default drive mapping: the drive of -s so that -s lands on -d */
   if(sysDos.size() >= 2 && sysDos[1] == ':' && isalpha((unsigned char)sysDos[0]) &&
      !mapped[toupper((unsigned char)sysDos[0]) - 'A'])
   {
      std::string dir = sysDir;
      for(char& c : dir) if(c == '\\') c = '/';
      while(dir.size() > 1 && dir.back() == '/') dir.pop_back();
      std::string tail = sysDos.substr(2);                 /* "\PB\" */
      for(char& c : tail) if(c == '\\') c = '/';
      while(!tail.empty() && tail.back() == '/') tail.pop_back();   /* "/PB" */

      std::string root;
      bool match = !tail.empty() && dir.size() > tail.size() &&
                   upper(dir.substr(dir.size() - tail.size())) == upper(tail);
      if(match)
      {
         root = dir.substr(0, dir.size() - tail.size());
         if(root.empty() || root.back() == ':') root += "/";
      }
      else
      {
         fprintf(stderr, "pexrun: %s doesn't end in %s; use -m to map drive %c:\n",
                 sysDir.c_str(), sysDos.c_str(), sysDos[0]);
         return 2;
      }
      pbx_map_drive(sysDos[0], root.c_str());
      fprintf(stderr, "pexrun: drive %c: is %s\n", toupper((unsigned char)sysDos[0]), root.c_str());
   }

   /* the PEX file name is relative to where we were started */
   std::string pexPath = argv[i];
   {
      char full[4096];
#ifdef _WIN32
      if(_fullpath(full, pexPath.c_str(), sizeof full)) pexPath = full;
#else
      if(realpath(pexPath.c_str(), full)) pexPath = full;
#endif
   }

   if(chdir(sysDir.c_str()) != 0)
   {
      fprintf(stderr, "pexrun: can't change to %s\n", sysDir.c_str());
      return 2;
   }

#ifdef _WIN32
   /* ANSI colours and the CP437 line-drawing characters */
   HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
   DWORD mode;
   if(GetConsoleMode(h, &mode)) SetConsoleMode(h, mode | 0x0004 /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */);
   SetConsoleOutputCP(437);
#endif

   ConsoleBBS bbs;
   PexHost host(bbs);

   /* system data */
   std::string cfgPath = bbs.mapPath(sysDos + "CONFIG.PRO");
   if(FILE *f = fopen(cfgPath.c_str(), "rb"))
   {
      if(fread(host.config, sizeof host.config, 1, f) != 1)
         fprintf(stderr, "pexrun: %s is short\n", cfgPath.c_str());
      fclose(f);
   }
   else
      fprintf(stderr, "pexrun: no CONFIG.PRO in %s (running with an empty config)\n", sysDir.c_str());

   std::string limPath = bbs.mapPath(sysDos + "LIMITS.PRO");
   if(FILE *f = fopen(limPath.c_str(), "rb"))
   {
      uint8_t rec[28];
      while(fread(rec, 28, 1, f) == 1) host.limits.insert(host.limits.end(), rec, rec + 28);
      fclose(f);
   }

   /* the user files live in the message base directory */
   std::string msgPath((char *)host.config + offsetof(PB2_CONFIG, msgpath));
   std::string userDir = bbs.mapPath(msgPath.empty() ? sysDos : msgPath);
   if(userDir.empty() || userDir.back() != '/') userDir += '/';
   _User::setDir((char *)userDir.c_str());
   host.numUsers = _User::numUsers();
   if(!bbs.readUser(userRec, host.user))
      fprintf(stderr, "pexrun: no user record %ld (running with an empty user)\n", userRec);
   else
   {
      int32_t r = int32_t(userRec);
      memcpy(host.user + offsetof(PB2_USER_REC, record), &r, 4);
   }

   host.trace      = trace;
   host.userRecNr  = userRec;
   host.nodeNumber = node;
   host.sysPath    = sysDos;
   host.myPath     = sysDos;        /* ProBoard's mypath: where PROBOARD.EXE is */
   {
      std::string n((char *)host.user + offsetof(PB2_USER_REC, name));
      host.firstName = n.substr(0, n.find(' '));
   }

   if(!host.load(pexPath))
   {
      fprintf(stderr, "pexrun: %s: %s\n", pexPath.c_str(), host.error().c_str());
      return 3;
   }

   std::vector<std::string> args;
   std::string name = argv[i];
   size_t slash = name.find_last_of("/\\");
   if(slash != std::string::npos) name = name.substr(slash + 1);
   args.push_back(upper(name));
   for(int k = i + 1; k < argc; k++) args.push_back(argv[k]);

   int r = host.run(args);
   host.unload();
   fflush(stdout);

   if(!host.error().empty())
   {
      fprintf(stderr, "\npexrun: %s (after %llu instructions)\n", host.error().c_str(),
              (unsigned long long)host.instructions());
      return 3;
   }
   fprintf(stderr, "\npexrun: main() returned %d after %llu instructions\n", r,
           (unsigned long long)host.instructions());
   return 0;
}
