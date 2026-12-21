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
 * DOS paths the PEX uses are mapped into DIR: "C:\PB\NODES.TXT" (with
 * -s C:\PB\) becomes DIR/NODES.TXT, and any other "C:\X" becomes
 * DIR/../X.  Nothing outside DIR's parent is touched.
 */
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "pex_host.h"

#include "pbx_platform.h"
#include "../pb2/pb_lib.hpp"
#include "../pb2/pb2_sdk.h"

#ifdef _WIN32
#  include <windows.h>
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
   void out(const std::string& text) override
   {
      fwrite(text.data(), 1, text.size(), stdout);
      fflush(stdout);
   }

   void fullColor(uint8_t a) override
   {
      static const int ansi[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };
      printf("\x1b[0;%s3%d;4%dm", (a & 8) ? "1;" : "", ansi[a & 7], ansi[(a >> 4) & 7]);
   }

   void gotoXY(int x, int y) override { printf("\x1b[%d;%dH", y, x); }
   void clrEol() override             { printf("\x1b[K"); }

   char waitKey() override
   {
      fflush(stdout);
      int c = getchar();
      if(c == '\n') c = '\r';
      return c == EOF ? 0 : char(c);
   }

   std::string input(int maxLen, int) override
   {
      fflush(stdout);
      std::string s;
      std::getline(std::cin, s);
      if(int(s.size()) > maxLen) s.resize(maxLen);
      return s;
   }

   void log(int level, const std::string& text) override
   {
      fprintf(stderr, "[log %d] %s\n", level, text.c_str());
   }

   void menuFunction(int func, const std::string& data) override
   {
      fprintf(stderr, "[menu function %d \"%s\"]\n", func, data.c_str());
   }

   std::string mapPath(const std::string& dosPath) override
   {
      std::string p = dosPath;
      std::string root = upper(sysDos);
      std::string host;

      if(upper(p).compare(0, root.size(), root) == 0)
         host = sysDir + "/" + p.substr(root.size());
      else if(p.size() >= 3 && p[1] == ':' && (p[2] == '\\' || p[2] == '/'))
         host = sysDir + "/../" + p.substr(3);
      else if(!p.empty() && (p[0] == '\\' || p[0] == '/'))
         host = sysDir + "/../" + p.substr(1);
      else
         host = sysDir + "/" + p;

      for(char& c : host) if(c == '\\') c = '/';

      char buf[4096];
      snprintf(buf, sizeof buf, "%s", host.c_str());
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

   for(; i < argc && argv[i][0] == '-' && argv[i][1]; i++)
   {
      std::string o = argv[i];
      if(o == "-d" && i + 1 < argc)      sysDir = argv[++i];
      else if(o == "-s" && i + 1 < argc) sysDos = argv[++i];
      else if(o == "-u" && i + 1 < argc) userRec = atol(argv[++i]);
      else if(o == "-n" && i + 1 < argc) node = atoi(argv[++i]);
      else if(o == "-t")                 trace = true;
      else { fprintf(stderr, "pexrun: unknown option %s\n", o.c_str()); return 2; }
   }
   if(i >= argc)
   {
      fprintf(stderr, "usage: pexrun [-d PBDIR] [-s C:\\PB\\] [-u USERREC] [-n NODE] FILE.PEX [args]\n");
      return 2;
   }
   if(sysDos.empty() || sysDos.back() != '\\') sysDos += '\\';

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
   host.myPath     = sysDos + "PEX\\";
   {
      std::string n((char *)host.user + offsetof(PB2_USER_REC, name));
      host.firstName = n.substr(0, n.find(' '));
   }

   if(!host.load(argv[i]))
   {
      fprintf(stderr, "pexrun: %s: %s\n", argv[i], host.error().c_str());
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
