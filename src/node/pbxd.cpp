/*
 * pbxd - PB-X's telnet server
 *
 *   pbxd [-p<port>] [-n<nodes>] [-f<first node>] [pbx options...]
 *
 * Listens for telnet callers and starts one pbx node program per caller
 * (pbx -N<node> -H<socket> plus any pbx options given here, e.g.
 * -DE:\PB).  A caller who arrives while every node is busy is told so.
 * Default: port 23, nodes 1-4.  The telnet server is optional: run an
 * external one instead and have it start pbx with -H<socket>, the way
 * DOOR32.SYS doors are started.
 */
#include <cerrno>
#include <cstdarg>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "connection.h"

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
   typedef int socklen_t;
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <sys/wait.h>
#  include <unistd.h>
#endif

struct Node
{
   int  number = 0;
   bool busy   = false;
#ifdef _WIN32
   HANDLE process = NULL;
#else
   pid_t  pid = 0;
#endif
   std::string peer;
   time_t since = 0;
};

static std::vector<Node> nodes;
static std::string       pbxPath;
static std::vector<std::string> pbxArgs;

static void
logLine(const char *fmt, ...)
{
   char t[32];
   time_t now = time(nullptr);
   strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S", localtime(&now));
   va_list v;
   va_start(v, fmt);
   printf("%s  ", t);
   vprintf(fmt, v);
   printf("\n");
   fflush(stdout);
   va_end(v);
}

/* free nodes whose pbx has finished */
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
      }
#else
      int status;
      if(waitpid(n.pid, &status, WNOHANG) == n.pid)
      {
         n.busy = false;
         logLine("node %d: %s left (errorlevel %d)", n.number, n.peer.c_str(),
                 WIFEXITED(status) ? WEXITSTATUS(status) : -1);
      }
#endif
   }
}

static bool
startNode(Node& n, intptr_t sock)
{
   std::vector<std::string> args = { pbxPath, "-N" + std::to_string(n.number),
                                     "-H" + std::to_string((long long)sock) };
   args.insert(args.end(), pbxArgs.begin(), pbxArgs.end());

#ifdef _WIN32
   SetHandleInformation((HANDLE)sock, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
   std::string cmd;
   for(auto& a : args) cmd += "\"" + a + "\" ";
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

int
main(int argc, char **argv)
{
   int port = 23, count = 4, first = 1;

   for(int i = 1; i < argc; i++)
   {
      std::string a = argv[i];
      if(a.size() > 2 && a[0] == '-' && a[1] == 'p')      port  = atoi(a.c_str() + 2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'n') count = atoi(a.c_str() + 2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'f') first = atoi(a.c_str() + 2);
      else pbxArgs.push_back(a);                           /* for pbx */
   }

   /* pbx sits next to pbxd */
   pbxPath = argv[0];
   size_t slash = pbxPath.find_last_of("/\\");
   pbxPath = (slash == std::string::npos ? std::string() : pbxPath.substr(0, slash + 1)) +
#ifdef _WIN32
             "pbx.exe";
#else
             "pbx";
   signal(SIGPIPE, SIG_IGN);
#endif

   for(int i = 0; i < count; i++) { Node n; n.number = first + i; nodes.push_back(n); }

   pbx_sockets_init();
   intptr_t ls = (intptr_t)socket(AF_INET6, SOCK_STREAM, 0);
   bool v6 = ls >= 0;
   if(!v6) ls = (intptr_t)socket(AF_INET, SOCK_STREAM, 0);
   int one = 1, zero = 0;
   setsockopt((int)ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
   if(v6) setsockopt((int)ls, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&zero, sizeof zero);
#ifdef _WIN32
   SetHandleInformation((HANDLE)ls, HANDLE_FLAG_INHERIT, 0);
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
      fprintf(stderr, "pbxd: can't listen on port %d\n", port);
      return 1;
   }
   logLine("PB-X telnet server on port %d, nodes %d-%d, node program %s", port, first, first + count - 1, pbxPath.c_str());

   for(;;)
   {
      /* wait up to a second for a caller, then see whether a node is free again */
      fd_set rs; FD_ZERO(&rs); FD_SET(ls, &rs);
      struct timeval tv = { 1, 0 };
      int ready = select(int(ls + 1), &rs, NULL, NULL, &tv);
      reap();
      if(ready <= 0) continue;

      struct sockaddr_storage peer;
      socklen_t plen = sizeof peer;
      intptr_t s = (intptr_t)accept((int)ls, (struct sockaddr *)&peer, &plen);
      if(s < 0) continue;

      char host[64] = "?";
      if(peer.ss_family == AF_INET)
         inet_ntop(AF_INET, &((struct sockaddr_in *)&peer)->sin_addr, host, sizeof host);
      else
         inet_ntop(AF_INET6, &((struct sockaddr_in6 *)&peer)->sin6_addr, host, sizeof host);

      Node *free = nullptr;
      for(Node& n : nodes) if(!n.busy) { free = &n; break; }
      if(!free)
      {
         const char *msg = "\r\nAll nodes are busy - please call back later.\r\n";
         send((int)s, msg, (int)strlen(msg), 0);
         closeSocket(s);
         logLine("%s turned away: all nodes busy", host);
         continue;
      }

      if(!startNode(*free, s))
      {
         logLine("node %d: can't start %s", free->number, pbxPath.c_str());
         closeSocket(s);
         continue;
      }
      free->busy = true;
      free->peer = host;
      free->since = time(nullptr);
      logLine("node %d: %s connected", free->number, host);
      closeSocket(s);                 /* the node has its own copy */
   }
}
