/* pbx_rssfeed.cpp - see pbx_rssfeed.hpp.  Copyright (C) 2026 PB-X contributors.  GPL 3. */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include "pbx_platform.h"
#include "proboard.hpp"
#include "pbx_rssfeed.hpp"

typedef std::string S;

static S trim(const S& s)
{
   size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
   return a == S::npos ? S() : s.substr(a, b - a + 1);
}
static S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }

static void utf8(S& o, unsigned long u)
{
   if(u < 32 && u != '\n' && u != '\t') return;
   if(u < 0x80) o += char(u);
   else if(u < 0x800) { o += char(0xC0 | (u >> 6)); o += char(0x80 | (u & 63)); }
   else if(u < 0x10000) { o += char(0xE0 | (u >> 12)); o += char(0x80 | ((u >> 6) & 63)); o += char(0x80 | (u & 63)); }
   else if(u < 0x110000) { o += char(0xF0 | (u >> 18)); o += char(0x80 | ((u >> 12) & 63)); o += char(0x80 | ((u >> 6) & 63)); o += char(0x80 | (u & 63)); }
}

/* &amp; &#8217; &eacute; ... */
static S entities(const S& s)
{
   static const std::map<S, unsigned> named = {
      { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", ' ' }, { "shy", 0 },
      { "lsquo", 0x2018 }, { "rsquo", 0x2019 }, { "ldquo", 0x201C }, { "rdquo", 0x201D }, { "ndash", 0x2013 }, { "mdash", 0x2014 },
      { "hellip", 0x2026 }, { "bull", 0x2022 }, { "middot", 0xB7 }, { "copy", 0xA9 }, { "reg", 0xAE }, { "trade", 0x2122 }, { "deg", 0xB0 },
      { "euro", 0x20AC }, { "pound", 0xA3 }, { "yen", 0xA5 }, { "cent", 0xA2 }, { "sect", 0xA7 }, { "para", 0xB6 }, { "times", 0xD7 },
      { "frac12", 0xBD }, { "frac14", 0xBC }, { "laquo", 0xAB }, { "raquo", 0xBB }, { "iexcl", 0xA1 }, { "iquest", 0xBF },
      { "agrave", 0xE0 }, { "aacute", 0xE1 }, { "acirc", 0xE2 }, { "atilde", 0xE3 }, { "auml", 0xE4 }, { "aring", 0xE5 }, { "aelig", 0xE6 }, { "ccedil", 0xE7 },
      { "egrave", 0xE8 }, { "eacute", 0xE9 }, { "ecirc", 0xEA }, { "euml", 0xEB }, { "igrave", 0xEC }, { "iacute", 0xED }, { "icirc", 0xEE }, { "iuml", 0xEF },
      { "ntilde", 0xF1 }, { "ograve", 0xF2 }, { "oacute", 0xF3 }, { "ocirc", 0xF4 }, { "otilde", 0xF5 }, { "ouml", 0xF6 }, { "oslash", 0xF8 },
      { "ugrave", 0xF9 }, { "uacute", 0xFA }, { "ucirc", 0xFB }, { "uuml", 0xFC }, { "szlig", 0xDF },
      { "Auml", 0xC4 }, { "Ouml", 0xD6 }, { "Uuml", 0xDC }, { "Eacute", 0xC9 }, { "Ntilde", 0xD1 }, { "Aring", 0xC5 }, { "Ccedil", 0xC7 } };
   S o;
   for(size_t i = 0; i < s.size(); i++)
   {
      if(s[i] != '&') { o += s[i]; continue; }
      size_t e = s.find(';', i);
      if(e == S::npos || e - i > 10 || e == i + 1) { o += '&'; continue; }
      S n = s.substr(i + 1, e - i - 1);
      if(n[0] == '#')
      {
         unsigned long u = n.size() > 1 && (n[1] == 'x' || n[1] == 'X') ? strtoul(n.c_str() + 2, nullptr, 16) : strtoul(n.c_str() + 1, nullptr, 10);
         if(u >= 0x80 && u < 0xA0)             /* Windows-1252 written as numbers */
         {
            static const unsigned w[32] = { 0x20AC,0x81,0x201A,0x192,0x201E,0x2026,0x2020,0x2021,0x2C6,0x2030,0x160,0x2039,0x152,0x8D,0x17D,0x8F,
                                            0x90,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x2DC,0x2122,0x161,0x203A,0x153,0x9D,0x17E,0x178 };
            u = w[u - 0x80];
         }
         utf8(o, u);
         i = e;
         continue;
      }
      auto it = named.find(n);
      if(it == named.end()) { o += '&'; continue; }
      if(it->second) utf8(o, it->second);
      i = e;
   }
   return o;
}

S pbx_html_text(const S& h)
{
   S o;
   S skip;
   for(size_t i = 0; i < h.size(); i++)
   {
      if(h[i] == '<')
      {
         if(h.compare(i, 4, "<!--") == 0) { size_t e = h.find("-->", i); if(e == S::npos) break; i = e + 2; continue; }
         size_t e = h.find('>', i);
         if(e == S::npos) break;
         S t = low(h.substr(i + 1, e - i - 1));
         bool end = !t.empty() && t[0] == '/';
         S n = t.substr(end ? 1 : 0);
         n = n.substr(0, n.find_first_of(" \t\r\n/"));
         i = e;
         if(!skip.empty()) { if(end && n == skip) skip.clear(); continue; }
         if(!end && (n == "script" || n == "style") && t.back() != '/') { skip = n; continue; }
         if(n == "br") o += '\n';
         else if(n == "p" || n == "div" || n == "ul" || n == "ol" || n == "table" || n == "blockquote" || n == "figure" || n == "pre" || (n.size() == 2 && n[0] == 'h' && isdigit((unsigned char)n[1]))) o += "\n\n";
         else if(n == "li") o += end ? "" : "\n- ";
         else if(n == "tr") o += '\n';
         else if(n == "td" || n == "th") o += ' ';
         continue;
      }
      if(!skip.empty()) continue;
      char c = h[i];
      o += c == '\n' || c == '\r' || c == '\t' ? ' ' : c;
   }
   o = entities(o);
   /* one space, at most one empty line, no spaces round line ends */
   S r;
   int nl = 2;
   bool sp = false;
   for(size_t i = 0; i < o.size(); i++)
   {
      unsigned char c = (unsigned char)o[i];
      if(c == 0xC2 && i + 1 < o.size() && (unsigned char)o[i + 1] == 0xA0) { i++; c = ' '; }
      if(c == '\n') { sp = false; if(nl < 2) r += '\n'; nl++; continue; }
      if(c < 32 || c == ' ') { sp = true; continue; }
      if(sp && nl == 0) r += ' ';
      sp = false; nl = 0;
      r += char(c);
   }
   while(!r.empty() && (r.back() == '\n' || r.back() == ' ')) r.pop_back();
   return r;
}

/* "Tue, 08 Dec 2026 01:42:04 +0000", "2026-12-08T01:42:04-05:00" */
static long long parseDate(const S& s0)
{
   S s = trim(s0);
   struct tm t; memset(&t, 0, sizeof t);
   int y = 0, mo = 0, d = 0, h = 0, mi = 0, se = 0, used = 0;
   if(sscanf(s.c_str(), "%4d-%2d-%2d%n", &y, &mo, &d, &used) == 3)
   {
      if(s.size() > size_t(used)) { int u2 = 0; if(sscanf(s.c_str() + used + 1, "%2d:%2d%n", &h, &mi, &u2) == 2) { used += 1 + u2; if(s[size_t(used)] == ':') { se = atoi(s.c_str() + used + 1); used += 3; } } }
   }
   else
   {
      size_t c = s.find(',');
      if(c != S::npos) s = trim(s.substr(c + 1));
      char m[16] = "";
      if(sscanf(s.c_str(), "%2d %15s %4d%n", &d, m, &y, &used) != 3) return 0;
      static const char *mn = "janfebmaraprmayjunjulaugsepoctnovdec";
      m[3] = 0;
      const char *p = strstr(mn, low(m).c_str());
      if(!p || !m[0]) return 0;
      mo = int(p - mn) / 3 + 1;
      if(y < 100) y += y < 70 ? 2000 : 1900;
      int u2 = 0;
      if(sscanf(s.c_str() + used, " %2d:%2d%n", &h, &mi, &u2) == 2) { used += u2; if(s[size_t(used)] == ':') { se = atoi(s.c_str() + used + 1); used += 3; } }
   }
   if(y < 1970 || y > 2100 || mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
   /* days since 1970 */
   int yy = y - (mo <= 2), era = yy / 400, yoe = yy - era * 400, doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
   long long days = era * 146097LL + (yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468;
   long long r = days * 86400 + h * 3600 + mi * 60 + se;
   S z = size_t(used) < s.size() ? s.substr(size_t(used)) : "";
   size_t k = z.find_first_not_of(" .0123456789");
   z = k == S::npos ? S() : z.substr(k);
   if(!z.empty() && (z[0] == '+' || z[0] == '-'))
   {
      int zh = 0, zm = 0;
      S dg; for(char c : z) if(isdigit((unsigned char)c)) dg += c;
      if(dg.size() >= 4) { zh = atoi(dg.substr(0, 2).c_str()); zm = atoi(dg.substr(2, 2).c_str()); }
      r -= (z[0] == '+' ? 1 : -1) * (zh * 3600 + zm * 60);
   }
   else if(z.compare(0, 3, "EST") == 0) r += 5 * 3600; else if(z.compare(0, 3, "EDT") == 0) r += 4 * 3600;
   else if(z.compare(0, 3, "CST") == 0) r += 6 * 3600; else if(z.compare(0, 3, "CDT") == 0) r += 5 * 3600;
   else if(z.compare(0, 3, "MST") == 0) r += 7 * 3600; else if(z.compare(0, 3, "MDT") == 0) r += 6 * 3600;
   else if(z.compare(0, 3, "PST") == 0) r += 8 * 3600; else if(z.compare(0, 3, "PDT") == 0) r += 7 * 3600;
   return r;
}

/* what is in an element: CDATA as it is, the rest with its entities read */
static S content(const S& s)
{
   S o;
   size_t i = 0;
   while(i < s.size())
   {
      size_t a = s.find("<![CDATA[", i);
      o += entities(s.substr(i, a == S::npos ? S::npos : a - i));
      if(a == S::npos) break;
      size_t e = s.find("]]>", a);
      o += s.substr(a + 9, e == S::npos ? S::npos : e - a - 9);
      if(e == S::npos) break;
      i = e + 3;
   }
   return o;
}

/* the first <tag ...>...</tag> in s; attr gets the tag's attributes */
static bool element(const S& s, const char *tag, S& body, S *attr = nullptr, size_t *from = nullptr)
{
   size_t i = from ? *from : 0;
   S open = S("<") + tag, close = S("</") + tag;
   while((i = s.find(open, i)) != S::npos)
   {
      char c = i + open.size() < s.size() ? s[i + open.size()] : 0;
      if(!strchr(" \t\r\n/>", c) || !c) { i++; continue; }
      size_t e = s.find('>', i);
      if(e == S::npos) return false;
      if(attr) *attr = s.substr(i + open.size(), e - i - open.size());
      if(s[e - 1] == '/') { body.clear(); if(from) *from = e + 1; return true; }
      size_t z = s.find(close, e);
      if(z == S::npos) return false;
      body = s.substr(e + 1, z - e - 1);
      if(from) { size_t q = s.find('>', z); *from = q == S::npos ? s.size() : q + 1; }
      return true;
   }
   return false;
}

static S attribute(const S& a, const char *name)
{
   S k = S(name) + "=";
   size_t i = a.find(k);
   if(i == S::npos || i + k.size() >= a.size()) return "";
   char q = a[i + k.size()];
   if(q != '"' && q != '\'') return "";
   size_t e = a.find(q, i + k.size() + 1);
   return e == S::npos ? S() : entities(a.substr(i + k.size() + 1, e - i - k.size() - 1));
}

bool pbx_rss_parse(const S& xml0, std::vector<PbxRssItem>& items, S& why)
{
   items.clear();
   S xml = xml0;
   if(xml.compare(0, 3, "\xEF\xBB\xBF") == 0) xml.erase(0, 3);
   {
      S head = low(xml.substr(0, xml.find("?>") == S::npos ? 0 : xml.find("?>")));
      if(head.find("iso-8859-") != S::npos || head.find("windows-1252") != S::npos)
      {
         S o;
         for(char c : xml) if((unsigned char)c < 0x80) o += c; else o += entities("&#" + std::to_string((unsigned char)c) + ";");
         xml = o;
      }
   }
   bool atom = xml.find("<entry") != S::npos && xml.find("<item") == S::npos;
   if(!atom && xml.find("<item") == S::npos && xml.find("<rss") == S::npos && xml.find("<feed") == S::npos && xml.find("<rdf:RDF") == S::npos) { why = "that isn't a feed"; return false; }
   size_t at = 0;
   S x, a;
   while(items.size() < 500 && element(xml, atom ? "entry" : "item", x, &a, &at))
   {
      PbxRssItem it;
      S b;
      if(element(x, "title", b)) it.title = pbx_html_text(content(b));
      for(char& c : it.title) if(c == '\n') c = ' ';
      if(atom)
      {
         size_t l = 0; S la, lb;
         while(element(x, "link", lb, &la, &l)) { S rel = attribute(la, "rel"); if(rel.empty() || rel == "alternate" || it.link.empty()) it.link = trim(attribute(la, "href")); if(rel.empty() || rel == "alternate") break; }
      }
      else if(element(x, "link", b)) it.link = trim(content(b));
      S shortText, full;
      if(element(x, atom ? "summary" : "description", b)) shortText = pbx_html_text(content(b));
      if(element(x, atom ? "content" : "content:encoded", b)) full = pbx_html_text(content(b));
      it.text = full.size() > shortText.size() ? full : shortText;
      if(it.text.size() > 60000) it.text.resize(60000);
      for(const char *t : { "pubDate", "dc:date", "published", "updated" }) if(!it.date && element(x, t, b)) it.date = parseDate(content(b));
      if(element(x, atom ? "id" : "guid", b)) it.id = trim(content(b));
      if(it.id.empty()) it.id = it.link.empty() ? it.title : it.link;
      if(it.link.compare(0, 7, "http://") != 0 && it.link.compare(0, 8, "https://") != 0) it.link.clear();
      for(S *p : { &it.id, &it.link }) for(char& c : *p) if((unsigned char)c <= 32) c = '_';
      if(it.title.empty()) it.title = trim(it.text.substr(0, 60));
      if(!it.title.empty()) items.push_back(it);
   }
   if(items.empty()) { why = "there is nothing in the feed"; return false; }
   std::stable_sort(items.begin(), items.end(), [](const PbxRssItem& p, const PbxRssItem& q) { return p.date > q.date; });
   return true;
}

/* ------------------------------------------------------------------ */

static bool yes(const S& v, bool d) { return v.empty() ? d : strchr("YyTt1", v[0]) != nullptr; }

std::vector<PbxRssFeed> pbx_rss_feeds(const PbxSettings& st)
{
   std::vector<PbxRssFeed> v;
   for(int n = 1; n <= 30; n++)
   {
      S sec = "RSS Feed " + std::to_string(n);
      auto get = [&](const char *k, const char *d = "") { return trim(st.get(sec.c_str(), k, d)); };
      PbxRssFeed f;
      f.num = n;
      f.name = get("Name"); f.urls = get("Url");
      if(f.urls.empty() || !yes(get("Enabled"), true)) continue;
      if(f.name.empty()) f.name = "Feed " + std::to_string(n);
      f.keep = std::max(1, std::min(500, atoi(get("Keep", "50").c_str())));
      f.level = atoi(get("Level", "0").c_str());
      f.web = yes(get("Web"), true);
      f.area = atoi(get("Area", "0").c_str());
      f.strip = get("StripTitle");
      v.push_back(f);
   }
   return v;
}

static S fileOf(const PbxRssFeed& f)
{
   S d = pbx_data_dir() ? pbx_data_dir() : "";
   if(d.empty()) { char h[1024]; pbx_host_path(syspath, h, sizeof h); d = h; }          /* a board without a DATA folder */
#ifdef _WIN32
   const char *sep = "\\";
#else
   const char *sep = "/";
#endif
   if(!d.empty() && d.back() != '/' && d.back() != '\\') d += sep;
   d += "RSS";
   pbx_mkdir(d.c_str());
   return d + sep + "FEED" + std::to_string(f.num) + ".TXT";
}

/* U <addresses> <when>; then for every item: T title, L link, I id, D date, B lines of text, a "." */
bool pbx_rss_save(const PbxRssFeed& f, const std::vector<PbxRssItem>& items)
{
   S p = fileOf(f), t = p + ".new";
   FILE *o = fopen(t.c_str(), "wb");
   if(!o) return false;
   fprintf(o, "U%s\nW%lld\n", f.urls.c_str(), (long long)time(nullptr));
   for(size_t i = 0; i < items.size() && int(i) < f.keep; i++)
   {
      const PbxRssItem& x = items[i];
      fprintf(o, "T%s\nL%s\nI%s\nD%lld\n", x.title.c_str(), x.link.c_str(), x.id.c_str(), x.date);
      size_t a = 0;
      while(a < x.text.size())
      {
         size_t e = x.text.find('\n', a); if(e == S::npos) e = x.text.size();
         fprintf(o, "B%s\n", x.text.substr(a, e - a).c_str());
         a = e + 1;
      }
      fprintf(o, ".\n");
   }
   bool ok = !ferror(o);
   if(fclose(o)) ok = false;
   if(ok) { remove(p.c_str()); ok = rename(t.c_str(), p.c_str()) == 0; }
   return ok;
}

std::vector<PbxRssItem> pbx_rss_load(const PbxRssFeed& f, long long *fetched)
{
   std::vector<PbxRssItem> v;
   if(fetched) *fetched = 0;
   FILE *i = fopen(fileOf(f).c_str(), "rb");
   if(!i) return v;
   S d; char b[8192]; size_t n;
   while((n = fread(b, 1, sizeof b, i)) > 0) d.append(b, n);
   fclose(i);
   PbxRssItem x;
   size_t a = 0;
   while(a < d.size())
   {
      size_t e = d.find('\n', a); if(e == S::npos) e = d.size();
      S l = d.substr(a, e - a);
      a = e + 1;
      if(l.empty()) continue;
      S r = l.substr(1);
      switch(l[0])
      {
         case 'U': if(r != f.urls) return v; break;            /* another feed had this number */
         case 'W': if(fetched) *fetched = atoll(r.c_str()); break;
         case 'T': x.title = r; break;
         case 'L': x.link = r; break;
         case 'I': x.id = r; break;
         case 'D': x.date = atoll(r.c_str()); break;
         case 'B': x.text += r + "\n"; break;
         case '.': v.push_back(x); x = PbxRssItem(); break;
      }
   }
   return v;
}
