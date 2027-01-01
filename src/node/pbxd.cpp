/*
 * pbxd - PB-X system monitor and server
 *
 *   pbxd [-p<port>] [-n<nodes>] [-f<first node>] [-q] [pbx options...]
 *
 * One program for the sysop: it answers every service (telnet now;
 * rlogin/SSH later), gives each caller a free node (pbx -N<node>
 * -H<socket> plus any pbx options given here, e.g. -DC:\PB) and shows
 * the nodes on a full-screen monitor:
 *
 *   node, state, who is on (ONLINE.PRO), what they are doing, where
 *   from, how long; the log; keys to log on locally, throw a caller
 *   off, run the configuration program and quit.
 *
 * -q (or no console) runs without the screen and writes the log to
 * standard output, for running as a service.  The log is also kept in
 * LOGS\PBXD.LOG in the ProBoard directory.  Default: port 23, nodes 1-4.
 */
#include <cerrno>
#include <cstdarg>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <algorithm>
#include <atomic>
#include <deque>
#include <string>
#include <random>
#include <vector>

#include "connection.h"
#include "pbx_dbglog.hpp"
#include "pb_lib.hpp"
#include "pbx_public.hpp"
#include <thread>
#include "pbx_settings.hpp"
#include "pbx_python.hpp"
#include "pbx_netaddr.hpp"
#include "pbx_access.hpp"
#include <map>
#include <set>
#ifndef _WIN32
#include <sys/wait.h>
#endif
#include <filesystem>
#include <system_error>
#include "pbx_platform.h"
#include "pbx_addons.hpp"
#include <mutex>
#include <tswin.hpp>

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#  include <direct.h>
   typedef int socklen_t;
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <sys/wait.h>
#  include <fcntl.h>
#  include <unistd.h>
#endif

#include "pbx_version.h"
#include "ftncfg.hpp"
#include "pbxsecure.hpp"
#include "pbxmqtt.hpp"
#include "pbxmrc.hpp"
#include "pbxmsp.hpp"
#include "pbxwan.hpp"
#include "pbxhooks.hpp"
#include "pbx_watch.hpp"
#define PBXD_VERSION PBX_VERSION

struct Node
{
   int  number = 0;
   bool busy   = false;
   bool local  = false;           /* a local logon from the monitor */
#ifdef _WIN32
   HANDLE process = NULL;
#else
   pid_t  pid = 0;
#endif
   std::string peer, service;
   time_t since = 0;
   int    web = 0;                /* PB-X: a web terminal's number (pbxsecure), 0 = not one */
   bool   webIn = false, webTrusted = false;
   std::string webAddr;
   bool   gone = false;           /* no longer in the settings: taken out when the caller leaves */
};
static void webNodeEnded(Node& n);

struct Service
{
   std::string name;
   int         port = 0;
   intptr_t    sock = -1;          /* IPv4 */
   intptr_t    sock6 = -1;         /* IPv6 only */
   long        calls = 0;
   bool        enabled = true;
   time_t      tried = 0;          /* a port that can't be used: tried last */
   int         newPort = 0;        /* the settings say this one, but it can't be used yet: port still answers */
   bool        part = false;       /* in use by another program for IPv4 or IPv6, the other one answers */
   bool listening() const { return sock >= 0 || sock6 >= 0; }
};

static std::vector<Node>        nodes;
static std::vector<Service>     services;
static std::string              pbxPath, cfgPath, sysDir;
static std::vector<std::string> pbxArgs;
static std::deque<std::string>  logLines;
/* PB-X: Tab goes to the log and back; there the arrows, PgUp and so on scroll */
static const size_t             LOG_KEEP = 2000;
static bool                     logFocus = false;
static bool                     netPage  = false;  /* the Network page instead of nodes and log */
static int                      netTop   = 0;
static int                      logAt    = -1;     /* first line on the screen; -1 = the newest lines */
static int                      logRows  = 10;     /* lines of it on the screen (draw) */
static bool                     screen  = false;
static int                      selected = 0;
static bool                     dirty   = true;
static long                     callsToday = 0;

/* ------------------------------------------------------------------ */
/* the log                                                              */

static void
logLine(const char *fmt, ...)
{
   char t[32], msg[512];
   time_t now = time(nullptr);
   strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S", localtime(&now));
   va_list v;
   va_start(v, fmt);
   vsnprintf(msg, sizeof msg, fmt, v);
   va_end(v);

   std::string line = std::string(t) + "  " + msg;
   pbx_logf(pbx_log_guess(msg), "%s", msg);                                 /* PB-X: the debug log has every log line */
   if(screen)
   {
      logLines.push_back(line.substr(11));            /* the time is enough on screen */
      while(logLines.size() > LOG_KEEP) { logLines.pop_front(); if(logAt > 0) logAt--; }   /* what is read stays put */
      dirty = true;
   }
   else
   {
      printf("%s\n", line.c_str());
      fflush(stdout);
   }

   if(!sysDir.empty() && !(pbx_data_dir() && pbx_log_is_text()))            /* a text log of [Logging] is LOGS\PBXD.LOG itself */
   {
      char lp[2048];
      FILE *f = fopen(pbx_data_dir() ? pbx_log_path("PBXD.LOG", lp, sizeof lp) : (sysDir + "PBXD.LOG").c_str(), "a");
      if(f) { fprintf(f, "%s\n", line.c_str()); fclose(f); }
   }
}

/* PBXD.LOG from before the logs were in LOGS */
static void
movePbxdLog()
{
   if(!pbx_data_dir()) return;
   const std::string from = sysDir + "PBXD.LOG", to = sysDir + "LOGS/PBXD.LOG", old = sysDir + "LOGS/PBXD-OLD.LOG";
   std::error_code ec;
   if(!std::filesystem::exists(from, ec)) return;
   std::filesystem::rename(from, std::filesystem::exists(to, ec) || std::filesystem::exists(sysDir + "LOGS/PBXD.log", ec) ? old : to, ec);
}

/* ------------------------------------------------------------------ */
/* who is on: ProBoard's ONLINE.PRO, one 64-byte record per node        */

#pragma pack(push, 1)
struct OnlineRec
{
   char     name[36];
   char     city[16];
   uint16_t baud;
   int16_t  status;
   uint8_t  extra[8];
};
#pragma pack(pop)
static_assert(sizeof(OnlineRec) == 64, "ONLINE.PRO record");

static bool
readOnline(int node, OnlineRec& r, bool invisible = true)
{
   memset(&r, 0, sizeof r);
   const std::string dir = pbx_data_dir() ? std::string(pbx_data_dir()) : sysDir;   /* 12-24: was always the system folder: no names with DATA\ */
   FILE *f = fopen((dir + "ONLINE.PRO").c_str(), "rb");
   if(!f) return false;
   bool ok = fseek(f, long(node - 1) * long(sizeof r), SEEK_SET) == 0 && fread(&r, sizeof r, 1, f) == 1;
   fclose(f);
   if(ok && invisible && !r.name[0] && (f = fopen((dir + "ONLINEX.PRO").c_str(), "rb")) != NULL)
   {                                         /* invisible logon: the console always shows it */
      OnlineRec x;
      if(fseek(f, long(node - 1) * long(sizeof x), SEEK_SET) == 0 && fread(&x, sizeof x, 1, f) == 1 && x.name[0])
      {
         int16_t st = r.status;
         r = x;
         r.status = st;
         r.extra[0] = 1;
      }
      fclose(f);
   }
   r.name[35] = r.city[15] = 0;
   return ok;
}

static const char *
statusText(const Node& n, const OnlineRec& r)
{
   static char b[40];
   if(!n.busy)           return "Waiting for a caller";
   if(!r.name[0])        return "Logging in";
   if(r.extra[0] == 1 && r.status == 0) return "Online (invisible)";
   switch(r.status)
   {
      case  0: return "Online";
      case -1: return "Chatting";
      case -2: return "Logging off";
      case -3: return "In a door";
      case -4: return "Busy";
   }
   if(r.status > 0) { snprintf(b, sizeof b, "Chatting with node %d", r.status); return b; }
   return "Online";
}

/* ------------------------------------------------------------------ */
/* nodes                                                                */

static void
reap()
{
   for(Node& n : nodes)
   {
      if(!n.busy) continue;
#ifdef _WIN32
      DWORD code;
      if(GetExitCodeProcess(n.process, &code) && code != STILL_ACTIVE)
      {
         CloseHandle(n.process);
         n.process = NULL;
         n.busy = false;
         logLine("node %d: %s left (errorlevel %lu)", n.number, n.peer.c_str(), code);
         webNodeEnded(n);
      }
#else
      int status;
      if(waitpid(n.pid, &status, WNOHANG) == n.pid)
      {
         n.busy = false;
         logLine("node %d: %s left (errorlevel %d)", n.number, n.peer.c_str(),
                 WIFEXITED(status) ? WEXITSTATUS(status) : -1);
         webNodeEnded(n);
      }
#endif
   }
   for(size_t i = 0; i < nodes.size(); )
      if(nodes[i].gone && !nodes[i].busy) { nodes.erase(nodes.begin() + long(i)); dirty = true; if(selected >= int(nodes.size())) selected = int(nodes.size()) - 1; }
      else i++;
}

static std::string
quoteArgs(const std::vector<std::string>& args)
{
   std::string cmd;
   for(auto& a : args) cmd += "\"" + a + "\" ";
   return cmd;
}

/* a caller on a socket */
static bool
startNode(Node& n, intptr_t sock, bool rlogin = false, const char *extra = NULL,
          const std::vector<std::string>& more = std::vector<std::string>())
{
   std::vector<std::string> args = { pbxPath, "-N" + std::to_string(n.number),
                                     "-H" + std::to_string((long long)sock) };
   if(rlogin) args.push_back("-RLOGIN");
   if(extra) args.push_back(extra);                    /* PB-X: -PETSCII40 / -PETSCII80 */
   args.insert(args.end(), more.begin(), more.end());  /* PB-X: -PEER / -VIA / -RAWssh (relayed callers) */
   args.insert(args.end(), pbxArgs.begin(), pbxArgs.end());
   if(pbx_dbg_on())
   {
      std::string c;
      for(const std::string& a : args) { c += a; c += ' '; }
      pbx_dbg("node %d: starting %s", n.number, c.c_str());
   }

#ifdef _WIN32
   SetHandleInformation((HANDLE)sock, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
   std::string cmd = quoteArgs(args);
   STARTUPINFOA si; memset(&si, 0, sizeof si); si.cb = sizeof si;
   PROCESS_INFORMATION pi;
   BOOL ok = CreateProcessA(NULL, &cmd[0], NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
   SetHandleInformation((HANDLE)sock, HANDLE_FLAG_INHERIT, 0);
   if(!ok) return false;
   CloseHandle(pi.hThread);
   n.process = pi.hProcess;
#else
   pid_t pid = fork();
   if(pid < 0) return false;
   if(pid == 0)
   {
      int devnull = open("/dev/null", O_RDWR);   /* keep the node off the monitor's screen */
      if(devnull >= 0) { dup2(devnull, 0); dup2(devnull, 1); dup2(devnull, 2); }
      std::vector<char *> av;
      for(auto& a : args) av.push_back(&a[0]);
      av.push_back(nullptr);
      execv(pbxPath.c_str(), av.data());
      _exit(127);
   }
   n.pid = pid;
#endif
   return true;
}

static void
closeSocket(intptr_t s)
{
#ifdef _WIN32
   closesocket((SOCKET)s);
#else
   close((int)s);
#endif
}

/* PB-X: binkp answered by pbxd (FTN.INI [Mailer] AnswerCalls = Yes), as
   Mystic's MIS and Synchronet's services do: pbxd owns the port, and each
   call runs "pbxbink answer <ip>", which runs binkd (pbxbinkd -i) on the
   caller's socket (PBX_BINKD_SOCKET).  Tossing stays pbxtoss's job. */
static void mailArrived();

struct BinkpCall
{
#ifdef _WIN32
   HANDLE process = NULL;
#else
   pid_t  pid = 0;
#endif
   std::string peer;
};
static std::vector<BinkpCall> g_binkp;
static int g_binkpMax = 4;

static std::string
ftnIniPath()
{
   const char *dd = pbx_data_dir();
   std::string p = (dd ? std::string(dd) : sysDir) + "FTN.INI";
   auto there = [](const std::string& f) { FILE *x = fopen(f.c_str(), "rb"); if(x) fclose(x); return x != NULL; };
   if(there(p)) return p;
#ifndef _WIN32
   for(const char *n : { "ftn.ini", "Ftn.ini" })
   {
      std::string q = (dd ? std::string(dd) : sysDir) + n;
      if(there(q)) return q;
   }
#endif
   return sysDir + "FTN.INI";
}

/* the system folder for a program's -D: without the last \ (Windows reads
   \" at the end of a quoted argument as a quote: "-DC:\PB\" broke the
   command line) */
static std::string
sysDirArg()
{
   std::string d = sysDir;
   while(d.size() > 1 && (d.back() == '\\' || d.back() == '/')) d.pop_back();
   if(d.size() == 2 && d[1] == ':') d += '.';
   return d;
}

static std::string
pbxbinkPath()
{
   std::string d = pbxPath;
   size_t sl = d.find_last_of("/\\");
   d = sl == std::string::npos ? std::string() : d.substr(0, sl + 1);
#ifdef _WIN32
   return d + "pbxbink.exe";
#else
   return d + "pbxbink";
#endif
}

static void
reapBinkp()
{
   for(size_t i = 0; i < g_binkp.size(); )
   {
#ifdef _WIN32
      DWORD code;
      bool ended = GetExitCodeProcess(g_binkp[i].process, &code) && code != STILL_ACTIVE;
      if(ended) CloseHandle(g_binkp[i].process);
      long rc = ended ? long(code) : 0;
#else
      int status = 0;
      bool ended = waitpid(g_binkp[i].pid, &status, WNOHANG) == g_binkp[i].pid;
      long rc = ended ? (WIFEXITED(status) ? WEXITSTATUS(status) : -1) : 0;
#endif
      if(!ended) { i++; continue; }
      logLine("binkp: session with %s ended (exit code %ld)", g_binkp[i].peer.c_str(), rc);
      g_binkp.erase(g_binkp.begin() + i);
      if(rc == 0) mailArrived();                 /* PB-X: toss what came in */
   }
}

static void
startBinkp(intptr_t s, const std::string& ip)
{
   reapBinkp();
   if((int)g_binkp.size() >= g_binkpMax)
   {
      closeSocket(s);
      logLine("binkp: %s turned away (%d sessions running, FTN.INI [Mailer] MaxServers)", ip.c_str(), (int)g_binkp.size());
      return;
   }
   std::vector<std::string> args = { pbxbinkPath(), "-D" + sysDirArg(), "answer", ip };
   std::string sockStr = std::to_string((long long)s);
   BinkpCall bc;
   bc.peer = ip;
#ifdef _WIN32
   SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
   SetEnvironmentVariableA("PBX_BINKD_SOCKET", sockStr.c_str());
   std::string cmd = quoteArgs(args);
   STARTUPINFOA si; memset(&si, 0, sizeof si); si.cb = sizeof si;
   PROCESS_INFORMATION pi;
   BOOL ok = CreateProcessA(NULL, &cmd[0], NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, sysDir.c_str(), &si, &pi);
   SetEnvironmentVariableA("PBX_BINKD_SOCKET", NULL);
   SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);
   if(ok) { CloseHandle(pi.hThread); bc.process = pi.hProcess; }
#else
   pid_t pid = fork();
   if(pid == 0)
   {
      int devnull = open("/dev/null", O_RDWR);
      if(devnull >= 0) { dup2(devnull, 0); dup2(devnull, 1); dup2(devnull, 2); }
      setenv("PBX_BINKD_SOCKET", sockStr.c_str(), 1);
      if(!sysDir.empty() && chdir(sysDir.c_str())) _exit(127);
      std::vector<char *> av;
      for(auto& a : args) av.push_back(&a[0]);
      av.push_back(nullptr);
      execv(args[0].c_str(), av.data());
      _exit(127);
   }
   bool ok = pid > 0;
   if(ok) bc.pid = pid;
#endif
   closeSocket(s);                        /* the session has its own copy */
   if(!ok) { logLine("binkp: can't start %s", args[0].c_str()); return; }
   g_binkp.push_back(bc);
   logLine("binkp: call from %s", ip.c_str());
}

/* run a program on the sysop's console: in its own window on Windows (the
   monitor keeps running); on Linux the monitor's screen is handed over
   until it ends.  Returns false if it could not start. */
static bool
runLocal(const std::vector<std::string>& args, Node *node)
{
#ifdef _WIN32
   std::string cmd = quoteArgs(args);
   STARTUPINFOA si; memset(&si, 0, sizeof si); si.cb = sizeof si;
   PROCESS_INFORMATION pi;
   if(!CreateProcessA(NULL, &cmd[0], NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, sysDir.c_str(), &si, &pi))
      return false;
   CloseHandle(pi.hThread);
   if(node) node->process = pi.hProcess; else CloseHandle(pi.hProcess);
   return true;
#else
   tsw_console_close();
   std::string cmd = quoteArgs(args);
   int rc = system(cmd.c_str());
   tsw_console_open();
   dirty = true;
   if(node)                                   /* it has already ended */
   {
      node->busy = false;
      logLine("node %d: local logon ended (errorlevel %d)", node->number, WIFEXITED(rc) ? WEXITSTATUS(rc) : -1);
      return true;
   }
   return rc != -1;
#endif
}

static void
localLogon(Node& n)
{
   std::vector<std::string> args = { pbxPath, "-N" + std::to_string(n.number) };
   args.insert(args.end(), pbxArgs.begin(), pbxArgs.end());
   n.busy = true;
   n.local = true;
   n.peer = "local";
   n.service = "local";
   n.since = time(nullptr);
   logLine("node %d: local logon", n.number);
   if(!runLocal(args, &n))
   {
      n.busy = false;
      logLine("node %d: can't start %s", n.number, pbxPath.c_str());
   }
}

static void
hangUp(Node& n)
{
   if(!n.busy) return;
#ifdef _WIN32
   if(n.process) TerminateProcess(n.process, 1);
#else
   if(n.pid > 0) { kill(n.pid, SIGHUP); usleep(200000); kill(n.pid, SIGKILL); }
#endif
   logLine("node %d: %s thrown off by the sysop", n.number, n.peer.c_str());
}

/* ------------------------------------------------------------------ */
/* the screen                                                           */

static const ATTR A_BAR   = 0x1F, A_HEAD = 0x30, A_TEXT = 0x07, A_DIM = 0x08,
                  A_SEL   = 0x70, A_BUSY = 0x0E, A_FREE = 0x02, A_LOG = 0x07,
                  A_BOX   = 0x09, A_KEY  = 0x0F;

static void
put(int x, int y, ATTR a, const std::string& s, int width = 0)
{
   std::string t = s;
   if(width > 0) { if((int)t.size() > width) t.resize(width); else t.append(width - t.size(), ' '); }
   tsw_maputs(x, y, a, t.c_str());
}

static std::string
fmtTime(time_t secs)
{
   char b[40];
   long s = long(secs);
   snprintf(b, sizeof b, "%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
   return b;
}

/* PB-X: the monitor's second page: our addresses outside and inside */
static void
drawNetwork(int W, int H)
{
   std::vector<std::pair<ATTR, std::string>> l;
   auto add = [&](ATTR a, const std::string& s) { l.push_back({ a, s }); };
   WanState w = wan_state();
   add(A_HEAD, " WAN addresses (what the internet sees)");
   if(w.minutes < 1) add(A_DIM, "   Not asked for: switched off in pbxcfg, PB-X Settings, Networks, WAN addresses");
   else
   {
      const std::string none = w.checked ? "none" : "looking...";
      add(w.ip4.empty() ? A_DIM : A_BUSY, "   IPv4   " + (w.ip4.empty() ? none + (w.err4.empty() ? "" : "   (" + w.err4 + ")") : w.ip4));
      add(w.ip6.empty() ? A_DIM : A_BUSY, "   IPv6   " + (w.ip6.empty() ? none + (w.err6.empty() ? "" : "   (" + w.err6 + ")") : w.ip6));
      char t[40] = "";
      if(w.checked) strftime(t, sizeof t, "%H:%M:%S", localtime(&w.checked));
      add(A_DIM, w.busy ? "   Checking now..." : "   Checked at " + std::string(t) + ", again every " + std::to_string(w.minutes) + " minutes");
   }
   add(A_TEXT, "");
   add(A_HEAD, " Internal network addresses (this computer)");
   static std::vector<NetAddress> v;
   static time_t read = 0;
   if(time(nullptr) - read >= 5) { v = net_addresses(); read = time(nullptr); }
   std::string last;
   for(const NetAddress& a : v)
   {
      if(a.adapter != last) { add(A_TEXT, "   " + a.adapter); last = a.adapter; }
      std::string s = std::string(a.v6 ? "      IPv6   " : "      IPv4   ") + a.ip;
      if(s.size() < 54) s.resize(54, ' ');
      add(a.local || a.temporary ? A_DIM : A_FREE, s + (a.local ? " this network only" : a.temporary ? " temporary, changes" : ""));
   }
   if(v.empty()) add(A_DIM, "   No network adapter is connected");

   const int rows = std::max(1, H - 4);
   netTop = std::max(0, std::min(netTop, int(l.size()) - rows));
   for(int i = 0; i < rows && netTop + i < int(l.size()); i++) put(1, 4 + i, l[netTop + i].first, l[netTop + i].second, W);
}

static void
draw()
{
   int W = tsw_hsize, H = tsw_vsize;
   time_t now = time(nullptr);
   char clk[32];
   strftime(clk, sizeof clk, "%a %d %b %Y  %H:%M:%S", localtime(&now));

   tsw_fillrect(1, 1, W, H, ' ', A_TEXT);

   /* title */
   tsw_fillrect(1, 1, W, 1, ' ', A_BAR);
   put(2, 1, A_BAR, "PB-X System Monitor " PBXD_VERSION);
   put(W - (int)strlen(clk), 1, A_BAR, clk);

   /* services */
   std::string svc;
   for(auto& s : services)
      svc += s.name + (s.enabled ? " :" + std::to_string(s.port) + ((s.sock >= 0 || s.sock6 >= 0) ? " listening" : " NOT LISTENING")
                                 : std::string(" off")) + "   ";
   char calls[48];
   snprintf(calls, sizeof calls, "Calls since start: %ld", callsToday);
   put(2, 2, A_TEXT, svc, W - (int)strlen(calls) - 4);
   put(W - (int)strlen(calls), 2, A_DIM, calls);

   if(netPage)
   {
      drawNetwork(W, H);
      tsw_fillrect(1, H, W, H, ' ', A_HEAD);
      put(1, H, A_HEAD, " \x18\x19 Scroll   U Check the WAN addresses now   Tab Back to the nodes");
      if(tsw_refresh) tsw_refresh();
      dirty = false;
      return;
   }

   /* node table */
   int top = 4;
   tsw_fillrect(1, top - 1, W, top - 1, ' ', A_HEAD);
   put(1, top - 1, A_HEAD, " Node  User                      Status                From              Time");
   int rows = int(nodes.size());
   int maxRows = H - 12;                      /* leave room for the log */
   if(maxRows < 4) maxRows = 4;
   int first = selected >= maxRows ? selected - maxRows + 1 : 0;
   for(int i = 0; i < maxRows && first + i < rows; i++)
   {
      Node& n = nodes[first + i];
      OnlineRec r;
      if(n.busy) readOnline(n.number, r); else memset(&r, 0, sizeof r);
      int y = top + i;
      bool sel = first + i == selected;
      ATTR a = sel ? A_SEL : (n.busy ? A_BUSY : A_FREE);
      char num[8]; snprintf(num, sizeof num, " %3d  ", n.number);
      std::string who = n.busy ? (r.name[0] ? r.name : "-") : "";
      std::string from = n.busy ? n.peer : "";
      std::string tm = n.busy ? fmtTime(now - n.since) : "";
      tsw_fillrect(1, y, W, y, ' ', a);
      put(1, y, a, num);
      put(7, y, a, who, 25);
      put(33, y, a, statusText(n, r), 21);
      put(55, y, a, from, 17);
      put(73, y, a, tm, W - 72);
   }

   /* log */
   int logTop = top + std::min(rows, maxRows) + 1;
   tsw_fillrect(1, logTop, W, logTop, (char)0xC4, A_BOX);
   logRows = std::max(1, H - 1 - logTop);
   const int newest = std::max(0, int(logLines.size()) - logRows);
   if(logAt >= newest) logAt = -1;                         /* at the end: follow it again */
   int startLine = logAt < 0 ? newest : logAt;
   {
      std::string t = " Log ";
      if(logFocus)
         t += " " + std::to_string(logLines.empty() ? 0 : startLine + 1) + "-" + std::to_string(std::min(startLine + logRows, int(logLines.size()))) +
              " of " + std::to_string(logLines.size()) + " ";
      put(3, logTop, logFocus ? A_SEL : A_BOX, t);
   }
   for(int i = 0; i < logRows && startLine + i < (int)logLines.size(); i++)
      put(2, logTop + 1 + i, A_LOG, logLines[startLine + i], W - 2);

   /* keys */
   tsw_fillrect(1, H, W, H, ' ', A_HEAD);
   put(1, H, A_HEAD, logFocus ? " \x18\x19 PgUp PgDn  Scroll   Home Oldest   End Newest   Tab Network"
                              : " \x18\x19 Select  Tab Log  N Network  L Local  K Kick  C Configure  R Restart  Q Quit");
   (void)A_KEY;

   if(tsw_refresh) tsw_refresh();
   dirty = false;
}

static bool
confirm(const char *question)
{
   int W = tsw_hsize, H = tsw_vsize;
   int len = int(strlen(question)) + 12;
   int x1 = (W - len) / 2, y = H / 2;
   tsw_fillrect(x1, y - 1, x1 + len, y + 1, ' ', 0x4F);
   put(x1 + 2, y, 0x4F, std::string(question) + " (Y/N)");
   if(tsw_refresh) tsw_refresh();
   for(;;)
   {
      KEY k = KB.get();
      if(k == 'y' || k == 'Y') { dirty = true; return true; }
      if(k == 'n' || k == 'N' || k == KEY_ESC) { dirty = true; return false; }
   }
}

/* PB-X: R = restart pbxd (sysop 2026-12-23) */
static bool g_restart = false;
#ifdef _WIN32
static HANDLE g_serviceJob = NULL;   /* pbxweb and pbxftp (helperStart) */
#endif

/* a key on the monitor; returns false to quit */
static bool
handleKey(KEY k)
{
   dirty = true;
   int count = int(nodes.size());
   /* nodes -> log -> network -> nodes */
   if(k == KEY_ESC && (logFocus || netPage)) { logFocus = netPage = false; logAt = -1; return true; }
   if(k == KEY_TAB || k == KEY_STAB)
   {
      int at = netPage ? 2 : logFocus ? 1 : 0;
      at = (at + (k == KEY_TAB ? 1 : 2)) % 3;
      logFocus = at == 1; netPage = at == 2;
      logAt = -1; netTop = 0;
      return true;
   }
   if(netPage)
      switch(k)
      {
         case KEY_UP: case KEY_PGUP: netTop = std::max(0, netTop - (k == KEY_UP ? 1 : 10)); return true;
         case KEY_DN: case KEY_PGDN: netTop += k == KEY_DN ? 1 : 10; return true;     /* drawNetwork stops it at the end */
         default:
            if(toupper(k & 0xFF) == 'U') { wan_check_now(); return true; }
            if(toupper(k & 0xFF) == 'K' || toupper(k & 0xFF) == 'L') return true;     /* no node to be seen here */
      }
   if(logFocus)
   {
      const int newest = std::max(0, int(logLines.size()) - logRows);
      int at = logAt < 0 ? newest : logAt;
      switch(k)
      {
         case KEY_UP:   at--;                         break;
         case KEY_DN:   at++;                         break;
         case KEY_PGUP: at -= std::max(1, logRows - 1); break;
         case KEY_PGDN: at += std::max(1, logRows - 1); break;
         case KEY_HOME: at = 0;                       break;
         case KEY_END:  at = newest;                  break;
         default:       at = -2;                      break;     /* L, K, C, R, Q as always */
      }
      if(at != -2 || k == KEY_UP || k == KEY_PGUP)
      {
         at = std::max(0, at);
         logAt = at >= newest ? -1 : at;
         return true;
      }
   }
   switch(k)
   {
      case KEY_UP:   if(selected > 0) selected--;          return true;
      case KEY_DN:   if(selected < count - 1) selected++;  return true;
      case KEY_HOME: selected = 0;                         return true;
      case KEY_END:  selected = count - 1;                 return true;
   }
   switch(toupper(k & 0xFF))
   {
      case 'L':
      {
         Node *n = &nodes[selected];
         if(n->busy)                                    /* use the first free node */
         {
            n = nullptr;
            for(Node& m : nodes) if(!m.busy) { n = &m; break; }
         }
         if(!n) logLine("no free node for a local logon");
         else   localLogon(*n);
         return true;
      }
      case 'K':
         if(nodes[selected].busy &&
            confirm(("Throw node " + std::to_string(nodes[selected].number) + " off?").c_str()))
            hangUp(nodes[selected]);
         return true;
      case 'N': netPage = true; logFocus = false; netTop = 0; return true;
      case 'C':
         if(!runLocal({ cfgPath }, nullptr)) logLine("can't start %s", cfgPath.c_str());
         return true;
      case 'R':
      {
         bool anyone = false;
         for(Node& n : nodes) if(n.busy) anyone = true;
         if(!confirm(anyone ? "Callers are on - they will be cut off. Restart pbxd?" : "Restart pbxd?")) return true;
         for(Node& n : nodes) if(n.busy) hangUp(n);
         g_restart = true;
         return false;
      }
      case 'Q':
      case 0x1B:
      {
         bool anyone = false;
         for(Node& n : nodes) if(n.busy) anyone = true;
         return !confirm(anyone ? "Callers are on - quit the server anyway?" : "Quit the server?");
      }
   }
   return true;
}

/* ------------------------------------------------------------------ */
/* listening                                                            */

/* PB-X: one listener per address family.  IPv4 callers get real IPv4
   sockets (not IPv4-mapped IPv6 ones): DOSBox's socket inheritance and
   other door tools that hand the socket on only understand IPv4 sockets. */
static intptr_t
listenOn(int port, bool v6, bool& inUse)
{
   intptr_t ls = (intptr_t)socket(v6 ? AF_INET6 : AF_INET, SOCK_STREAM, 0);
   if(ls < 0) return -1;
   int one = 1;
#ifdef _WIN32
   /* PB-X: on Windows SO_REUSEADDR lets a second program listen on a port
      that is already in use.  SO_EXCLUSIVEADDRUSE makes the second bind
      fail, so a second pbxd says "can't listen" */
   setsockopt((SOCKET)ls, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);
#else
   setsockopt((int)ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
#endif
   if(v6) setsockopt((int)ls, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&one, sizeof one);
#ifdef _WIN32
   SetHandleInformation((HANDLE)ls, HANDLE_FLAG_INHERIT, 0);
#else
   fcntl((int)ls, F_SETFD, FD_CLOEXEC);          /* a node that has it too would keep the port when pbxd lets it go */
#endif
   int r;
   if(v6)
   {
      struct sockaddr_in6 a; memset(&a, 0, sizeof a);
      a.sin6_family = AF_INET6; a.sin6_port = htons((unsigned short)port); a.sin6_addr = in6addr_any;
      r = bind((int)ls, (struct sockaddr *)&a, sizeof a);
   }
   else
   {
      struct sockaddr_in a; memset(&a, 0, sizeof a);
      a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = INADDR_ANY;
      r = bind((int)ls, (struct sockaddr *)&a, sizeof a);
   }
   if(r != 0 || listen((int)ls, 16) != 0)
   {
#ifdef _WIN32
      const int e = WSAGetLastError();
      inUse = inUse || e == WSAEADDRINUSE || e == WSAEACCES;       /* (another program's exclusive port: "access denied") */
#else
      inUse = inUse || errno == EADDRINUSE || errno == EACCES;
#endif
      closeSocket(ls);
      return -1;
   }
   return ls;
}

static void
listenService(Service& svc)
{
   bool inUse = false;
   svc.sock  = listenOn(svc.port, false, inUse);
   svc.sock6 = listenOn(svc.port, true, inUse);        /* no IPv6 on this machine: IPv4 only */
   svc.part  = inUse && svc.listening();
}

/* ------------------------------------------------------------------ */
/* PB-X (task 18): the certificate - the mail server's ([Email] CertFile /
   KeyFile) unless [Certificate] names others; fetched / renewed from Let's
   Encrypt with ssacme.py (from ssweb) when [Certificate] Domain is set. */

static std::string hostPathOf(const std::string& p)
{
   if(p.empty()) return p;
   char h[1024];
   pbx_host_path(p.c_str(), h, sizeof h);
   return h;
}

static std::string withSlash(std::string d)
{
#ifdef _WIN32
   if(!d.empty() && d.back() != '\\' && d.back() != '/') d += '\\';
#else
   if(!d.empty() && d.back() != '/') d += '/';
#endif
   return d;
}

static std::string dataDirOr()
{
   const char *dd = pbx_data_dir();
   return dd ? std::string(dd) : sysDir;
}

static bool fileThere(const std::string& p) { FILE *f = fopen(p.c_str(), "rb"); if(f) fclose(f); return f != nullptr; }
static std::string certFolder(const PbxSettings& st);

static void certFiles(const PbxSettings& st, std::string& cert, std::string& key)
{
   cert = st.get("Certificate", "CertFile");
   key  = st.get("Certificate", "KeyFile");
   if(cert.empty()) cert = st.get("Email", "CertFile");
   if(key.empty())  key  = st.get("Email", "KeyFile");
   cert = hostPathOf(cert);
   key  = hostPathOf(key);
   if(cert.empty() && key.empty())
   {
      /* none named: the pair in the certificate folder, where ssacme.py puts it */
      std::string d = certFolder(st);
      if(fileThere(d + "fullchain.pem") && fileThere(d + "domain.key")) { cert = d + "fullchain.pem"; key = d + "domain.key"; }
   }
}

static std::string certFolder(const PbxSettings& st)
{
   std::string f = st.get("Certificate", "Folder");
   return withSlash(f.empty() ? dataDirOr() + "CERTS" : hostPathOf(f));
}

static std::string certChallengeDir(const PbxSettings& st)
{
   return withSlash(certFolder(st) + "acme");
}

#ifdef _WIN32
static HANDLE g_certProc = NULL;
#else
static pid_t  g_certProc = 0;
#endif
static time_t g_certLastCheck = 0;

static bool copyFile(const std::string& from, const std::string& to)
{
   FILE *a = fopen(from.c_str(), "rb");
   if(!a) return false;
   FILE *b = fopen(to.c_str(), "wb");
   if(!b) { fclose(a); return false; }
   char buf[8192]; size_t n;
   while((n = fread(buf, 1, sizeof buf, a)) > 0) fwrite(buf, 1, n, b);
   fclose(a); fclose(b);
   return true;
}

/* the fetch has ended: put the new files in place and load them */
static void certFetched(long rc)
{
   PbxSettings st;
   st.load(sysDir.c_str());
   if(rc != 0) { logLine("certificate: Let's Encrypt request FAILED (exit code %ld) - see the lines above", rc); return; }
   std::string cert, key, dir = certFolder(st);
   certFiles(st, cert, key);
   std::string newCert = dir + "fullchain.pem", newKey = dir + "domain.key";
   if(cert.empty() || key.empty()) { cert = newCert; key = newKey; }
   else
   {
      copyFile(cert, cert + ".old");
      copyFile(key, key + ".old");
      if(!copyFile(newCert, cert) || !copyFile(newKey, key))
      { logLine("certificate: can't copy the new one to %s / %s", cert.c_str(), key.c_str()); return; }
   }
   std::string why;
   if(sec_tls_load(cert, key, why))
      logLine("certificate: new one in use, %d days left", sec_cert_days_left());
   else logLine("certificate: the new one doesn't load: %s", why.c_str());
}

/* once a minute: fetch running? due? asked for (DATA\CERTNOW.FLG)? */
static void checkCertificate()
{
#ifdef _WIN32
   if(g_certProc)
   {
      DWORD code;
      if(!GetExitCodeProcess(g_certProc, &code) || code == STILL_ACTIVE) return;
      CloseHandle(g_certProc); g_certProc = NULL;
      certFetched(long(code));
      return;
   }
#else
   if(g_certProc)
   {
      int status = 0;
      if(waitpid(g_certProc, &status, WNOHANG) != g_certProc) return;
      g_certProc = 0;
      certFetched(WIFEXITED(status) ? WEXITSTATUS(status) : -1);
      return;
   }
#endif
   time_t now = time(nullptr);
   if(now - g_certLastCheck < 60) return;
   g_certLastCheck = now;
   PbxSettings st;
   st.load(sysDir.c_str());
   std::string domain = st.get("Certificate", "Domain");
   std::string flag = dataDirOr() + "CERTNOW.FLG";
   FILE *ff = fopen(flag.c_str(), "rb");
   bool asked = ff != nullptr;
   if(ff) { fclose(ff); remove(flag.c_str()); }
   if(domain.empty()) { if(asked) logLine("certificate: no Domain in PBX.INI [Certificate] - nothing fetched"); return; }
   int renew = atoi(st.get("Certificate", "RenewDaysLeft", "30").c_str());
   int left = sec_cert_days_left();
   if(left < 0)
   {
      std::string c, k, why;
      certFiles(st, c, k);
      if(!c.empty() && !k.empty() && sec_tls_load(c, k, why)) left = sec_cert_days_left();
   }
   static time_t lastTry = 0;
   bool due = left < 0 || left < renew;
   if(!asked && (!due || now - lastTry < 12 * 3600)) return;     /* a failed try waits 12 hours */
   lastTry = now;
   std::string script = st.get("Certificate", "AcmeScript");
   script = script.empty() ? sysDir + "ssacme.py" : hostPathOf(script);
   size_t cut = script.find_last_of("/\\");
   std::string sdir = cut == std::string::npos ? "." : script.substr(0, cut);
   std::string mod = cut == std::string::npos ? script : script.substr(cut + 1);
   if(mod.size() > 3 && mod.compare(mod.size() - 3, 3, ".py") == 0) mod.resize(mod.size() - 3);
#ifdef _WIN32
   std::string py = st.get("Certificate", "Python", "python");
#else
   std::string py = st.get("Certificate", "Python", "python3");
#endif
   std::string staging = st.get("Certificate", "Staging", "No");
   bool stg = !staging.empty() && strchr("YyTt1", staging[0]);
   std::string dir = certFolder(st), acme = certChallengeDir(st);
   std::string email = st.get("Certificate", "Email");
   std::string code = "import sys; sys.path.insert(0, r'" + sdir + "'); import " + mod + " as a; "
                      "a.get_certificate(r'" + domain + "', r'" + email + "', r'" + acme + "', r'" + dir + "', " +
                      (stg ? "True" : "False") + ")";
   logLine("certificate: asking Let's Encrypt for %s (%s)", domain.c_str(),
           asked ? "asked for in pbxcfg" : left < 0 ? "none yet" : (std::to_string(left) + " days left").c_str());
#ifdef _WIN32
   std::string line = "cmd.exe /C \"" + py + " -c \"" + code + "\" >> \"" + dir + "acme.log\" 2>&1\"";
   CreateDirectoryA(dir.c_str(), NULL);
   CreateDirectoryA(acme.c_str(), NULL);
   STARTUPINFOA si; PROCESS_INFORMATION pi;
   memset(&si, 0, sizeof si); si.cb = sizeof si;
   if(CreateProcessA(NULL, &line[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, sysDir.c_str(), &si, &pi))
   { CloseHandle(pi.hThread); g_certProc = pi.hProcess; }
   else logLine("certificate: can't run %s", py.c_str());
#else
   mkdir(dir.c_str(), 0755);
   mkdir(acme.c_str(), 0755);
   pid_t p = fork();
   if(p == 0)
   {
      std::string logf = dir + "acme.log";
      FILE *lf = freopen(logf.c_str(), "a", stdout);
      (void)lf;
      dup2(1, 2);
      execlp(py.c_str(), py.c_str(), "-c", code.c_str(), (char *)NULL);
      _exit(127);
   }
   if(p > 0) g_certProc = p;
   else logLine("certificate: can't run %s", py.c_str());
#endif
}

struct Waiting { std::string service, host, shown; };
static std::map<int, Waiting> g_waiting;          /* encryption being set up, by sec_start_relay's number */

/* ---- PB-X: the web server ([Web], docs/WEB.md) ---------------------- */
static std::string g_webNodeDir;                  /* NODE<n>.TXT with a web caller's address */
static int         g_webPort = 0;                 /* pbxweb's, on 127.0.0.1 */
static std::string g_webKey;

static bool
webTrusted(const std::string& addr)
{
   PbxSettings st;
   st.load(sysDir.c_str());
   PbxAccess acc;
   const char *dd = pbx_data_dir();
   acc.load(dd ? std::string(dd) : sysDir, st);
   std::string why, cc;
   return acc.check(addr, why, cc) && why == "allow list";
}

static void
webNodeEnded(Node& n)
{
   if(!n.web) return;
   if(!n.webIn) web_failed(n.webAddr, n.webTrusted, "terminal sessions without a login");
   if(!g_webNodeDir.empty()) remove((g_webNodeDir + "node" + std::to_string(n.number) + ".txt").c_str());
   n.web = 0;
}

/* a name on the node: the web caller is logged in */
static void
webTick()
{
   for(Node& n : nodes)
      if(n.busy && n.web && !n.webIn)
      {
         OnlineRec r;
         if(!readOnline(n.number, r) || !r.name[0] || r.status == -2) continue;
         n.webIn = true;
         web_logged_in(n.web);
         logLine("node %d: web caller %s logged in as %s", n.number, n.webAddr.c_str(), r.name);
      }
}

static void
answer(Service& svc, intptr_t ls)
{
   struct sockaddr_storage peer;
   socklen_t plen = sizeof peer;
   intptr_t s = (intptr_t)accept((int)ls, (struct sockaddr *)&peer, &plen);
   if(s < 0) return;

   char host[64] = "?";
   if(peer.ss_family == AF_INET)
      inet_ntop(AF_INET, &((struct sockaddr_in *)&peer)->sin_addr, host, sizeof host);
   else
      inet_ntop(AF_INET6, &((struct sockaddr_in6 *)&peer)->sin6_addr, host, sizeof host);
   std::string h = host;
   if(h.compare(0, 7, "::ffff:") == 0) h = h.substr(7);          /* IPv4 caller on the v6 socket */
   const std::string hostOnly = h;                                /* before " (country)" is added */

   /* PB-X: port 80 only answers Let's Encrypt (no allow/deny lists: its
      checks come from addresses all over the world) */
   if(svc.name == "http")
   {
      PbxSettings st;
      st.load(sysDir.c_str());
      sec_start_http(s, certChallengeDir(st), hostOnly);
      return;
   }

   /* PB-X: allow/deny lists and country blocking (re-read for each call,
      so edits to the lists work without restarting pbxd) */
   {
      PbxSettings st;
      st.load(sysDir.c_str());
      PbxAccess acc;
      const char *dd = pbx_data_dir();
      acc.load(dd ? std::string(dd) : sysDir, st);
      std::string why, cc;
      if(!acc.check(h, why, cc))
      {
         if(!acc.blockedMessage.empty() && svc.name != "binkp" && svc.name.compare(0, 3, "web") != 0)
         {
            std::string m = "\r\n" + acc.blockedMessage + "\r\n";
            send((int)s, m.c_str(), (int)m.size(), 0);
         }
         closeSocket(s);
         logLine("%s: %s blocked (%s)", svc.name.c_str(), h.c_str(), why.c_str());
         return;
      }

      /* PB-X: flood ban - more than FloodCalls calls from one address in
         FloodSeconds seconds puts it in DENYLIST.TXT (off when 0) */
      int floodCalls = atoi(st.get("Access", "FloodCalls", "0").c_str());
      int floodSecs  = atoi(st.get("Access", "FloodSeconds", "60").c_str());
      const bool webPort = svc.name == "web" || svc.name == "web-tls";
      if(webPort)                        /* a page is many connections: the web server has its own limits */
      {
         web_start(s, svc.name == "web-tls", hostOnly, why == "allow list");
         svc.calls++;
         return;
      }
      const bool ownPc = hostOnly.compare(0, 4, "127.") == 0 || hostOnly == "::1";      /* this computer (dial-up callers come from here): never banned */
      if(floodCalls > 0 && why != "allow list" && !ownPc)
      {
         static std::map<std::string, std::deque<time_t>> recent;
         time_t now = time(nullptr);
         const std::string group = pbx_ip_group(h);                 /* an IPv6 caller: his /64 */
         std::deque<time_t>& q = recent[group];
         q.push_back(now);
         while(!q.empty() && now - q.front() > floodSecs) q.pop_front();
         if((int)q.size() > floodCalls)
         {
            std::string list = (dd ? std::string(dd) : sysDir) + "DENYLIST.TXT";
            FILE *f = fopen(list.c_str(), "at");
            if(f)
            {
               char stamp[32];
               strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M", localtime(&now));
               fprintf(f, "%s ; PB-X flood ban %s (%d calls in %d s)\n", group.c_str(), stamp, (int)q.size(), floodSecs);
               fclose(f);
            }
            recent.erase(group);
            if(!acc.blockedMessage.empty() && svc.name != "binkp")
            {
               std::string m = "\r\n" + acc.blockedMessage + "\r\n";
               send((int)s, m.c_str(), (int)m.size(), 0);
            }
            closeSocket(s);
            logLine("%s: %s banned (too many calls) and added to DENYLIST.TXT", svc.name.c_str(), h.c_str());
            return;
         }
      }
      if(!cc.empty()) h += " (" + cc + ")";
   }

   if(svc.name == "binkp") { startBinkp(s, hostOnly); return; }

   /* PB-X: SSH / telnet over TLS / WebSocket: a thread does the encryption;
      the node is started when that is set up (startReady) */
   SecKind sk = svc.name == "ssh" ? SEC_SSH : svc.name == "telnet-tls" ? SEC_TLS :
                svc.name == "websocket" ? SEC_WS : svc.name == "websocket-tls" ? SEC_WSS : SecKind(0);
   if(sk)
   {
      int id = sec_start_relay(sk, s, hostOnly);
      if(!id) { closeSocket(s); logLine("%s: %s turned away, too many connections being set up", svc.name.c_str(), h.c_str()); return; }
      g_waiting[id] = { svc.name, hostOnly, h };
      return;
   }
   Node *free = nullptr;
   for(Node& n : nodes) if(!n.busy) { free = &n; break; }
   if(!free)
   {
      const char *msg = "\r\nAll nodes are busy - please call back later.\r\n";
      send((int)s, msg, (int)strlen(msg), 0);
      closeSocket(s);
      logLine("%s: %s turned away, all nodes busy", svc.name.c_str(), h.c_str());
      return;
   }
   if(!startNode(*free, s, svc.name == "rlogin",
                 svc.name == "petscii40" ? "-PETSCII40" : svc.name == "petscii80" ? "-PETSCII80" : NULL))
   {
      logLine("node %d: can't start %s", free->number, pbxPath.c_str());
      closeSocket(s);
      return;
   }
   free->busy = true;
   free->local = false;
   free->peer = h;
   free->service = svc.name;
   free->since = time(nullptr);
   svc.calls++;
   callsToday++;
   logLine("node %d: %s caller from %s", free->number, svc.name.c_str(), h.c_str());
   closeSocket(s);                        /* the node has its own copy */
}

/* callers whose encryption is set up: a node for each, joined to the thread
   by a local socket pair */
static void
startReady()
{
   std::vector<std::pair<int, std::string>> ready = sec_take_ready();
   for(auto& r : ready)
   {
      auto it = g_waiting.find(r.first);
      int webCols = 0, webRows = 0;
      bool web = it == g_waiting.end() && web_caller(r.first, webCols, webRows);
      if(it == g_waiting.end() && !web) { sec_give_node(r.first, -1); continue; }
      Waiting w;
      if(web)
      {
         w = { "web", r.second, r.second };
      }
      else { w = it->second; g_waiting.erase(it); }
      Service off, *found = &off;               /* off: taken out of the settings while this caller was being connected */
      off.name = w.service;
      for(Service& x : services) if(x.name == w.service) found = &x;
      Service& svc = *found;
      Node *free = nullptr;
      for(Node& n : nodes) if(!n.busy) { free = &n; break; }
      intptr_t relayEnd = -1, nodeEnd = -1;
      if(!free) { sec_give_node(r.first, -1); logLine("%s: %s turned away, all nodes busy", svc.name.c_str(), w.shown.c_str()); continue; }
      if(!sec_make_pair(relayEnd, nodeEnd)) { sec_give_node(r.first, -1); logLine("%s: can't make a local connection for %s", svc.name.c_str(), w.host.c_str()); continue; }
      std::vector<std::string> more = { std::string("-PEER") + w.host };
      std::string sizeFile;
      if(web) more.push_back("-RAWweb:" + std::to_string(webCols) + ":" + std::to_string(webRows));
      else if(svc.name == "ssh")
      {
         int c = 0, l = 0;
         sec_size(r.first, c, l);
         more.push_back("-RAWssh:" + std::to_string(c) + ":" + std::to_string(l));
         sizeFile = sysDir + "NODE" + std::to_string(free->number) + "/" PBX_WINDOW_FILE;
         remove(sizeFile.c_str());                                /* the last caller's */
      }
      else more.push_back("-VIA" + svc.name);
      bool ok = startNode(*free, nodeEnd, false, NULL, more);
      closeSocket(nodeEnd);                  /* the node has its own copy */
      if(!ok) { closeSocket(relayEnd); sec_give_node(r.first, -1); logLine("node %d: can't start %s", free->number, pbxPath.c_str()); continue; }
      sec_give_node(r.first, relayEnd, sizeFile);
      free->busy = true;
      free->local = false;
      free->peer = w.shown;
      free->service = web ? "web" : svc.name;
      free->since = time(nullptr);
      free->web = web ? r.first : 0;
      if(web)
      {
         free->webIn = false; free->webAddr = w.host; free->webTrusted = webTrusted(w.host);
         if(!g_webNodeDir.empty())
            if(FILE *f = fopen((g_webNodeDir + "node" + std::to_string(free->number) + ".txt").c_str(), "wb")) { fprintf(f, "%s\r\n", w.host.c_str()); fclose(f); }
      }
      else svc.calls++;
      callsToday++;
      logLine("node %d: %s caller from %s", free->number, web ? "web" : svc.name.c_str(), w.shown.c_str());
   }
   if(g_waiting.size() > 200) g_waiting.erase(g_waiting.begin());      /* setups that failed */
}

/* ------------------------------------------------------------------ */

/* PB-X: helper programs pbxd keeps running while it runs (PBX.INI
   [Services] Run = <command>), e.g. PPESERVER for PCBoard PPE games.
   Each is started once, in the system folder, with no window; pbxd
   stops them when it ends. */
#ifdef _WIN32
typedef HANDLE Proc;
#else
typedef pid_t  Proc;
#endif
struct KeptRunning
{
   std::string cmd;
   Proc        proc = 0;
#ifdef _WIN32
   HANDLE      job = NULL;          /* the program and all it starts */
#endif
};
static std::vector<KeptRunning> g_services;

/* "--port N" / "-port N" / "--port=N" in a service's command line, else 0 */
static int
servicePort(const std::string& cmd)
{
   std::string low = cmd;
   for(char& c : low) c = char(tolower((unsigned char)c));
   size_t at = low.find("-port");
   if(at == std::string::npos) return 0;
   at += 5;
   while(at < low.size() && (low[at] == ' ' || low[at] == '=' || low[at] == ':')) at++;
   return atoi(low.c_str() + at);
}

/* is something already listening on 127.0.0.1:port? */
static bool
portInUse(int port)
{
   if(port <= 0 || port > 65535) return false;
   intptr_t s = (intptr_t)socket(AF_INET, SOCK_STREAM, 0);
   if(s < 0) return false;
   sockaddr_in a; memset(&a, 0, sizeof a);
   a.sin_family = AF_INET;
   a.sin_port = htons((unsigned short)port);
   a.sin_addr.s_addr = htonl(0x7F000001);
   bool used = connect((int)s, (sockaddr *)&a, sizeof a) == 0;
   closeSocket(s);
   return used;
}

/* a service that has ended: say so in the log (once) */
static void
watchServices()
{
   for(size_t i = 0; i < g_services.size(); )
   {
#ifdef _WIN32
      DWORD code;
      bool ended = GetExitCodeProcess(g_services[i].proc, &code) && code != STILL_ACTIVE;
      if(ended) { CloseHandle(g_services[i].proc); if(g_services[i].job) CloseHandle(g_services[i].job); }
      long rc = ended ? long(code) : 0;
#else
      int status = 0;
      bool ended = waitpid(g_services[i].proc, &status, WNOHANG) == g_services[i].proc;
      long rc = ended ? (WIFEXITED(status) ? WEXITSTATUS(status) : -1) : 0;
#endif
      if(!ended) { i++; continue; }
      const std::string cmd = g_services[i].cmd;
      int port = servicePort(cmd);
      if(port && portInUse(port))
         logLine("SERVICE ENDED (exit code %ld): %s - port %d is in use by another program (an old copy still running?)",
                 rc, cmd.c_str(), port);
      else
         logLine("SERVICE ENDED (exit code %ld): %s", rc, cmd.c_str());
      g_services.erase(g_services.begin() + i);
   }
}

/* PB-X: pbxweb makes the web pages, pbxftp is the FTP server: started here,
   started again when they end */
struct Helper
{
   const char *prog;                            /* pbxweb, pbxftp */
   const char *what;                            /* web, ftp: for the log */
   bool        on;
   Proc        proc;
   time_t      start;
   int         tries;
   long        lastEnd;                         /* the exit code that was logged last */
};
static Helper g_webHelper = { "pbxweb", "web", false, 0, 0, 0, 0 };
static Helper g_ftpHelper = { "pbxftp", "ftp", false, 0, 0, 0, 0 };

static void
helperStart(Helper& h)
{
   std::string exe = pbxPath.substr(0, pbxPath.find_last_of("/\\") + 1);
   std::vector<std::string> args = { "-D" + sysDirArg() };
   const bool web = &h == &g_webHelper;
   if(web) args.push_back("-P" + std::to_string(g_webPort));
   h.start = time(nullptr);
#ifdef _WIN32
   if(!g_serviceJob)
   {
      g_serviceJob = CreateJobObjectA(NULL, NULL);
      if(g_serviceJob)
      {
         JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
         memset(&li, 0, sizeof li);
         li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
         SetInformationJobObject(g_serviceJob, JobObjectExtendedLimitInformation, &li, sizeof li);
      }
   }
   args.insert(args.begin(), exe + h.prog + ".exe");
   std::string line = quoteArgs(args);
   STARTUPINFOA si; PROCESS_INFORMATION pi;
   memset(&si, 0, sizeof si); si.cb = sizeof si;
   if(web) SetEnvironmentVariableA("PBXWEB_KEY", g_webKey.c_str());          /* only for pbxweb, not for nodes and doors */
   BOOL ok = CreateProcessA(NULL, &line[0], NULL, NULL, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, sysDir.empty() ? NULL : sysDir.c_str(), &si, &pi);
   if(web) SetEnvironmentVariableA("PBXWEB_KEY", NULL);
   if(!ok) { if(!h.tries || h.lastEnd != -2) logLine("%s: can't start %s%s.exe", h.what, exe.c_str(), h.prog); h.lastEnd = -2; return; }
   if(g_serviceJob) AssignProcessToJobObject(g_serviceJob, pi.hProcess);
   ResumeThread(pi.hThread);
   CloseHandle(pi.hThread);
   h.proc = pi.hProcess;
#else
   std::string prog = exe + h.prog;
   if(access(prog.c_str(), X_OK)) prog = exe + "../web/" + h.prog;       /* a build folder */
   pid_t pid = fork();
   if(pid == 0)
   {
      if(web) setenv("PBXWEB_KEY", g_webKey.c_str(), 1);
      int nul = open("/dev/null", O_RDWR);
      if(nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
      execl(prog.c_str(), prog.c_str(), args[0].c_str(), args.size() > 1 ? args[1].c_str() : (char *)NULL, (char *)NULL);
      _exit(127);
   }
   if(pid > 0) h.proc = pid;
#endif
}

static void
helperCheck(Helper& h)
{
   if(!h.on) return;
   if(h.proc)
   {
      long rc = 0;
#ifdef _WIN32
      if(WaitForSingleObject(h.proc, 0) != WAIT_OBJECT_0) { if(time(nullptr) - h.start > 60) { h.tries = 0; h.lastEnd = 0; } return; }
      DWORD code = 0;
      GetExitCodeProcess(h.proc, &code);
      rc = long(code);
      CloseHandle(h.proc);
#else
      int st = 0;
      if(waitpid(h.proc, &st, WNOHANG) != h.proc) { if(time(nullptr) - h.start > 60) { h.tries = 0; h.lastEnd = 0; } return; }
      rc = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
#endif
      h.proc = 0;
      if(rc != h.lastEnd || !h.tries)                        /* the same trouble is logged once */
         logLine("%s: %s ended (exit code %ld%s), it is started again", h.what, h.prog, rc,
                 &h != &g_ftpHelper ? "" : rc == 3 ? ": its port is in use" : rc == 4 ? ": RequireTLS without a certificate" : "");
      h.lastEnd = rc;
   }
   if(time(nullptr) - h.start < std::min(60, 2 << std::min(h.tries, 5))) return;
   h.tries++;
   helperStart(h);
}

static void
helperStop(Helper& h)
{
   h.on = false;
#ifdef _WIN32
   if(h.proc) { TerminateProcess(h.proc, 0); CloseHandle(h.proc); }
#else
   if(h.proc)
   {
      kill(h.proc, SIGTERM);
      std::thread([pid = h.proc] { int st; waitpid(pid, &st, 0); }).detach();      /* no dead process stays behind */
   }
#endif
   h.proc = 0;
}

static void
stopProgram(KeptRunning& k)
{
#ifdef _WIN32
   if(k.job) { TerminateJobObject(k.job, 0); CloseHandle(k.job); }
   TerminateProcess(k.proc, 0);
   CloseHandle(k.proc);
#else
   kill(-k.proc, SIGTERM);                         /* PB-X: the whole group (setsid): sh and the program */
   for(int i = 0; i < 20 && waitpid(k.proc, NULL, WNOHANG) == 0; i++) usleep(50000);
#endif
}

static void
stopServices()
{
   helperStop(g_webHelper);
   helperStop(g_ftpHelper);
   for(KeptRunning& k : g_services) stopProgram(k);
   g_services.clear();
}

static void
startProgram(const std::string& cmd)
{
   if(cmd.empty()) return;
   int port = servicePort(cmd);
   if(port && portInUse(port))
      logLine("WARNING: port %d is already in use before starting: %s - an old copy may still be running",
              port, cmd.c_str());
   KeptRunning k;
   k.cmd = cmd;
#ifdef _WIN32
   /* PB-X: every service runs in a job that Windows closes when pbxd ends
      in any way (Q, closing the window, a crash): PPESERVER and the rest
      stop with it.  (They run through cmd.exe, so stopping cmd.exe alone
      left the program itself running.)  One job each: a program taken out
      of the settings is stopped alone. */
   k.job = CreateJobObjectA(NULL, NULL);
   if(k.job)
   {
      JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
      memset(&li, 0, sizeof li);
      li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
      SetInformationJobObject(k.job, JobObjectExtendedLimitInformation, &li, sizeof li);
   }
   std::string line = "cmd.exe /C \"" + cmd + "\"";     /* outer quotes: see schedStart */
   STARTUPINFOA si; PROCESS_INFORMATION pi;
   memset(&si, 0, sizeof si); si.cb = sizeof si;
   if(!CreateProcessA(NULL, &line[0], NULL, NULL, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL,
                      sysDir.empty() ? NULL : sysDir.c_str(), &si, &pi))
   {
      if(k.job) CloseHandle(k.job);
      logLine("could not start: %s", cmd.c_str());
      return;
   }
   if(k.job && !AssignProcessToJobObject(k.job, pi.hProcess))
   {
      logLine("note: %s can't be tied to pbxd (it may keep running after pbxd stops)", cmd.c_str());
      CloseHandle(k.job);
      k.job = NULL;
   }
   ResumeThread(pi.hThread);
   CloseHandle(pi.hThread);
   k.proc = pi.hProcess;
#else
   pid_t p = fork();
   if(p == 0)
   {
      if(!sysDir.empty() && chdir(sysDir.c_str())) _exit(127);
      setsid();
      execl("/bin/sh", "sh", "-c", cmd.c_str(), (char *)NULL);
      _exit(127);
   }
   if(p < 0) { logLine("could not start: %s", cmd.c_str()); return; }
   k.proc = p;
#endif
   g_services.push_back(k);
   logLine("started: %s", cmd.c_str());
}

/* the programs the settings want running */
static std::vector<std::string>
programsOf(const PbxSettings& st)
{
   std::vector<std::string> run = st.getAll("Services", "Run");
   std::string on = st.get("AI Bridge", "Enabled", "No");      /* off unless the sysop uses Claude */
   if(!on.empty() && strchr("YyTt1", on[0])) run.push_back(st.get("AI Bridge", "Program", "python CLAUDE\\pbxclaude.py"));
   return run;
}

static void
startServices(const PbxSettings& st)
{
   for(const std::string& cmd : programsOf(st)) startProgram(cmd);
   atexit(stopServices);
}

/* other settings: stop what is no longer in them, start what is new; the rest
   runs on.  mail: [Email] is new too - pbxmail reads it by itself, but it
   ends at once without a domain, so it may have to be started */
static void
changeServices(const PbxSettings& was, const PbxSettings& now, bool mail)
{
   std::vector<std::string> gone = programsOf(was), fresh;
   for(const std::string& cmd : programsOf(now))
   {
      auto it = std::find(gone.begin(), gone.end(), cmd);
      if(it == gone.end()) { fresh.push_back(cmd); continue; }
      gone.erase(it);
      std::string low = cmd;
      for(char& c : low) c = char(tolower((unsigned char)c));
      bool runs = false;
      for(const KeptRunning& k : g_services) runs = runs || k.cmd == cmd;
      if(mail && !runs && low.find("pbxmail") != std::string::npos) fresh.push_back(cmd);
   }
   for(const std::string& cmd : gone)
      for(size_t i = 0; i < g_services.size(); i++)
         if(g_services[i].cmd == cmd)
         {
            stopProgram(g_services[i]);
            g_services.erase(g_services.begin() + long(i));
            logLine("stopped, no longer in the settings: %s", cmd.c_str());
            break;
         }
   for(const std::string& cmd : fresh) startProgram(cmd);
}

/* PB-X: scheduled programs.  ProBoard's own events (EVENTS.PRO, made in
   pbxcfg's Events) of type "Command" run here at their time on their days,
   since PB-X has no node sitting idle to run them; and PBX.INI
   [Schedule] Every = <minutes> <command> runs a program every so many
   minutes (e.g. pbxnews).  Each runs in the system folder with no window;
   one that is still running isn't started again. */
struct Scheduled
{
   std::string cmd;
   int         every = 0;          /* minutes ([Schedule]); 0 = EVENTS.PRO; -1 = no longer in the settings, still running */
   time_t      last  = 0;
   std::string why;                /* "schedule", "event", "mail" - for the log */
   std::string out;                /* PB-X: the program's output, shown in the log when it ends */
   time_t      started = 0;
   bool        again = false;      /* asked for while running: run once more after */
#ifdef _WIN32
   HANDLE      proc  = NULL;
#else
   pid_t       proc  = 0;
#endif
};
static std::vector<Scheduled> g_sched;
static std::map<std::string, Scheduled> g_eventRuns;   /* EVENTS.PRO, by command */
static Scheduled g_afterMail;                          /* FTN.INI [Mailer] AfterReceive */
static void afterMailEnded(const Scheduled& s, long rc);

/* PB-X: has it ended?  Then its end, exit code and output go in the log */
static bool
schedRunning(Scheduled& s)
{
   long rc = 0;
#ifdef _WIN32
   if(!s.proc) return false;
   if(WaitForSingleObject(s.proc, 0) != WAIT_OBJECT_0) return true;
   DWORD code = 0;
   GetExitCodeProcess(s.proc, &code);
   rc = long(code);
   CloseHandle(s.proc); s.proc = NULL;
#else
   if(s.proc <= 0) return false;
   int st = 0;
   pid_t r = waitpid(s.proc, &st, WNOHANG);
   if(r == 0) return true;
   rc = r == s.proc && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
   s.proc = 0;
#endif
   logLine("%s: %s finished (exit code %ld, %ld s)", s.why.c_str(), s.cmd.c_str(), rc, long(time(nullptr) - s.started));
   if(!s.out.empty())
   {
      FILE *f = fopen(s.out.c_str(), "rb");
      if(f)
      {
         std::vector<std::string> lines;
         char b[512];
         while(fgets(b, sizeof b, f))
         {
            std::string l = b;
            while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
            if(l.find_first_not_of(" \t") != std::string::npos) lines.push_back(l);
         }
         fclose(f);
         size_t from = lines.size() > 15 ? lines.size() - 15 : 0;       /* the last 15 lines */
         if(from) logLine("   ... (%d lines)", int(from));
         for(size_t i = from; i < lines.size(); i++) logLine("   %s", lines[i].c_str());
      }
      remove(s.out.c_str());
   }
   if(&s != &g_afterMail && rc == 0 && (s.cmd.find("pbxbink") != std::string::npos || s.cmd.find("PBXBINK") != std::string::npos))
      afterMailEnded(s, rc);                            /* a poll may have brought mail */
   if(&s == &g_afterMail) afterMailEnded(s, rc);
   return false;
}

static void
schedStart(Scheduled& s, const char *why)
{
   s.why = why;
   if(schedRunning(s)) { logLine("%s: %s still running - not started again", why, s.cmd.c_str()); return; }
   /* PB-X: output to a file in the system folder, shown in the log when it ends */
   static int seq = 0;
   s.out = sysDir + "PBXDRUN" + std::to_string(++seq % 1000) + ".TMP";
   s.started = time(nullptr);
#ifdef _WIN32
   /* cmd.exe /C takes off the first and last quote of the line: the outer
      pair keeps "C:\PB\pbxtoss.exe" toss > "file" whole */
   std::string line = "cmd.exe /C \"" + s.cmd + " > \"" + s.out + "\" 2>&1\"";
   STARTUPINFOA si; PROCESS_INFORMATION pi;
   memset(&si, 0, sizeof si); si.cb = sizeof si;
   if(CreateProcessA(NULL, &line[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL,
                     sysDir.empty() ? NULL : sysDir.c_str(), &si, &pi))
   {
      CloseHandle(pi.hThread);
      s.proc = pi.hProcess;
      logLine("%s: started %s", why, s.cmd.c_str());
   }
   else { logLine("%s: could not start %s", why, s.cmd.c_str()); s.out.clear(); }
#else
   std::string line = s.cmd + " > '" + s.out + "' 2>&1";
   pid_t p = fork();
   if(p == 0)
   {
      if(!sysDir.empty() && chdir(sysDir.c_str())) _exit(127);
      execl("/bin/sh", "sh", "-c", line.c_str(), (char *)NULL);
      _exit(127);
   }
   if(p > 0) { s.proc = p; logLine("%s: started %s", why, s.cmd.c_str()); }
   else { logLine("%s: could not start %s", why, s.cmd.c_str()); s.out.clear(); }
#endif
}

/* PB-X: mail came in (a binkp call, or a poll that ended well): run
   FTN.INI [Mailer] AfterReceive (default: pbxtoss toss).  Calls that end
   while it runs make it run once more afterwards. */
static void
mailArrived()
{
   if(g_afterMail.cmd.empty()) return;
   g_afterMail.why = "mail";
   if(schedRunning(g_afterMail)) { g_afterMail.again = true; return; }
   schedStart(g_afterMail, "mail");
}

static void
afterMailEnded(const Scheduled& s, long)
{
   if(&s != &g_afterMail) { mailArrived(); return; }
   if(g_afterMail.again) { g_afterMail.again = false; schedStart(g_afterMail, "mail"); }
}

/* PB-X: sending posted FidoNet mail (FTN.INI [Mailer] SendMail):
   Immediately - when a caller posts (pbx leaves DATA\FTNPOST.SEM)
   AtLogoff    - when a caller who posted leaves (DATA\FTNLOGOFF.SEM)
   ByEvent     - only by schedule: SendEvery minutes, and/or pbxcfg Events
   The command is [Mailer] SendCommand (default: pbxtoss scan, then pbxbink poll). */
static int       g_sendMode = 0;            /* 0 Immediately, 1 AtLogoff, 2 ByEvent */
static int       g_sendEvery = 0;
static time_t    g_sendLast = 0;
static Scheduled g_send;

static void
loadSendMail(const FtnIni& fi)
{
   std::string m = fi.get("Mailer", "SendMail", "Immediately");
   g_sendMode = (m.size() && (m[0] == 'A' || m[0] == 'a')) ? 1 : (m.size() && (m[0] == 'B' || m[0] == 'b')) ? 2 : 0;
   g_sendEvery = atoi(fi.get("Mailer", "SendEvery", "0").c_str());
   std::string d = pbxPath.substr(0, pbxPath.find_last_of("/\\") + 1);
   bool has = false;
   for(auto& e : fi.entries) if(e.section == "Mailer" && e.key == "SendCommand") has = true;
#ifdef _WIN32
   std::string def = "\"" + d + "pbxtoss.exe\" scan & \"" + d + "pbxbink.exe\" poll";
#else
   std::string def = "'" + d + "pbxtoss' scan; '" + d + "pbxbink' poll";
#endif
   g_send.cmd = has ? fi.get("Mailer", "SendCommand") : def;
   /* after a poll that brought mail: toss it ([Mailer] AfterReceive), also
      when pbxd doesn't answer binkp itself */
   {
      bool ha = false;
      for(auto& e : fi.entries) if(e.section == "Mailer" && e.key == "AfterReceive") ha = true;
#ifdef _WIN32
      std::string tdef = "\"" + d + "pbxtoss.exe\" toss";
#else
      std::string tdef = "'" + d + "pbxtoss' toss";
#endif
      g_afterMail.cmd = ha ? fi.get("Mailer", "AfterReceive") : tdef;
   }
   g_sendLast = time(nullptr);
   static const char *names[] = { "as soon as it is posted", "when the caller logs off", "by event only" };
   logLine("FidoNet: posted mail is sent %s%s", names[g_sendMode],
           g_sendMode == 2 && g_sendEvery > 0 ? (" (every " + std::to_string(g_sendEvery) + " minutes)").c_str() : "");
}

static void
sendMailNow(const char *why)
{
   if(g_send.cmd.empty()) return;
   if(schedRunning(g_send)) { g_send.again = true; return; }
   schedStart(g_send, why);
}

static void
checkSendMail()
{
   std::string dd = pbx_data_dir() ? pbx_data_dir() : sysDir;
   std::string post = dd + "FTNPOST.SEM", off = dd + "FTNLOGOFF.SEM";
   auto take = [](const std::string& f) { FILE *x = fopen(f.c_str(), "rb"); if(!x) return false; fclose(x); remove(f.c_str()); return true; };
   bool posted = take(post), loggedOff = take(off);
   if(g_sendMode == 0 && posted) sendMailNow("send");
   if(g_sendMode == 1 && loggedOff) sendMailNow("send");
   if(g_sendMode == 2 && g_sendEvery > 0 && time(nullptr) - g_sendLast >= (time_t)g_sendEvery * 60)
   {
      g_sendLast = time(nullptr);
      sendMailNow("send");
   }
   if(!schedRunning(g_send) && g_send.again) { g_send.again = false; schedStart(g_send, "send"); }
}

/* [Maintenance] Nightly = Yes: pbxmaint users, once a day at Time */
static Scheduled g_nightly;
static int g_nightlyAt = -1;                               /* minutes since midnight */
/* [Maintenance] Weekly = Yes: pbxmaint weekly, on WeeklyDay at WeeklyTime */
static Scheduled g_weekly;
static int g_weeklyAt = -1, g_weeklyDay = 0;               /* 0 = Monday */

/* the programs started here: see whether they ended (for the log) */
static void
checkPrograms()
{
   for(auto& s : g_sched) schedRunning(s);
   for(auto& e : g_eventRuns) schedRunning(e.second);
   schedRunning(g_afterMail);
   schedRunning(g_nightly);
   schedRunning(g_weekly);
   checkSendMail();
}

static void
loadSchedule(const PbxSettings& st)
{
   g_nightlyAt = g_weeklyAt = -1;
   std::vector<Scheduled> was;
   was.swap(g_sched);
   {
      std::string on = st.get("Maintenance", "Nightly", "No"), t = st.get("Maintenance", "Time", "02:05");
      int h = -1, m = -1;
      if(!on.empty() && strchr("YyTt1", on[0]) && sscanf(t.c_str(), "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60)
      {
         g_nightlyAt = h * 60 + m;
#ifdef _WIN32
         g_nightly.cmd = "\"" + sysDir + "pbxmaint.exe\" users";
#else
         g_nightly.cmd = "pbxmaint users";
#endif
         logLine("schedule: nightly at %02d:%02d: pbxmaint users", h, m);
      }
      on = st.get("Maintenance", "Weekly", "No"); t = st.get("Maintenance", "WeeklyTime", "04:00");
      h = m = -1;
      if(!on.empty() && strchr("YyTt1", on[0]) && sscanf(t.c_str(), "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60)
      {
         static const char *days[] = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" };
         std::string d = st.get("Maintenance", "WeeklyDay", "Monday");
         g_weeklyDay = 0;
         for(int i = 0; i < 7; i++) if(d.size() >= 2 && toupper((unsigned char)d[0]) == days[i][0] && tolower((unsigned char)d[1]) == days[i][1]) g_weeklyDay = i;
         g_weeklyAt = h * 60 + m;
#ifdef _WIN32
         g_weekly.cmd = "\"" + sysDir + "pbxmaint.exe\" weekly";
#else
         g_weekly.cmd = "pbxmaint weekly";
#endif
         logLine("schedule: every %s at %02d:%02d: pbxmaint weekly", days[g_weeklyDay], h, m);
      }
   }
   for(std::string line : st.getAll("Schedule", "Every"))
   {
      size_t p = 0;
      while(p < line.size() && isspace((unsigned char)line[p])) p++;
      int mins = atoi(line.c_str() + p);
      while(p < line.size() && !isspace((unsigned char)line[p])) p++;
      while(p < line.size() && isspace((unsigned char)line[p])) p++;
      if(mins < 1 || p >= line.size()) { logLine("PBX.INI [Schedule] Every = %s: needs <minutes> <command>", line.c_str()); continue; }
      Scheduled s;
      s.every = mins;
      s.cmd = line.substr(p);
      auto old = std::find_if(was.begin(), was.end(), [&](const Scheduled& x) { return x.every == mins && x.cmd == s.cmd; });
      if(old != was.end()) { g_sched.push_back(*old); was.erase(old); continue; }      /* goes on as it was */
      s.last = time(nullptr) - (time_t)mins * 60 + 60;          /* first run a minute after start */
      g_sched.push_back(s);
      logLine("schedule: every %d minutes: %s", mins, s.cmd.c_str());
   }
   for(Scheduled& s : was) if(schedRunning(s)) { s.every = -1; g_sched.push_back(s); }
}

#pragma pack(push, 1)
struct PbEvent
{
   int16_t type;              /* 0 errorlevel, 1 command */
   int16_t errorlevel;
   char    command[80];
   uint8_t start[3];          /* hour, minute, second */
   int16_t duration;
   uint8_t empty;
   uint8_t days;              /* bit 0 = Monday ... bit 6 = Sunday */
   uint8_t node;
   uint8_t enabled;
};
#pragma pack(pop)
static_assert(sizeof(PbEvent) == 93, "EVENTS.PRO record");

static void
checkSchedule()
{
   static time_t lastMinute = 0;
   time_t now = time(nullptr);
   for(size_t i = 0; i < g_sched.size(); )
      if(g_sched[i].every < 0 && !schedRunning(g_sched[i])) g_sched.erase(g_sched.begin() + long(i)); else i++;
   for(auto& s : g_sched)
      if(s.every > 0 && now - s.last >= (time_t)s.every * 60) { s.last = now; schedStart(s, "schedule"); }

   if(now / 60 == lastMinute) return;
   lastMinute = now / 60;
   if(g_nightlyAt >= 0)
   {
      struct tm t = *localtime(&now);
      if(t.tm_hour * 60 + t.tm_min == g_nightlyAt) schedStart(g_nightly, "nightly");
   }
   if(g_weeklyAt >= 0)
   {
      struct tm t = *localtime(&now);
      if((t.tm_wday + 6) % 7 == g_weeklyDay && t.tm_hour * 60 + t.tm_min == g_weeklyAt) schedStart(g_weekly, "weekly");
   }

   /* EVENTS.PRO (in DATA\ when there is one) */
   std::string path = std::string(pbx_data_dir() ? pbx_data_dir() : sysDir.c_str());
   if(!path.empty() && path.back() != '/' && path.back() != '\\')
#ifdef _WIN32
      path += '\\';
#else
      path += '/';
#endif
   FILE *f = fopen((path + "EVENTS.PRO").c_str(), "rb");
   if(!f) f = fopen((sysDir + "EVENTS.PRO").c_str(), "rb");
   if(!f) return;
   struct tm lt = *localtime(&now);
   int wd = (lt.tm_wday + 6) % 7;                               /* 0 = Monday */
   PbEvent e;
   static bool warned = false;
   while(fread(&e, sizeof e, 1, f) == 1)
   {
      if(!e.enabled || !(e.days & (1 << wd)) || e.start[0] != lt.tm_hour || e.start[1] != lt.tm_min) continue;
      if(e.type != 1)
      {
         if(!warned) logLine("event at %02d:%02d is an errorlevel event - PB-X runs only Command events", e.start[0], e.start[1]);
         warned = true;
         continue;
      }
      std::string cmd(e.command, strnlen(e.command, sizeof e.command));
      if(cmd.empty()) continue;
      Scheduled& s = g_eventRuns[cmd];
      s.cmd = cmd;
      schedStart(s, "event");
   }
   fclose(f);
}

/* PB-X: add-ons (PBX.INI [Addons], src/addon/pbx_addon.h).  Their log
   lines may come from their own threads, so they queue up here and the
   main loop writes them. */
static PbxAddons                g_addons;
static PbxSettings              g_addonSettings;
static std::string              g_addonDataDir;
static std::mutex               g_addonLogMx;
static std::vector<std::string> g_addonLog;
static std::mutex               g_addonSetMx;
static std::map<std::string, std::set<std::string>> g_addonRead;   /* the sections each add-on reads only when it starts */

static void PBX_ADDON_CALL
addonLog(const char *text)
{
   std::lock_guard<std::mutex> lk(g_addonLogMx);
   g_addonLog.push_back(text ? text : "");
}

static int PBX_ADDON_CALL
addonSetting(const char *section, const char *key, char *out, int size)
{
   std::string none = "\x01", v;
   {
      std::lock_guard<std::mutex> lk(g_addonSetMx);
      v = g_addonSettings.get(section, key, none.c_str());
      if(!PbxAddons::starting().empty()) g_addonRead[PbxAddons::starting()].insert(section);
   }
   if(v == none) { if(out && size > 0) out[0] = 0; return -1; }
   if(out && size > 0) { strncpy(out, v.c_str(), size - 1); out[size - 1] = 0; }
   return (int)v.size();
}

static void
flushAddonLog()
{
   std::vector<std::string> v;
   {
      std::lock_guard<std::mutex> lk(g_addonLogMx);
      v.swap(g_addonLog);
   }
   for(auto& l : v) logLine("%s", l.c_str());
}

static std::thread       g_chore;                 /* what may take seconds: callers don't wait for it */
static std::atomic<bool> g_choreBusy{ false };
static std::set<std::string> g_choreAsked;         /* "mrc", "msp", "addons" */
static std::set<std::string> g_addonAgain;         /* loaded again though their name was there */

static void
finishChores()
{
   if(g_chore.joinable()) g_chore.join();
}

static void
stopAddons()
{
   finishChores();
   g_addons.unloadAll();
   flushAddonLog();
}

static void
startAddons(const PbxSettings& st)
{
   g_addonSettings = st;
   g_addonDataDir = pbx_data_dir() ? pbx_data_dir() : sysDir;
   if(!g_addonDataDir.empty() && g_addonDataDir.back() != '\\' && g_addonDataDir.back() != '/')
#ifdef _WIN32
      g_addonDataDir += '\\';
#else
      g_addonDataDir += '/';
#endif
   PbxHost h {};
   h.sys_dir  = sysDir.c_str();
   h.data_dir = g_addonDataDir.c_str();
   h.node     = 0;
   h.program  = "pbxd";
   h.log      = addonLog;
   h.setting  = addonSetting;
   g_addons.loadAll(g_addonSettings, h);
   g_addons.startAll();
   flushAddonLog();
   atexit(stopAddons);
}

/* PB-X: MQTT (task 19) - what pbxd knows about the nodes, for pbxmqtt */
static void
mqttTick()
{
   std::vector<MqttNode> v;
   std::vector<MspUser> on;
   MqttWeb web;
   for(const Service& s : services)
      if((s.name == "websocket" || s.name == "websocket-tls" || s.name == "web" || s.name == "web-tls") && (s.sock >= 0 || s.sock6 >= 0)) web.on = true;
   static std::map<int, std::pair<std::string, std::string>> shown;     /* node -> real name, handle: looked up once a call */
   auto handle = [&](const Node& n, const char *name) -> const std::string&
   {
      auto& s = shown[n.number];
      if(s.first != name) s = { name, pbx_public_name(name) };
      return s.second;
   };
   for(const Node& n : nodes)
   {
      if(!n.busy) shown.erase(n.number);
      MqttNode m;
      m.num = n.number;
      m.busy = n.busy;
      m.service = n.local ? "local" : n.service;
      m.peer = n.peer;
      m.since = n.since;
      if(n.busy)
      {
         OnlineRec r;
         if(readOnline(n.number, r) && r.name[0] && r.status != -2) { m.user = handle(n, r.name); m.location = r.city; m.action = "Online"; }
         if(readOnline(n.number, r, false) && r.name[0] && r.status != -2) { MspUser u; u.node = n.number; u.name = handle(n, r.name); u.action = "Online"; u.since = n.since; on.push_back(u); }
         if(n.service == "websocket" || n.service == "websocket-tls" || n.service == "web") web.callers++;
      }
      v.push_back(m);
   }
   web.certDays = sec_tls_ready() ? sec_cert_days_left() : -1;
   mqtt_tick(v, web);
   for(const std::string& l : mqtt_take_log()) logLine("%s", l.c_str());
   msp_users(on);
   for(const std::string& l : msp_take_log()) logLine("%s", l.c_str());
   for(const std::string& l : wan_take_log()) logLine("%s", l.c_str());
   for(const std::string& l : hooks_take_log()) logLine("%s", l.c_str());
   for(const std::string& l : mrc_take_log()) logLine("%s", l.c_str());
}

/* ------------------------------------------------------------------ */
/* PB-X: the settings, at the start and when pbxcfg has saved others
   (docs/SETTINGS.md).  Callers who are on never notice a change of a port or
   of the number of nodes: a port that closes only takes no new callers. */

static PbxSettings g_settings;                               /* the ones in use */
static PbxWatch    g_watch;
enum { W_PBX, W_FTN, W_AKA, W_CONFIG, W_FTN2 };
static int         g_argPort = -1, g_argCount = -1, g_argFirst = -1;      /* the command line wins over PBX.INI */
static std::vector<int> g_binkpPorts;
static bool        g_sshReady = false;                       /* there is a host key */
static std::string g_userDir;                                /* CONFIG.PRO's message folder */

/* those still readable in the user files, in the background */
static void
encryptPasswords()
{
   if(g_userDir.empty()) return;
   std::thread([dir = g_userDir] {
      static std::mutex mx;
      std::lock_guard<std::mutex> l(mx);
      long n = pbx_encrypt_all_passwords(dir.c_str());
      if(n) pbx_logf(PBXL_NORMAL, "%ld password(s) encrypted in the user files", n);
   }).detach();
}

static void
watchSettings()
{
   PbxSettings st;
   st.load(sysDir.c_str());                                  /* for its path */
   g_watch.add(st.path);
   g_watch.add(ftnIniPath());
   g_watch.add(hostPathOf(sysDir + "AKA.PRO"));               /* these two: addresses and names in BINKD.CFG */
   g_watch.add(hostPathOf(sysDir + "CONFIG.PRO"));
   g_watch.add(dataDirOr() + "FTN.INI");                      /* the first one ever is made here (ftnIniPath) */
}

static bool
settingOn(const PbxSettings& st, const char *section, const char *key = "Enabled", bool def = false)
{
   std::string v = st.get(section, key);
   return v.empty() ? def : strchr("YyTt1", v[0]) != nullptr;
}

/* every port pbxd answers with these settings */
struct Want { std::string name; int port; };
static std::vector<Want>
wantedPorts(const PbxSettings& st)
{
   std::vector<Want> v;
   auto num = [&](const char *sec, const char *key, int def) { std::string s = st.get(sec, key); return s.empty() ? def : atoi(s.c_str()); };
   /* 0 = off, where it can be.  One that is no port: what answers now stays */
   auto add = [&](const std::string& name, int port, bool canBeOff = false) {
      if(port > 0 && port < 65536) { v.push_back({ name, port }); return; }
      if(port == 0 && canBeOff) return;
      for(const Service& s : services)
         if(s.name == name && s.enabled)
         {
            logLine("%s: %d is not a port (1 to 65535), it stays on port %d", name.c_str(), port, s.port);
            v.push_back({ name, s.port });
            return;
         }
      logLine("%s: %d is not a port (1 to 65535), not opened", name.c_str(), port);
   };
   if(st.telnetEnabled || g_argPort > 0) add("telnet", g_argPort > 0 ? g_argPort : st.telnetPort);
   if(st.rloginEnabled) add("rlogin", st.rloginPort);                    /* PB-X: rlogin server (PBX.INI [RLogin]) */
   /* PB-X: PETSCII ports (PBX.INI [PETSCII]): every caller there is a
      Commodore 64/128 (or a PETSCII terminal) at that width - as
      Synchronet's and ANetBBS's 40 / 80 column PETSCII ports */
   if(settingOn(st, "PETSCII", "Enabled40")) add("petscii40", num("PETSCII", "Port40", 6400));
   if(settingOn(st, "PETSCII", "Enabled80")) add("petscii80", num("PETSCII", "Port80", 6401));
   /* PB-X (task 18): SSH, telnet over TLS, WebSocket */
   if(settingOn(st, "TelnetTLS") && sec_tls_ready()) add("telnet-tls", num("TelnetTLS", "Port", 992));
   if(settingOn(st, "WebSocket"))
   {
      add("websocket", num("WebSocket", "Port", 8080));
      if(sec_tls_ready()) add("websocket-tls", num("WebSocket", "TLSPort", 0), true);
   }
   int http = num("Certificate", "HttpPort", 0);
   if(settingOn(st, "Web"))
   {
      const int port = num("Web", "Port", 80);
      add("web", port, true);
      if(http == port) http = 0;                                         /* it answers Let's Encrypt too */
      add("web-tls", num("Web", "TLSPort", 443), true);
   }
   add("http", http, true);
   if(settingOn(st, "SSH") && g_sshReady) add("ssh", num("SSH", "Port", 22));
   for(int p : g_binkpPorts) add("binkp", p);
   return v;
}

/* the certificate: [Certificate] CertFile / KeyFile, the mail server's
   ([Email]) when those are blank, else the pair in the certificate folder */
static void
setupTls(const PbxSettings& st)
{
   const bool web = settingOn(st, "Web") && atoi(st.get("Web", "TLSPort", "443").c_str()) > 0;
   if(!web && !settingOn(st, "TelnetTLS") && !(settingOn(st, "WebSocket") && atoi(st.get("WebSocket", "TLSPort", "0").c_str()) > 0)) return;
   std::string cert, key, why;
   certFiles(st, cert, key);
   if(cert.empty() || key.empty()) logLine("TLS: no certificate (PBX.INI [Certificate] or [Email] CertFile / KeyFile)");
   else if(!sec_tls_load(cert, key, why)) logLine("TLS: %s", why.c_str());
   else logLine("TLS: certificate %s, %d days left", cert.c_str(), sec_cert_days_left());
}

static void
setupWeb(const PbxSettings& st)
{
   if(!settingOn(st, "Web")) { if(g_webHelper.on) { helperStop(g_webHelper); logLine("web: switched off"); } return; }
   auto num = [&](const char *k, int d) { std::string v = st.get("Web", k); return v.empty() ? d : atoi(v.c_str()); };
   auto yes = [&](const char *k, bool d) { std::string v = st.get("Web", k); return v.empty() ? d : strchr("YyTt1", v[0]) != nullptr; };
   auto low = [](std::string v) { for(char& c : v) c = char(tolower((unsigned char)c)); return v; };
   auto host = [&](const char *k, const std::string& d) {
      std::string v = st.get("Web", k);
      if(v.empty()) return d;
      char h[1024]; pbx_host_path(v.c_str(), h, sizeof h);
      return std::string(h);
   };
   const std::string dd = dataDirOr();
   WebCfg w;
   w.host = low(st.get("Web", "HostName"));
   std::string x = low(st.get("Web", "ExtraOrigins")), one;
   for(char c : x + " ") if(strchr(" ,;", c)) { if(!one.empty()) w.extraOrigins.push_back(one); one.clear(); } else one += c;
   std::vector<std::string> bad;
   w.frameSites = web_frame_sites(st.get("Web", "FrameSites"), bad);
   for(const std::string& b : bad) logLine("web: FrameSites: '%.60s' is not a site name, left out", b.c_str());
   w.tlsPort = num("TLSPort", 443);
   w.redirect = yes("RedirectToTLS", true);
   w.hsts = yes("HSTS", true);
   w.challengeDir = certChallengeDir(st);
   w.maxSessions = num("MaxSessions", 20);
   w.perAddress = num("SessionsPerAddress", 3);
   w.perMinute = num("ConnectsPerMinute", 10);
   w.idleMinutes = num("IdleMinutes", 30);
   w.requestsPerMinute = num("RequestsPerMinute", 600);
   w.maxUpload = yes("Uploads", true) ? (long long)num("MaxUploadMB", 50) << 20 : 0;
   w.tlsFailMinutes = num("TLSFailRepeatMinutes", 10);
   w.failedLogins = num("FailedLogins", 5);
   w.windowMinutes = num("WindowMinutes", 30);
   w.banMinutes = num("BanMinutes", 60);
   w.floodBan = yes("BanConnectFloods", true);
   w.toDenyList = yes("AddToDenyList", false);
   w.bansFile = host("BansFile", dd + "WEBBANS.TXT");
   w.denyFile = dd + "DENYLIST.TXT";
   w.capture = yes("Capture", false);
   auto folder = [](std::string f) {
#ifdef _WIN32
      if(!f.empty() && f.back() != '\\' && f.back() != '/') f += '\\';
#else
      if(!f.empty() && f.back() != '/') f += '/';
#endif
      if(!f.empty()) pbx_mkdir(f.substr(0, f.size() - 1).c_str());
      return f;
   };
   if(w.capture) w.captureDir = folder(host("CaptureFolder", sysDir + "LOGS/WEBCAP"));
   g_webNodeDir = folder(host("NodeAddressFolder", ""));
   /* a free local port for pbxweb, and a key only the two know */
   if(!g_webHelper.on)
   {
      g_webKey.clear();
      int s = (int)socket(AF_INET, SOCK_STREAM, 0);
      struct sockaddr_in a; memset(&a, 0, sizeof a);
      a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(0x7F000001);
      socklen_t al = sizeof a;
      if(!bind(s, (struct sockaddr *)&a, sizeof a) && !getsockname(s, (struct sockaddr *)&a, &al)) g_webPort = ntohs(a.sin_port);
      closeSocket(s);
      std::random_device rd;
      char b[12];
      for(int i = 0; i < 8; i++) { snprintf(b, sizeof b, "%08x", unsigned(rd())); g_webKey += b; }
   }
   w.backPort = g_webPort; w.backKey = g_webKey;
   web_config(w);
   if(w.tlsPort > 0) { if(!sec_tls_ready()) logLine("web: https works as soon as there is a certificate (docs/SECURE.md)"); }
   else if(yes("LoginNeedsTLS", true)) logLine("web: without https nobody can log in on the web pages (LoginNeedsTLS)");
   if(g_webHelper.on) return;                 /* pbxweb reads its settings itself */
   g_webHelper.on = true;
   helperStart(g_webHelper);
}

static void
setupFtp(const PbxSettings& st)
{
   const bool on = settingOn(st, "FTP");
   if(!on) { if(g_ftpHelper.on) { helperStop(g_ftpHelper); logLine("ftp: switched off"); } return; }
   if(g_ftpHelper.on)                                        /* pbxftp reads its settings itself; one that couldn't start tries again now */
   {
      if(!g_ftpHelper.proc) g_ftpHelper.start = g_ftpHelper.tries = 0;
      return;
   }
   g_ftpHelper.on = true;
   helperStart(g_ftpHelper);
   logLine("ftp: pbxftp on port %s (docs/FTP.md, LOGS\\FTP.LOG)", st.get("FTP", "Port", "21").c_str());
}

static void
setupSsh(const PbxSettings& st)
{
   if(!settingOn(st, "SSH")) return;
   std::string hk = st.get("SSH", "HostKey"), why;
   g_sshReady = sec_ssh_load(hostPathOf(hk.empty() ? dataDirOr() + "SSHHOST.KEY" : hk), why);
   if(!g_sshReady) logLine("SSH: %s", why.c_str());
}

/* PB-X: FTN.INI [Mailer]: sending, and binkp (AnswerCalls = Yes, Port) */
static void
setupBinkp()
{
   const std::vector<int> was = g_binkpPorts;
   g_binkpPorts.clear();
   FtnIni fi;
   if(!fi.load(ftnIniPath())) return;
   loadSendMail(fi);
   std::string on = fi.get("Mailer", "AnswerCalls", "No");
   if(on.empty() || !strchr("YyTt1", on[0])) return;
   g_binkpMax = atoi(fi.get("Mailer", "MaxServers", "4").c_str());
   /* PB-X: after mail comes in: [Mailer] AfterReceive (empty = nothing) */
   {
      std::string d = pbxbinkPath();
      d = d.substr(0, d.find_last_of("/\\") + 1);
#ifdef _WIN32
      std::string def = "\"" + d + "pbxtoss.exe\" toss";
#else
      std::string def = "'" + d + "pbxtoss' toss";
#endif
      bool has = false;
      for(auto& e : fi.entries) if(e.section == "Mailer" && e.key == "AfterReceive") has = true;
      g_afterMail.cmd = has ? fi.get("Mailer", "AfterReceive") : def;
      if(!g_afterMail.cmd.empty()) logLine("binkp: after mail arrives: %s", g_afterMail.cmd.c_str());
   }
   if(g_binkpMax < 1) g_binkpMax = 1;
   /* write BINKD.CFG now: calls only write it if it's missing */
   std::string cmd = quoteArgs({ pbxbinkPath(), "-D" + sysDirArg(), "config" });
#ifdef _WIN32
   cmd = "\"" + cmd + "\"";
#endif
#ifdef _WIN32
   /* run it without a window, and wait for it */
   int rc = -1;
   {
      std::string line = quoteArgs({ pbxbinkPath(), "-D" + sysDirArg(), "config" });
      STARTUPINFOA si; PROCESS_INFORMATION pi;
      memset(&si, 0, sizeof si); si.cb = sizeof si;
      if(CreateProcessA(NULL, &line[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL,
                        sysDir.empty() ? NULL : sysDir.c_str(), &si, &pi))
      {
         WaitForSingleObject(pi.hProcess, 60000);
         DWORD code = 1;
         GetExitCodeProcess(pi.hProcess, &code);
         rc = int(code);
         CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
      }
   }
#else
   int rc = system(cmd.c_str());
#endif
   if(rc != 0) logLine("binkp: \"pbxbink config\" failed (%d) - see PBXDEBUG / FTN.INI", rc);
   /* one port or several (24554, 24556): links can call on any */
   std::string ports = fi.get("Mailer", "Port", "24554");
   for(char& c : ports) if(c == ',' || c == ';') c = ' ';
   const char *pp = ports.c_str();
   char *end;
   for(long n; (n = strtol(pp, &end, 10)), end != pp; pp = end)
   {
      if(n <= 0 || n > 65535) { logLine("binkp: %ld is not a port (1 to 65535)", n); continue; }
      g_binkpPorts.push_back(int(n));
   }
   if(g_binkpPorts.empty() && !was.empty()) { g_binkpPorts = was; logLine("binkp: no port in FTN.INI, it stays on port %d", was[0]); }
}

/* the nodes first ... first + count - 1; one with a caller that isn't among them goes when he leaves */
static void
setNodes(int first, int count)
{
   std::vector<Node> v;
   for(int i = first; i < first + count; i++)
   {
      Node n;
      n.number = i;
      for(const Node& o : nodes) if(o.number == i) { n = o; n.gone = false; }
      v.push_back(n);
   }
   for(const Node& o : nodes)
      if(o.busy && (o.number < first || o.number >= first + count)) { v.push_back(o); v.back().gone = true; }
   nodes.swap(v);
   selected = std::min(selected, int(nodes.size()) - 1);
   dirty = true;
}

static void
closeService(Service& s)
{
   if(s.sock >= 0) closeSocket(s.sock);
   if(s.sock6 >= 0) closeSocket(s.sock6);
   s.sock = s.sock6 = -1;
   s.part = false;
}

static void
sayPart(const Service& s)
{
   if(s.part) logLine("%s: port %d is in use by another program for %s: only %s calls are answered, trying again every 30 seconds",
                      s.name.c_str(), s.port, s.sock < 0 ? "IPv4" : "IPv6", s.sock < 0 ? "IPv6" : "IPv4");
}

/* open and close ports until they are what the settings say */
static void
changePorts()
{
   std::vector<Want> want = wantedPorts(g_settings);
   std::vector<Service> old;
   old.swap(services);
   auto take = [&](const std::string& name, int port, Service& s) {      /* port 0 = any */
      for(size_t i = 0; i < old.size(); i++)
         if(old[i].name == name && (!port || (old[i].enabled && old[i].port == port)))
         { s = old[i]; old.erase(old.begin() + long(i)); return true; }
      return false;
   };
   if(want.empty() || want[0].name != "telnet") want.insert(want.begin(), { "telnet", 0 });
   std::vector<bool> kept(want.size());
   std::vector<Service> v(want.size());
   for(size_t i = 0; i < want.size(); i++) if(want[i].port) kept[i] = take(want[i].name, want[i].port, v[i]);
   for(size_t i = 0; i < want.size(); i++) if(!kept[i]) { if(!take(want[i].name, 0, v[i])) { v[i].name = want[i].name; v[i].enabled = false; } }
   for(Service& s : old)
   {
      if(s.listening()) logLine("%s: port %d closed", s.name.c_str(), s.port);
      closeService(s);
   }
   /* a port that another of these gives up has to be let go first */
   for(size_t i = 0; i < want.size(); i++)
   {
      Service& s = v[i];
      if(kept[i]) { s.newPort = 0; continue; }
      bool needed = !want[i].port || !s.listening();
      for(size_t k = 0; k < want.size(); k++) needed = needed || (k != i && !kept[k] && want[k].port == s.port);
      if(needed)
      {
         if(!want[i].port && s.listening()) logLine("%s: port %d closed", s.name.c_str(), s.port);
         closeService(s);
      }
   }
   for(size_t i = 0; i < want.size(); i++)
   {
      Service& s = v[i];
      if(kept[i]) continue;
      if(!want[i].port) { s.enabled = false; s.newPort = 0; continue; }
      Service n = s;
      n.port = want[i].port;
      n.enabled = true;
      n.newPort = 0;
      n.tried = time(nullptr);
      listenService(n);
      const bool stay = s.listening() && n.part;            /* all of the new one, or the old one stays */
      if(stay) closeService(n);
      if(n.listening())
      {
         closeService(s);
         s = n;
         logLine("%s: now on port %d", s.name.c_str(), s.port);
         sayPart(s);
      }
      else if(s.listening())
      {
         s.newPort = n.port;
         s.tried = n.tried;
         logLine("%s: can't use port %d (in use, or not allowed), it stays on port %d until that is free", s.name.c_str(), n.port, s.port);
      }
      else
      {
         s = n;
         logLine("%s: can't use port %d (in use, or not allowed), trying again every 30 seconds", s.name.c_str(), s.port);
      }
   }
   services.swap(v);
   dirty = true;
}

/* a port that couldn't be used: Windows also keeps one for as long as somebody
   who came in on it is still on */
static void
retryPorts()
{
   const time_t now = time(nullptr);
   for(Service& s : services)
   {
      if(!s.enabled || (s.listening() && !s.newPort && !s.part) || now - s.tried < 30) continue;
      s.tried = now;
      if(s.part && !s.newPort)                               /* the half that another program had */
      {
         bool inUse = false;
         if(s.sock < 0) s.sock = listenOn(s.port, false, inUse);
         if(s.sock6 < 0) s.sock6 = listenOn(s.port, true, inUse);
         if(inUse) continue;
         s.part = false;
         logLine("%s: port %d answers on IPv4 and IPv6 now", s.name.c_str(), s.port);
         continue;
      }
      Service n = s;
      if(s.newPort) n.port = s.newPort;
      n.newPort = 0;
      listenService(n);
      if(s.listening() && n.part) closeService(n);
      if(!n.listening()) continue;
      closeService(s);
      s = n;
      logLine("%s: now on port %d", s.name.c_str(), s.port);
      sayPart(s);
      dirty = true;
   }
}

/* one thread at a time for what can take seconds: hanging up at the MRC hub,
   an add-on that waits for an answer from the Internet */
static void
doChores()
{
   if(g_choreBusy || g_choreAsked.empty()) return;
   finishChores();
   std::set<std::string> what;
   what.swap(g_choreAsked);
   std::set<std::string> again;
   if(what.count("addons"))
   {
      bool dialup = false;
      for(const PbxLoadedAddon& a : g_addons.addons()) dialup = dialup || a.name == "DIALUP";
      if(dialup) for(const Node& n : nodes) if(n.busy && n.peer.compare(0, 4, "127.") == 0) { what.erase("addons"); g_choreAsked.insert("addons"); break; }   /* maybe on the modem: when he has left */
      if(what.count("addons")) again.swap(g_addonAgain);
      if(what.empty()) return;
   }
   g_choreBusy = true;
   g_chore = std::thread([what, again, st = g_settings] {
      try
      {
         if(what.count("mrc")) { mrc_stop(); mrc_start(sysDir); }
         if(what.count("msp")) { msp_stop(); msp_start(sysDir, dataDirOr()); }
         if(what.count("addons")) g_addons.change(st, again);
      }
      catch(const std::exception& e) { addonLog((std::string("settings: ") + e.what()).c_str()); }
      g_choreBusy = false;
   });
}

/* an add-on's own settings, ADDONS\NAME\NAME.INI */
static void
checkAddonFiles()
{
   if(g_choreBusy) return;                                   /* the list is being changed */
   static std::map<std::string, PbxWatch> files;
   for(const PbxLoadedAddon& a : g_addons.addons())
   {
      auto it = files.find(a.name);
      if(it == files.end())
      {
         files[a.name].add(hostPathOf(withSlash(withSlash(sysDir + "ADDONS") + a.name) + a.name + ".INI"));
         continue;
      }
      if(!it->second.poll()) continue;
      logLine("settings: %s.INI is new, the add-on starts again", a.name.c_str());
      g_addonAgain.insert(a.name);
      g_choreAsked.insert("addons");
   }
}

static void
changeSettings(const PbxSettings& st)
{
   const std::vector<std::string> d = st.differs(g_settings);
   if(d.empty()) return;
   std::string names;
   for(const std::string& x : d) names += (names.empty() ? "[" : " [") + x + "]";
   logLine("settings: PBX.INI is new: %.200s", names.c_str());
   auto has = [&](std::initializer_list<const char *> l) {
      for(const char *n : l) for(const std::string& x : d) if(!strcasecmp(x.c_str(), n)) return true;
      return false;
   };
   const PbxSettings was = g_settings;
   g_settings = st;
   if(has({ "Logging", "Debug" })) pbx_log_reload(sysDir.c_str());
   if(has({ "Paths" })) pbx_use_python(sysDir.c_str());
   if(has({ "Nodes" })) setNodes(g_argFirst > 0 ? g_argFirst : st.firstNode, g_argCount > 0 ? g_argCount : st.numNodes);
   if(has({ "Certificate", "Email", "TelnetTLS", "WebSocket", "Web" })) setupTls(st);
   if(has({ "Certificate", "Web" })) setupWeb(st);
   if(has({ "Certificate", "Email", "FTP" })) setupFtp(st);
   if(has({ "SSH" })) setupSsh(st);
   changePorts();
   if(has({ "Services", "AI Bridge", "Email" })) changeServices(was, st, has({ "Email" }));
   if(has({ "Schedule", "Maintenance" })) loadSchedule(st);
   if(has({ "Login" }) && pbx_encrypt_passwords) encryptPasswords();
   if(has({ "Network" })) wan_check_now();
   if(has({ "MRC" })) g_choreAsked.insert("mrc");
   if(has({ "MSP" })) g_choreAsked.insert("msp");
   for(const std::string& x : d) if(!strncasecmp(x.c_str(), "MQTT", 4) || !strcasecmp(x.c_str(), "Nodes")) { mqtt_change(); break; }
   {
      std::lock_guard<std::mutex> lk(g_addonSetMx);
      g_addonSettings = st;
      for(const auto& a : g_addonRead)
         for(const std::string& sec : a.second)
            if(has({ sec.c_str() })) { g_addonAgain.insert(a.first); g_choreAsked.insert("addons"); }
   }
   if(has({ "Addons" })) g_choreAsked.insert("addons");
}

static void
checkSettings()
{
   checkAddonFiles();
   static bool tls = sec_tls_ready();
   if(tls != sec_tls_ready()) { tls = !tls; changePorts(); }                /* the first certificate came: the ports that waited for it */
   const unsigned w = g_watch.poll();
   const std::string d = g_watch.doubt();
   if(!d.empty()) logLine("settings: %s", d.c_str());
   if(w & (1u << W_PBX))
   {
      PbxSettings st;
      if(st.load(sysDir.c_str())) { if(g_watch.still(W_PBX)) changeSettings(st); }
      else logLine("settings: PBX.INI can't be read, the ones from before stay");
   }
   if(w & (1u << W_FTN | 1u << W_FTN2 | 1u << W_AKA | 1u << W_CONFIG))
   {
      logLine("settings: %s is new", w & (1u << W_FTN | 1u << W_FTN2) ? "FTN.INI" : w & (1u << W_AKA) ? "AKA.PRO" : "CONFIG.PRO");
      setupBinkp();
      for(int i : { W_FTN, W_FTN2, W_AKA, W_CONFIG }) if(w & (1u << i)) g_watch.still(i);     /* written again meanwhile: once more */
      changePorts();
   }
}

#ifndef _WIN32
static volatile sig_atomic_t g_term = 0;
static void onTerm(int) { g_term = 1; }
#endif

int
main(int argc, char **argv)
{
   pbx_log_args(argc, argv);                          /* PB-X: --log=<level> */
   int port = -1, count = -1, first = -1;      /* -1: from PBX.INI (or default) */
   bool quiet = false;
   bool useConsole = false;

   for(int i = 1; i < argc; i++)
   {
      std::string a = argv[i];
      if(a.size() > 2 && a[0] == '-' && a[1] == 'p')      port  = atoi(a.c_str() + 2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'n') count = atoi(a.c_str() + 2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'f') first = atoi(a.c_str() + 2);
      else if(a == "-q")                                  quiet = true;
      else if(a == "-console" || a == "/console")         useConsole = true;   /* PB-X: Windows: the console, not pbxd's window */
      else
      {
         pbxArgs.push_back(a);                           /* for pbx */
         if(a.size() > 2 && (a[0] == '-' || a[0] == '/') && toupper((unsigned char)a[1]) == 'D')
            sysDir = a.substr(2);
      }
   }
   /* the nodes get -M... as it is; the other programs started here find it in PBX_MAP */
   {
      std::string maps;
      for(const std::string& a : pbxArgs)
         if(a.size() > 4 && a[0] == '-' && a[1] == 'M' && a.find('=') != std::string::npos) maps += (maps.empty() ? "" : "|") + a.substr(2);
#ifdef _WIN32
      if(!maps.empty()) SetEnvironmentVariableA("PBX_MAP", maps.c_str());
#else
      if(!maps.empty()) setenv("PBX_MAP", maps.c_str(), 1);
#endif
   }
   if(sysDir.empty() && getenv("PROBOARD")) sysDir = getenv("PROBOARD");
   if(sysDir.empty())                                  /* PB-X: the current folder */
   {
      char cwd[1024];
      if(getcwd(cwd, sizeof cwd)) sysDir = cwd;
   }
   if(!sysDir.empty() && sysDir.back() != '/' && sysDir.back() != '\\')
#ifdef _WIN32
      sysDir += '\\';
#else
      sysDir += '/';
#endif

   /* PB-X: PBX.INI (in DATA\ when there is one) - command line wins */
   PbxSettings settings;
   if(!sysDir.empty()) { pbx_set_data_dir(sysDir.c_str()); movePbxdLog(); pbx_move_logs(); watchSettings(); settings.load(sysDir.c_str()); pbx_use_python(sysDir.c_str()); }
   if(!sysDir.empty()) pbx_dbg_init(sysDir.c_str(), "PBXD");
   g_argPort = port; g_argCount = count; g_argFirst = first;
   bool telnetOn = settings.telnetEnabled || port > 0;
   if(port  < 0) port  = settings.telnetPort;
   if(count < 0) count = settings.numNodes;
   if(first < 0) first = settings.firstNode;
   pbx_logf(PBXL_NORMAL, "pbxd start: system %s, telnet %s port %d, nodes %d-%d", sysDir.c_str(), telnetOn ? "on" : "off",
           port, first, first + count - 1);

   /* pbx and pbxcfg sit next to pbxd (its own full path: argv[0] may be
      just "pbxd.exe") */
   std::string dir = argv[0];
#ifdef _WIN32
   {
      char me[MAX_PATH];
      DWORD n = GetModuleFileNameA(NULL, me, sizeof me);
      if(n > 0 && n < sizeof me) dir = me;
   }
#else
   {
      char me[4096];
      ssize_t n = readlink("/proc/self/exe", me, sizeof me - 1);
      if(n > 0) { me[n] = 0; dir = me; }
   }
#endif
   size_t slash = dir.find_last_of("/\\");
   dir = slash == std::string::npos ? std::string() : dir.substr(0, slash + 1);
#ifdef _WIN32
   pbxPath = dir + "pbx.exe";
   cfgPath = dir + "pbxcfg.exe";
#else
   pbxPath = dir + "pbx";
   cfgPath = dir + "pbxcfg";
   signal(SIGPIPE, SIG_IGN);
   signal(SIGTERM, onTerm);                   /* docker stop, systemctl stop */
#endif

   /* PB-X: passwords still readable in the user files are encrypted now
      ([Login] EncryptPasswords, on unless switched off) */
   if(!sysDir.empty())
   {
#ifndef _WIN32
      pbx_map_dir("C:\\PB", sysDir.c_str());
#endif
      static _Config c;
      File f;
      if(f.open((char *)(sysDir + "CONFIG.PRO").c_str(), fmode_read) && f.read(&c, sizeof c) == int(sizeof c) && c.msgpath[0])
      {
         /* the user files out of the message folder, into DATA (nobody is on yet) */
         int mv = pbx_move_user_files(c.msgpath);
         if(mv > 0) logLine("the user files are now in DATA (they were in %s)", c.msgpath);
         if(mv < 0) logLine("!the user files can't be moved from %s to DATA: they stay there", c.msgpath);
         pbx_set_old_user_dir(c.msgpath);
         _User::setDir(c.msgpath);                          /* for pbx_public_name */
         g_userDir = c.msgpath;
         if(pbx_encrypt_passwords) encryptPasswords();
      }
   }

   for(int i = 0; i < count; i++) { Node n; n.number = first + i; nodes.push_back(n); }

   pbx_sockets_init();
   {
      Service telnet;                          /* always the first one, also when it is off */
      telnet.name = "telnet";
      telnet.enabled = false;
      services.push_back(telnet);
   }
   setupTls(settings);
   setupWeb(settings);
   setupFtp(settings);
   setupSsh(settings);
   setupBinkp();
   g_settings = settings;
   for(const Want& w : wantedPorts(settings))
   {
      Service sv;
      Service& x = w.name == "telnet" ? services[0] : sv;
      x.name = w.name;
      x.port = w.port;
      x.enabled = true;
      x.tried = time(nullptr);
      listenService(x);
      if(w.name != "telnet") services.push_back(sv);
   }

   tsw_console_resizable = true;            /* PB-X: a bigger window shows more */
#ifdef _WIN32
   /* PB-X: Windows: pbxd's own window, which can be made bigger (same size
      letters, more shown); -console = in the console window as before */
   if(!quiet && !useConsole)
   {
      tsw_window_grow(true);
      screen = tsw_window_open("PB-X System Monitor (pbxd)");
      if(!screen) screen = tsw_console_open();
      else
      {
         /* PB-X: no second (console) window next to pbxd's own: a console
            made just for pbxd is let go (it closes); one shared with
            PBXD.BAT is hidden while pbxd runs */
         HWND cw = GetConsoleWindow();
         DWORD procs[4];
         if(GetConsoleProcessList(procs, 4) <= 1) FreeConsole();
         else if(cw)
         {
            ShowWindow(cw, SW_HIDE);
            static HWND hidden = cw;
            atexit([]() { ShowWindow(hidden, SW_SHOW); });
         }
      }
   }
   else
#endif
   screen = !quiet && tsw_console_open();
   tsw_keys_block = true;

   if(telnetOn && services[0].sock < 0 && services[0].sock6 < 0)
   {
      if(screen) tsw_console_close();
      fprintf(stderr, "pbxd: can't listen on port %d (in use, or not allowed)\n", port);
      return 1;
   }
   for(size_t i = 1; i < services.size(); i++)
      if(services[i].sock < 0 && services[i].sock6 < 0) logLine("pbxd: can't listen for %s on port %d", services[i].name.c_str(), services[i].port);
      else logLine("PB-X %s: %s on port %d", PBXD_VERSION, services[i].name.c_str(), services[i].port);
   for(const Service& s : services) sayPart(s);
   if(telnetOn)
      logLine("PB-X %s: telnet on port %d, nodes %d-%d, node program %s", PBXD_VERSION, port, first,
              first + count - 1, pbxPath.c_str());
   else
      logLine("PB-X %s: telnet server off (PBX.INI), nodes %d-%d for local logons", PBXD_VERSION, first,
              first + count - 1);

   startServices(settings);
   startAddons(settings);
   loadSchedule(settings);
   mqtt_configure(sysDir, pbx_data_dir() ? std::string(pbx_data_dir()) : sysDir);
   mrc_start(sysDir);
   wan_start(sysDir);
   hooks_start(sysDir);
   msp_start(sysDir, dataDirOr());

   time_t lastDraw = 0;
   for(;;)
   {
      /* wait up to a quarter second for a caller */
      fd_set rs; FD_ZERO(&rs);
      intptr_t maxfd = 0;
      for(auto& s : services)
      {
         if(s.sock >= 0)  { FD_SET(s.sock, &rs);  if(s.sock > maxfd) maxfd = s.sock; }
         if(s.sock6 >= 0) { FD_SET(s.sock6, &rs); if(s.sock6 > maxfd) maxfd = s.sock6; }
      }
      struct timeval tv = { 0, sec_pending() ? 50000 : screen ? 250000 : 1000000 };
      int ready = select(int(maxfd + 1), &rs, NULL, NULL, &tv);
      reap();
#ifndef _WIN32
      if(g_term)
      {
         if(screen) tsw_console_close();
         for(Node& n : nodes) if(n.busy && n.pid > 0) { logLine("node %d: %s cut off, the server stops", n.number, n.peer.c_str()); kill(n.pid, SIGHUP); }
         for(int i = 0; i < 50; i++)                  /* 5 seconds to finish */
         {
            bool any = false;
            reap();
            for(Node& n : nodes) any = any || (n.busy && n.pid > 0);
            if(!any) break;
            usleep(100000);
         }
         for(Node& n : nodes) if(n.busy && n.pid > 0) kill(n.pid, SIGKILL);
         finishChores();
         mqtt_shutdown();
         mrc_stop();
         msp_stop();
         logLine("PB-X server stopped (SIGTERM)");
         return 0;
      }
#endif
      reapBinkp();
      startReady();
      watchServices();
      helperCheck(g_webHelper);
      helperCheck(g_ftpHelper);
      webTick();
      for(const std::string& l : sec_take_log()) logLine("%s", l.c_str());
      checkCertificate();
      flushAddonLog();
      checkSettings();
      retryPorts();
      doChores();
      checkSchedule();
      checkPrograms();
      mqttTick();
      if(ready > 0)
         for(auto& s : services)
         {
            if(s.sock >= 0 && FD_ISSET(s.sock, &rs)) answer(s, s.sock);
            if(s.sock6 >= 0 && FD_ISSET(s.sock6, &rs)) answer(s, s.sock6);
         }

      if(screen)
      {
         while(KB.hit())
            if(!handleKey(KB.get()))
            {
               tsw_console_close();
               finishChores();
               mqtt_shutdown();
               mrc_stop();
               msp_stop();
               if(g_restart)
               {
                  /* PB-X: R - stop everything, let go of the ports, start
                     a new pbxd with the same command line */
                  logLine("PB-X server restarting (sysop)");
                  stopServices();
#ifdef _WIN32
                  if(g_serviceJob) TerminateJobObject(g_serviceJob, 0);
#endif
                  for(auto& sv : services)
                  {
                     if(sv.sock >= 0) closeSocket(sv.sock);
                     if(sv.sock6 >= 0) closeSocket(sv.sock6);
                     sv.sock = sv.sock6 = -1;
                  }
#ifdef _WIN32
                  Sleep(1500);                       /* the services' ports come free */
                  std::string line = GetCommandLineA();
                  STARTUPINFOA si; PROCESS_INFORMATION pi;
                  memset(&si, 0, sizeof si); si.cb = sizeof si;
                  if(CreateProcessA(NULL, &line[0], NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, NULL, &si, &pi))
                  { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
                  else logLine("restart: could not start pbxd again");
                  return 0;
#else
                  sleep(1);
                  execv("/proc/self/exe", argv);
                  logLine("restart: could not start pbxd again");
                  return 1;
#endif
               }
               logLine("PB-X server stopped by the sysop");
               return 0;
            }
         time_t now = time(nullptr);
         if(tsw_console_resized()) dirty = true;    /* PB-X: the window was resized */
         if(dirty || now != lastDraw) { draw(); lastDraw = now; }
      }
   }
}
