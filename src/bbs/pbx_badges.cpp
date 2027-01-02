/*
 * pbx_badges.cpp - PB-X: badges callers earn by calling, writing, sending
 * files ...  (docs/BADGES.md)
 *
 * The board gives them by itself.  When a caller comes to a menu their numbers
 * are compared with the list ([Badges] in PBX.INI); a new badge is shown the
 * way a node message is.  102 shows the caller's own.
 *
 * Earned badges are in DATA\USERX\<n>.INI ("Badge calls10 = 20261231"), the
 * newest of everybody in DATA\BADGES.TXT.  A caller who earns many at once
 * (the first call after badges were switched on) gets one line for all.
 */
#include "proboard.hpp"
#include "pbx_badgelist.hpp"
#include "pbx_badges.hpp"
#include "pbx_browse.hpp"
#include "pbx_fit.hpp"
#include "pbx_hooks.hpp"
#include "pbx_msgc.hpp"
#include "pbx_platform.h"
#include "pbx_prompt.hpp"
#include "pbx_settings.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

typedef std::string S;
S pbx_userx_get(const S& key, const S& def);
S pbx_userx_get_of(long record, const S& key, const S& def);
void pbx_userx_set(const S& key, const S& value);
std::vector<S> pbx_userx_keys(long record);
void pbx_system_note(const S& text);              /* pbx_nodemsg.cpp */

static const struct { const char *what, *label; } kinds[] = {
   { "calls", "calls" }, { "posts", "messages" }, { "uploads", "uploads" }, { "downloads", "downloads" }, { "hours", "hours online" }, { "years", "years" } };

static bool is_yes(const S& v) { return !v.empty() && strchr("YyTt1", v[0]); }

bool
pbx_badges_on()
{
   PbxSettings st;
   st.load(syspath);
   return is_yes(st.get("Badges", "Enabled", "No"));
}

std::vector<PbxBadge>
pbx_badge_rules()
{
   PbxSettings st;
   st.load(syspath);
   std::vector<S> l = st.getAll("Badges", "Badge");
   if(l.empty()) l.assign(std::begin(pbx_badge_defaults), std::end(pbx_badge_defaults));
   std::vector<PbxBadge> v;
   for(const S& s : l)
   {
      PbxBadge b;
      char what[16] = "";
      size_t a = s.find(';'), e = a == S::npos ? a : s.find(';', a + 1);
      if(a != S::npos && sscanf(s.c_str(), " %15[A-Za-z] %ld", what, &b.need) == 2 && b.need > 0)
         for(const auto& k : kinds) if(!stricmp(what, k.what)) b.what = k.what;
      if(!b.what.empty()) { b.name = s.substr(a + 1, e == S::npos ? e : e - a - 1); if(e != S::npos) b.text = s.substr(e + 1); }
      auto trim = [](S& t) { while(!t.empty() && t.back() == ' ') t.pop_back(); while(!t.empty() && t[0] == ' ') t.erase(0, 1); };
      trim(b.name); trim(b.text);
      if(b.name.empty()) { LOG(1, "Badges: \"%s\" is not <what> <how many>;<name>;<text>", s.substr(0, 60).c_str()); continue; }
      bool twice = false;
      for(const PbxBadge& x : v) twice = twice || x.id() == b.id();
      if(!twice) v.push_back(b);
   }
   return v;
}

/* this caller's number, now */
static long
have(const S& what)
{
   if(what == "calls") return long(user.timesCalled) + 1;               /* this call is counted when it ends */
   if(what == "posts") return long(user.msgsPosted);
   if(what == "uploads") return long(user.numUploads);
   if(what == "downloads") return long(user.numDownloads);
   if(what == "hours") return long(user.totalTimeUsed + timer.online()) / 60;
   Date f = user.firstDate, t(TODAY);
   if(!f[0] || !f[1]) return 0;
   int y = t.year() - f.year();
   if(t[1] < f[1] || (t[1] == f[1] && t[0] < f[0])) y--;
   return y;
}

S
pbx_badge_date(long record, const PbxBadge& b) { return pbx_userx_get_of(record, "Badge " + b.id(), ""); }

/* the list of badges is read once: a caller's program ends with the call */
S
pbx_badge_number(long record)
{
   static int on = -1;
   static std::vector<S> ids;
   if(on < 0)
   {
      on = pbx_badges_on();
      if(on) for(const PbxBadge& b : pbx_badge_rules()) ids.push_back("badge " + b.id());
   }
   if(!on || record < 0) return "";
   int n = 0;
   for(S k : pbx_userx_keys(record))
   {
      for(char& c : k) c = char(tolower((unsigned char)c));
      if(std::find(ids.begin(), ids.end(), k) != ids.end()) n++;
   }
   return n ? std::to_string(n) : S();
}

static S
news_file()
{
   const char *dd = pbx_data_dir();
   if(dd) return S(dd) + "BADGES.TXT";
   char host[1024];
   pbx_host_path(FileName(syspath, "BADGES.TXT"), host, sizeof host);
   return host;
}

static S
today()
{
   Date d(TODAY);
   char b[24];
   snprintf(b, sizeof b, "%04d%02d%02d", d.year(), d[1], d[0]);
   return b;
}

void
pbx_badge_check()
{
   static int state = -1;                         /* -1 not looked yet, 0 off, 1 on: once a call */
   static std::vector<PbxBadge> open;             /* the ones this caller doesn't have */
   static bool tell;
   if(state == 0 || user_recnr < 0 || pbx_invisible || (user.uFlags & UFLAG_GUEST)) return;
   if(state < 0)
   {
      state = pbx_badges_on();
      if(!state) return;
      for(const PbxBadge& b : pbx_badge_rules()) if(pbx_badge_date(user_recnr, b).empty()) open.push_back(b);
      PbxSettings st;
      st.load(syspath);
      tell = is_yes(st.get("Badges", "TellOthers", "No"));
   }
   std::vector<PbxBadge> got;
   for(size_t i = 0; i < open.size(); )
      if(have(open[i].what) >= open[i].need) { got.push_back(open[i]); open.erase(open.begin() + long(i)); }
      else i++;
   if(got.empty()) return;
   for(const PbxBadge& b : got) pbx_userx_set("Badge " + b.id(), today());
   if(got.size() > 2)                             /* earned before there were badges */
   {
      LOG(1, "Badges: %d for what was done before", int(got.size()));
      pbx_say((char *)S_BD_MANY, { std::to_string(got.size()) });
      return;
   }
   for(const PbxBadge& b : got)
   {
      LOG(1, "Badge earned: %s", b.name.c_str());
      if(FILE *f = fopen(news_file().c_str(), "ab")) { fprintf(f, "%s\t%s\t%s\r\n", today().c_str(), user.name, b.name.c_str()); fclose(f); }
      pbx_hook("Badge", { { "who", pbx_public_name(user.name) }, { "badge", b.name }, { "about", b.text } });
      if(tell) pbx_system_note(pbx_fill((char *)S_BD_TOLD, { pbx_public_name(user.name), b.name }));
      pbx_say((char *)S_BD_EARNED, { b.name, b.text });
   }
}

std::vector<PbxBadgeNews>
pbx_badge_news(size_t max)
{
   std::vector<PbxBadgeNews> v;
   FILE *f = fopen(news_file().c_str(), "rb");
   if(!f) return v;
   char b[256];
   if(!fseek(f, 0, SEEK_END) && ftell(f) > 20000) { fseek(f, -20000, SEEK_END); if(!fgets(b, sizeof b, f)) b[0] = 0; }      /* the end is enough */
   else rewind(f);
   while(fgets(b, sizeof b, f))
   {
      S l = b;
      while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      size_t a = l.find('\t'), e = a == S::npos ? a : l.find('\t', a + 1);
      if(e != S::npos) v.insert(v.begin(), { l.substr(0, a), l.substr(a + 1, e - a - 1), l.substr(e + 1) });
   }
   fclose(f);
   if(v.size() > max) v.resize(max);
   return v;
}

/* 102 */
void
pbx_badges(char *data)
{
   if(user_recnr < 0) return;
   if(data && *data) { pbx_badge_lists(data); return; }
   if(!pbx_badges_on()) { LOG(1, "Badges are off (PBX.INI [Badges])"); io << S_BD_NONE; return; }
   pbx_badge_check();
   std::vector<PbxBadge> all = pbx_badge_rules(), next;
   std::vector<std::pair<S, PbxBadge>> mine;
   for(const PbxBadge& b : all)
   {
      S d = pbx_badge_date(user_recnr, b);
      if(!d.empty()) { mine.push_back({ d, b }); continue; }
      bool lower = false;                         /* only the next step of each kind */
      for(PbxBadge& n : next) if(n.what == b.what) { lower = true; if(b.need < n.need) n = b; }
      if(!lower) next.push_back(b);
   }
   std::stable_sort(mine.begin(), mine.end(), [](const std::pair<S, PbxBadge>& a, const std::pair<S, PbxBadge>& b) { return a.first < b.first; });
   pbx_say((char *)S_BD_HEAD, { std::to_string(mine.size()), std::to_string(all.size()) });
   const PbxFitTable fit(S_BD_ROW, { 1, 2 }), fitNext(S_BD_NEXT_ROW, { 1, 2, 3 });
   linecounter(4);
   for(const auto& m : mine)
   {
      int y = 0, mo = 1, dd = 1;
      sscanf(m.first.c_str(), "%4d%2d%2d", &y, &mo, &dd);
      Date d(byte(dd), byte(mo), byte(y - 1900));
      pbx_mc_info({ m.second.name, (char *)d.format(date_formats_long[user.dateFormat]), m.second.text });
      { PbxFitTable::Row w(fit); pbx_show_fields((char *)S_BD_ROW); }
      if(linecounter()) return;
   }
   if(!next.empty()) io << S_BD_NEXT_HEAD;
   for(const PbxBadge& n : next)
   {
      const char *label = "";
      for(const auto& k : kinds) if(n.what == k.what) label = k.label;
      pbx_mc_info({ n.name, std::to_string(have(n.what)), std::to_string(n.need), label });
      { PbxFitTable::Row w(fitNext); pbx_show_fields((char *)S_BD_NEXT_ROW); }
      if(linecounter()) return;
   }
   io << S_BD_FOOT;
}
