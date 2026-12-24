/*
 * smoke_door - run a door through ProBoard's shell() (menu function 7):
 *              drop files in the node directory, the door's standard
 *              input/output connected to the caller, its errorlevel back
 *
 *   smoke_door SCRATCHDIR      (POSIX: the test door is a shell script)
 */
#define Use_MsgBase

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <algorithm>
#include <deque>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/socket.h>

#include "proboard.hpp"
#include "session.hpp"
#include "dropfile.hpp"

static int failures = 0;

#define CHECK(cond) do { if(!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while(0)

/* a caller who types "x" once the door asks */
class TestConsole : public PbxConsole
{
public:
   std::string seen;
   std::deque<int> keys;
   void out(const std::string& s) override
   {
      seen += s;
      if(s.find("Type a key:") != std::string::npos) keys.push_back('x');
   }
   bool keyReady() override { return !keys.empty(); }
   int  readKey() override  { int k = keys.front(); keys.pop_front(); return k; }
   const char *protocol() override { return "telnet"; }
   intptr_t sock = -1;
   intptr_t socketHandle() override { return sock; }
   int  termCols() override { return 132; }
   void log(int, const char *text) override { printf("  [log] %s\n", text); }
};

static std::string
slurp(const std::string& p)
{
   FILE *f = fopen(p.c_str(), "rb");
   if(!f) return "";
   std::string s;
   char b[4096];
   size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
   fclose(f);
   return s;
}

int
main(int argc, char **argv)
{
   if(argc < 2) { printf("usage: smoke_door SCRATCHDIR\n"); return 2; }
   setvbuf(stdout, NULL, _IONBF, 0);
   std::string dir = argv[1];
   if(chdir(dir.c_str())) { perror(dir.c_str()); return 2; }

   pbx_map_drive('X', dir.c_str());

   memset((void *)&cfg, 0, sizeof cfg);
   strcpy(cfg.msgpath, "X:\\");
   strcpy(cfg.sysopname, "Joe Sysop");
   strcpy(cfg.bbsname, "Test BBS");
   for(const char *n : { "MSGHDR.BBS", "MSGTXT.BBS", "MSGTOIDX.BBS", "MSGIDX.BBS", "MSGINFO.BBS" })
      fclose(fopen((dir + "/" + n).c_str(), "wb"));

   TestConsole console;
   pbx_session_console = &console;
   pbx_session_start("X:\\");

   strcpy(user.name, "Test User");
   strcpy(user.alias, "Tester");
   strcpy(user.city, "Villa Rica");
   user.level = 50;
   user.screenLength = 24;
   user.uFlags |= UFLAG_ANSI;
   user_recnr = 4;

   /* the door: shows its drop file, reads a key, ends with errorlevel 3 */
   std::string door = dir + "/door.sh";
   FILE *f = fopen(door.c_str(), "w");
   fprintf(f, "#!/bin/bash\n"
              "echo \"door here, drop files in $1\"\n"
              "tr -d '\\r' < \"${1}DOOR32.SYS\" | head -7 | tail -2\n"
              "printf 'Type a key:'\n"
              "k=$(dd bs=1 count=1 2>/dev/null)\n"
              "echo \"got [$k]\"\n"
              "[ -f \"${1}DOOR32.SYS\" ] && echo found > \"%s/seen.txt\"\n"
              "cp \"${1}DOOR32.SYS\" \"${1}DOORDROP.INI\" \"${1}CHAIN.TXT\" \"${1}GTUSER.BBS\" \"%s/\"\n"
              "exit 3\n", dir.c_str(), dir.c_str());
   fclose(f);
   chmod(door.c_str(), 0755);

   shell((char *)(door + " *U*Q").c_str());

   printf("door output:\n%s\n", console.seen.c_str());
   CHECK(console.seen.find("door here") != std::string::npos);
   CHECK(console.seen.find("got [x]") != std::string::npos);
   CHECK(returnvalue == 3);
   CHECK(slurp(dir + "/seen.txt") == "found\n");

   std::string d32 = slurp(dir + "/DOOR32.SYS");
   printf("DOOR32.SYS:\n%s\n", d32.c_str());
   CHECK(d32.find("Test User\r\nTester\r\n50\r\n") != std::string::npos);
   CHECK(d32.compare(0, 3, "0\r\n") == 0);              /* stdio door: no socket */

   std::string dd = slurp(dir + "/DOORDROP.INI");
   CHECK(dd.find("USER_ALIAS=Tester") != std::string::npos);
   CHECK(dd.find("SYS_NAME=Test BBS") != std::string::npos);
   CHECK(dd.find("TERM_COLS=132") != std::string::npos);
   CHECK(dd.find("COMM_TYPE=stdio") != std::string::npos);

   std::string chain = slurp(dir + "/CHAIN.TXT");
   CHECK(chain.compare(0, 3, "5\r\n") == 0);            /* record number, from 1 */

   std::string gt = slurp(dir + "/GTUSER.BBS");
   printf("GTUSER.BBS: %s", gt.c_str());
   CHECK(gt.compare(0, 37, "A Test User UP,DN,PR,MS,DR 38400 ANSI") == 0);
   CHECK(gt.size() > 2 && gt.compare(gt.size() - 2, 2, "\r\n") == 0);
   CHECK(std::count(gt.begin(), gt.end(), ' ') == 9);  /* ten fields */

   /* a DOOR32 door (*J) gets the caller's socket and writes to it itself */
   int sv[2];
   CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
   console.sock = sv[0];
   std::string door32 = dir + "/door32.sh";
   f = fopen(door32.c_str(), "w");
   fprintf(f, "#!/bin/bash\n"
              "h=$(sed -n 2p \"${1}DOOR32.SYS\" | tr -d '\\r')\n"
              "t=$(sed -n 1p \"${1}DOOR32.SYS\" | tr -d '\\r')\n"
              "echo \"socket door, type $t\" >&$h\n"
              "exit 0\n");
   fclose(f);
   chmod(door32.c_str(), 0755);
   shell((char *)(door32 + " *U*J*Q").c_str());
   char got[100] = "";
   ssize_t n = recv(sv[1], got, sizeof got - 1, MSG_DONTWAIT);
   if(n > 0) got[n] = '\0';
   printf("socket door wrote: %s", got);
   CHECK(strstr(got, "socket door, type 2") != NULL);

   /* Mystic-style: *K = socket handle on the command line (Mystic %0, as
      NetFoss and DOSBox -socket want it), drop files in -U's directory */
   pbx_drop_template = "X:\\TEMP#";
   std::string kdoor = dir + "/kdoor.sh";
   f = fopen(kdoor.c_str(), "w");
   fprintf(f, "#!/bin/bash\n"
              "[ -f \"%s/TEMP1/DOOR32.SYS\" ] && echo \"handle door on $2\" >&$2\n"
              "exit 0\n", dir.c_str());
   fclose(f);
   chmod(kdoor.c_str(), 0755);
   shell((char *)(kdoor + " *# *K*Q").c_str());
   got[0] = '\0';
   n = recv(sv[1], got, sizeof got - 1, MSG_DONTWAIT);
   if(n > 0) got[n] = '\0';
   printf("*K door wrote: %s", got);
   char want[64];
   snprintf(want, sizeof want, "handle door on %d", sv[0]);
   CHECK(strstr(got, want) != NULL);
   CHECK(access((dir + "/TEMP1/DOOR32.SYS").c_str(), F_OK) != 0);
   pbx_drop_template.clear();
   console.sock = -1;

   /* the node directory is emptied afterwards */
   CHECK(access((dir + "/NODE1/DOOR32.SYS").c_str(), F_OK) != 0);

   pbx_session_console = nullptr;      /* the console is gone before io's destructor runs */
   printf("%s (%d failure%s)\n", failures ? "FAILED" : "smoke_door: PASSED", failures, failures == 1 ? "" : "s");
   return failures ? 1 : 0;
}
