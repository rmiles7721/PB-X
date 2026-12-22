/*
 * pbxbink.cpp - PB-X's binkp mailer: writes binkd's settings from FTN.INI
 * and runs binkd (built here as pbxbinkd, github.com/pgul/binkd).
 *
 *   pbxbink config          write FTN\BINKD.CFG (has the session passwords)
 *   pbxbink server          answer binkp calls (run it from pbxd [Services])
 *   pbxbink poll [addr...]  call links: the ones given, or every link with mail
 *                           waiting (not Hold), then exit
 *   pbxbink freq <addr> <file> [!password] ...   request files (FTS-5005 .req), then call
 *
 * binkp: FTS-1026 (binkp/1.0), FTS-1027 (CRAM-MD5), FTS-1028 (binkp URLs),
 * FTS-1029 (NR mode), FTS-1030 (CRYPT, not used).  Outbound: FTS-5005 BSO.
 * Fileboxes: binkd's per-node obox (Mystic-style folders).
 * File requests: binkd's SRIF hook runs pbxfreq for *.req.
 * GPLv3, part of PB-X.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <string>
#include <vector>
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

#ifdef _WIN32
static const char SEP = '\\';
static const char *EXE = ".exe";
#else
static const char SEP = '/';
static const char *EXE = "";
#endif

static std::string g_self, g_sysDir;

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

static std::string
cfgPath(const FtnConfig& c)
{
   return c.workDir + SEP + "BINKD.CFG";
}

static bool
writeConfig(const FtnConfig& c, std::string& err)
{
   const FtnIni& in = c.ini;
   const char *M = "Mailer";
   for(const std::string& d : { c.workDir, c.inbound, c.unsecure, c.outbound, c.fileBoxes, c.temp, c.temp + SEP + "BINKD" })
      ftn_mkdirs(d);
   std::string p = cfgPath(c), tmp = p + ".new";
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
   for(const FtnAddr& a : c.akas)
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
   fprintf(f, "iport %s\n", in.get(M, "Port", "24554").c_str());
   std::string listen = in.get(M, "Listen");
   if(!listen.empty()) fprintf(f, "listen %s\n", listen.c_str());
   fprintf(f, "log %s\nloglevel %s\nconlog %s\npercents\nprintq\n",
           q(c.workDir + SEP + "BINKD.LOG").c_str(), in.get(M, "LogLevel", "4").c_str(), in.get(M, "ConLog", "4").c_str());
   fprintf(f, "inbound %s\ninbound-nonsecure %s\ntemp-inbound %s\n", q(c.inbound).c_str(),
           q(c.unsecure).c_str(), q(c.temp + SEP + "BINKD").c_str());
   fprintf(f, "minfree 2048\nminfree-nonsecure 2048\nkill-dup-partial-files\nkill-old-partial-files 1d\nkill-old-bsy 12h\n");
   fprintf(f, "try %s\nhold %s\ncall-delay %s\nrescan-delay %s\n", in.get(M, "Try", "10").c_str(),
           in.get(M, "Hold", "10m").c_str(), in.get(M, "CallDelay", "60").c_str(), in.get(M, "RescanDelay", "60").c_str());
   fprintf(f, "maxservers %s\nmaxclients %s\n", in.get(M, "MaxServers", "4").c_str(), in.get(M, "MaxClients", "4").c_str());
   fprintf(f, "send-if-pwd\nprescan\n");
   fprintf(f, "timeout %s\nconnect-timeout %s\n", in.get(M, "Timeout", "5m").c_str(), in.get(M, "ConnectTimeout", "1m").c_str());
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
      line += " " + (l.host.empty() ? std::string("-") : l.host);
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
   int r = system(cmd.c_str());
#ifndef _WIN32
   if(r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#endif
   return r;
}

int
main(int argc, char **argv)
{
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
                "usage: pbxbink [-D<dir>] config | server | poll [address...] | freq <address> <file> [!pw]...\n"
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

   FtnConfig c;
   if(!c.load(sysDos.c_str())) { for(auto& e : c.errors) fprintf(stderr, "pbxbink: %s\n", e.c_str()); return 2; }
   std::string err;
   if(!writeConfig(c, err)) { fprintf(stderr, "pbxbink: %s\n", err.c_str()); return 2; }
   if(command.empty() || command == "config") { printf("written: %s\n", cfgPath(c).c_str()); return 0; }
   if(command == "server") return run({ "-s", cfgPath(c) });
   if(command == "poll")
   {
      std::vector<std::string> a = { "-p" };
      for(const std::string& x : args)
      {
         FtnAddr ad;
         if(!ad.parse(x)) { fprintf(stderr, "pbxbink: bad address %s\n", x.c_str()); return 2; }
         if(ad.domain.empty()) ad.domain = c.domainFor(ad.zone);
         a.push_back("-P");
         a.push_back(ad.str(false, true));
      }
      a.push_back(cfgPath(c));
      return run(a);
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
      FILE *r = fopen((base + ".req").c_str(), "at");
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
