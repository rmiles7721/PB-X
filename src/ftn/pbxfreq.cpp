/*
 * pbxfreq.cpp - answers file requests (FTS-0006 / FSC-0086 .REQ) for the
 * binkp mailer through its SRIF hook (Standard Request Information File,
 * as binkd, Argus and others use it):
 *
 *   pbxfreq [-D<dir>] <srif file>
 *
 * The request names files (DOS wildcards allowed) or magic names; they are
 * looked up in the PB-X file areas (FILESIDX.PB / FILESIDX.PBX) the
 * request level may see, and listed in the SRIF ResponseList for the
 * mailer to send.  Settings: FTN.INI [FileRequest].  GPLv3, part of PB-X.
 */
#include "pbx_dbglog.hpp"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <ctime>
#include <string>
#include <vector>
#include <unistd.h>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "ftncfg.hpp"
#include "ftnarc.hpp"

void create_dirlist(int area, char *firstdir, LinkedList<String>& dirlist);

#ifdef _WIN32
static const char SEP = '\\';
#else
static const char SEP = '/';
#endif

static std::string g_log;

static void
say(const char *fmt, ...)
{
   char b[2048];
   va_list a;
   va_start(a, fmt);
   vsnprintf(b, sizeof b, fmt, a);
   va_end(a);
   time_t t = time(NULL);
   char ts[32];
   strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", localtime(&t));
   printf("%s\n", b);
   pbx_logf(pbx_log_guess(b), "%s", b);
   if(!g_log.empty()) if(FILE *f = fopen(g_log.c_str(), "a")) { fprintf(f, "%s pbxfreq: %s\n", ts, b); fclose(f); }
}

class QuietConsole : public PbxConsole
{
public:
   void out(const std::string&) override {}
   void log(int, const char *) override {}
};

static std::string
trim(const std::string& s)
{
   size_t a = 0, b = s.size();
   while(a < b && isspace((unsigned char)s[a])) a++;
   while(b > a && isspace((unsigned char)s[b - 1])) b--;
   return s.substr(a, b - a);
}

static std::string
upper(std::string s)
{
   for(char& c : s) c = char(toupper((unsigned char)c));
   return s;
}

static bool
yes(const std::string& v, bool def)
{
   return v.empty() ? def : strchr("YyTt1", v[0]) != nullptr;
}

struct Hit { std::string path; long size; };

/* every file of the areas the request level may see that matches pattern */
static void
lookup(const std::string& pattern, int level, std::vector<Hit>& out, size_t max)
{
   char pat[300];
   snprintf(pat, sizeof pat, "%s", upper(pattern).c_str());
   auto tryArea = [&](int area, const std::string& name)
   {
      char nm[300];
      snprintf(nm, sizeof nm, "%s", upper(name).c_str());
      if(!matchfile(pat, nm)) return;
      FileArea fa;
      if(!fa.read(area) || fa.level > level || fa.minAge) return;
      for(int k = 1; k <= 32; k++) if(fa.flags.getflag(k)) return;          /* PB-X: closed by a flag: callers only */
      LinkedList<String> dirs;
      create_dirlist(area, fa.filepath, dirs);
      for(dirs.rewind(); !dirs.eol(); dirs++)
      {
         std::string dos = (const char *)dirs.get();
         if(!dos.empty() && dos.back() != '\\' && dos.back() != '/') dos += '\\';
         char host[1024];
         pbx_host_path((dos + name).c_str(), host, sizeof host);
#ifndef _WIN32
         pbx_resolve_case(host, sizeof host);
#endif
         long sz = ftn_file_size(host);
         if(sz < 0) continue;
         for(const Hit& h : out) if(h.path == host) return;
         if(out.size() < max) out.push_back({ host, sz });
         return;
      }
   };
   char p[1024];
   pbx_host_path(FileName(syspath, "FILESIDX.PB"), p, sizeof p);
#ifndef _WIN32
   pbx_resolve_case(p, sizeof p);
#endif
   if(FILE *f = fopen(p, "rb"))
   {
      FilesIdx r;
      while(out.size() < max && fread(&r, sizeof r, 1, f) == 1)
      {
         char n[14];
         memcpy(n, r.name, 13); n[13] = 0;
         tryArea(r.area, n);
      }
      fclose(f);
   }
   pbx_host_path(FileName(syspath, "FILESIDX.PBX"), p, sizeof p);
#ifndef _WIN32
   pbx_resolve_case(p, sizeof p);
#endif
   if(FILE *f = fopen(p, "rt"))
   {
      char line[700];
      while(out.size() < max && fgets(line, sizeof line, f))
      {
         char *tab = strchr(line, '\t');
         if(!tab) continue;
         *tab++ = 0;
         tab[strcspn(tab, "\r\n")] = 0;
         tryArea(atoi(line), tab);
      }
      fclose(f);
   }
}

static int
run(int argc, char **argv)
{
   pbx_log_args(argc, argv);                          /* PB-X: --log=<level> */
   std::string sysDir, sysDos, srif;
   for(int i = 1; i < argc; i++)
   {
      std::string a = argv[i];
      if(a.size() > 2 && (a[0] == '-' || a[0] == '/') && toupper((unsigned char)a[1]) == 'D') sysDir = a.substr(2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'S') sysDos = a.substr(2);
      else srif = a;
   }
   if(srif.empty()) { fprintf(stderr, "usage: pbxfreq [-D<dir>] <srif file>\n"); return 2; }
   if(sysDir.empty()) { char cwd[1024]; if(getcwd(cwd, sizeof cwd)) sysDir = cwd; }
   if(!sysDir.empty() && sysDir.back() != '/' && sysDir.back() != '\\') sysDir += SEP;
   if(chdir(sysDir.c_str()) != 0) { fprintf(stderr, "pbxfreq: can't change to %s\n", sysDir.c_str()); return 2; }
#ifdef _WIN32
   if(sysDos.empty()) sysDos = sysDir;
#else
   if(sysDos.empty()) { sysDos = "C:\\PB\\"; pbx_map_dir("C:\\PB", sysDir.c_str()); }
#endif
   if(sysDos.back() != '\\') sysDos += '\\';
   pbx_set_data_dir(sysDos.c_str());
   pbx_dbg_init(sysDos.c_str(), "PBXFREQ");
   pbx_logf(PBXL_NORMAL, "pbxfreq start: %s", srif.c_str());

   FtnConfig c;
   if(!c.load(sysDos.c_str())) { for(auto& e : c.errors) fprintf(stderr, "pbxfreq: %s\n", e.c_str()); return 2; }
   g_log = c.logFile;
   const char *F = "FileRequest";
   bool enabled = yes(c.ini.get(F, "Enabled"), true);
   int level = atoi(c.ini.get(F, "Level", "10").c_str());
   size_t maxFiles = size_t(atoi(c.ini.get(F, "MaxFiles", "10").c_str()));
   long long maxBytes = atoll(c.ini.get(F, "MaxMB", "50").c_str()) * 1024 * 1024;
   bool unsecure = yes(c.ini.get(F, "Unsecure"), true);

   /* the SRIF */
   std::string reqList, rspList, aka, remote = "UNPROTECTED";
   FILE *s = fopen(srif.c_str(), "rt");
   if(!s) { say("can't read %s", srif.c_str()); return 2; }
   char buf[1024];
   while(fgets(buf, sizeof buf, s))
   {
      std::string l = trim(buf);
      size_t sp = l.find(' ');
      if(sp == std::string::npos) continue;
      std::string k = upper(l.substr(0, sp)), v = trim(l.substr(sp + 1));
      if(k == "REQUESTLIST") reqList = v;
      else if(k == "RESPONSELIST") rspList = v;
      else if(k == "AKA" && aka.empty()) aka = v;
      else if(k == "REMOTESTATUS") remote = upper(v);
   }
   fclose(s);
   if(reqList.empty() || rspList.empty()) { say("%s: no RequestList/ResponseList", srif.c_str()); return 2; }

   static QuietConsole console;
   pbx_session_console = &console;
   strcpy(syspath, sysDos.c_str());
   readconfig();
   pbx_session_start(sysDos.c_str());

   FILE *rsp = fopen(rspList.c_str(), "wt");
   if(!rsp) { say("can't write %s", rspList.c_str()); return 2; }
   FILE *req = fopen(reqList.c_str(), "rt");
   if(!req) { fclose(rsp); say("no request list %s", reqList.c_str()); return 0; }
   if(!enabled) say("file request from %s refused: [FileRequest] Enabled = No", aka.c_str());
   else if(remote != "PROTECTED" && !unsecure) say("file request from %s refused: not a password-protected session", aka.c_str());
   else
   {
      std::vector<Hit> all;
      long long bytes = 0;
      while(fgets(buf, sizeof buf, req))
      {
         std::string l = trim(buf);
         if(l.empty()) continue;
         /* "NAME [!password] [+time|-time]" (FTS-0006 / FSC-0086) */
         std::string name = l.substr(0, l.find_first_of(" \t"));
         std::string pw;
         size_t bang = l.find('!');
         if(bang != std::string::npos) pw = l.substr(bang + 1, l.find_first_of(" \t", bang) - bang - 1);
         if(name.find_first_of("/\\:") != std::string::npos || name.find("..") != std::string::npos)
         {
            say("  %s: refused (no paths in file requests)", name.c_str());
            continue;
         }
         std::vector<Hit> hits;
         /* magic names: Magic = NAME path [password] */
         bool magic = false;
         for(const std::string& m : c.ini.getAll(F, "Magic"))
         {
            std::string mn = m.substr(0, m.find_first_of(" \t"));
            if(upper(mn) != upper(name)) continue;
            magic = true;
            std::string rest = trim(m.substr(mn.size()));
            std::string path = rest.substr(0, rest.find_first_of(" \t"));
            std::string mpw = trim(rest.substr(path.size()));
            if(!mpw.empty() && upper(mpw) != upper(pw)) { say("  %s: wrong password", name.c_str()); break; }
            char host[1024];
            pbx_host_path(path.c_str(), host, sizeof host);
#ifndef _WIN32
            pbx_resolve_case(host, sizeof host);
#endif
            long sz = ftn_file_size(host);
            if(sz >= 0) hits.push_back({ host, sz });
            else say("  %s: magic file %s is missing", name.c_str(), path.c_str());
         }
         if(!magic) lookup(name, level, hits, maxFiles);
         if(hits.empty()) { say("  %s: not found", name.c_str()); continue; }
         for(const Hit& h : hits)
         {
            if(all.size() >= maxFiles) { say("  %s: over the limit of %u files", h.path.c_str(), unsigned(maxFiles)); break; }
            if(bytes + h.size > maxBytes) { say("  %s: over the size limit", h.path.c_str()); break; }
            all.push_back(h);
            bytes += h.size;
            fprintf(rsp, "+%s\n", h.path.c_str());
            say("  %s -> %s (%ld bytes)", name.c_str(), h.path.c_str(), h.size);
         }
      }
      say("file request from %s: %u file(s), %lld bytes", aka.c_str(), unsigned(all.size()), bytes);
   }
   fclose(req);
   fclose(rsp);
   return 0;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxfreq", run, argc, argv, [](const std::string& s) { say("%s", s.c_str()); }); }
