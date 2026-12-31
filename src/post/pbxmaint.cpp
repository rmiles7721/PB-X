/*
 * pbxmaint - PB-X maintenance, nightly and weekly (docs/MAINT.md)
 *
 *   pbxmaint [-D<dir>] users [-n]     removes the users marked deleted; -n: only says who
 *                     messages [-n]  message areas: too old or too many go, pack, reply links
 *                     files [-n]     file lists: files that aren't there go
 *                     weekly [-n]    messages and files, as [Maintenance] says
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
#include <map>
#include <set>
#include <sys/stat.h>
#include "proboard.hpp"
#include "session.hpp"
#include "bbsdata.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_version.h"
#include "pbx_jampack.hpp"
#include "ftncfg.hpp"
#include "ftnarc.hpp"
#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  define NOUSER
#  define NOGDI
#  include <windows.h>
#else
#  include <unistd.h>
#endif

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

static S data_dos() { return pbx_data_dir() ? bbs_dos + "DATA\\" : bbs_dos; }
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

static S
size(long long n)
{
   char b[40];
   if(n >= 10LL << 20) snprintf(b, sizeof b, "%.1f MB", double(n) / (1 << 20)); else snprintf(b, sizeof b, "%lld KB", (n + 1023) / 1024);
   return b;
}

/* ------------------------------------------------------------ messages */
/* too old, received long ago, or more than the area may hold (pbxcfg, F6) */
struct Seen { long num; long age, rcv; bool stay; };

static std::vector<long>
to_purge(const MsgArea& ma, std::vector<Seen>& v)            /* v: oldest first */
{
   std::vector<long> out;
   std::vector<char> gone(v.size(), 0);
   long left = long(v.size());
   for(size_t i = 0; i < v.size(); i++)
      if(!v[i].stay && ((ma.msgKillDays && v[i].age > ma.msgKillDays) || (ma.rcvKillDays && v[i].rcv > ma.rcvKillDays))) { gone[i] = 1; left--; }
   for(size_t i = 0; ma.maxMsgs && left > ma.maxMsgs && i < v.size(); i++)
      if(!gone[i] && !v[i].stay) { gone[i] = 1; left--; }
   for(size_t i = 0; i < v.size(); i++) if(gone[i]) out.push_back(v[i].num);
   return out;
}

static long
days_ago(const Date& d)
{
   if(d.year() < 1981) return -1;
   return long(Date(TODAY) - d);
}

static int
messages(const PbxSettings& st, bool dry)
{
   const char *M = "Maintenance";
   const bool purge = yes(st.get(M, "PurgeMessages", "Yes")), pack = yes(st.get(M, "PackMessages", "Yes")), link = yes(st.get(M, "LinkMessages", "Yes"));
   int errors = 0;
   const S flag = bbs_host(data_dos() + "PACKING.FLG");
   if(!dry)
   {
      S m;
      if(jam_recover(flag, m)) { say("%s", m.c_str()); if(m[0] == '!') return 1; }
   }
   /* not while pbxtoss runs, and it not while we do */
   FtnConfig fc;
   S lock;
   {
      struct stat x;
      if(!dry && !stat(bbs_host(bbs_dos + "FTN.INI").c_str(), &x)) { fc.load(bbs_dos.c_str()); lock = fc.workDir + "/PBXTOSS"; }
   }
   if(!lock.empty())
   {
      int i = 0;
      while(!ftn_bso_lock(lock))
      {
         if(++i > 120) { say("!pbxtoss is running all the time (%s.bsy): the message areas stay as they are", lock.c_str()); return 1; }
#ifdef _WIN32
         Sleep(5000);
#else
         sleep(5);
#endif
      }
   }
   struct Unlock { const S& l; ~Unlock() { if(!l.empty()) ftn_bso_unlock(l); } } unlock{ lock };

   long areas = 0, removed = 0, linked = 0, packed = 0, busy = 0;
   long long won = 0;
   std::set<S> done;
   const time_t now = time(NULL);
   for(int a = 1; a <= MsgArea::highAreaNum(); a++)
   {
      MsgArea ma;
      if(!ma.read(a) || !ma.name[0] || !ma.msgBase) continue;
      const S name = bbs_trim(ma.name);
      areas++;
      if(ma.msgBaseType != MSGBASE_JAM)
      {
         /* Hudson, Squish, *.MSG: only the limits */
         if(!purge || (!ma.msgKillDays && !ma.rcvKillDays && !ma.maxMsgs)) continue;
         std::vector<Seen> v;
         const long hi = ma.highMsg();
         for(long n = ma.lowMsg(); n > 0 && n <= hi; n++)
         {
            Message m(a);
            if(!m.read(n) || m.num != n || m.testFlag(MSGATTR_DELETED)) continue;
            Seen s;
            s.num = n; s.age = days_ago(m.postDate);
            s.rcv = m.testFlag(MSGATTR_RECEIVED) ? (m.recvDate.year() > 1980 ? days_ago(m.recvDate) : s.age) : -1;
            s.stay = m.testFlag(MSGATTR_LOCKED) || m.testFlag(MSGATTR_UNSENT_ECHO) || m.testFlag(MSGATTR_UNSENT_NET) ||
                     (ma.msgKind != MSG_LOCAL && m.testFlag(MSGATTR_LOCAL) && !m.testFlag(MSGATTR_SENT));
            v.push_back(s);
         }
         std::vector<long> go = to_purge(ma, v);
         long k = 0;
         for(size_t i = go.size(); i-- > 0; )                /* from the end: Squish counts again after each one */
         {
            if(dry) { k++; continue; }
            Message m(a);
            if(m.read(go[i]) && m.num == go[i]) { m.remove(); k++; }
         }
         if(k) say("area %d %s: %ld of %zu messages %s", a, name.c_str(), k, v.size(), dry ? "to remove" : "removed");
         removed += k;
         continue;
      }
      const S base = bbs_host(ma.path);
      if(!done.insert(base).second) continue;                /* two areas on one base */
      jamMsgBase->close();
      std::error_code ec;
      if(!std::filesystem::exists(bbs_host(S(ma.path) + ".JHR"), ec)) continue;
      S why, what;
      std::vector<long> go;
      size_t had = 0;
      if(purge && (ma.msgKillDays || ma.rcvKillDays || ma.maxMsgs))
      {
         std::vector<JamMsgInfo> v;
         if(!jam_scan(base, v, why)) { say("!area %d %s: %s", a, name.c_str(), why.c_str()); errors++; continue; }
         had = v.size();
         std::vector<Seen> s;
         /* JAM keeps local time as if it were UTC */
         struct tm t = *localtime(&now);
         const long today = long((long long)now + (
#ifdef _WIN32
            (long long)_mkgmtime(&t) - now
#else
            (long long)timegm(&t) - now
#endif
            )) / 86400;
         for(const JamMsgInfo& m : v)
         {
            Seen x;
            const uint32_t when = m.processed > 86400 ? m.processed : m.written;
            x.num = m.num; x.age = when > 86400 ? today - long(when / 86400) : -1;
            x.rcv = (m.attribute & 8) ? (m.received > 86400 ? today - long(m.received / 86400) : x.age) : -1;       /* read by who it is to */
            x.stay = (m.attribute & 0x40000000u) || (ma.msgKind != MSG_LOCAL && (m.attribute & 1) && !(m.attribute & 0x10));   /* locked; not sent yet */
            s.push_back(x);
         }
         go = to_purge(ma, s);
         why.clear();
         long k = dry ? long(go.size()) : jam_delete(base, go, why);
         if(!why.empty()) { say("!area %d %s: %s", a, name.c_str(), why.c_str()); errors++; }
         if(k) what += std::to_string(k) + " of " + std::to_string(had) + (dry ? " messages to remove" : " messages removed");
         removed += k;
      }
      if(link || (!go.empty() && !dry))
      {
         why.clear();
         long k = jam_link(base, why, dry);
         if(k < 0) { say("!area %d %s: %s", a, name.c_str(), why.c_str()); errors++; }
         else if(k) { what += (what.empty() ? "" : ", ") + S("reply links of ") + std::to_string(k) + (dry ? " to set" : " set"); linked += k; }
      }
      if(pack)
      {
         JamPacked p;
         why.clear();
         int k = jam_pack(base, flag, p, why, dry);
         if(k < 0) { say("area %d %s: not packed: %s", a, name.c_str(), why.c_str()); busy++; }
         if(k > 0) { what += (what.empty() ? "" : ", ") + S(dry ? "to pack: " : "packed: ") + size(p.before) + " -> " + size(p.after); packed++; won += p.before - p.after; }
      }
      if(!what.empty()) say("area %d %s: %s", a, name.c_str(), what.c_str());
      if(ec) ec.clear();
   }
   say("messages: %ld areas; %ld messages %s, reply links of %ld %s, %ld areas %s (%s less)%s%s", areas, removed, dry ? "to remove" : "removed", linked, dry ? "to set" : "set",
       packed, dry ? "to pack" : "packed", size(won).c_str(), busy ? (", " + std::to_string(busy) + " not packed").c_str() : "", dry ? "; nothing changed (-n)" : "");
   return errors ? 1 : 0;
}

/* --------------------------------------------------------------- files */
static S up(S s) { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }

/* the files of a folder that aren't empty; false: the folder can't be read */
static bool
folder(const S& dos, std::set<S>& out)
{
   S d = dos;
   while(d.size() > 3 && (d.back() == '\\' || d.back() == '/')) d.pop_back();
#ifdef _WIN32
   /* the sizes come with the names: asking for each file takes minutes over a network */
   WIN32_FIND_DATAA fd;
   S h = bbs_host(d);
   if(h.empty()) return false;
   if(h.back() != '\\') h += '\\';
   HANDLE f = FindFirstFileExA((h + "*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);
   if(f == INVALID_HANDLE_VALUE) return false;
   do
      if(!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (fd.nFileSizeLow || fd.nFileSizeHigh)) out.insert(up(fd.cFileName));
   while(FindNextFileA(f, &fd));
   const bool all = GetLastError() == ERROR_NO_MORE_FILES;
   FindClose(f);
   return all;
#else
   std::error_code ec;
   std::filesystem::directory_iterator it(bbs_host(d), ec), end;
   if(ec) return false;
   for(; it != end; it.increment(ec))
   {
      if(ec) return false;
      std::error_code e2;
      if(!it->is_regular_file(e2)) continue;
      auto n = it->file_size(e2);
      if(e2 || n) out.insert(up(it->path().filename().string()));
   }
   return !ec;
#endif
}

/* a letter outside ASCII: the folder may write it another way */
static bool odd(const S& s) { for(char c : s) if((unsigned char)c >= 128) return true; return false; }

static bool
put(const S& path, const S& d)
{
   const S t = path + ".$$$";
   FILE *f = fopen(t.c_str(), "wb");
   if(!f) return false;
   bool ok = d.empty() || fwrite(d.data(), d.size(), 1, f) == 1;
   if(fclose(f)) ok = false;
   std::error_code ec;
   if(ok) { std::filesystem::rename(t, path, ec); ok = !ec; }
   if(!ok) remove(t.c_str());
   return ok;
}

/* the entry's name when a line of a file list starts one (listfile.cpp) */
static S
entry_name(const S& l)
{
   const unsigned char c = l.empty() ? 0 : (unsigned char)l[0];
   if(c == '"') { size_t p = l.find('"', 1); return l.substr(1, p == S::npos ? S::npos : p - 1); }
   if(c <= ' ' || strchr("-+|!;*", c)) return "";
   return l.substr(0, l.find_first_of(" \t\r\n"));
}

static int
files(const PbxSettings&, bool dry)
{
   long areas = 0, entries = 0, removed = 0, changed = 0, skipped = 0;
   int errors = 0;
   std::set<std::pair<int, S>> gone;                        /* for the index */
   { std::error_code ec; if(!std::filesystem::exists(bbs_host(bbs_dos + "FILECFG.PRO"), ec)) { say("files: no file areas"); return 0; } }
   const S bak = data_dos() + "LISTBAK";
   for(int a = 1; a <= FileArea::highAreaNum(); a++)
   {
      FileArea fa;
      if(!fa.read(a) || !fa.name[0] || !fa.filepath[0] || fa.cdrom) continue;
      areas++;
      const S name = bbs_trim(fa.name), list = bbs_host(fa.listpath);
      S d;
      bbs_read_file(list, d);
      if(d.empty()) continue;
      /* the area's folders */
      std::vector<S> dirs(1, fa.filepath);
      {
         S c;
         bbs_read_file(bbs_host(bbs_dos + "FA_" + std::to_string(a) + ".CTL"), c);
         for(size_t i = 0; i < c.size(); )
         {
            size_t e = c.find('\n', i); if(e == S::npos) e = c.size();
            S l = bbs_trim(c.substr(i, e - i));
            while(!l.empty() && (l.back() == '\r' || l.back() == 26)) l.pop_back();
            if(!l.empty()) dirs.push_back(l);
            i = e + 1;
         }
      }
      std::set<S> there;
      bool ok = true;
      for(const S& x : dirs) if(!folder(x, there)) { say("area %d %s: %s can't be read, the list stays as it is", a, name.c_str(), x.c_str()); ok = false; break; }
      if(!ok) { skipped++; continue; }
      S out;
      std::vector<S> lost;
      long n = 0;
      bool drop = false;                                     /* in an entry that goes: its description goes too */
      for(size_t i = 0; i < d.size(); )
      {
         size_t e = d.find('\n', i); e = e == S::npos ? d.size() : e + 1;
         const S l = d.substr(i, e - i);
         i = e;
         const S f = entry_name(l);
         if(!f.empty())
         {
            n++;
            drop = f.find_first_of("\\/:*?") == S::npos && !odd(f) && !there.count(up(f));
            if(drop) lost.push_back(f);
         }
         else if(drop)
         {
            size_t k = l.find_first_not_of(" \t");
            if(k == S::npos || !strchr("+|!", l[k])) drop = false;
         }
         if(!drop) out += l;
      }
      entries += n;
      if(lost.empty()) continue;
      if(long(lost.size()) == n && n > 1)
      { say("area %d %s: none of its %ld files is in %s: is that folder right?  The list stays as it is", a, name.c_str(), n, fa.filepath); skipped++; continue; }
      if(!dry)
      {
         S again;
         pbx_mkdir(bak.c_str());
         if(!copy(list, bbs_host(bak + "\\" + std::to_string(a) + ".BBS"))) { say("!area %d %s: can't copy the list to %s", a, name.c_str(), bak.c_str()); errors++; continue; }
         bbs_read_file(list, again);
         if(again != d) { say("area %d %s: the list changed just now, next time", a, name.c_str()); skipped++; continue; }
         if(!put(list, out)) { say("!area %d %s: can't write %s", a, name.c_str(), fa.listpath); errors++; continue; }
      }
      for(const S& f : lost) { say("area %d %s: %s %s", a, name.c_str(), f.c_str(), dry ? "isn't there" : "isn't there, removed from the list"); gone.insert({ a, up(f) }); }
      removed += long(lost.size());
      changed++;
   }
   if(!dry && !gone.empty())
   {
      /* the index of all files: name[13] and area; long names in the text file */
      S p = bbs_host(bbs_dos + "FILESIDX.PB"), d, o;
      bbs_read_file(p, d);
      for(size_t i = 0; i + 15 <= d.size(); i += 15)
      {
         char n[14]; memcpy(n, d.data() + i, 13); n[13] = 0;
         const int ar = (unsigned char)d[i + 13] | (unsigned char)d[i + 14] << 8;
         if(!gone.count({ ar, up(n) })) o.append(d, i, 15);
      }
      if(o.size() < d.size() && d.size() % 15 == 0 && !put(p, o)) { say("!can't write FILESIDX.PB"); errors++; }
      p = bbs_host(bbs_dos + "FILESIDX.PBX"); d.clear(); o.clear();
      bbs_read_file(p, d);
      for(size_t i = 0; i < d.size(); )
      {
         size_t e = d.find('\n', i); e = e == S::npos ? d.size() : e + 1;
         S l = d.substr(i, e - i), n;
         i = e;
         size_t t = l.find('\t');
         if(t != S::npos) { n = l.substr(t + 1); while(!n.empty() && (n.back() == '\r' || n.back() == '\n')) n.pop_back(); }
         if(t == S::npos || !gone.count({ atoi(l.c_str()), up(n) })) o += l;
      }
      if(o.size() < d.size() && !put(p, o)) { say("!can't write FILESIDX.PBX"); errors++; }
   }
   say("files: %ld areas, %ld files; %ld in %ld areas %s%s%s", areas, entries, removed, changed, dry ? "aren't there" : "weren't there and are out of the lists",
       skipped ? (", " + std::to_string(skipped) + " areas left alone").c_str() : "", dry ? "; nothing changed (-n)" : "");
   return errors ? 1 : 0;
}

static int
run(int argc, char **argv)
{
   pbx_log_args(argc, argv);
   S sysDir, dosDir;
   std::vector<S> a;
   for(int i = 1; i < argc; i++)
   {
      S x = argv[i];
      if(a.empty() && x.size() > 2 && x[0] == '-' && toupper((unsigned char)x[1]) == 'D') sysDir = x.substr(2);
      else if(a.empty() && x.size() > 2 && x[0] == '-' && x[1] == 'S') dosDir = x.substr(2);
      else if(a.empty() && x.size() > 4 && x[0] == '-' && x[1] == 'M')
      {
         S m = x.substr(2);
         size_t eq = m.find('=');
         if(eq == 1 || (eq == 2 && m[1] == ':')) pbx_map_drive(m[0], m.substr(eq + 1).c_str());
         else if(eq != S::npos) pbx_map_dir(m.substr(0, eq).c_str(), m.substr(eq + 1).c_str());
      }
      else a.push_back(x);
   }
   if(a.empty() || (a[0] != "users" && a[0] != "messages" && a[0] != "files" && a[0] != "weekly"))
   {
      printf("pbxmaint %s - PB-X maintenance\nusage: pbxmaint [-D<dir>] [-M<dir>=<folder>] users | messages | files | weekly [-n]\n"
             "users:    removes the users marked deleted\n"
             "messages: message areas: old messages go (the area's limits), pack, reply links\n"
             "files:    takes files that aren't there out of the file lists\n"
             "weekly:   messages and files\n"
             "-n only says what it would do.  Settings: PBX.INI [Maintenance], docs/MAINT.md\n", PBX_VERSION);
      return a.empty() ? 0 : 2;
   }
   S why;
   if(!bbs_start(sysDir, dosDir, "PBXMAINT", why)) { fprintf(stderr, "pbxmaint: %s\n", why.c_str()); return 2; }
   PbxSettings st;
   st.load(bbs_dos.c_str());
   const bool dry = a.size() > 1 && a[1] == "-n";
   try
   {
      if(a[0] == "users") return users(st, dry);
      if(a[0] == "messages") return messages(st, dry);
      if(a[0] == "files") return files(st, dry);
      int r = 0;
      if(yes(st.get("Maintenance", "PurgeMessages", "Yes")) || yes(st.get("Maintenance", "PackMessages", "Yes")) || yes(st.get("Maintenance", "LinkMessages", "Yes"))) r = messages(st, dry);
      if(yes(st.get("Maintenance", "MissingFiles", "Yes")) && files(st, dry)) r = 1;
      return r;
   }
   catch(std::exception& e) { say("%s", e.what()); }
   catch(PbxExit&) { say("ended with an error"); }
   return 1;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxmaint", run, argc, argv, [](const std::string& s) { say("%s", s.c_str()); }); }
