/*
 * pbx_badgelists.cpp - PB-X: badges for everybody to see (docs/BADGES.md)
 *
 * Menu function 102 with data:
 *   newest [n]   who earned a badge lately, for the login; nothing when nobody did
 *   leaders      top lists side by side: badges, games, messages, uploads, hours, longest here
 *   counts       writes DATA\BADGECNT.<node> for PEX files and add-ons (who's online, last callers)
 * The look is in the theme's BADGES.INI, written as USERLIST.INI is.
 * Copyright (C) 2027 PB-X contributors.  GPL 3.
 */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <algorithm>
#include "proboard.hpp"
#include "pbx_badges.hpp"
#include "pbx_doorstat.hpp"
#include "pbx_hooks.hpp"
#include "pbx_msgc.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_userlist.hpp"

typedef std::string S;

/* for a theme without BADGES.INI, or without one of its sections.  The lines of a section stay together */
static const char *const builtin[] = {
   "newest.head1=|CL|14Newest badges",
   "newest.head2=|08|$D77-",
   "newest.row=|15{name,28} |11{badge,34} |07{date,11}",
   "newest.foot1=",
   "newest40.head1=|CL|14Newest badges",
   "newest40.head2=|08|$D38-",
   "newest40.row=|15{name,16} |11{badge,21}",
   "newest40.foot1=",
   "leaders.head1=|CL|14The best of |BN",
   "leaders.head2=|08|$D77-",
   "leaders.title=|11{title,39}",
   "leaders.line=|08{place,2} |15{name,26} |07{number,6}   ",
   "leaders.line.since=|08{place,2} |15{name,21} |07{date,11}   ",
   "leaders.width=39",
   "leaders.columns=2",
   "leaders.rows=5",
   "leaders40.head1=|CL|14The best of |BN",
   "leaders40.head2=|08|$D38-",
   "leaders40.title=|11{title,38}",
   "leaders40.line=|08{place,2} |15{name,28} |07{number,6}",
   "leaders40.line.since=|08{place,2} |15{name,23} |07{date,11}",
   "leaders40.width=38",
   "leaders40.columns=1",
   "leaders40.rows=3",
   "leaders40.lists=badges doors posts uploads",
   "leaders132.head1=|CL|14The best of |BN",
   "leaders132.head2=|08|$D129-",
   "leaders132.title=|11{title,43}",
   "leaders132.line=|08{place,2} |15{name,30} |07{number,6}   ",
   "leaders132.line.since=|08{place,2} |15{name,25} |07{date,11}   ",
   "leaders132.width=43",
   "leaders132.columns=3",
   "leaders132.rows=8",
   "titles.badges=Most badges",
   "titles.doors=Most played games",
   "titles.posts=Most messages",
   "titles.uploads=Most uploads",
   "titles.downloads=Most downloads",
   "titles.calls=Most calls",
   "titles.hours=Most hours online",
   "titles.since=Longest with us",
   NULL };

static S
words(S s)
{
   for(char& c : s) c = c == ',' || c == ';' || c == '\t' ? ' ' : char(tolower((unsigned char)c));
   return " " + s + " ";
}

static S
day_text(int d, int m, int y)
{
   return m < 1 || m > 12 ? S("---") : S((char *)form("%2d %s %02d", d, months_short[m], y % 100));
}

/* nobody else may see this user in a list */
static bool
unseen(const User& u)
{
   return !u.name[0] || (u.uFlags & (UFLAG_DELETED | UFLAG_HIDDEN | UFLAG_GUEST)) || (cfg.discrete && !strcmpl(u.name, cfg.sysopname));
}

static S
data_file(const S& name)
{
   const char *dd = pbx_data_dir();
   if(dd) return S(dd) + name;
   char host[1024];
   pbx_host_path(FileName(syspath, name.c_str()), host, sizeof host);
   return host;
}

/* ------------------------------------------------ newest badges */
static void
newest(int count)
{
   if(!pbx_badges_on()) return;
   PbxUserList look("BADGES.INI", "newest", "row", builtin);
   if(!look.load()) return;
   if(count < 1) count = atoi(look.key("count").c_str());
   if(count < 1) count = 5;
   std::vector<PbxListFields> rows;
   std::vector<S> texts;
   for(const PbxBadgeNews& n : pbx_badge_news(200))
   {
      User u;
      int y = 0, m = 0, d = 0;
      if(!u.search((char *)n.realName.c_str()) || unseen(u)) continue;
      sscanf(n.date.c_str(), "%4d%2d%2d", &y, &m, &d);
      rows.push_back({ { "name", pbx_public_name(u.name) }, { "badge", n.badge }, { "date", day_text(d, m, y) } });
      if(int(rows.size()) == count) break;
   }
   if(rows.empty()) return;
   LOG(2, "Newest badges");
   look.head();
   io.enablestop();
   for(const PbxListFields& r : rows) if(!look.row(r)) break;
   io.disablestop();
   look.foot();
}

/* ------------------------------------------------ the leaderboard */
namespace {
struct Entry { S name, date; long number; };
struct Board { S key; std::vector<Entry> v; };
}

static bool
named(const S& list, const char *who)                /* "Test User, Other User" */
{
   size_t a = 0;
   while(a < list.size())
   {
      size_t e = std::min(list.find(',', a), list.size());
      S n = pbx_doorstat_trim(list.substr(a, e - a));
      if(!n.empty() && !stricmp(n.c_str(), who)) return true;
      a = e + 1;
   }
   return false;
}

static void
fill_users(std::vector<Board>& boards)
{
   PbxSettings st;
   st.load(syspath);
   /* who is left out: as in the add-on TOPCALL, whose settings count when there are none here */
   const int level = atoi(st.get("Badges", "ExcludeLevel", st.get("TOPCALL", "ExcludeLevel", "200").c_str()).c_str());
   const S names = st.get("Badges", "ExcludeNames", st.get("TOPCALL", "ExcludeNames", "").c_str());
   User u;
   for(long rec = 0; u.read(rec); rec++)
   {
      if(unseen(u) || (u.uFlags & UFLAG_NOTOPS) || (level > 0 && int(u.level) >= level) || !strcmpl(u.name, cfg.sysopname)) continue;
      if(named(names, u.name) || (u.alias[0] && named(names, u.alias))) continue;
      const Date f = u.firstDate;
      for(Board& b : boards)
      {
         Entry e;
         e.name = pbx_public_name(u.name);
         e.number = b.key == "badges" ? atol(pbx_badge_number(rec).c_str()) : b.key == "posts" ? long(u.msgsPosted) : b.key == "uploads" ? long(u.numUploads) :
                    b.key == "downloads" ? long(u.numDownloads) : b.key == "calls" ? long(u.timesCalled) : b.key == "hours" ? long(u.totalTimeUsed) / 60 : 0;
         if(b.key == "since" && f[1]) { e.number = 99999999L - (Date(f).year() * 10000L + f[1] * 100L + f[0]); e.date = day_text(f[0], f[1], Date(f).year()); }
         if(e.number > 0) b.v.push_back(e);
      }
   }
   for(Board& b : boards) if(b.key != "doors") std::stable_sort(b.v.begin(), b.v.end(), [](const Entry& a, const Entry& c) { return a.number > c.number; });
}

static void
leaders()
{
   PbxUserList look("BADGES.INI", "leaders", "line", builtin);
   if(!look.load()) return;
   auto num = [&](const char *k, int def, int most) { int n = atoi(look.key(k).c_str()); return n < 1 ? def : std::min(n, most); };
   const int rows = num("rows", 5, 20), width = num("width", 39, 132), columns = num("columns", 1, 4);
   S wanted = look.key("lists");
   if(wanted.empty()) wanted = "badges doors posts uploads hours since";
   std::vector<Board> boards;
   S all = words(wanted);
   for(size_t a = all.find_first_not_of(' '); a != S::npos; a = all.find_first_not_of(' ', all.find(' ', a)))
   {
      S k = all.substr(a, all.find(' ', a) - a);
      if(S(" badges doors posts uploads downloads calls hours since ").find(" " + k + " ") == S::npos) LOG(1, "BADGES.INI: Lists: no such list: %s", k.c_str());
      else boards.push_back({ k, {} });
   }
   fill_users(boards);
   for(Board& b : boards) if(b.key == "doors")
   {
      S text;
      if(FILE *f = fopen(data_file("DOORSTAT.CSV").c_str(), "rb"))
      {
         char b2[4096];
         for(size_t n; (n = fread(b2, 1, sizeof b2, f)) > 0; ) text.append(b2, n);
         fclose(f);
      }
      for(const PbxDoorPlays& d : pbx_top_doors(text)) b.v.push_back({ d.name, d.last, d.plays });
   }
   boards.erase(std::remove_if(boards.begin(), boards.end(), [](const Board& b) { return b.v.empty(); }), boards.end());
   LOG(2, "Leaderboard");

   look.head();
   io.enablestop();
   const S title = look.key("title"), line = look.key("line");
   for(size_t at = 0; at < boards.size() && !stopped; at += size_t(columns))
   {
      const size_t to = std::min(boards.size(), at + size_t(columns));
      if(at) { io << '\n'; if(linecounter()) break; }
      size_t most = 0;
      for(size_t b = at; b < to; b++)
      {
         most = std::max(most, std::min(boards[b].v.size(), size_t(rows)));
         look.show(title, { { "title", look.key("titles", boards[b].key.c_str()) } }, false, b + 1 == to);
      }
      bool end = linecounter() != 0;
      for(size_t i = 0; i < most && !end && !stopped; i++)
      {
         for(size_t b = at; b < to; b++)
         {
            if(i >= boards[b].v.size()) { if(b + 1 < to) io << S(size_t(width), ' ').c_str(); else io << '\n'; continue; }
            const Entry& e = boards[b].v[i];
            const S own = look.key(("line." + boards[b].key).c_str());
            look.show(own.empty() ? line : own, { { "place", std::to_string(i + 1) }, { "name", e.name }, { "number", std::to_string(e.number) }, { "date", e.date } }, false, b + 1 == to);
         }
         end = linecounter() != 0;
      }
      if(end) break;
   }
   io.disablestop();
   look.foot();
}

/* ------------------------------------------------ for PEX files and add-ons: "<badges> <user name>" */
static void
counts()
{
   const S tmp = data_file("BADGECNT." + std::to_string(node_number));
   FILE *f = fopen(tmp.c_str(), "wb");
   if(!f) { LOG(1, "Can't write %s", tmp.c_str()); return; }
   User u;
   for(long rec = 0; u.read(rec); rec++)
   {
      if(unseen(u)) continue;
      const S n = pbx_badge_number(rec);
      if(!n.empty()) fprintf(f, "%s %s\r\n", n.c_str(), u.name);
   }
   fclose(f);
}

void
pbx_badge_lists(const S& data)
{
   char what[16] = "";
   int n = 0;
   sscanf(data.c_str(), " %15[A-Za-z] %d", what, &n);
   if(!stricmp(what, "newest")) newest(n);
   else if(!stricmp(what, "leaders")) leaders();
   else if(!stricmp(what, "counts")) counts();
   else LOG(1, "Menu function 102: \"%s\" is not newest, leaders or counts", data.substr(0, 40).c_str());
}
