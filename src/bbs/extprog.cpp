/*
 * extprog.cpp - PB-X: running doors and other external programs
 *
 * ProBoard 2.22 ran them under DOS with swapshell() and left the caller
 * on the FOSSIL for the door to use.  PB-X starts a native program and
 * connects it to the caller one of three ways:
 *
 *   PBX_RUN_STDIO   the program's standard input/output carry the
 *                   caller's terminal: PB-X passes the bytes both ways
 *                   (telnet already handled) until it ends.  Linux
 *                   doors, Windows console doors, scripts.
 *   PBX_RUN_SOCKET  a DOOR32 door: it gets the caller's socket (its
 *                   number is in DOOR32.SYS / DOORDROP.INI) and talks
 *                   to the caller itself; PB-X waits.
 *   PBX_RUN_LOCAL   nothing is connected (sysop shell on the local
 *                   console, utilities run by menus or events).
 *
 * The command runs through the system's shell (cmd.exe /C or /bin/sh -c),
 * so batch files and redirection work as they did under DOS.  The result
 * is the program's exit code (DOS errorlevel), or -1 if it didn't start.
 */
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

#include "session.hpp"
#include "extprog.hpp"
#include <ctime>
#include <cerrno>
void LOG(int level, char * ...);          // ProBoard log (misc.cpp)
bool pbx_debug_on();                       // PB-X debug log (pbx_debug.cpp)
void pbx_debug(const char *fmt, ...);

#ifdef _WIN32
#  include <winsock2.h>
#  include <windows.h>
#else
#  include <unistd.h>
#  include <fcntl.h>
#  include <poll.h>
#  include <signal.h>
#  include <sys/wait.h>
#endif

/* pass the caller's keys to the program and its output to the caller */
static bool
pumpKeys(std::string& toChild)
{
   PbxConsole *c = pbx_session_console;
   if(!c) return true;
   while(c->keyReady())
   {
      int k = c->readKey();
      if(k < 0) return false;
      toChild += char(k);
   }
   return c->carrier();
}

static void
toCaller(const char *buf, size_t n)
{
   if(pbx_session_console && n)
   {
      pbx_session_console->out(std::string(buf, n));
      pbx_session_console->flush();
   }
}

/* ------------------------------------------------------------------ */
/* IPv6 callers: an IPv4 loopback bridge for the door                  */
/* ------------------------------------------------------------------ */
#ifdef _WIN32
#  include <ws2tcpip.h>
typedef SOCKET bsock;
#  define BSOCK_BAD INVALID_SOCKET
static void bclose(bsock s) { if(s != INVALID_SOCKET) closesocket(s); }
#else
#  include <sys/socket.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <arpa/inet.h>
#  include <sys/select.h>
typedef int bsock;
#  define BSOCK_BAD (-1)
static void bclose(bsock s) { if(s >= 0) close(s); }
#endif

static bsock g_bridgeDoor = BSOCK_BAD;      /* the door's end */
static bsock g_bridgeOurs = BSOCK_BAD;      /* ours, relayed to the caller */

/* PB-X: a PETSCII caller in a door (not in a file transfer, which must get
   every byte as it is) */
bool pbx_file_transfer = false;
static bool translated() { return pbx_session_console && pbx_session_console->petscii() && !pbx_file_transfer; }

/* telnet commands a DOOR32 door sends: not for the translation */
static std::string
withoutTelnet(const char *p, size_t n)
{
   static int st = 0;
   std::string o;
   for(size_t i = 0; i < n; i++)
   {
      unsigned char c = (unsigned char)p[i];
      switch(st)
      {
         case 0: if(c == 255) st = 1; else o += char(c); break;
         case 1: st = c >= 251 && c <= 254 ? 2 : c == 250 ? 3 : 0; if(c == 255) o += char(c); break;
         case 2: st = 0; break;
         case 3: if(c == 255) st = 4; break;
         case 4: st = c == 240 ? 0 : 3; break;
      }
   }
   return o;
}

intptr_t
pbx_door_socket()
{
   intptr_t s = pbx_session_console ? pbx_session_console->socketHandle() : -1;
   if(s == -1) return -1;
   if(g_bridgeDoor != BSOCK_BAD) return (intptr_t)g_bridgeDoor;

   struct sockaddr_storage a;
   socklen_t al = sizeof a;
   if(!translated()                                /* a Commodore's door is always bridged: its output is turned into PETSCII */
      && (getsockname((bsock)s, (struct sockaddr *)&a, &al) != 0 || a.ss_family != AF_INET6))
      return s;                                   /* IPv4: the caller's own socket */

   bsock ls = socket(AF_INET, SOCK_STREAM, 0);
   if(ls == BSOCK_BAD) return s;
   struct sockaddr_in b;
   memset(&b, 0, sizeof b);
   b.sin_family = AF_INET;
   b.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
   socklen_t bl = sizeof b;
   bsock c = BSOCK_BAD, d = BSOCK_BAD;
   if(bind(ls, (struct sockaddr *)&b, sizeof b) == 0 && listen(ls, 1) == 0
      && getsockname(ls, (struct sockaddr *)&b, &bl) == 0
      && (c = socket(AF_INET, SOCK_STREAM, 0)) != BSOCK_BAD
      && connect(c, (struct sockaddr *)&b, sizeof b) == 0)
      d = accept(ls, NULL, NULL);
   bclose(ls);
   if(d == BSOCK_BAD) { bclose(c); return s; }    /* no bridge: the door gets the IPv6 socket */

#ifdef _WIN32
   SetHandleInformation((HANDLE)c, HANDLE_FLAG_INHERIT, 0);      /* ours stays ours */
#else
   fcntl(c, F_SETFD, FD_CLOEXEC);
#endif
   int one = 1;
   setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
   setsockopt(d, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
   g_bridgeDoor = d;
   g_bridgeOurs = c;
   return (intptr_t)d;
}

/* one round of relaying (up to waitMs); false when either side has closed */
static bool
bridgeRelay(int waitMs)
{
   bsock caller = (bsock)pbx_session_console->socketHandle();
   bsock ours = g_bridgeOurs;
   fd_set rs; FD_ZERO(&rs);
   FD_SET(caller, &rs); FD_SET(ours, &rs);
   struct timeval tv = { waitMs / 1000, (waitMs % 1000) * 1000 };
   int n = select(int((caller > ours ? caller : ours) + 1), &rs, NULL, NULL, &tv);
   if(n <= 0) return true;
   char buf[4096];
   if(translated())
   {
      if(FD_ISSET(caller, &rs))
      {
         std::string keys;
         if(!pumpKeys(keys)) return false;
         for(size_t i = 0; i < keys.size();) { int k = (int)send(ours, keys.data() + i, int(keys.size() - i), 0); if(k <= 0) return false; i += size_t(k); }
      }
      if(FD_ISSET(ours, &rs))
      {
         int got = (int)recv(ours, buf, sizeof buf, 0);
         if(got <= 0) return false;
         std::string t = withoutTelnet(buf, size_t(got));
         pbx_session_console->out(t);
         pbx_session_console->flush();
         if(t.find("\x1b[") != std::string::npos)              /* "where is the cursor?": PB-X answers for the Commodore */
         {
            std::string keys;
            if(!pumpKeys(keys)) return false;
            if(!keys.empty()) send(ours, keys.data(), int(keys.size()), 0);
         }
      }
      return true;
   }
   bsock from[2] = { caller, ours }, to[2] = { ours, caller };
   for(int i = 0; i < 2; i++)
   {
      if(!FD_ISSET(from[i], &rs)) continue;
      int got = (int)recv(from[i], buf, sizeof buf, 0);
      if(got <= 0) return false;
      int put = 0;
      while(put < got)
      {
         int k = (int)send(to[i], buf + put, got - put, 0);
         if(k <= 0) return false;
         put += k;
      }
   }
   return true;
}

static void
bridgeEnd()
{
   bclose(g_bridgeOurs);  g_bridgeOurs = BSOCK_BAD;
   bclose(g_bridgeDoor);  g_bridgeDoor = BSOCK_BAD;
}

/* PB-X: a DOOR32 door has the caller's socket, so PB-X can't see the
   caller leave by reading it.  It looks without taking anything
   (MSG_PEEK): no bytes and the connection closed = the caller hung up.
   Some doors (Sherlock 3) never notice, so after DOOR_GRACE seconds
   PB-X ends the door and everything it started. */
#define DOOR_GRACE 30

static bool
callerGone()
{
   if(!pbx_session_console) return false;
   bsock s = (bsock)pbx_session_console->socketHandle();
   if(s == BSOCK_BAD) return false;
   fd_set rs; FD_ZERO(&rs); FD_SET(s, &rs);
   fd_set es; FD_ZERO(&es); FD_SET(s, &es);
   struct timeval tv = { 0, 0 };
   int n = select(int(s + 1), &rs, NULL, &es, &tv);
   if(n < 0) return true;
   if(n == 0) return false;
   if(FD_ISSET(s, &es)) return true;
   char c;
#ifdef _WIN32
   int k = recv(s, &c, 1, MSG_PEEK);
   if(k == 0) return true;
   if(k < 0) return WSAGetLastError() != WSAEWOULDBLOCK;
#else
   ssize_t k = recv(s, &c, 1, MSG_PEEK | MSG_DONTWAIT);
   if(k == 0) return true;
   if(k < 0) return errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR;
#endif
   /* keys are waiting that the door hasn't read: the end of the connection is
      behind them, so ask the system (Sherlock 3 was still loading when the
      caller typed something and left; it then ran on for ever) */
#ifdef _WIN32
   {
      DWORD version = 0, got = 0;
      union { int state; char room[512]; } info;           /* TCP_INFO_v0: the state is its first field */
      memset(&info, 0, sizeof info);
      if(WSAIoctl(s, 0xD8000027 /* SIO_TCP_INFO, Windows 10 1703 */, &version, sizeof version, &info, sizeof info, &got, NULL, NULL) == 0 && got >= 4)
         return info.state != 4;                           /* TCPSTATE_ESTABLISHED */
      typedef struct { SOCKET fd; SHORT events, revents; } PollFd;
      typedef int (WSAAPI *PollFn)(PollFd *, ULONG, INT);
      static PollFn wsaPoll = (PollFn)(void *)GetProcAddress(GetModuleHandleA("ws2_32.dll"), "WSAPoll");
      PollFd p = { s, 0x0100 /* POLLRDNORM */, 0 };
      return wsaPoll && wsaPoll(&p, 1, 0) > 0 && (p.revents & 3) != 0;   /* POLLERR | POLLHUP */
   }
#else
#  ifdef POLLRDHUP
   struct pollfd p = { int(s), POLLRDHUP, 0 };
   return poll(&p, 1, 0) > 0 && (p.revents & (POLLRDHUP | POLLHUP | POLLERR));
#  else
   return false;
#  endif
#endif
}

static void
logHangup(const char *what)
{
   if(pbx_debug_on()) pbx_debug("%s", what);
   LOG(1, (char *)"%s", what);
}

#ifdef _WIN32
/* ================================================================== */

static int
run_program_impl(const char *cmd, int mode, const char *dir)
{
   std::string line = std::string("cmd.exe /C ") + cmd;

   STARTUPINFOA si;
   PROCESS_INFORMATION pi;
   memset(&si, 0, sizeof si);
   si.cb = sizeof si;

   HANDLE inR = NULL, inW = NULL, outR = NULL, outW = NULL;
   SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };

   if(mode == PBX_RUN_STDIO)
   {
      if(!CreatePipe(&inR, &inW, &sa, 0) || !CreatePipe(&outR, &outW, &sa, 0)) return -1;
      SetHandleInformation(inW,  HANDLE_FLAG_INHERIT, 0);    /* our ends stay ours */
      SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);
      si.dwFlags    = STARTF_USESTDHANDLES;
      si.hStdInput  = inR;
      si.hStdOutput = outW;
      si.hStdError  = GetStdHandle(STD_ERROR_HANDLE);
   }
   if(mode == PBX_RUN_SOCKET && pbx_session_console)
   {
      intptr_t s = pbx_door_socket();
      if(s != -1) SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
   }
   bool bridged = mode == PBX_RUN_SOCKET && g_bridgeOurs != BSOCK_BAD;

   /* PB-X: a door (DOOR32 or console) runs in a job, so that after a hang-up
      PB-X can end the door and anything it started (cmd.exe /C starts the door) */
   HANDLE job = mode != PBX_RUN_LOCAL ? CreateJobObjectA(NULL, NULL) : NULL;
   BOOL ok = CreateProcessA(NULL, &line[0], NULL, NULL, TRUE, job ? CREATE_SUSPENDED : 0, NULL,
                            (dir && *dir) ? dir : NULL, &si, &pi);
   if(ok && job)
   {
      if(!AssignProcessToJobObject(job, pi.hProcess)) { CloseHandle(job); job = NULL; }
      ResumeThread(pi.hThread);
   }
   else if(job && !ok) { CloseHandle(job); job = NULL; }
   if(inR)  CloseHandle(inR);
   if(outW) CloseHandle(outW);
   if(!ok)
   {
      if(inW)  CloseHandle(inW);
      if(outR) CloseHandle(outR);
      bridgeEnd();
      return -1;
   }
   if(bridged) { closesocket(g_bridgeDoor); g_bridgeDoor = BSOCK_BAD; }   /* the door has its copy */
   CloseHandle(pi.hThread);

   std::string pending;
   time_t goneAt = 0;
   for(;;)
   {
      DWORD w = WaitForSingleObject(pi.hProcess, mode == PBX_RUN_STDIO ? 10 : bridged ? 0 : 200);
      bool wasBridged = bridged;
      if(bridged && !bridgeRelay(50)) bridged = false;          /* IPv6 caller <-> the door's IPv4 socket */

      /* PB-X: DOOR32 door - the caller hung up?  DOOR_GRACE s, then end it */
      if(mode == PBX_RUN_SOCKET && w != WAIT_OBJECT_0)
      {
         if(!goneAt && (!wasBridged || !bridged) && callerGone())       /* (a bridge also ends when the door closes its side) */
         {
            goneAt = time(NULL);
            logHangup("Caller hung up in a DOOR32 door - it gets 30 s to end");
         }
         if(goneAt && time(NULL) - goneAt >= DOOR_GRACE)
         {
            logHangup("DOOR32 door still running 30 s after the hang-up - ended by PB-X");
            if(job) TerminateJobObject(job, 254);
            else    TerminateProcess(pi.hProcess, 254);
            WaitForSingleObject(pi.hProcess, 5000);
            break;
         }
      }

      if(mode == PBX_RUN_STDIO)
      {
         DWORD avail = 0;
         while(PeekNamedPipe(outR, NULL, 0, NULL, &avail, NULL) && avail)
         {
            char buf[4096]; DWORD got = 0;
            if(!ReadFile(outR, buf, avail < sizeof buf ? avail : sizeof buf, &got, NULL) || !got) break;
            toCaller(buf, got);
         }
         if(!pumpKeys(pending))
         {
            /* the caller hung up: end the door and what it started (cmd.exe /C
               alone would leave the door program running) */
            if(job) TerminateJobObject(job, 1);
            else    TerminateProcess(pi.hProcess, 1);
            break;
         }
         if(!pending.empty())
         {
            DWORD put = 0;
            WriteFile(inW, pending.data(), DWORD(pending.size()), &put, NULL);
            pending.erase(0, put);
         }
      }
      /* PBX_RUN_SOCKET: the door has the socket; just wait for it */

      if(w == WAIT_OBJECT_0) break;
   }

   bridgeEnd();
   WaitForSingleObject(pi.hProcess, 5000);
   DWORD code = 0;
   GetExitCodeProcess(pi.hProcess, &code);
   CloseHandle(pi.hProcess);
   if(job) CloseHandle(job);
   if(inW)  CloseHandle(inW);
   if(outR) CloseHandle(outR);
   return int(code);
}

#else
/* ================================================================== */

static int
run_program_impl(const char *cmd, int mode, const char *dir)
{
   int in[2] = { -1, -1 }, out[2] = { -1, -1 };
   if(mode == PBX_RUN_STDIO && (pipe(in) || pipe(out))) return -1;
   if(mode == PBX_RUN_SOCKET) pbx_door_socket();
   bool bridged = mode == PBX_RUN_SOCKET && g_bridgeOurs != BSOCK_BAD;

   pid_t pid = fork();
   if(pid < 0) return -1;
   if(pid == 0)
   {
      if(mode == PBX_RUN_STDIO)
      {
         dup2(in[0], 0);
         dup2(out[1], 1);
         close(in[0]); close(in[1]); close(out[0]); close(out[1]);
      }
      if(dir && *dir && chdir(dir) != 0) _exit(127);
      if(mode != PBX_RUN_LOCAL) setpgid(0, 0);      /* PB-X: its own group, ended together after a hang-up */
      signal(SIGPIPE, SIG_DFL);
      execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
      _exit(127);
   }

   if(mode != PBX_RUN_LOCAL) setpgid(pid, pid);    /* (also here: no race with the child) */
   if(bridged) { close(g_bridgeDoor); g_bridgeDoor = BSOCK_BAD; }   /* the door has its copy */
   if(mode == PBX_RUN_STDIO)
   {
      close(in[0]); close(out[1]);
      fcntl(out[0], F_SETFL, O_NONBLOCK);
      fcntl(in[1],  F_SETFL, O_NONBLOCK);
   }

   void (*oldPipe)(int) = signal(SIGPIPE, SIG_IGN);
   std::string pending;
   int status = 0;
   bool outOpen = mode == PBX_RUN_STDIO;
   time_t goneAt = 0;
   bool killed = false;

   for(;;)
   {
      if(mode == PBX_RUN_STDIO)
      {
         struct pollfd p = { out[0], POLLIN, 0 };
         if(outOpen && poll(&p, 1, 10) > 0)
         {
            char buf[4096];
            ssize_t n = read(out[0], buf, sizeof buf);
            if(n > 0) toCaller(buf, size_t(n));
            else if(n == 0) outOpen = false;
         }
         else if(!outOpen) usleep(10000);

         if(!pumpKeys(pending))
         {
            kill(-pid, SIGHUP);                       /* the caller hung up: the door and what it started */
            kill(pid, SIGHUP);
            usleep(200000);
            kill(-pid, SIGKILL);
            kill(pid, SIGKILL);
         }
         if(!pending.empty())
         {
            ssize_t n = write(in[1], pending.data(), pending.size());
            if(n > 0) pending.erase(0, size_t(n));
         }
      }
      else
      {
         bool wasBridged = bridged;
         if(bridged) { if(!bridgeRelay(50)) bridged = false; }   /* IPv6 caller <-> the door's IPv4 socket */
         else usleep(100000);

         /* PB-X: DOOR32 door - the caller hung up?  DOOR_GRACE s, then end it */
         if(mode == PBX_RUN_SOCKET)
         {
            if(!goneAt && (!wasBridged || !bridged) && callerGone())       /* (a bridge also ends when the door closes its side) */
            {
               goneAt = time(NULL);
               logHangup("Caller hung up in a DOOR32 door - it gets 30 s to end");
            }
            if(goneAt && time(NULL) - goneAt >= DOOR_GRACE && !killed)
            {
               logHangup("DOOR32 door still running 30 s after the hang-up - ended by PB-X");
               kill(-pid, SIGHUP);
               usleep(200000);
               kill(-pid, SIGKILL);
               kill(pid, SIGKILL);
               killed = true;
            }
         }
      }

      pid_t r = waitpid(pid, &status, WNOHANG);
      if(r == pid) break;
      if(r < 0) { status = 0; break; }
   }

   if(mode == PBX_RUN_STDIO)
   {
      /* whatever the program wrote last */
      char buf[4096];
      ssize_t n;
      while(outOpen && (n = read(out[0], buf, sizeof buf)) > 0) toCaller(buf, size_t(n));
      close(in[1]); close(out[0]);
   }
   signal(SIGPIPE, oldPipe);
   bridgeEnd();

   if(WIFEXITED(status)) return WEXITSTATUS(status) == 127 ? -1 : WEXITSTATUS(status);
   return 255;
}
#endif

/* PB-X debug: every external program the node runs (doors, shells, editors) */
int
pbx_run_program(const char *cmd, int mode, const char *dir)
{
   time_t t0 = time(NULL);
   std::string script;                       /* PB-X: SCRIPT.PY parameters -> run by Python */
   {
      const char *e = strchr(cmd, ' ');
      size_t n = e ? size_t(e - cmd) : strlen(cmd);
      if(n > 3 && *cmd != '"' && cmd[n - 3] == '.' && (cmd[n - 2] | 32) == 'p' && (cmd[n - 1] | 32) == 'y')
      {
#ifdef _WIN32
         script = std::string("python ") + cmd;
#else
         script = std::string("python3 ") + cmd;
#endif
         cmd = script.c_str();
      }
   }
   if(pbx_debug_on())
      pbx_debug("program start: \"%s\" mode %s, folder %s", cmd,
                mode == PBX_RUN_SOCKET ? "socket" : mode == PBX_RUN_STDIO ? "stdio" : "local (nothing connected)",
                (dir && *dir) ? dir : "(node's own)");
   int r = run_program_impl(cmd, mode, dir);
   /* PB-X: a program that had the caller's socket (SEXYZ, many DOOR32 doors)
      may leave it non-blocking; PB-X then took "would block" for a hang-up */
   if(mode == PBX_RUN_SOCKET && pbx_session_console && pbx_session_console->socketHandle() != -1)
   {
      bsock s = (bsock)pbx_session_console->socketHandle();
#ifdef _WIN32
      u_long off = 0;
      WSAEventSelect(s, NULL, 0);
      ioctlsocket(s, FIONBIO, &off);
#else
      int fl = fcntl(s, F_GETFL, 0);
      if(fl != -1 && (fl & O_NONBLOCK)) fcntl(s, F_SETFL, fl & ~O_NONBLOCK);
#endif
   }
   if(pbx_debug_on())
      pbx_debug("program end: \"%s\" exit code %d after %ld s%s", cmd, r, long(time(NULL) - t0),
                (pbx_session_console && !pbx_session_console->carrier()) ? ", caller gone" : "");
   return r;
}

/* pbxjs beside this program, for load(true, ...) (pbx_js.cpp) */
bool pbx_run_beside(const std::string& sysDir, const std::vector<std::string>& v)
{
   std::string sys = sysDir, exe;
   char b[1024];
   while(sys.size() > 3 && (sys.back() == '\\' || sys.back() == '/')) sys.pop_back();
#ifdef _WIN32
   DWORD n = GetModuleFileNameA(NULL, b, sizeof b);
   exe.assign(b, n);
   exe = exe.substr(0, exe.find_last_of("/\\") + 1) + "pbxjs.exe";
   std::string line = "\"" + exe + "\" \"-D" + sys + "\"";
   for(std::string s : v) { if(!s.empty() && s.back() == '\\') s += '\\'; line += " \"" + s + "\""; }
   STARTUPINFOA si; PROCESS_INFORMATION pi;
   memset(&si, 0, sizeof si); si.cb = sizeof si;
   if(!CreateProcessA(NULL, &line[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) return false;
   CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
   return true;
#else
   ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
   if(n <= 0) return false;
   exe.assign(b, size_t(n));
   exe = exe.substr(0, exe.rfind('/') + 1) + "pbxjs";
   if(access(exe.c_str(), X_OK)) return false;
   std::string d = "-D" + sys;
   std::vector<char *> a = { (char *)exe.c_str(), (char *)d.c_str() };
   for(const std::string& s : v) a.push_back((char *)s.c_str());
   a.push_back(nullptr);
   pid_t p = fork();
   if(p == 0) { if(fork() == 0) { for(int i = 3; i < 256; i++) close(i); execv(a[0], a.data()); } _exit(0); }
   if(p > 0) { int st; waitpid(p, &st, 0); }
   return p > 0;
#endif
}

