/*
 * pbx_rss.cpp - PB-X: the news reader (menu function 99)
 *
 *   99               the feeds, then a feed's items, then the item
 *   99 <number>      the items of [RSS Feed <number>] at once
 *   99 <name>        the feed with this name
 *
 * pbxrss fetches the feeds (docs/RSS.md); nothing here goes out to the net.
 * Optional theme screens RSSFEEDS, RSSITEMS and RSSREAD (RSSITEMS2, RSSREAD2:
 * only for feed 2), with |!1 and |!2 for the first and last line of the list or
 * text and |!3 for the bottom line.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_fit.hpp"
#include "pbx_prompt.hpp"
#include "pbx_settings.hpp"
#include "pbx_codes.hpp"
#include "pbx_msgc.hpp"
#include "pbx_callerset.hpp"
#include "pbx_rssfeed.hpp"
#include "pbx_areaorder.hpp"

typedef std::string S;
std::string pbx_userx_get(const std::string& key, const std::string& def);
void pbx_userx_set(const std::string& key, const std::string& value);

static const unsigned short CP437_HI[128] = {
   0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, 0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
   0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, 0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
   0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA, 0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
   0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
   0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
   0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
   0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4, 0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
   0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248, 0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0 };

/* UTF-8 (or something else when it isn't) -> code page 437 */
static S pc(const S& s)
{
   S o;
   for(size_t i = 0; i < s.size(); i++)
   {
      unsigned c = (unsigned char)s[i];
      int n = c < 0x80 ? 0 : c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : -1;
      if(n < 0) { o += '?'; continue; }
      if(n) { c &= 0x3F >> n; for(; n > 0 && i + 1 < s.size() && ((unsigned char)s[i + 1] & 0xC0) == 0x80; n--) c = c << 6 | ((unsigned char)s[++i] & 0x3F); }
      if(c < 32 || c == 127) { if(c == '\n') o += '\n'; continue; }
      if(c < 127) { o += char(c); continue; }
      switch(c)
      {
         case 0x2018: case 0x2019: case 0x201A: case 0x2032: case 0x2B9: o += '\''; continue;
         case 0x201C: case 0x201D: case 0x201E: case 0x2033: o += '"'; continue;
         case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2212: o += '-'; continue;
         case 0x2014: case 0x2015: o += "--"; continue;
         case 0x2026: o += "..."; continue;
         case 0x2022: case 0x25CF: o += char(0xF9); continue;
         case 0x2122: o += "(TM)"; continue;
         case 0xA9: o += "(C)"; continue;
         case 0xAE: o += "(R)"; continue;
         case 0x20AC: o += "EUR"; continue;
         case 0xA0: case 0x202F: case 0x2009: o += ' '; continue;
         case 0xAD: case 0x200B: case 0x200C: case 0x200D: case 0x200E: case 0x200F: case 0xFEFF: case 0xFE0F: continue;
      }
      int k = 128;
      while(k < 256 && CP437_HI[k - 128] != c) k++;
      if(k < 256) { o += char(k); continue; }
      static const char *lat = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
      if(c >= 0xC0 && c < 0x100) o += lat[c - 0xC0];
      else if(c < 0x1F000) o += '?';                      /* emoji are left out */
   }
   return o;
}

/* also for pbx_ai.cpp */
S pbx_utf8_to_cp437(const S& s) { return pc(s); }
S pbx_cp437_to_utf8(const S& s)
{
   S o;
   for(unsigned char c : s)
   {
      unsigned u = c < 128 ? c : CP437_HI[c - 128];
      if(u < 0x80) o += char(u);
      else if(u < 0x800) { o += char(0xC0 | u >> 6); o += char(0x80 | (u & 63)); }
      else { o += char(0xE0 | u >> 12); o += char(0x80 | (u >> 6 & 63)); o += char(0x80 | (u & 63)); }
   }
   return o;
}
static S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static S fit(S s, int w) { if(w < 0) w = 0; s.resize(size_t(w), ' '); return s; }
/* PBX.INI [News Reader] ShortDate (lists) and LongDate; month and day names are the theme's */
static S g_short = "%e %b", g_long = "%d %b %Y %H:%M";
static S when(long long t, const S& f)
{
   if(!t) return "";
   time_t x = time_t(t); struct tm *m = localtime(&x);
   if(!m) return "";
   S o; char b[16];
   for(size_t i = 0; i < f.size() && o.size() < 40; i++)
   {
      if(f[i] != '%' || i + 1 >= f.size()) { o += f[i]; continue; }
      switch(f[++i])
      {
         case 'd': snprintf(b, sizeof b, "%d", m->tm_mday); break;
         case 'e': snprintf(b, sizeof b, "%2d", m->tm_mday); break;
         case 'D': snprintf(b, sizeof b, "%02d", m->tm_mday); break;
         case 'm': snprintf(b, sizeof b, "%02d", m->tm_mon + 1); break;
         case 'b': o += months_short[m->tm_mon + 1]; continue;
         case 'a': o += days_short[m->tm_wday]; continue;
         case 'y': snprintf(b, sizeof b, "%02d", m->tm_year % 100); break;
         case 'Y': snprintf(b, sizeof b, "%d", m->tm_year + 1900); break;
         case 'H': snprintf(b, sizeof b, "%02d", m->tm_hour); break;
         case 'I': snprintf(b, sizeof b, "%2d", (m->tm_hour + 11) % 12 + 1); break;
         case 'M': snprintf(b, sizeof b, "%02d", m->tm_min); break;
         case 'p': snprintf(b, sizeof b, "%s", m->tm_hour < 12 ? "am" : "pm"); break;
         default: snprintf(b, sizeof b, "%c", f[i]);
      }
      o += b;
   }
   return o;
}
/* room for a date in a list: the longest there is with this format */
static int shortWidth()
{
   size_t w = 0;
   for(int i = 0; i < 12; i++) w = std::max(w, when(1767700800LL + i * 2629800LL + 20 * 86400, g_short).size());
   return int(w);
}

static std::vector<S> wrapped(const S& t, int w)
{
   std::vector<S> v;
   size_t i = 0;
   while(i <= t.size())
   {
      size_t e = t.find('\n', i); if(e == S::npos) e = t.size();
      S l = t.substr(i, e - i);
      while(int(l.size()) > w)
      {
         size_t c = l.rfind(' ', size_t(w));
         if(c == S::npos || c < size_t(w) / 3) { v.push_back(l.substr(0, size_t(w))); l.erase(0, size_t(w)); continue; }
         v.push_back(l.substr(0, c)); l.erase(0, c + 1);
      }
      v.push_back(l);
      i = e + 1;
   }
   while(!v.empty() && v.back().empty()) v.pop_back();
   return v;
}

struct Lines { int y1, y2, yq; };
static Lines place(bool tmpl, int first)
{
   Lines l = { first, pbx_mc_rows() - 1, pbx_mc_rows() };
   if(tmpl && pbx_screen_info[1].set) l.y1 = pbx_screen_info[1].y;
   if(tmpl && pbx_screen_info[2].set) l.y2 = pbx_screen_info[2].y;
   if(tmpl && pbx_screen_info[3].set) l.yq = pbx_screen_info[3].y;
   if(l.y2 < l.y1) l.y2 = l.y1;
   return l;
}

/* the line under a header that was just printed, "first" at least */
static int below(int first)
{
   int x = 1, y = 1;
   SCREEN.getPos(x, y);
   if(x > 1) y++;
   return std::max(first, std::min(y, pbx_mc_rows() - 3));
}
/* the screen for this feed (RSSITEMS2), else the one for all (RSSITEMS); the
   key help comes on the last line when the screen has no |!3 */
static bool screenFor(const char *name, int feed, char *foot)
{
   bool t = (feed && pbx_mc_screen((name + std::to_string(feed)).c_str())) || pbx_mc_screen(name);
   if(t && !pbx_screen_info[3].set) { pbx_mc_goto(1, pbx_mc_rows()); io << foot; }
   return t;
}

static bool lightbar() { return ansi_mode && pbx_caller_set(PBX_SET_READER); }

/* a list with a bar; row(i, bar) shows line i.  -1 = back */
template<class Head, class Row>
static int choose(int n, int& sel, const char *screen, int feed, Head head, Row row)
{
   if(!lightbar())
   {
      io << "\r\n";
      head();
      io << "\r\n";
      linecounter(4);
      for(int i = 0; i < n; i++) { io << fit(std::to_string(i + 1), 4).c_str(); row(i, false); io << "\r\n"; MoreNumber more; if(linecounter()) break; }
      int k = atoi(pbx_mc_ask((char *)S_RSS_ASK_NUMBER, 4, "").c_str());
      if(k < 1 || k > n) return -1;
      return sel = k - 1;
   }
   bool tmpl = screenFor(screen, feed, (char *)S_RSS_LIST_FOOT);
   int first = 3;
   if(!tmpl) { pbx_mc_cls(); head(); first = below(3); pbx_mc_goto(1, pbx_mc_rows()); pbx_fit_line(S_RSS_LIST_FOOT); }
   Lines p = place(tmpl, first);
   int rows = p.y2 - p.y1 + 1, top = 0;
   auto draw = [&](int i) { pbx_mc_goto(1, p.y1 + i - top); io << "\x1b[0m"; if(i < n) { row(i, i == sel); io << "\x1b[0m"; } io.clreol(); };
   bool all = true;
   for(;;)
   {
      sel = std::max(0, std::min(n - 1, sel));
      if(sel < top) { top = sel; all = true; }
      if(sel >= top + rows) { top = sel - rows + 1; all = true; }
      if(all) for(int i = 0; i < rows; i++) draw(top + i);
      all = false;
      pbx_mc_goto(1, p.yq);
      int k = pbx_mc_key(), old = sel;
      switch(k < 256 ? toupper(k) : k)
      {
         case MK_UP: sel--; break;
         case MK_DOWN: sel++; break;
         case MK_PGUP: sel -= rows; break;
         case MK_PGDN: case ' ': sel += rows; break;
         case MK_HOME: sel = 0; break;
         case MK_END: sel = n - 1; break;
         case 13: case MK_RIGHT: return sel;
         case MK_ESC: case MK_LEFT: case 'Q': return -1;
      }
      sel = std::max(0, std::min(n - 1, sel));
      if(sel != old && sel >= top && sel < top + rows) { draw(old); draw(sel); }
   }
}

/* 0 back to the list, 1 next, -1 previous */
static int readItem(const PbxRssFeed& f, const PbxRssItem& it, int pos, int count)
{
   const int cols = pbx_mc_cols();
   S title = pc(it.title), text = pc(it.text);
   if(low(text.substr(0, title.size())) == low(title) && text.size() < title.size() + 30) text.clear();      /* only the title again (and who wrote it) */
   if(int(title.size()) > cols - 1) text = title + "\n\n" + text;
   if(!it.link.empty()) text += "\n\n" + pc(it.link);
   std::vector<S> l = wrapped(text, cols - 2);
   auto head = [&] { pbx_say((char *)S_RSS_READ_HEAD, { title.substr(0, size_t(cols - 1)), pc(f.name), when(it.date, g_long), std::to_string(pos + 1), std::to_string(count) }); };
   if(!lightbar())
   {
      io << "\r\n";
      head();
      io << "\r\n";
      linecounter(4);
      for(const S& x : l) { pbx_mc_raw(x); io << "\r\n"; if(linecounter()) return 0; }
      io << "\r\n" << S_PRESS_ENTER_TO_CONTINUE;
      return 0;
   }
   pbx_mc_info({ title.substr(0, size_t(cols - 1)), pc(f.name), when(it.date, g_long), std::to_string(pos + 1), std::to_string(count) });
   bool tmpl = screenFor("RSSREAD", f.num, (char *)S_RSS_READ_FOOT);
   int attr = tmpl && pbx_screen_info[1].set ? pbx_screen_info[1].attr : 7;
   int first = 4;
   if(!tmpl) { pbx_mc_cls(); head(); first = below(4); pbx_mc_goto(1, pbx_mc_rows()); pbx_fit_line(S_RSS_READ_FOOT); }
   Lines p = place(tmpl, first);
   int rows = p.y2 - p.y1 + 1, top = 0, last = std::max(0, int(l.size()) - rows);
   for(;;)
   {
      io.fullcolor(byte(attr));
      for(int r = 0; r < rows; r++)
      {
         pbx_mc_goto(1, p.y1 + r);
         if(top + r < int(l.size())) { io << ' '; pbx_mc_raw(l[size_t(top + r)]); }
         io.clreol();
      }
      for(;;)
      {
         pbx_mc_goto(1, p.yq);
         int k = pbx_mc_key(), was = top;
         switch(k < 256 ? toupper(k) : k)
         {
            case MK_UP: top--; break;
            case MK_DOWN: top++; break;
            case MK_PGUP: top -= rows; break;
            case MK_PGDN: top += rows; break;
            case MK_HOME: top = 0; break;
            case MK_END: top = last; break;
            case 13: case ' ': if(top >= last) return pos + 1 < count ? 1 : 0; top += rows; break;
            case MK_RIGHT: case 'N': if(pos + 1 < count) return 1; break;
            case MK_LEFT: case 'P': if(pos > 0) return -1; break;
            case MK_ESC: case 'Q': return 0;
         }
         top = std::max(0, std::min(last, top));
         if(top != was) break;
      }
   }
}

static void items(const PbxRssFeed& f)
{
   long long got = 0;
   std::vector<PbxRssItem> v = pbx_rss_load(f, &got);
   if(v.empty()) { pbx_say((char *)S_RSS_EMPTY, { pc(f.name) }); return; }
   LOG(2, "News read: %.60s", pc(f.name).c_str());
   /* new since this caller was here last */
   S key = "RSS" + std::to_string(f.num);
   long long seen = user_recnr >= 0 ? atoll(pbx_userx_get(key, "0").c_str()) : 0, newest = 0;
   for(const PbxRssItem& x : v) newest = std::max(newest, x.date);
   if(user_recnr >= 0 && newest > seen) pbx_userx_set(key, std::to_string(newest));
   int sel = 0, n = int(v.size());
   for(;;)
   {
      pbx_mc_info({ pc(f.name), std::to_string(n), when(got, g_long) });
      int k = choose(n, sel, "RSSITEMS", f.num,
         [&] { pbx_say((char *)S_RSS_ITEMS_HEAD, { pc(f.name), std::to_string(n), when(got, g_long) }); },
         [&](int i, bool bar) {
            const PbxRssItem& x = v[size_t(i)];
            pbx_say((char *)(bar ? S_RSS_ITEM_BAR : S_RSS_ITEM), { x.date > seen ? "*" : " ", fit(when(x.date, g_short), shortWidth()), fit(pc(x.title), pbx_mc_cols() - shortWidth() - (lightbar() ? 7 : 11)) }); });
      if(k < 0) return;
      for(int d; (d = readItem(f, v[size_t(sel)], sel, n)) != 0; ) sel += d;
   }
}

static void reader(char *data)
{
   PbxSettings st;
   st.load(syspath);
   g_short = st.get("News Reader", "ShortDate", "%e %b");
   g_long  = st.get("News Reader", "LongDate", "%d %b %Y %H:%M");
   std::vector<PbxRssFeed> f;
   for(PbxRssFeed& x : pbx_rss_feeds(st)) if(user.level >= x.level) f.push_back(x);
   S d = data ? data : "";
   while(!d.empty() && d.back() == ' ') d.pop_back();
   d.erase(0, d.find_first_not_of(' ') == S::npos ? d.size() : d.find_first_not_of(' '));
   if(!d.empty())
   {
      bool number = d.find_first_not_of("0123456789") == S::npos;
      for(const PbxRssFeed& x : f) if(number ? x.num == atoi(d.c_str()) : low(pc(x.name)) == low(d)) { items(x); return; }
      LOG(1, "Function 99: no news feed \"%.40s\" for this caller (docs/RSS.md)", d.c_str());
      pbx_say((char *)S_RSS_EMPTY, { d });
      return;
   }
   if(f.empty()) { pbx_say((char *)S_RSS_EMPTY, { "" }); return; }
   struct Seen { int count = 0; long long last = 0; bool fresh = false; };
   int sel = 0;
   for(;;)
   {
      std::vector<Seen> s;
      for(const PbxRssFeed& x : f)
      {
         Seen y;
         for(const PbxRssItem& i : pbx_rss_load(x)) { y.count++; y.last = std::max(y.last, i.date); }
         y.fresh = y.last > (user_recnr >= 0 ? atoll(pbx_userx_get("RSS" + std::to_string(x.num), "0").c_str()) : 0);
         s.push_back(y);
      }
      pbx_mc_info({ std::to_string(f.size()) });
      int k = choose(int(f.size()), sel, "RSSFEEDS", 0,
         [&] { pbx_say((char *)S_RSS_FEEDS_HEAD, { std::to_string(f.size()) }); },
         [&](int i, bool bar) {
            char n[12]; snprintf(n, sizeof n, "%4d", s[size_t(i)].count);
            pbx_say((char *)(bar ? S_RSS_FEED_BAR : S_RSS_FEED), { s[size_t(i)].fresh ? "*" : " ", fit(pc(f[size_t(i)].name), pbx_mc_cols() - shortWidth() - (lightbar() ? 12 : 16)), n, fit(when(s[size_t(i)].last, g_short), shortWidth()) }); });
      if(k < 0) return;
      items(f[size_t(k)]);
   }
}

void pbx_rss(char *data)
{
   reader(data);
   if(lightbar()) pbx_mc_cls();
}
