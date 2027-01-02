/*
 * echonotice.cpp - email to callers when somebody writes to them in the echomail areas
 *
 * For callers with a verified address who asked for it (menu function 94
 * "echomail", or the web site's account page): immediately, or once a day at
 * [Email] EchoNoticeTime.  Off until the sysop says [Email] EchoNotices = Yes,
 * and then off for each caller until he switches it on.
 *
 * Once a minute the size and the change counter of each echomail base is
 * looked at; only in one that changed the names of the new messages are
 * compared (JAM: in the index).  A message to a caller waits in the list
 * below until the others that come with it are there too, then one email
 * tells about all of them.  The message bases are only read: nothing of this
 * is ever posted or sent to a network.
 *
 * DATA\MAIL\NOTICES.TXT, tabs between the fields:
 *    A <base> <last message> <which message> <when it came> <state>   how far an area was looked through
 *    P <user> <found> <which> <base> <number> <from> <area> <subject> <date>   waits to be told
 *    T <which, and to whom> <time>      was told, or waits: never again
 *    M <user> <time>                    an email went out (EchoNoticeMax)
 * Bases are known by their files, messages by their MSGID: area and message
 * numbers change when areas are moved or packed.
 */
#include "mailcore.hpp"
#include "article.hpp"
#include "proboard.hpp"
#include "msgbase.hpp"
#include "pbx_callerset.hpp"
#include "pbx_platform.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <set>
#ifdef _WIN32
#define NOUSER                                       /* its MSG isn't ours */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

void mail_load_bbs(Message&, BbsMail&);              /* mailcore.cpp */

static const long OLD_DAYS  = 7;                     /* written longer ago: an import or a rescan, nobody is told */
static const long TOLD_DAYS = 60;
static const int  MOST_LISTED = 40;                  /* messages described in one email */
static const long MOST_BACK = 1000;                  /* how far back the last message is looked for in a base that was packed */
static const long GATHER = 50, GATHER_MOST = 300;    /* seconds: wait for more that comes with it */

typedef std::vector<std::string> Fields;

struct Seen { long num = 0; std::string id = "0"; unsigned long came = 0; std::string state; };
struct Waiting { std::string user, id, base, from, area, subj, date; long found = 0, num = 0; };
struct State
{
   std::map<std::string, Seen> areas;
   std::vector<Waiting> waiting;
   std::map<std::string, long> told;
   std::vector<std::pair<std::string, long>> mails;
};
struct Reader { User u; std::string name, alias; int how; unsigned long since; };

static std::string stateFile() { return g_mail().workDir + "/NOTICES.TXT"; }

static std::string
hash64(const std::string& s)
{
   unsigned long long h = 1469598103934665603ULL;
   for(unsigned char c : s) { h ^= c; h *= 1099511628211ULL; }
   char b[20];
   snprintf(b, sizeof b, "%016llx", h);
   return b;
}

static State
loadState()
{
   State s;
   FILE *f = fopen(stateFile().c_str(), "rb");
   if(!f) return s;
   char b[1024];
   while(fgets(b, sizeof b, f))
   {
      std::string l = b;
      while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      Fields v;
      for(size_t i = 0;;) { size_t e = l.find('\t', i); v.push_back(l.substr(i, e == std::string::npos ? e : e - i)); if(e == std::string::npos) break; i = e + 1; }
      auto num = [&](size_t i) { return strtol(v[i].c_str(), nullptr, 10); };
      if(v[0] == "A" && v.size() == 6) { Seen x; x.num = num(2); x.id = v[3]; x.came = strtoul(v[4].c_str(), nullptr, 10); x.state = v[5]; s.areas[v[1]] = x; }
      else if(v[0] == "P" && v.size() == 10)
      {
         Waiting w;
         w.user = v[1]; w.found = num(2); w.id = v[3]; w.base = v[4]; w.num = num(5); w.from = v[6]; w.area = v[7]; w.subj = v[8]; w.date = v[9];
         s.waiting.push_back(w);
      }
      else if(v[0] == "T" && v.size() == 3) s.told[v[1]] = num(2);
      else if(v[0] == "M" && v.size() == 3) s.mails.push_back({ v[1], num(2) });
   }
   fclose(f);
   return s;
}

/* "pbxmail notices" while the server runs: one at a time, or both would send */
struct OneAtATime
{
#ifdef _WIN32
   HANDLE h;
   OneAtATime() { h = CreateFileA((stateFile() + ".lck").c_str(), GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL); }
   ~OneAtATime() { if(mine()) CloseHandle(h); }
   bool mine() const { return h != INVALID_HANDLE_VALUE; }
#else
   int h;
   OneAtATime() { h = open((stateFile() + ".lck").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600); if(h >= 0 && flock(h, LOCK_EX | LOCK_NB)) { close(h); h = -1; } }
   ~OneAtATime() { if(h >= 0) close(h); }
   bool mine() const { return h >= 0; }
#endif
};

static bool
saveState(const State& s)
{
   const std::string path = stateFile(), tmp = path + ".new";
   FILE *f = fopen(tmp.c_str(), "wb");
   if(f)
   {
      for(auto& a : s.areas) fprintf(f, "A\t%s\t%ld\t%s\t%lu\t%s\n", a.first.c_str(), a.second.num, a.second.id.c_str(), a.second.came, a.second.state.c_str());
      for(const Waiting& w : s.waiting)
         fprintf(f, "P\t%s\t%ld\t%s\t%s\t%ld\t%s\t%s\t%s\t%s\n", w.user.c_str(), w.found, w.id.c_str(), w.base.c_str(), w.num, w.from.c_str(), w.area.c_str(), w.subj.c_str(), w.date.c_str());
      for(auto& t : s.told) fprintf(f, "T\t%s\t%ld\n", t.first.c_str(), t.second);
      for(auto& m : s.mails) fprintf(f, "M\t%s\t%ld\n", m.first.c_str(), m.second);
      bool ok = fflush(f) == 0 && !ferror(f);
#ifdef _WIN32
      ok = ok && _commit(_fileno(f)) == 0;           /* on the disk, also when the power goes */
#else
      ok = ok && fsync(fileno(f)) == 0;
#endif
      if(fclose(f) == 0 && ok)
      {
#ifdef _WIN32
         if(MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
#else
         if(rename(tmp.c_str(), path.c_str()) == 0) return true;
#endif
      }
      remove(tmp.c_str());
   }
   mail_log("!notices: can't write %s, nothing is sent", path.c_str());
   return false;
}

/* text for a line of the file and of the email: no control characters */
static std::string
plain(const char *s)
{
   std::string r = s;
   for(char& c : r) if((unsigned char)c < 32 || c == 127) c = ' ';
   return trim(r);
}

static bool same(const std::string& a, const std::string& b) { return !a.empty() && !strcasecmp_pbx(a.c_str(), b.c_str()); }

/* which message it is, wherever it lies */
static std::string
idOf(Message& msg)
{
   BbsMail m;
   mail_load_bbs(msg, m);
   std::string s = m.kludge("MSGID");
   if(s.empty())
   {
      s = m.from + "|" + m.to + "|" + m.subj + "|" + std::to_string((long long)m.when);
      for(const std::string& l : m.text) s += "\r" + l;
   }
   return hash64(s);
}

/* which base an area record has: its files, not its number */
static std::string
baseOf(const MsgArea& ma)
{
   std::string p = ma.msgBaseType == MSGBASE_HUDSON ? "HUDSON " + std::to_string(ma.hudsonBase) : ma.path;
   for(char& c : p) c = (unsigned char)c < 32 ? ' ' : c == '/' ? '\\' : char(toupper((unsigned char)c));
   return p;
}

/* changes when a message comes in.  JAM: without opening the base: change counter, first number, messages, index size */
static std::string
lookAt(MsgArea& ma)
{
   if(ma.msgBaseType != MSGBASE_JAM) return std::to_string(ma.highMsg()) + "/" + std::to_string(ma.numMsgs());
   auto host = [&](const char *ext)
   {
      char h[1024];
      pbx_host_path((std::string(ma.path) + ext).c_str(), h, sizeof h);
#ifndef _WIN32
      pbx_resolve_case(h, sizeof h);
#endif
      return std::string(h);
   };
   uint32_t h[7] = { 0 };                            /* signature, created, mod counter, active, password, first number */
   FILE *f = fopen(host(".JHR").c_str(), "rb");
   if(!f) return "none";
   const bool ok = fread(h, 4, 6, f) == 6;
   fclose(f);
   long size = -1;
   if((f = fopen(host(".JDX").c_str(), "rb"))) { if(fseek(f, 0, SEEK_END) == 0) size = ftell(f); fclose(f); }
   if(!ok || size < 0) return "none";
   char b[80];
   snprintf(b, sizeof b, "%lu/%lu/%lu/%ld", (unsigned long)h[2], (unsigned long)h[3], (unsigned long)h[5], size);
   return b;
}

/* may this caller read the area?  check_access and sysopAccess are for the caller who is on */
static bool
allowed(User& u, unsigned level, AccessFlags on, AccessFlags off)
{
   if(u.level < level) return false;
   for(int i = 1; i <= 32; i++) if((on.getflag(i) && !u.aFlags.getflag(i)) || (off.getflag(i) && u.aFlags.getflag(i))) return false;
   return true;
}
static bool
mayRead(User& u, MsgArea& ma)
{
   return allowed(u, ma.readLevel, ma.readFlags, ma.readFlagsNot) || allowed(u, ma.sysopLevel, ma.sysopFlags, ma.sysopFlagsNot) ||
          same(trim(ma.sysop), trim(u.name)) || same(trim(cfg.sysopname), trim(u.name));
}

/* who wants to be told, and has a verified address now */
static std::vector<Reader>
readers()
{
   std::vector<Reader> v;
   const long n = User::numUsers();
   User u;
   for(long r = 0; r < n; r++)
   {
      if(!u.read(r) || (u.uFlags & (UFLAG_DELETED | UFLAG_GUEST)) || !u.level || !u.name[0]) continue;
      if(!(u.pbxFlags & PBXU_VERIFIED) || !strchr(u.email, '@')) continue;
      Reader x;
      x.how = pbx_echo_notice_of(r, &x.since);
      if(x.how == PBX_ECHO_OFF) continue;
      x.u = u; x.name = trim(u.name); x.alias = trim(u.alias);
      v.push_back(x);
   }
   return v;
}

static bool
isEcho(const MsgArea& ma) { return ma.msgKind == MSG_ECHO || ma.msgKind == MSG_PVTECHO || ma.msgKind == MSG_QWK; }

/* a candidate whose header isn't there yet (it is being written): looked at once more */
static std::map<std::string, long> g_half;

/* the new messages of one area that changed */
static void
lookThrough(MsgArea& ma, const std::string& base, const std::string& state, const std::vector<Reader>& who, State& s)
{
   const int area = ma.areaNum;
   const long now = long(time(NULL));
   const bool known = s.areas.count(base) != 0;
   Seen was = known ? s.areas[base] : Seen(), next;
   next.state = state;
   long hi = ma.highMsg();
   const long low = std::max(1L, ma.lowMsg());
   if(hi < 0) hi = 0;
   if(known && !who.empty())
   {
      long from = low;
      Message x;
      if(was.num > 0)
      {
         from = was.num + 1;
         if(was.num > hi || !x.read(was.num, area) || x.num != was.num || idOf(x) != was.id)
         {
            /* packed or made anew: back to the message that was the last one, or to what came before it */
            long n = hi;
            for(; n >= low && hi - n < MOST_BACK; n--)
               if(x.read(n, area) && x.num == n && ((x.arrived && x.arrived < was.came) || idOf(x) == was.id)) break;
            from = n + 1;
         }
      }
      std::vector<std::string> names;
      for(const Reader& r : who) { names.push_back(r.name); if(!r.alias.empty()) names.push_back(r.alias); }
      std::vector<long> maybe;
      if(from <= hi && !ma.msgBase->maybeTo(ma, from - 1, names, maybe))
         for(long n = std::max(from, hi - MOST_BACK + 1); n <= hi; n++) maybe.push_back(n);
      for(long n : maybe)
      {
         if(n > hi) break;
         Message msg;
         if(!msg.read(n, area) || msg.num != n)
         {
            if(ma.msgBaseType != MSGBASE_JAM || g_half[base] == n) continue;
            g_half[base] = n;
            hi = n - 1;
            next.state = "again";
            break;
         }
         if(msg.attr & (MSGATTR_DELETED | MSGATTR_RECEIVED)) continue;
         const std::string to = plain(msg.to), by = plain(msg.from);
         std::string id;
         for(const Reader& r : who)
         {
            if(!same(to, r.name) && !same(to, r.alias)) continue;
            if(same(by, r.name) || same(by, r.alias)) continue;
            User u = r.u;
            if(!mayRead(u, ma)) continue;
            BbsMail m;
            mail_load_bbs(msg, m);
            if(m.when > 0 && now - long(m.when) > OLD_DAYS * 86400) continue;
            if(msg.arrived ? msg.arrived < r.since : m.when > 0 && pbx_arrived_now() - (unsigned long)(now - long(m.when)) < r.since) continue;
            if(id.empty()) id = idOf(msg);
            const std::string told = hash64(id + "|" + lower(r.name));
            if(s.told.count(told)) continue;
            s.told[told] = now;
            Waiting w;
            w.user = r.name; w.found = now; w.id = id; w.base = base; w.num = n; w.from = by; w.area = plain(ma.name); w.subj = plain(msg.subj);
            char d[40];
            snprintf(d, sizeof d, "%04d-%02d-%02d %02d:%02d", msg.postDate.year(), msg.postDate.month(), msg.postDate.day(), msg.postTime[0], msg.postTime[1]);
            w.date = d;
            s.waiting.push_back(w);
         }
      }
   }
   for(long n = hi; n >= low && hi - n < MOST_BACK; n--)              /* the last message there is */
   {
      Message x;
      if(!x.read(n, area) || x.num != n) continue;
      next.num = n; next.id = idOf(x); next.came = x.arrived;
      break;
   }
   s.areas[base] = next;
}

/* the message is still there and not read; false: no need to tell */
static bool
stillNew(const Waiting& w, const std::map<std::string, int>& numbers, User& u)
{
   auto it = numbers.find(w.base);
   MsgArea ma;
   if(it == numbers.end() || !ma.read(it->second) || !ma.msgBase || !mayRead(u, ma)) return false;
   Message m;
   const bool there = m.read(w.num, it->second) && m.num == w.num && idOf(m) == w.id;
   ma.msgBase->close();
   return !there || !(m.attr & (MSGATTR_DELETED | MSGATTR_RECEIVED));      /* it has another number now: told rather than lost */
}

/* the last time the clock showed EchoNoticeTime */
static long
lastDailyTime(long now)
{
   for(int back = 0; back < 3; back++)
   {
      time_t t = now;
      struct tm l = *localtime(&t);
      l.tm_mday -= back; l.tm_hour = g_mail().echoNoticeTime / 60; l.tm_min = g_mail().echoNoticeTime % 60; l.tm_sec = 0; l.tm_isdst = -1;
      const long at = long(mktime(&l));
      if(at <= now) return at;
   }
   return now;
}

static bool
sendNotice(const Reader& r, const std::vector<Waiting>& w, std::string& err, bool& permanent, bool& unsure)
{
   MailIdentity board;
   if(!mail_identity("Mail system", board, err)) { permanent = false; return false; }
   const std::string bbs = cp437_to_utf8(trim(cfg.bbsname).empty() ? g_mail().domain : trim(cfg.bbsname));
   const size_t n = w.size();
   std::string ids;
   for(const Waiting& x : w) ids += x.id;
   const std::string subject = n == 1 ? "A message for you on " + bbs : std::to_string(n) + " messages for you on " + bbs;
   const std::string head = "From: " + mail_mailbox(trim(cfg.bbsname).empty() ? board.name : trim(cfg.bbsname), board.addr) + "\r\n" +
                            "To: <" + std::string(r.u.email) + ">\r\nSubject: " + encode_words(subject) + "\r\n" +
                            "Date: " + format_date(time(NULL)) + "\r\n" +
                            "Message-ID: <echo." + hash64(ids + "|" + lower(r.name)) + "@" + g_mail().domain + ">\r\n" +
                            "Auto-Submitted: auto-generated\r\nX-Auto-Response-Suppress: All\r\n";
   std::vector<std::string> t;
   t.push_back(r.alias.empty() ? "Hello," : "Hello " + cp437_to_utf8(r.alias) + ",");
   t.push_back("");
   t.push_back(n == 1 ? "Somebody wrote to you in the message areas of " + bbs + ":" : "There are " + std::to_string(n) + " messages for you in the message areas of " + bbs + ":");
   for(size_t i = 0; i < n && i < size_t(MOST_LISTED); i++)
   {
      t.push_back("");
      t.push_back("From:    " + cp437_to_utf8(w[i].from));
      t.push_back("Area:    " + cp437_to_utf8(w[i].area));
      t.push_back("Subject: " + cp437_to_utf8(w[i].subj));
      t.push_back("Written: " + w[i].date);
   }
   if(n > size_t(MOST_LISTED)) { t.push_back(""); t.push_back("... and " + std::to_string(n - MOST_LISTED) + " more."); }
   t.push_back("");
   t.push_back("Read and answer " + std::string(n == 1 ? "it" : "them") + " on the BBS. An answer to this email doesn't reach the writer" + (n == 1 ? "." : "s."));
   t.push_back("");
   t.push_back("--");
   t.push_back("You get this because you switched on email about echomail for you, " + std::string(r.how == PBX_ECHO_NOW ? "immediately" : "once a day") + ".");
   t.push_back("To stop it, switch it off in your settings on the BBS" + std::string(g_mail().webSite ? ", or on your account page of its web site." : "."));
   return smtp_send(board.addr, { r.u.email }, mail_mime(head, t, {}), err, permanent, &unsure);
}

/* once a minute from pbxmail's server.  now: don't wait for more that comes with it, or for the daily time ("pbxmail notices") */
int
echo_notices(bool atOnce)
{
   static std::map<std::string, long> later;         /* the relay didn't take it: not before this time */
   static bool wasOn = true;
   if(!g_mail().echoNotices)
   {
      if(!wasOn) return 0;
      State s = loadState();                         /* switched on again: nothing that came meanwhile */
      if(s.areas.empty() && s.waiting.empty()) { wasOn = false; return 0; }
      s.areas.clear(); s.waiting.clear();
      if(saveState(s)) wasOn = false;
      return 0;
   }
   wasOn = true;
   OneAtATime lock;
   if(!lock.mine())
   {
      if(atOnce) mail_log("!notices: another pbxmail is busy with them, or %s.lck can't be written", stateFile().c_str());
      return 0;
   }
   State s = loadState();
   bool changed = false;
   const long start = long(time(NULL));
   std::vector<Reader> who;
   bool haveWho = false;
   auto want = [&] { if(!haveWho) { who = readers(); haveWho = true; } };
   std::map<std::string, int> numbers;
   int high;
   {
      std::lock_guard<std::mutex> g(g_pbLock);
      MsgArea::close();                              /* areas may have been added or changed */
      high = MsgArea::highAreaNum();
   }
   for(int i = 1; i <= high; i++)
   {
      std::lock_guard<std::mutex> g(g_pbLock);       /* area by area: the mail servers wait for it */
      MsgArea ma;
      if(!ma.read(i) || !ma.msgBase || !isEcho(ma)) continue;
      const std::string base = baseOf(ma);
      if(base.empty() || !numbers.insert({ base, i }).second) continue;
      const std::string state = lookAt(ma);
      auto it = s.areas.find(base);
      if(state == "none" || (it != s.areas.end() && it->second.state == state)) { if(ma.msgBaseType != MSGBASE_JAM) ma.msgBase->close(); continue; }
      want();
      ma.msgBase->close();                           /* not what was read before */
      lookThrough(ma, base, state, who, s);
      ma.msgBase->close();
      changed = true;
   }
   for(auto it = s.areas.begin(); it != s.areas.end(); ) if(numbers.count(it->first)) ++it; else { it = s.areas.erase(it); changed = true; }
   for(auto it = s.told.begin(); it != s.told.end(); ) if(start - it->second <= TOLD_DAYS * 86400) ++it; else { it = s.told.erase(it); changed = true; }
   for(size_t i = s.mails.size(); i-- > 0; ) if(start - s.mails[i].second >= 86400) { s.mails.erase(s.mails.begin() + long(i)); changed = true; }
   for(size_t i = s.waiting.size(); i-- > 0; ) if(start - s.waiting[i].found > OLD_DAYS * 86400) { s.waiting.erase(s.waiting.begin() + long(i)); changed = true; }
   if(changed && !saveState(s)) return 0;
   if(s.waiting.empty()) return 0;

   /* whose turn is it? */
   {
      std::lock_guard<std::mutex> g(g_pbLock);
      want();
   }
   std::map<std::string, std::vector<Waiting>> lists;
   for(const Waiting& w : s.waiting) lists[w.user].push_back(w);
   int sent = 0;
   for(auto& l : lists)
   {
      const std::string& user = l.first;
      auto drop = [&] { for(size_t i = s.waiting.size(); i-- > 0; ) if(s.waiting[i].user == user) s.waiting.erase(s.waiting.begin() + long(i)); };
      const Reader *r = nullptr;
      for(const Reader& x : who) if(x.name == user) r = &x;
      if(!r) { drop(); if(!saveState(s)) return sent; continue; }      /* switched off, or the address isn't verified any more */
      long oldest = l.second.front().found, newest = oldest;
      for(const Waiting& w : l.second) { oldest = std::min(oldest, w.found); newest = std::max(newest, w.found); }
      if(!atOnce)
      {
         if(later.count(user) && start < later[user]) continue;
         if(r->how == PBX_ECHO_DAILY ? oldest >= lastDailyTime(start) : start - newest < GATHER && start - oldest < GATHER_MOST) continue;
      }
      int today = 0;
      for(auto& m : s.mails) today += m.first == user;
      if(r->how == PBX_ECHO_NOW && g_mail().echoNoticeMax > 0 && today >= g_mail().echoNoticeMax) continue;      /* they wait, and come in one email */
      std::vector<Waiting> tell;
      {
         std::lock_guard<std::mutex> g(g_pbLock);
         User u = r->u;
         for(const Waiting& w : l.second) if(stillNew(w, numbers, u)) tell.push_back(w);
      }
      /* written down before it goes out: a stop in the middle can lose a notice, never send it twice */
      drop();
      if(!tell.empty()) s.mails.push_back({ user, start });
      if(!saveState(s)) return sent;
      if(tell.empty()) continue;
      std::string err;
      bool permanent = false, unsure = false;
      if(sendNotice(*r, tell, err, permanent, unsure))
      {
         later.erase(user);
         sent++;
         mail_log("notice to %s about %d message(s)", user.c_str(), int(tell.size()));
         continue;
      }
      if(unsure)                                     /* it may have arrived: never a second one */
      {
         mail_log("!notice to %s: %s - no answer after the whole email, not sent again", user.c_str(), err.c_str());
         continue;
      }
      mail_log("!notice to %s: %s%s", user.c_str(), err.c_str(), permanent ? " - given up" : " - will retry");
      s.mails.pop_back();
      if(!permanent)
      {
         s.waiting.insert(s.waiting.end(), tell.begin(), tell.end());
         later[user] = start + std::max(1, g_mail().retryMinutes) * 60L;
      }
      if(!saveState(s)) return sent;
   }
   return sent;
}
