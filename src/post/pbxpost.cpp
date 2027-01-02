/*
 * pbxpost.cpp - PB-X: posts texts in message areas, from an event or a script
 *
 *   pbxpost [-D<dir>] ads [number or name]     the messages of PBX.INI [Post 1], [Post 2] ...
 *   pbxpost [-D<dir>] text <area[,area]> <from> <to> <subject> <file> [address]
 *   pbxpost [-D<dir>] areas                    the areas, one a line, for scripts
 *   pbxpost [-D<dir>] listed [yyyymmdd]        looks for files that came into the lists; the ones since that day, for scripts
 *   pbxpost [-D<dir>] bbslist [show]           the board's entry for the Synchronet BBS List, once a month
 *
 * What Mystic's MUTIL does with [PostTextFiles].  ANSI files go in as they are,
 * without their SAUCE record.  docs/POST.md
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <sys/stat.h>
#define Use_MsgBase
#define Use_LinkedList
#include "pbx_dbglog.hpp"
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_version.h"
#include "bbsdata.hpp"
#include "bbslist.hpp"
#include "pbx_listed.hpp"
#ifdef _WIN32
#  include <direct.h>
#  define chdir _chdir
#else
#  include <unistd.h>
#endif

typedef std::string S;

static void say(const char *fmt, ...)
{
   char b[600], t[32];
   va_list va; va_start(va, fmt); vsnprintf(b, sizeof b, fmt, va); va_end(va);
   puts(b);
   time_t now = time(nullptr);
   strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S", localtime(&now));
   if(FILE *f = fopen(bbs_host(bbs_dos + "LOGS\\POST.LOG").c_str(), "ab")) { fprintf(f, "%s  %s\r\n", t, b); fclose(f); }
}

static S dated(S s)                      /* {date} {bbs} in a subject */
{
   char d[32];
   time_t now = time(nullptr);
   strftime(d, sizeof d, "%d %b %Y", localtime(&now));
   for(size_t p; (p = s.find("{date}")) != S::npos;) s.replace(p, 6, d);
   for(size_t p; (p = s.find("{bbs}")) != S::npos;) s.replace(p, 5, (char *)cfg.bbsname);
   return s;
}

static bool postText(const S& t, const S& areas, const S& from, const S& to, const S& subject, const S& address);

/* true: posted in every area */
static bool post(const S& areas, const S& from, const S& to, const S& subject, const S& file, const S& address)
{
   S d;
   if(!bbs_read_file(bbs_host(file), d) || d.empty()) { say("can't read %s", file.c_str()); return false; }
   size_t end = d.find('\x1A');
   if(end != S::npos) d.resize(end);
   S t;
   bool start = true;
   for(char c : d)                       /* CR LF line ends; a line of the file is never a control line */
   {
      if(c == '\r' || !c) continue;
      if(start && c == 1) continue;
      if(c == '\n') { t += "\r\n"; start = true; continue; }
      t += c; start = false;
   }
   if(!start) t += "\r\n";
   return postText(t, areas, from, to, dated(subject), address);
}

static bool postText(const S& t, const S& areas, const S& from, const S& to, const S& subject, const S& address)
{
   bool all = true;
   size_t i = 0;
   while(i < areas.size())
   {
      size_t e = areas.find_first_of(", ;", i); if(e == S::npos) e = areas.size();
      S one = areas.substr(i, e - i);
      i = e + 1;
      if(one.empty()) continue;
      int a = atoi(one.c_str());
      MsgArea ma;
      if(a < 1 || !ma.read(a) || !ma.name[0]) { say("there is no message area %s", one.c_str()); all = false; continue; }
      Message msg(a);
      snprintf(msg.from, sizeof msg.from, "%s", from.empty() ? (char *)cfg.sysopname : from.c_str());
      snprintf(msg.to, sizeof msg.to, "%s", to.empty() ? "All" : to.c_str());
      snprintf(msg.subj, sizeof msg.subj, "%s", subject.substr(0, 71).c_str());
      if(ma.msgKind == MSG_NET)
      {
         int z = 0, n = 0, f = 0, p = 0;
         if(sscanf(address.c_str(), "%d:%d/%d.%d", &z, &n, &f, &p) < 3 || z < 1) { say("area %d is netmail: it needs an address (zone:net/node)", a); all = false; continue; }
         msg.destZone = z; msg.destNet = n; msg.destNode = f; msg.destPoint = p;
         msg.attr |= MSGATTR_PRIVATE;
      }
      FILE *f = fopen("MSGTMP", "wb");
      if(!f || fwrite(t.data(), 1, t.size(), f) != t.size()) { if(f) fclose(f); say("can't write MSGTMP"); return false; }
      fclose(f);
      msg.postDate.today();
      msg.postTime.now();
      long nr = msg.add();
      remove("MSGTMP");
      if(nr < 1) { say("area %d: the message could not be saved", a); all = false; continue; }
      say("posted \"%s\" in area %d (%s)", (char *)msg.subj, a, bbs_trim(ma.name).c_str());
   }
   return all;
}

/* the entry for the Synchronet BBS List: show it, or post it when this month's is due */
static int bbsList(const PbxSettings& st, bool show)
{
   const S on = st.get("BBSList", "Enabled", "No");
   if(!show && (on.empty() || !strchr("YyTt1", on[0]))) { puts("the Synchronet BBS List is off (pbxcfg, Networks)"); return 0; }
   char today[16];
   time_t now = time(nullptr);
   strftime(today, sizeof today, "%Y-%m-%d", localtime(&now));
   S why;
   BbsListLog done;
   if(!show)
   {
      if(!done.open(bbs_data + "BBSLIST.DAT", why)) { say("BBS list: %s", why.c_str()); return 1; }
      if(!bbslist_due(done.last, today, st.number("BBSList", "Day", 1, 1, 28), why)) { printf("nothing to do: %s\n", why.c_str()); return 0; }
   }
   const BbsListEntry e = bbslist_entry(st);
   if(show) printf("From:    %s\nTo:      SBL\nSubject: %s\nArea:    %d\n\n%s\n", e.from.c_str(), e.subject.c_str(), e.area, e.text.c_str());
   for(const S& p : e.problems) { if(show) printf("PROBLEM: %s\n", p.c_str()); else say("BBS list: %s", p.c_str()); }
   if(!e.problems.empty()) return 1;
   if(show) return 0;
   if(!done.write(today)) { say("BBS list: can't write BBSLIST.DAT, so nothing is posted"); return 1; }
   return postText(e.text, std::to_string(e.area), e.from, "SBL", e.subject, "") ? 0 : 1;
}

static int run(int argc, char **argv)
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
   if(a.empty() || !(a[0] == "areas" || (a[0] == "listed" && (a.size() == 1 || (a.size() == 2 && a[1].size() == 8 && a[1].find_first_not_of("0123456789") == S::npos))) || a[0] == "ads" || (a[0] == "bbslist" && (a.size() == 1 || (a.size() == 2 && a[1] == "show"))) || (a[0] == "text" && a.size() >= 6)))
   {
      printf("pbxpost %s - PB-X: posts texts in message areas\n"
             "usage: pbxpost [-D<dir>] ads [number or name]\n"
             "       pbxpost [-D<dir>] text <area[,area]> <from> <to> <subject> <file> [address]\n"
             "       pbxpost [-D<dir>] areas\n"
             "       pbxpost [-D<dir>] listed [yyyymmdd]\n"
             "       pbxpost [-D<dir>] bbslist [show]\n"
             "ads: the messages of pbxcfg, Messages to post (PBX.INI [Post 1] ...); docs/POST.md\n"
             "bbslist: the board's entry for the Synchronet BBS List, once a month; show: only shows it\n", PBX_VERSION);
      return a.empty() ? 0 : 2;
   }
   S why;
   if(!bbs_start(sysDir, dosDir, "PBXPOST", why)) { fprintf(stderr, "pbxpost: %s\n", why.c_str()); return 2; }
   pbx_mkdir((bbs_dos + "LOGS").c_str());
   if(a[0] == "areas")
   {
      for(int n = 1; n <= FileArea::highAreaNum(); n++)
      {
         FileArea fa;
         if(fa.read(n) && fa.name[0]) printf("file|%d|%s|%s|%s|%s\n", n, bbs_trim(fa.name).c_str(), bbs_host(fa.listpath).c_str(), bbs_host(fa.filepath).c_str(), fa.newFiles() ? "new" : "quiet");
      }
      for(int n = 1; n <= MsgArea::highAreaNum(); n++)
      {
         MsgArea ma;
         if(ma.read(n) && ma.name[0]) printf("msg|%d|%s|%s\n", n, bbs_trim(ma.name).c_str(), ma.msgKind == MSG_LOCAL ? "local" : ma.msgKind == MSG_NET ? "net" : "echo");
      }
      return 0;
   }
   if(a[0] == "listed")
   {
      int files = 0, looked = 0, bad = 0;
      const int since = a.size() > 1 ? atoi(a[1].c_str()) : 0;
      for(int n = 1; n <= FileArea::highAreaNum(); n++)
      {
         FileArea fa;
         if(!fa.read(n) || !fa.name[0] || !fa.filepath[0]) continue;
         PbxListedDays days;
         S why;
         int fresh = 0;
         looked++;
         if(!pbx_listed(fa, days, why, &fresh)) { bad++; say("area %d %s: %s", n, bbs_trim(fa.name).c_str(), why.c_str()); }
         files += fresh;
         if(since) for(auto& d : days) if(d.second >= since) printf("listed|%d|%08d|%s\n", n, d.second, d.first.c_str());
      }
      printf("%d new in the lists of %d areas%s\n", files, looked, bad ? (", " + std::to_string(bad) + " with a problem").c_str() : "");
      return 0;
   }
   /* a folder of its own for MSGTMP */
   char own[64]; snprintf(own, sizeof own, "LOGS\\POST%08x", unsigned(time(nullptr)) ^ unsigned(rand()) ^ unsigned((size_t)&argc >> 4));
   S tmp = bbs_dos + own;
   auto full = [&](const S& f) {         /* before the folder changes */
#ifdef _WIN32
      char b[1024];
      return S(_fullpath(b, f.c_str(), sizeof b) ? b : f.c_str());
#else
      char b[4096];
      return f.size() > 1 && f[1] == ':' ? f : S(realpath(f.c_str(), b) ? b : f.c_str());
#endif
   };
   PbxSettings st;
   st.load(bbs_dos.c_str());
   S file = a[0] == "text" ? full(a[5]) : S();
   pbx_mkdir(tmp.c_str());
   S tmpHost = bbs_host(tmp);
   if(chdir(tmpHost.c_str())) { fprintf(stderr, "pbxpost: can't use %s\n", tmp.c_str()); return 2; }
   msgbase.close();
   bool ok = true;
   try
   {
   msgbase.open();
   if(a[0] == "bbslist") ok = bbsList(st, a.size() > 1) == 0;
   else if(a[0] == "text") ok = post(a[1], a[2], a[3], a[4], file, a.size() > 6 ? a[6] : S());
   else
   {
      int did = 0;
      for(int n = 1; n <= 30; n++)
      {
         S sec = "Post " + std::to_string(n), name = st.get(sec.c_str(), "Name"), f = st.get(sec.c_str(), "File"), on = st.get(sec.c_str(), "Enabled", "Yes");
         if(f.empty()) continue;
         bool named = a.size() > 1 && (a[1] == std::to_string(n) || !strcasecmp(a[1].c_str(), name.c_str()));
         if(a.size() > 1 ? !named : on.empty() || !strchr("YyTt1", on[0])) continue;
         did++;
         if(!post(st.get(sec.c_str(), "Areas"), st.get(sec.c_str(), "From"), st.get(sec.c_str(), "To", "All"), st.get(sec.c_str(), "Subject"), f, st.get(sec.c_str(), "Address"))) ok = false;
      }
      if(!did) { say(a.size() > 1 ? "no message \"%s\" to post (pbxcfg, Messages to post)" : "nothing to post (pbxcfg, Messages to post)", a.size() > 1 ? a[1].c_str() : ""); ok = false; }
   }
   msgbase.close();
   }
   catch(std::exception& e) { say("%s", e.what()); ok = false; }
   catch(PbxExit&) { say("ended with an error"); ok = false; }
   if(chdir(bbs_sys.c_str())) {}
#ifdef _WIN32
   _rmdir(tmpHost.c_str());
#else
   rmdir(tmpHost.c_str());
#endif
   return ok ? 0 : 1;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxpost", run, argc, argv, [](const std::string& s) { say("%s", s.c_str()); }); }
