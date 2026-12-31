/*
 * pbxbink.cpp - PB-X's binkp mailer: writes binkd's settings from FTN.INI
 * and runs binkd (built here as pbxbinkd, github.com/pgul/binkd).
 *
 *   pbxbink config          write DATA\BINKD.CFG (has the session passwords)
 *   pbxbink server          answer binkp calls (run it from pbxd [Services])
 *   pbxbink answer [ip]     one call pbxd has answered (FTN.INI [Mailer]
 *                           AnswerCalls = Yes): pbxd owns the binkp port,
 *                           as Mystic's MIS, and passes each caller's socket
 *                           in PBX_BINKD_SOCKET; binkd runs it in -i mode
 *   pbxbink poll [addr...]  call links: the ones given, or every link with mail
 *                           waiting (not Hold), then exit.  Links with
 *                           Session = Directory / FTP exchange mail that way
 *                           (ftnxfer.cpp); links with their own Timeout /
 *                           BlockSize get a binkd run of their own.
 *   pbxbink freq <addr> <file> [!password] ...   request files (FTS-5005 .req), then call
 *
 * binkp: FTS-1026 (binkp/1.0), FTS-1027 (CRAM-MD5), FTS-1028 (binkp URLs),
 * FTS-1029 (NR mode), FTS-1030 (CRYPT, not used).  Outbound: FTS-5005 BSO.
 * Fileboxes: binkd's per-node obox (Mystic-style folders).
 * File requests: binkd's SRIF hook runs pbxfreq for *.req.
 * GPLv3, part of PB-X.
 */
#include "pbx_dbglog.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <ctime>
#include <string>
#include <vector>
#include <thread>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <unistd.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#endif
#include "pbx_platform.h"
#include "ftncfg.hpp"
#include "ftnarc.hpp"
#include "ftnout.hpp"
#include "ftnxfer.hpp"

#ifdef _WIN32
static const char SEP = '\\';
static const char *EXE = ".exe";
#else
static const char SEP = '/';
static const char *EXE = "";
#endif

static std::string g_self, g_sysDir;
static std::string g_binkdLog;          /* PB-X debug: BINKD.LOG, copied into the debug log while binkd runs */

/* binkd's config words: backslashes doubled, quoted when there are spaces */
static std::string
q(const std::string& s)
{
   std::string o;
   for(char c : s) { if(c == '\\') o += "\\\\"; else if(c == '"') o += "\\\""; else o += c; }
   if(o.find_first_of(" \t#") != std::string::npos || o.empty()) o = "\"" + o + "\"";
   return o;
}

static std::string
dirOf(const std::string& p)
{
   size_t s = p.find_last_of("/\\");
   return s == std::string::npos ? std::string(".") : p.substr(0, s);
}

/* the binkd configs go with FTN.INI (DATA): BINKD.CFG, BINKDPOL.CFG, BINKDONE.CFG */
static std::string
cfgDir(const FtnConfig& c)
{
   return dirOf(c.iniPath);
}

static std::string
cfgPath(const FtnConfig& c)
{
   return cfgDir(c) + SEP + "BINKD.CFG";
}

/* the copies older versions wrote in FTN\ (they hold the session passwords):
   removed when they are pbxbink's own (first line says so) */
static void
dropOldConfigs(const FtnConfig& c)
{
   if(cfgDir(c) == c.workDir) return;
   for(const char *n : { "BINKD.CFG", "BINKDPOL.CFG", "BINKDONE.CFG" })
   {
      std::string p = c.workDir + SEP + n;
      FILE *f = fopen(p.c_str(), "rt");
      if(!f) continue;
      char l[200] = "";
      bool ours = fgets(l, sizeof l, f) && strstr(l, "written by pbxbink");
      fclose(f);
      if(ours) remove(p.c_str());
   }
}

/* a link that our calls need a binkd run of its own for (binkd's timeout and block size are global) */
/* our address for this link must be shown first (no [FTN] PrimaryAka, no Hide
   AKAs, and it isn't the first of AKA.PRO): a run with its own config */
static const FtnConfig *g_cfg = nullptr;
static bool
ownFirst(const FtnLink& l)
{
   if(!g_cfg || l.hideAkas || g_cfg->akas.size() < 2) return false;
   FtnAddr p;
   std::string s = g_cfg->ini.get("FTN", "PrimaryAka");
   if(!s.empty() && p.parse(s) && p.valid()) return false;
   return !(g_cfg->akaFor(l.addr) == g_cfg->akas[0]);
}

static bool
ownRun(const FtnLink& l)
{
   return l.session == SES_BINKP && (l.timeoutSec > 0 || l.blockSize > 0 || ownFirst(l));
}

/* p: the file; only: a config for calling just this link (its timeout / block size);
   pollAll: the config our general calls use (links with a run of their own left out) */
static bool
writeConfig(const FtnConfig& c, std::string& err, std::string p = "", const FtnLink *only = nullptr, bool pollAll = false)
{
   const FtnIni& in = c.ini;
   const char *M = "Mailer";
   for(const std::string& d : { c.workDir, c.inbound, c.unsecure, c.outbound, c.fileBoxes, c.temp, c.temp + SEP + "BINKD" })
      ftn_mkdirs(d);
   if(p.empty()) p = cfgPath(c);
   dropOldConfigs(c);
   std::string tmp = p + ".new";
   FILE *f = fopen(tmp.c_str(), "wt");
   if(!f) { err = "can't write " + tmp; return false; }
#ifndef _WIN32
   chmod(tmp.c_str(), 0600);
#endif
   fprintf(f, "# BINKD.CFG - written by pbxbink from FTN.INI; changes here are replaced.\n");
   fprintf(f, "# HOLDS SESSION PASSWORDS: keep it private.\n\n");
   /* domains: <Outbound>\<domain>, default zone = the first zone listed */
   for(auto& d : c.domainZone)
      fprintf(f, "domain %s %s %d\n", d.first.c_str(), q(c.outbound + SEP + d.first).c_str(), d.second);
   std::string addrs;
   /* first the primary address ([FTN] PrimaryAka); without one, the address
      the link we call knows us by */
   FtnAddr prime;
   std::string pa = c.ini.get("FTN", "PrimaryAka");
   if(!pa.empty() && prime.parse(pa) && prime.domain.empty()) prime.domain = c.domainFor(prime.zone);
   if(!prime.valid() && only) prime = c.akaFor(only->addr);
   std::vector<FtnAddr> order = c.akas;
   for(size_t i = 1; i < order.size(); i++)
      if(prime.valid() && order[i].zone == prime.zone && order[i].net == prime.net && order[i].node == prime.node && order[i].point == prime.point)
      {
         std::rotate(order.begin(), order.begin() + i, order.begin() + i + 1);
         break;
      }
   for(const FtnAddr& a : order)
   {
      FtnAddr x = a;
      if(x.domain.empty()) x.domain = c.domainFor(x.zone);
      if(x.domain.empty()) { err = "no [Domains] entry for zone " + std::to_string(x.zone); fclose(f); return false; }
      addrs += " " + x.str(false, true);
   }
   if(addrs.empty()) { err = "no addresses in AKA.PRO"; fclose(f); return false; }
   fprintf(f, "address%s\n", addrs.c_str());
   fprintf(f, "sysname %s\n", q(c.bbsName.empty() ? "PB-X BBS" : c.bbsName).c_str());
   fprintf(f, "sysop %s\n", q(c.sysopName.empty() ? "Sysop" : c.sysopName).c_str());
   fprintf(f, "location %s\n", q(in.get(M, "Location", "Somewhere")).c_str());
   fprintf(f, "nodeinfo %s\n", in.get(M, "NodeInfo", "115200,TCP,BINKP").c_str());
   fprintf(f, "iport %d\n", atoi(in.get(M, "Port", "24554").c_str()));   /* binkd: the first of a list */
   std::string listen = in.get(M, "Listen");
   if(!listen.empty()) fprintf(f, "listen %s\n", listen.c_str());
   /* PB-X debug: with [Debug] Log on, binkd logs everything (level 7) */
   fprintf(f, "log %s\nloglevel %s\nconlog %s\npercents\nprintq\n",
           q(c.workDir + SEP + "BINKD.LOG").c_str(), pbx_dbg_on() ? "7" : in.get(M, "LogLevel", "4").c_str(), in.get(M, "ConLog", "4").c_str());
   fprintf(f, "inbound %s\ninbound-nonsecure %s\ntemp-inbound %s\n", q(c.inbound).c_str(),
           q(c.unsecure).c_str(), q(c.temp + SEP + "BINKD").c_str());
   fprintf(f, "minfree 2048\nminfree-nonsecure 2048\nkill-dup-partial-files\nkill-old-partial-files 1d\nkill-old-bsy 12h\n");
   fprintf(f, "try %s\nhold %s\ncall-delay %s\nrescan-delay %s\n", in.get(M, "Try", "10").c_str(),
           in.get(M, "Hold", "10m").c_str(), in.get(M, "CallDelay", "60").c_str(), in.get(M, "RescanDelay", "60").c_str());
   fprintf(f, "maxservers %s\nmaxclients %s\n", in.get(M, "MaxServers", "4").c_str(), in.get(M, "MaxClients", "4").c_str());
   fprintf(f, "send-if-pwd\nprescan\n");
   std::string tmo = only && only->timeoutSec > 0 ? std::to_string(only->timeoutSec) : in.get(M, "Timeout", "5m");
   fprintf(f, "timeout %s\nconnect-timeout %s\n", tmo.c_str(), in.get(M, "ConnectTimeout", "1m").c_str());
   if(only && only->blockSize > 0) fprintf(f, "oblksize %d\n", only->blockSize);
   /* file requests (SRIF) */
   std::string freq = dirOf(g_self) + SEP + "pbxfreq" + EXE;
   if(ftn_exists(freq))
      fprintf(f, "exec %s *.req\n", q(freq + " -D" + g_sysDir + " *S").c_str());
   fprintf(f, "\n");
   for(const FtnLink& l : c.links)
   {
      if(!l.active) continue;
      std::string line = "node " + l.addr.str(false, true);
      if(l.md5 == MD5_REQUIRED) line += " -md";
      if(l.md5 == MD5_NO) line += " -nomd";
      if(l.ipv == 4) line += " -4";
      if(l.ipv == 6) line += " -6";
      /* Mystic's upload / download limits (KB/s, 0 = none) */
      if(l.ulLimitKB > 0 || l.dlLimitKB > 0)
         line += " -bw " + std::to_string(l.ulLimitKB) + (l.ulLimitKB ? "k" : "") + "/" + std::to_string(l.dlLimitKB) + (l.dlLimitKB ? "k" : "");
      /* we don't call it with binkp: another session type, or a run of its own, or not the one this run calls */
      bool noCall = l.session != SES_BINKP || (pollAll && ownRun(l)) || (only && &l != only);
      line += " " + (l.host.empty() || noCall ? std::string("-") : l.host);
      line += " " + (l.sessionPw.empty() ? std::string("-") : l.sessionPw);
      std::string fl = "-";
      if(l.fileBox == FB_HOLD || l.flavour == "Hold") fl = "h";
      else if(l.fileBox == FB_CRASH || l.flavour == "Crash") fl = "c";
      else if(l.flavour == "Direct") fl = "d";
      line += " " + fl;
      if(l.fileBox != FB_NONE)
      {
         std::string box = c.fileBoxOf(l);
         ftn_mkdirs(box);
         line += " " + q(box);
      }
      fprintf(f, "%s\n", line.c_str());
   }
   /* Hide AKAs: the link sees only our address for it */
   for(const FtnLink& l : c.links)
   {
      if(!l.active || !l.hideAkas) continue;
      FtnAddr mine = c.akaFor(l.addr);
      if(mine.domain.empty()) mine.domain = c.domainFor(mine.zone);
      for(const FtnAddr& a : c.akas)
      {
         FtnAddr x = a;
         if(x.domain.empty()) x.domain = c.domainFor(x.zone);
         if(x == mine) continue;
         fprintf(f, "hide-aka %s %s\n", x.str(false, true).c_str(), l.addr.str(false, true).c_str());
      }
   }
   if(fclose(f) != 0) { err = "write error " + tmp; return false; }
   remove(p.c_str());
   if(rename(tmp.c_str(), p.c_str()) != 0) { err = "can't rename " + tmp; return false; }
   return true;
}

static int
run(const std::vector<std::string>& args)
{
   std::string bin = dirOf(g_self) + SEP + "pbxbinkd" + EXE;
   if(!ftn_exists(bin)) { fprintf(stderr, "pbxbink: %s is missing\n", bin.c_str()); return 2; }
   std::string cmd = "\"" + bin + "\"";
   for(const std::string& a : args) cmd += " \"" + a + "\"";
#ifdef _WIN32
   cmd = "\"" + cmd + "\"";              /* cmd.exe strips one pair of outer quotes */
#endif
   /* PB-X debug: every new BINKD.LOG line (the whole session) also goes to
      PBXDEBUG.PBXBINK, while binkd runs; password lines are left out */
   std::atomic<bool> done(false);
   std::thread tail;
   if(pbx_dbg_on() && !g_binkdLog.empty())
   {
      long start = 0;
      if(FILE *f = fopen(g_binkdLog.c_str(), "rb")) { fseek(f, 0, SEEK_END); start = ftell(f); fclose(f); }
      pbx_dbg("binkd start: %s", cmd.c_str());
      tail = std::thread([start, &done]() {
         long pos = start;
         std::string part;
         for(bool last = false; !last; )
         {
            last = done.load();
            if(FILE *f = fopen(g_binkdLog.c_str(), "rb"))
            {
               fseek(f, 0, SEEK_END);
               long end = ftell(f);
               if(end < pos) pos = 0;                 /* the log was started again */
               fseek(f, pos, SEEK_SET);
               char buf[4096];
               size_t n;
               while((n = fread(buf, 1, sizeof buf, f)) > 0) { part.append(buf, n); pos += long(n); }
               fclose(f);
            }
            size_t nl;
            while((nl = part.find('\n')) != std::string::npos)
            {
               std::string line = part.substr(0, nl);
               part.erase(0, nl + 1);
               while(!line.empty() && (line.back() == '\r')) line.pop_back();
               size_t pw = line.find(" PWD ");
               if(pw != std::string::npos) line = line.substr(0, pw) + " PWD (not logged)";
               pbx_dbg("binkd: %s", line.c_str());
            }
            if(!last) std::this_thread::sleep_for(std::chrono::milliseconds(300));
         }
      });
   }
   int r = system(cmd.c_str());
#ifndef _WIN32
   if(r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#endif
   if(tail.joinable())
   {
      std::this_thread::sleep_for(std::chrono::milliseconds(400));   /* binkd's last lines */
      done = true;
      tail.join();
      pbx_dbg("binkd end: exit code %d", r);
   }
   return r;
}

int
main(int argc, char **argv)
{
   pbx_log_args(argc, argv);                          /* PB-X: --log=<level> */
   g_self = argv[0];
   std::string sysDir, sysDos, command;
   std::vector<std::string> args;
   for(int i = 1; i < argc; i++)
   {
      std::string a = argv[i];
      if(a.size() > 2 && (a[0] == '-' || a[0] == '/') && toupper((unsigned char)a[1]) == 'D') sysDir = a.substr(2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'S') sysDos = a.substr(2);
      else if(a == "-h" || a == "-?" || a == "/?")
      {
         printf("pbxbink - PB-X binkp mailer (binkd)\n"
                "usage: pbxbink [-D<dir>] config | server | answer [ip] | poll [address...] | freq <address> <file> [!pw]...\n"
                "settings: DATA\\FTN.INI [Mailer] and [Link ...]; see docs/FTN.md\n");
         return 0;
      }
      else if(command.empty()) command = a;
      else args.push_back(a);
   }
#ifdef _WIN32
   if(g_self.find_first_of("/\\") == std::string::npos)
   {
      char b[1024];
      if(GetModuleFileNameA(NULL, b, sizeof b)) g_self = b;
   }
#else
   if(g_self.find('/') == std::string::npos)
   {
      char b[1024];
      ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
      if(n > 0) { b[n] = 0; g_self = b; }
   }
#endif
   if(sysDir.empty())
   {
      char cwd[1024];
      if(getcwd(cwd, sizeof cwd)) sysDir = cwd;
   }
   if(!sysDir.empty() && sysDir.back() != '/' && sysDir.back() != '\\') sysDir += SEP;
   g_sysDir = sysDir;
   while(g_sysDir.size() > 1 && (g_sysDir.back() == '/' || g_sysDir.back() == '\\')) g_sysDir.pop_back();
   if(chdir(sysDir.c_str()) != 0) { fprintf(stderr, "pbxbink: can't change to %s\n", sysDir.c_str()); return 2; }
#ifdef _WIN32
   if(sysDos.empty()) sysDos = sysDir;
#else
   if(sysDos.empty()) { sysDos = "C:\\PB\\"; pbx_map_dir("C:\\PB", sysDir.c_str()); }
#endif
   if(sysDos.back() != '\\') sysDos += '\\';
   pbx_set_data_dir(sysDos.c_str());
   pbx_dbg_init(sysDos.c_str(), "PBXBINK");
   pbx_logf(PBXL_NORMAL, "pbxbink start: %s", command.c_str());

   FtnConfig c;
   if(!c.load(sysDos.c_str())) { for(auto& e : c.errors) fprintf(stderr, "pbxbink: %s\n", e.c_str()); return 2; }
   g_cfg = &c;
   std::string err;
   g_binkdLog = c.workDir + SEP + "BINKD.LOG";
   /* answer: pbxd wrote the settings when it started (and every pbxbink
      run rewrites them); a call only writes them if they are missing, so
      calls at the same time don't write the file under each other */
   if(command != "answer" || !ftn_exists(cfgPath(c)))
      if(!writeConfig(c, err)) { fprintf(stderr, "pbxbink: %s\n", err.c_str()); return 2; }
   if(command.empty() || command == "config") { printf("written: %s\n", cfgPath(c).c_str()); return 0; }
   bool pbxdAnswers = strchr("YyTt1", (c.ini.get("Mailer", "AnswerCalls", "No") + "N")[0]) != NULL;
   if(command == "server")
   {
      if(pbxdAnswers)
      {
         fprintf(stderr, "pbxbink: pbxd answers binkp calls (FTN.INI [Mailer] AnswerCalls = Yes) - server not started\n");
         return 1;
      }
      return run({ "-s", cfgPath(c) });
   }
   if(command == "answer")
   {
      /* binkd reads the socket and the caller's address from the
         environment (PBX_BINKD_SOCKET / PBX_BINKD_PEER: README.PBX) */
      if(!args.empty())
      {
#ifdef _WIN32
         SetEnvironmentVariableA("PBX_BINKD_PEER", args[0].c_str());
#else
         setenv("PBX_BINKD_PEER", args[0].c_str(), 1);
#endif
      }
      return run({ cfgPath(c) });
   }
   if(command == "poll")
   {
      std::string log;
      int rc = 0;
      std::vector<std::string> general = { "-p" };
      std::vector<const FtnLink *> own, other;       /* own binkd runs; Directory / FTP links */
      bool everyone = args.empty();
      /* first the crash limiter: big files wait for the link to call */
      for(const FtnLink& l : c.links)
         if(l.active && l.session == SES_BINKP && l.crashLimitKB > 0) ftn_crash_limit(c, l, log);
      for(const std::string& x : args)
      {
         FtnAddr ad;
         if(!ad.parse(x)) { fprintf(stderr, "pbxbink: bad address %s\n", x.c_str()); return 2; }
         if(ad.domain.empty()) ad.domain = c.domainFor(ad.zone);
         const FtnLink *l = c.link(ad);
         if(l && l->session != SES_BINKP) other.push_back(l);
         else if(l && ownRun(*l)) own.push_back(l);
         else { general.push_back("-P"); general.push_back(ad.str(false, true)); }
      }
      if(everyone)
         for(const FtnLink& l : c.links)
         {
            if(!l.active) continue;
            if(l.session != SES_BINKP) other.push_back(&l);
            else if(ownRun(l))
            {
               /* only when mail is waiting that isn't on hold */
               std::string b = ftn_link_bso_base(c, l);
               bool mail = false;
               for(const char *e : { ".clo", ".dlo", ".flo", ".ilo", ".cut", ".dut", ".out", ".iut" }) mail |= ftn_exists(b + e);
               /* a link with a filebox has its bundles there, not in the outbound */
               if(l.fileBox != FB_NONE && l.fileBox != FB_HOLD && l.flavour != "Hold") mail |= !ftn_list_dir(c.fileBoxOf(l)).empty();
               if(mail) own.push_back(&l);
            }
         }
      for(const FtnLink *l : other)
         if(!(l->session == SES_DIR ? ftn_dir_exchange(c, *l, log) : ftn_ftp_exchange(c, *l, log))) rc = 1;
      if(everyone || general.size() > 1)
      {
         std::string p = cfgDir(c) + SEP + "BINKDPOL.CFG";
         if(!writeConfig(c, err, p, nullptr, true)) { fprintf(stderr, "pbxbink: %s\n", err.c_str()); return 2; }
         general.push_back(p);
         if(run(general) != 0) rc = 1;
      }
      for(const FtnLink *l : own)
      {
         std::string p = cfgDir(c) + SEP + "BINKDONE.CFG";
         if(!writeConfig(c, err, p, l)) { fprintf(stderr, "pbxbink: %s\n", err.c_str()); return 2; }
         if(run({ "-p", "-P", l->addr.str(false, true), p }) != 0) rc = 1;
      }
      if(!log.empty())
      {
         printf("%s", log.c_str());
         pbx_logf(pbx_log_guess(log.c_str()), "%s", log.c_str());
         if(FILE *f = fopen(c.logFile.c_str(), "at"))
         {
            char ts[32];
            time_t t = time(NULL);
            strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", localtime(&t));
            size_t i = 0;
            while(i < log.size()) { size_t e = log.find('\n', i); fprintf(f, "%s pbxbink %s\n", ts, log.substr(i, e - i).c_str()); if(e == std::string::npos) break; i = e + 1; }
            fclose(f);
         }
      }
      return rc;
   }
   if(command == "freq" && args.size() >= 2)
   {
      FtnAddr ad;
      if(!ad.parse(args[0])) { fprintf(stderr, "pbxbink: bad address %s\n", args[0].c_str()); return 2; }
      if(ad.domain.empty()) ad.domain = c.domainFor(ad.zone);
      FtnLink tmp;
      tmp.addr = ad;
      std::string base = ftn_link_bso_base(c, tmp);
      ftn_mkdirs(dirOf(base));
      FILE *r = fopen((base + ".req").c_str(), "ab");
      if(!r) { fprintf(stderr, "pbxbink: can't write %s.req\n", base.c_str()); return 2; }
      for(size_t i = 1; i < args.size(); i++)
      {
         if(args[i][0] == '!') continue;
         std::string line = args[i];
         if(i + 1 < args.size() && args[i + 1][0] == '!') line += " " + args[i + 1];
         fprintf(r, "%s\r\n", line.c_str());
      }
      fclose(r);
      return run({ "-p", "-P", ad.str(false, true), cfgPath(c) });
   }
   fprintf(stderr, "pbxbink: unknown command %s\n", command.c_str());
   return 2;
}
