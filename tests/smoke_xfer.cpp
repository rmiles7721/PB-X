/*
 * smoke_xfer - file transfers through an external protocol, the way
 *              ProBoard runs them (PROTOCOL.PRO command lines, DSZLOG):
 *              PB-X's bundled sexyz sends and receives a file over the
 *              caller's socket (*K); lrzsz's rz/sz is the caller.
 *
 *   smoke_xfer SCRATCHDIR SEXYZ        (POSIX)
 */
#define Use_MsgBase

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <poll.h>

#include "proboard.hpp"
#include "session.hpp"

bool send_files(protocol& p, LinkedList<DownloadFile>& files, LinkedList<String>& downloads, LinkedList<String>& uploads);
void pbx_zmodem_goodbye(const char *command);
bool check_dszlog(protocol& p, LinkedList<String>& downloads, LinkedList<String>& uploads);

static int failures = 0;
#define CHECK(cond) do { if(!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while(0)

class TestConsole : public PbxConsole
{
public:
   intptr_t sock = -1;
   void out(const std::string&) override {}
   bool keyReady() override { struct pollfd p = { int(sock), POLLIN, 0 }; char c; return sock >= 0 && poll(&p, 1, 0) > 0 && recv(int(sock), &c, 1, MSG_PEEK) == 1; }
   int  readKey() override  { unsigned char c; return recv(int(sock), &c, 1, 0) == 1 ? c : -1; }
   const char *protocol() override { return "telnet"; }
   intptr_t socketHandle() override { return sock; }
   void log(int, const char *text) override { printf("  [log] %s\n", text); }
};

static std::string
slurp(const std::string& p)
{
   FILE *f = fopen(p.c_str(), "rb");
   if(!f) return "";
   std::string s; char b[4096]; size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
   fclose(f);
   return s;
}

/* the caller's side: lrzsz on the other end of the socket */
static pid_t
caller(int fd, const char *dir, const char *const argv[])
{
   pid_t pid = fork();
   if(pid == 0)
   {
      if(chdir(dir)) _exit(126);
      dup2(fd, 0); dup2(fd, 1);
      int devnull = open("/dev/null", 1); dup2(devnull, 2);
      execvp(argv[0], (char *const *)argv);
      _exit(127);
   }
   return pid;
}

static void
setprot(protocol& p, const char *sexyz)
{
   memset(&p, 0, sizeof p);
   strcpy(p.name, "Zmodem (sexyz)");
   p.key = 'Z';
   p.flags = PROT_BATCH | PROT_ENABLED;
   strcpy(p.logfile, "DSZLOG.TXT");
   strcpy(p.ctlfile, "DSZCTL.TXT");
   snprintf(p.dlcom, sizeof p.dlcom, "%s *K -rlogin sz @DSZCTL.TXT", sexyz);
   snprintf(p.ulcom, sizeof p.ulcom, "%s *K -rlogin rz #", sexyz);
   strcpy(p.dlstring, "#");
   strcpy(p.dlkeyword, "z");
   strcpy(p.ulkeyword, "Z");
   p.wordnr = 10;
}

int
main(int argc, char **argv)
{
   if(argc < 3) { printf("usage: smoke_xfer SCRATCHDIR SEXYZ\n"); return 2; }
   setvbuf(stdout, NULL, _IONBF, 0);
   std::string dir = argv[1];
   if(chdir(dir.c_str())) { perror(dir.c_str()); return 2; }
   pbx_map_drive('X', dir.c_str());
   mkdir((dir + "/FILES").c_str(), 0755);
   mkdir((dir + "/RECV").c_str(), 0755);
   mkdir((dir + "/UP").c_str(), 0755);
   mkdir((dir + "/CALLER").c_str(), 0755);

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
   user.level = 50;
   user_recnr = 0;

   /* a file with every byte value, 0xFF and telnet's IAC included */
   std::string data;
   for(int i = 0; i < 70000; i++) data += char((i * 7 + i / 256) & 0xFF);
   FILE *f = fopen((dir + "/FILES/TEST.BIN").c_str(), "wb");
   fwrite(data.data(), 1, data.size(), f); fclose(f);

   protocol p;
   setprot(p, argv[2]);

   /* download: sexyz sends X:\FILES\TEST.BIN, rz receives it */
   int sv[2];
   CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
   console.sock = sv[0];
   const char *rz[] = { "rz", "-b", "-y", NULL };
   pid_t pid = caller(sv[1], (dir + "/RECV").c_str(), rz);
   close(sv[1]);

   LinkedList<DownloadFile> files;
   DownloadFile df;
   df.area = 1; df.size = long(data.size()); df.free = FALSE; df.copy = FALSE;
   df.name = "X:\\FILES\\TEST.BIN";
   files.add(df);
   LinkedList<String> downloads, uploads;
   bool ok = send_files(p, files, downloads, uploads);
   int st = 0; waitpid(pid, &st, 0);
   close(sv[0]);
   CHECK(ok);
   CHECK(slurp(dir + "/RECV/TEST.BIN") == data);
   downloads.rewind();
   CHECK(downloads.count() == 1 && !strcmp(downloads.get(), "TEST.BIN"));
   printf("download: %s, %d logged\n", slurp(dir + "/RECV/TEST.BIN") == data ? "file arrived intact" : "FAILED", downloads.count());

   /* upload: the caller's sz sends UPLOAD.BIN, sexyz receives it into X:\UP\ */
   f = fopen((dir + "/CALLER/UPLOAD.BIN").c_str(), "wb");
   fwrite(data.data(), 1, data.size() / 2, f); fclose(f);
   CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
   console.sock = sv[0];
   const char *sz[] = { "sz", "-b", "UPLOAD.BIN", NULL };
   pid = caller(sv[1], (dir + "/CALLER").c_str(), sz);
   close(sv[1]);

   String command = "*N*Q";
   for(const char *c = p.ulcom; *c; c++)
      if(*c == '#') command << (dir + "/UP/").c_str(); else command << *c;   /* upload() gives the host path */
   static char env[1100];
   snprintf(env, sizeof env, "DSZLOG=%s/DSZLOG.TXT", dir.c_str());
   putenv(env);
   shell(command);
   pbx_zmodem_goodbye(command);
   waitpid(pid, &st, 0);
   CHECK(!console.keyReady());                       /* the sender's "OO" is not typing */
   close(sv[0]);
   LinkedList<String> d2, u2;
   CHECK(check_dszlog(p, d2, u2));
   u2.rewind();
   CHECK(u2.count() == 1 && !strcmp(u2.get(), "UPLOAD.BIN"));
   CHECK(slurp(dir + "/UP/UPLOAD.BIN") == data.substr(0, data.size() / 2));
   printf("upload: %s, %d logged\n", slurp(dir + "/UP/UPLOAD.BIN") == data.substr(0, data.size() / 2) ? "file arrived intact" : "FAILED", u2.count());

   /* the goodbye by itself: late, in two parts, not there, or something typed */
   static const struct { const char *cmd, *sent, *left; } bye[] = {
      { "*N*Qsexyz.exe 5 -telnet rz /up/", "OO", "" },   { "*N*Qsexyz.exe 5 -telnet rz /up/", "OOab", "ab" },
      { "*N*Qsexyz.exe 5 -telnet rz /up/", "Ok", "Ok" }, { "*N*Qsexyz.exe 5 -telnet rz /up/", "x", "x" },
      { "*N*Qsexyz.exe 5 -telnet rz /up/", "O", "" },    { "*N*Qsexyz.exe 5 -telnet ry /up/", "OO", "OO" } };
   for(auto& b : bye)
   {
      CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
      console.sock = sv[0];
      pid = fork();
      if(pid == 0) { for(const char *c = b.sent; *c; c++) { usleep(200000); if(write(sv[1], c, 1) != 1) _exit(1); } _exit(0); }
      if(strstr(b.cmd, " ry ")) waitpid(pid, &st, 0);
      pbx_zmodem_goodbye(b.cmd);
      if(!strstr(b.cmd, " ry ")) waitpid(pid, &st, 0);
      std::string left;
      while(char c = io.inputbuffer.getnext()) left += c;
      while(console.keyReady()) left += char(console.readKey());
      printf("sent \"%s\" after %s: \"%s\" is left\n", b.sent, strstr(b.cmd, " ry ") ? "Ymodem" : "Zmodem", left.c_str());
      CHECK(left == b.left);
      close(sv[0]); close(sv[1]);
   }
   console.sock = -1;

   pbx_session_console = nullptr;
   printf("%s (%d failure%s)\n", failures ? "FAILED" : "smoke_xfer: PASSED", failures, failures == 1 ? "" : "s");
   return failures ? 1 : 0;
}
