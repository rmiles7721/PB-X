/*
 * pbxrss.cpp - PB-X: fetches the news feeds of PBX.INI ([RSS Feed 1] ...)
 *
 * Every feed's newest items are kept in DATA\RSS; callers read them with menu
 * function 99, visitors on the web pages.  A feed can also have its new items
 * posted in a message area.  docs/RSS.md.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <set>
#include <string>
#include <vector>
#define Use_MsgBase
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_dbglog.hpp"
#include "pbx_version.h"
#include "pbx_rssfeed.hpp"
#include "article.hpp"
#include "ftnarc.hpp"
#include "http.hpp"
#ifdef _WIN32
#  include <direct.h>
#  define getcwd _getcwd
#  define chdir _chdir
static const char SEP = '\\';
#else
#  include <unistd.h>
static const char SEP = '/';
#endif

typedef std::string S;
static FILE *g_log = nullptr;

static void say(const char *fmt, ...)
{
   char b[2048];
   va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
   printf("%s\n", b); fflush(stdout);
   pbx_logf(pbx_log_guess(b), "%s", b);
   if(g_log)
   {
      char t[32]; time_t now = time(nullptr);
      strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S ", localtime(&now));
      fprintf(g_log, "%s%s\n", t, b); fflush(g_log);
   }
}

class QuietConsole : public PbxConsole
{
public:
   void out(const S&) override {}
   void log(int, const char *text) override { pbx_logf(PBXL_VERBOSE, "[pb] %s", text); }
};

/* the address, following it when it moved (WinHTTP and curl do that themselves);
   file:<path> is for tests and feeds other programs write */
static bool fetch(const S& url, S& data, S& why)
{
   if(url.compare(0, 5, "file:") == 0)
   {
      char h[1024]; pbx_host_path(url.c_str() + 5, h, sizeof h);
      FILE *f = fopen(h, "rb");
      if(!f) { why = "can't read the file"; return false; }
      char b[65536]; size_t n;
      while((n = fread(b, 1, sizeof b, f)) > 0) data.append(b, n);
      fclose(f);
      return true;
   }
   if(url.compare(0, 7, "http://") != 0 && url.compare(0, 8, "https://") != 0) { why = "not an http address"; return false; }
   int status = 0;
   if(!http_post(url, "", 30, status, data, why)) return false;
   if(status != 200) { why = "the server answered " + std::to_string(status); return false; }
   if(data.size() > 20000000) { why = "too big"; return false; }
   return true;
}

static S strip(S t, const S& what)                /* StripTitle = " - CNN|Breaking:" */
{
   size_t a = 0;
   while(a < what.size())
   {
      size_t e = what.find('|', a); if(e == S::npos) e = what.size();
      S w = what.substr(a, e - a);
      a = e + 1;
      if(w.empty()) continue;
      if(t == w) return "";
      for(size_t p; t.size() > w.size() && (p = t.find(w)) != S::npos; ) t.erase(p, w.size());
   }
   while(!t.empty() && t.back() == ' ') t.pop_back();
   while(!t.empty() && t[0] == ' ') t.erase(0, 1);
   return t;
}

static int post(const PbxRssFeed& f, const PbxRssItem& x)
{
   FILE *o = fopen("MSGTMP", "wb");
   if(!o) return -1;
   S text = utf8_to_cp437(x.text + (x.link.empty() ? "" : "\n\n" + x.link) + "\n"), line;
   for(size_t i = 0; i <= text.size(); i++)
   {
      if(i < text.size() && text[i] != '\n') { if((unsigned char)text[i] >= 32) line += text[i]; continue; }
      if(line.compare(0, 4, "--- ") == 0 || line == "---" || line.compare(0, 10, " * Origin:") == 0 || line.compare(0, 8, "SEEN-BY:") == 0) line.insert(0, " ");
      while(line.size() > 78)
      {
         size_t c = line.rfind(' ', 78);
         if(c == S::npos || c < 20) c = line.find(' ', 78);
         if(c == S::npos) break;
         fprintf(o, "%s\r\n", line.substr(0, c).c_str());
         line.erase(0, c + 1);
      }
      if(i < text.size()) fprintf(o, "%s\r\n", line.c_str());
      line.clear();
   }
   fclose(o);
   char from[36], to[] = "All", subj[64];
   snprintf(from, sizeof from, "%s", utf8_to_cp437(f.name).c_str());
   snprintf(subj, sizeof subj, "%s", utf8_to_cp437(x.title).c_str());
   long n = post_message(from, to, subj, f.area, 0);
   remove("MSGTMP");
   return n > 0 ? 1 : -1;
}

static bool doFeed(const PbxRssFeed& f, bool test)
{
   std::vector<PbxRssItem> got;
   S why = "no address", used;
   size_t a = 0;
   while(got.empty() && a < f.urls.size())
   {
      size_t e = f.urls.find(' ', a); if(e == S::npos) e = f.urls.size();
      used = f.urls.substr(a, e - a);
      a = e + 1;
      if(used.empty()) continue;
      S data;
      if(!fetch(used, data, why) || !pbx_rss_parse(data, got, why)) { got.clear(); say("!%s: %.200s: %s", f.name.c_str(), used.c_str(), why.c_str()); }
   }
   if(got.empty()) return false;
   {
      std::set<S> titles;                          /* some feeds list a page over and over */
      std::vector<PbxRssItem> v;
      for(PbxRssItem& x : got) { x.title = strip(x.title, f.strip); if(!x.title.empty() && titles.insert(x.title).second) v.push_back(x); }
      got.swap(v);
   }
   if(test)
   {
      printf("%s: %d items from %s\n", f.name.c_str(), int(got.size()), used.c_str());
      for(size_t i = 0; i < got.size() && i < 10; i++) printf("  %.70s\n", got[i].title.c_str());
      return true;
   }
   std::vector<PbxRssItem> old = pbx_rss_load(f), all;
   std::set<S> known, have;
   for(const PbxRssItem& x : old) known.insert(x.id);
   std::vector<PbxRssItem> fresh;
   long long now = time(nullptr);
   for(PbxRssItem& x : got)
   {
      if(!have.insert(x.id).second) continue;
      if(!x.date)                                 /* no date in the feed: when it was first seen */
      {
         x.date = now;
         for(const PbxRssItem& y : old) if(y.id == x.id) x.date = y.date;
      }
      if(x.date > now + 86400) x.date = now;
      if(!known.count(x.id)) fresh.push_back(x);
      all.push_back(x);
   }
   for(const PbxRssItem& x : old) if(have.insert(x.id).second) all.push_back(x);
   std::stable_sort(all.begin(), all.end(), [](const PbxRssItem& p, const PbxRssItem& q) { return p.date > q.date; });
   if(!pbx_rss_save(f, all)) { say("!%s: can't write in DATA\\RSS", f.name.c_str()); return false; }
   int posted = 0;
   /* the first time only the newest one: not a whole feed of old news */
   if(f.area > 0)
      for(size_t i = old.empty() ? std::min<size_t>(1, fresh.size()) : std::min<size_t>(20, fresh.size()); i-- > 0;)
      {
         if(post(f, fresh[i]) < 0) { say("!%s: can't post in area %d (it must exist and not be netmail)", f.name.c_str(), f.area); break; }
         posted++;
      }
   if(posted) say("%s: %d new, %d posted in area %d", f.name.c_str(), int(fresh.size()), posted, f.area);
   else say("%s: %d new", f.name.c_str(), int(fresh.size()));
   return true;
}

static int run(int argc, char **argv)
{
   pbx_log_args(argc, argv);
   S sysDir, sysDos;
   int only = 0;
   bool test = false;
   for(int i = 1; i < argc; i++)
   {
      S a = argv[i];
      if(a.size() > 2 && a[0] == '-' && toupper((unsigned char)a[1]) == 'D') sysDir = a.substr(2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'S') sysDos = a.substr(2);
      else if(a == "test") test = true;
      else if(atoi(a.c_str()) > 0) only = atoi(a.c_str());
      else
      {
         printf("pbxrss %s - PB-X news feeds\nusage: pbxrss [-D<dir>] [test] [<feed number>]\n"
                "  test: show what is in the feeds, keep nothing\nsettings: pbxcfg, Networks, News feeds; docs/RSS.md\n", PBX_VERSION);
         return 0;
      }
   }
   if(sysDir.empty()) { char c[1024]; if(getcwd(c, sizeof c)) sysDir = c; }
   if(!sysDir.empty() && sysDir.back() != '/' && sysDir.back() != '\\') sysDir += SEP;
   if(chdir(sysDir.c_str()) != 0) { fprintf(stderr, "pbxrss: can't change to %s\n", sysDir.c_str()); return 2; }
#ifdef _WIN32
   if(sysDos.empty()) sysDos = sysDir;
#else
   if(sysDos.empty()) { sysDos = "C:\\PB\\"; pbx_map_dir("C:\\PB", sysDir.c_str()); }
#endif
   if(sysDos.back() != '\\') sysDos += '\\';
   PbxSettings st;
   pbx_set_data_dir(sysDos.c_str());
   st.load(sysDos.c_str());
   pbx_dbg_init(sysDos.c_str(), "PBXRSS");
   std::vector<PbxRssFeed> feeds = pbx_rss_feeds(st);
   if(feeds.empty()) { say("!No news feeds: add one in pbxcfg (Networks, News feeds)"); return 1; }
   S data = pbx_data_dir() ? pbx_data_dir() : sysDir;
   if(data.back() != '/' && data.back() != '\\') data += SEP;
   S dir = data + "RSS" + SEP;
   ftn_mkdirs(data + "RSS");
   g_log = fopen((dir + "PBXRSS.LOG").c_str(), "a");
   if(g_log && ftell(g_log) > 1000000) { fclose(g_log); remove((dir + "PBXRSS.OLD").c_str()); rename((dir + "PBXRSS.LOG").c_str(), (dir + "PBXRSS.OLD").c_str()); g_log = fopen((dir + "PBXRSS.LOG").c_str(), "a"); }
   strcpy(syspath, sysDos.c_str());
   bool posting = false;
   for(const PbxRssFeed& f : feeds) if(f.area > 0) posting = true;
   static QuietConsole console;
   S lock = dir + "PBXRSS.RUN";
   FtnLock locked(lock);
   if(!locked.ok) { say("!another pbxrss is running (or left %s.bsy)", lock.c_str()); return 3; }
   if(posting && !test)
   {
      pbx_session_console = &console;
      readconfig();
      pbx_session_start(sysDos.c_str());
      if(chdir(dir.c_str())) say("!can't use %s", dir.c_str());        /* its own MSGTMP */
   }
   int bad = 0, did = 0;
   for(const PbxRssFeed& f : feeds) if(!only || f.num == only) { did++; if(!doFeed(f, test)) bad++; }
   if(!did) { say("!no feed %d", only); bad = 1; }
   if(posting && !test) pbx_session_end();
   if(g_log) fclose(g_log);
   return bad ? 1 : 0;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxrss", run, argc, argv, [](const std::string& s) { say("%s", s.c_str()); }); }
