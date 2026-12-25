/*
 * pbxmaint - PB-X nightly maintenance (docs/MAINT.md)
 *
 *   pbxmaint [-D<dir>] users [-n]     removes the users marked deleted; -n: only says who
 *
 * PBX.INI [Maintenance]: RemoveDeleted (Yes), UnusedDays (0 = off),
 * UnusedLevel (up to this level).  pbxd runs it once a day at [Maintenance]
 * Time when Nightly = Yes.
 *
 * A removed user's record is wiped and free: the next new user gets it, and
 * free records at the end of the files are cut off.  The other users keep
 * their record numbers - doors, last-read marks and USERX\<n>.INI know
 * players by that number.
 */
#define Use_MsgBase
#include "pbx_dbglog.hpp"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>
#include "proboard.hpp"
#include "session.hpp"
#include "bbsdata.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_version.h"

typedef std::string S;

static void
say(const char *fmt, ...)
{
   char b[1024];
   va_list ap;
   va_start(ap, fmt);
   vsnprintf(b, sizeof b, fmt, ap);
   va_end(ap);
   printf("%s\n", b);
   fflush(stdout);
   LOG(1, "%s", b);
}

static bool yes(const S& s) { return !s.empty() && strchr("YyTt1", s[0]); }

static bool
copy(const S& from, const S& to)
{
   FILE *i = fopen(from.c_str(), "rb");
   if(!i) return false;
   FILE *o = fopen(to.c_str(), "wb");
   if(!o) { fclose(i); return false; }
   char b[65536];
   size_t n;
   bool ok = true;
   while((n = fread(b, 1, sizeof b, i)) > 0) if(fwrite(b, 1, n, o) != n) ok = false;
   fclose(i);
   return fclose(o) == 0 && ok;
}

static bool
online(const S& name)
{
   for(const BbsRow& r : bbs_online()) if(r.size() > 1 && !strcasecmp(r[1].c_str(), name.c_str())) return true;
   return false;
}

static int
users(const PbxSettings& st, bool dry)
{
   const char *M = "Maintenance";
   bool deleted = yes(st.get(M, "RemoveDeleted", "Yes"));
   int days = atoi(st.get(M, "UnusedDays", "0").c_str()), top = atoi(st.get(M, "UnusedLevel", "25").c_str());
   long n = User::numUsers();
   struct Gone { long rec; S name, why; };
   std::vector<Gone> gone;
   int kept = 0;
   Date today(TODAY);
   for(long r = 0; r < n; r++)
   {
      User u;
      if(!u.read(r) || !u.name[0]) continue;
      S why;
      if(deleted && (u.uFlags & UFLAG_DELETED)) why = "marked deleted";
      else if(days > 0 && int(u.level) <= top && !(u.uFlags & UFLAG_GUEST) && u.lastDate.year() > 1980 && long(today - u.lastDate) > days)
         why = "last call " + std::to_string(long(today - u.lastDate)) + " days ago";
      if(why.empty()) continue;
      if((u.uFlags & UFLAG_NOKILL) || !stricmp(u.name, cfg.sysopname) || (u.alias[0] && !stricmp(u.alias, cfg.sysopname)) || online(u.name))
      {
         say("%s: %s, but stays (NoKill, the sysop, or online now)", u.name, why.c_str());
         kept++;
         continue;
      }
      gone.push_back({ r, u.name, why });
   }
   if(dry)
   {
      for(auto& g : gone) say("would remove %s (record %ld): %s", g.name.c_str(), g.rec + 1, g.why.c_str());
      say("users: %ld records, %zu to remove, %d protected; nothing changed (-n)", n, gone.size(), kept);
      return 0;
   }
   static const char *files[] = { "USERS.BBS", "USERSXI.BBS", "USERSPB.BBS", "USERSIDX.BBS" };
   if(!gone.empty())
   {
      S bak = bbs_dos + "DATA\\USERBAK";
      pbx_mkdir(bak.c_str());
      for(const char *f : files)
         if(!copy(bbs_host(S(User::dir()) + f), bbs_host(bak + "\\" + f))) { say("!can't copy %s to USERBAK: nobody is removed", f); return 1; }
   }
   for(auto& g : gone)
   {
      if(!pbx_user_free(g.rec)) { say("!can't remove %s", g.name.c_str()); return 1; }
      /* what belongs to the number: the next one with it starts clean */
      for(int a = 1; a <= MsgArea::highAreaNum(); a++)
      {
         MsgArea ma;
         if(ma.read(a) && ma.name[0] && ma.msgBase && ma.lastRead(int(g.rec)) > 0) ma.setLastRead(int(g.rec), 0);
      }
      for(const char *e : { ".INI", ".SIG", ".RSS" }) remove(bbs_host(S(User::dir()) + "USERX\\" + std::to_string(g.rec + 1) + e).c_str());
      {
         S dir = bbs_host(S(User::dir()) + "DRAFTS"), pre = std::to_string(g.rec + 1) + "_";
         std::error_code ec;
         std::vector<std::filesystem::path> del;
         for(std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
            if(it->path().filename().string().compare(0, pre.size(), pre) == 0) del.push_back(it->path());
         for(auto& p : del) std::filesystem::remove(p, ec);
      }
      say("removed %s (record %ld): %s", g.name.c_str(), g.rec + 1, g.why.c_str());
   }
   long left = pbx_users_trim();
   say("users: %zu removed, %d protected; %ld records%s", gone.size(), kept, left < 0 ? n : left, left >= 0 && left < n ? (", " + std::to_string(n - left) + " cut off").c_str() : "");
   return 0;
}

int
main(int argc, char **argv)
{
   pbx_log_args(argc, argv);
   S sysDir, dosDir;
   std::vector<S> a;
   for(int i = 1; i < argc; i++)
   {
      S x = argv[i];
      if(a.empty() && x.size() > 2 && x[0] == '-' && toupper((unsigned char)x[1]) == 'D') sysDir = x.substr(2);
      else if(a.empty() && x.size() > 2 && x[0] == '-' && x[1] == 'S') dosDir = x.substr(2);
      else a.push_back(x);
   }
   if(a.empty() || a[0] != "users")
   {
      printf("pbxmaint %s - PB-X maintenance\nusage: pbxmaint [-D<dir>] users [-n]\n"
             "users: removes the users marked deleted (PBX.INI [Maintenance], docs/MAINT.md); -n only shows them\n", PBX_VERSION);
      return a.empty() ? 0 : 2;
   }
   S why;
   if(!bbs_start(sysDir, dosDir, "PBXMAINT", why)) { fprintf(stderr, "pbxmaint: %s\n", why.c_str()); return 2; }
   PbxSettings st;
   st.load(bbs_dos.c_str());
   try { return users(st, a.size() > 1 && a[1] == "-n"); }
   catch(std::exception& e) { say("%s", e.what()); }
   catch(PbxExit&) { say("ended with an error"); }
   return 1;
}
