/* wiki.cpp - see wiki.hpp.  Copyright (C) 2026 PB-X contributors.  GPL 3.
   The idea and the list of pages come from ANetBBS's wiki (anetonline, MIT). */
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#  include <io.h>
#else
#  include <unistd.h>
#endif
#include "ansiscreen.hpp"
#include "md4c.h"
#include "webos.hpp"
#include "wiki.hpp"

typedef std::string S;

/* ------------------------------------------------------------------ */
/* text                                                                */
/* ------------------------------------------------------------------ */

/* the character at i (moves i behind it); 0xFFFD for what isn't UTF-8 */
static unsigned next(const S& s, size_t& i)
{
   unsigned char c = (unsigned char)s[i++];
   if(c < 0x80) return c;
   int more = c >= 0xF0 && c < 0xF5 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
   if(!more || i + size_t(more) > s.size()) return 0xFFFD;
   unsigned u = c & (0x3Fu >> more);
   for(int k = 0; k < more; k++)
   {
      unsigned char d = (unsigned char)s[i + size_t(k)];
      if((d & 0xC0) != 0x80) return 0xFFFD;
      u = u << 6 | (d & 0x3F);
   }
   i += size_t(more);
   if((more == 2 && u < 0x800) || (more == 3 && u < 0x10000) || u > 0x10FFFF || (u >= 0xD800 && u < 0xE000)) return 0xFFFD;
   return u;
}

S wiki_clean(const S& s, size_t most, bool many)
{
   S o;
   for(size_t i = 0; i < s.size();)
   {
      size_t a = i;
      unsigned u = next(s, i);
      if(u == '\r') continue;
      S c;
      if(u == '\n' || u == '\t') c = many ? S(1, char(u)) : S(" ");
      else if(u < 32 || (u >= 0x7F && u < 0xA0)) continue;
      else if((u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069)) continue;      /* these turn the text around them */
      else if(u == 0xFFFD) c = "\xEF\xBF\xBD";
      else c = s.substr(a, i - a);
      if(o.size() + c.size() > most) break;
      o += c;
   }
   size_t e = o.find_last_not_of(" \t\n"), b = many ? 0 : o.find_first_not_of(' ');
   return e == S::npos ? "" : o.substr(b, e + 1 - b);
}

S wiki_fold(const S& s)
{
   S o = s;
   for(size_t i = 0; i < o.size(); i++)
   {
      unsigned char c = (unsigned char)o[i];
      if(c >= 'A' && c <= 'Z') o[i] = char(c + 32);
      else if(c == 0xC3 && i + 1 < o.size()) { unsigned char d = (unsigned char)o[++i]; if(d >= 0x80 && d <= 0x9E && d != 0x97) o[i] = char(d + 32); }
   }
   return o;
}

S wiki_slug(const S& title)
{
   static const char *latin = "aaaaaaaceeeeiiiidnooooo-ouuuuytsaaaaaaaceeeeiiiidnooooo-ouuuuyty";      /* U+00C0 .. U+00FF */
   S o;
   bool gap = false;
   for(size_t i = 0; i < title.size();)
   {
      unsigned u = next(title, i);
      S c;
      if(u < 128 && isalnum(int(u))) c = S(1, char(tolower(int(u))));
      else if(u == '+') c = "plus";
      else if(u == '\'' || u == 0x2019) continue;
      else if(u >= 0xC0 && u <= 0xFF && u != 0xD7 && u != 0xF7) c = S(1, latin[u - 0xC0]);
      else if(u >= 0x100 && u != 0xFFFD && !(u >= 0x2000 && u < 0x2C00) && u != 0x3000) { char b[12]; snprintf(b, sizeof b, "x%x", u); c = b; }
      if(c.empty()) { gap = true; continue; }
      if(o.size() + c.size() + 1 > 80) break;
      if(gap && !o.empty()) o += '-';
      gap = false;
      o += c;
   }
   static const std::set<S> taken = { "all", "deleted", "new", "orphans", "recent", "search", "wanted" };
   return taken.count(o) ? o + "-page" : o;
}

/* ------------------------------------------------------------------ */
/* Markdown -> HTML                                                    */
/* ------------------------------------------------------------------ */

struct Html
{
   S out, held, alt, plain;                 /* held: the page while a heading is written apart */
   std::set<S> *links = nullptr;
   std::function<bool(const S&)> there;
   int images = 0, anchors = 0;
   std::vector<S> close;                    /* what ends each open link or picture */
   std::map<S, int> ids;
   bool head = false;
};

/* only "&amp;" counts in an address: "javascript&colon;" must not turn into one */
static S attribute(const MD_ATTRIBUTE& a)
{
   S o(a.text ? a.text : "", a.size);
   for(size_t p = 0; (p = o.find("&amp;", p)) != S::npos; p++) o.erase(p + 1, 4);
   return o;
}

/* 0 = not allowed, 1 = on this site, 2 = elsewhere on the web, 3 = another program opens it */
static int linkKind(const S& u)
{
   if(u.empty()) return 0;
   for(unsigned char c : u) if(c <= 32 || c == 127 || c == '\\') return 0;
   if(u[0] == '#') return 1;
   if(u[0] == '/') return u.size() > 1 && u[1] == '/' ? 0 : 1;
   size_t c = u.find(':');
   if(c == S::npos) return 0;
   S scheme = wiki_fold(u.substr(0, c));
   if(scheme == "http" || scheme == "https") return u.compare(c, 3, "://") == 0 ? 2 : 0;
   for(const char *k : { "mailto", "telnet", "ssh", "ftp", "gopher", "gemini", "irc", "ircs" }) if(scheme == k) return 3;
   return 0;
}

static void openLink(Html& h, const S& url, const S& extra = "")
{
   int k = h.anchors ? 0 : linkKind(url);                       /* no link inside a link */
   if(!k) { h.close.push_back(""); return; }
   h.out += "<a href=\"" + html_escape(url) + "\"" + extra + (k == 2 ? " rel=\"noopener nofollow ugc\" target=\"_blank\"" : k == 3 ? " rel=\"nofollow ugc\"" : "") + ">";
   h.anchors++;
   h.close.push_back("</a>");
}
static void closeLink(Html& h)
{
   if(h.close.empty()) return;
   if(!h.close.back().empty()) h.anchors--;
   h.out += h.close.back();
   h.close.pop_back();
}

static bool picture(const S& u)             /* a picture of this site: the pages' security rules allow no other */
{
   S l = wiki_fold(u);
   if(linkKind(u) != 1 || u.find_first_of("?#%") != S::npos || l.find("..") != S::npos) return false;
   for(const char *e : { ".png", ".gif", ".jpg", ".jpeg", ".webp" }) { size_t n = strlen(e); if(l.size() > n && l.compare(l.size() - n, n, e) == 0) return true; }
   return false;
}

static S number(unsigned n) { return std::to_string(n); }

static int blockIn(MD_BLOCKTYPE t, void *d, void *u)
{
   Html& h = *(Html *)u;
   if(h.out.size() > 1000000) return 1;             /* a small text can make a table of a million cells: stop, and show it as text */
   switch(t)
   {
      case MD_BLOCK_QUOTE: h.out += "<blockquote>\n"; break;
      case MD_BLOCK_UL: h.out += "<ul>\n"; break;
      case MD_BLOCK_OL: { unsigned s = ((MD_BLOCK_OL_DETAIL *)d)->start; h.out += s == 1 ? S("<ol>\n") : "<ol start=\"" + number(s) + "\">\n"; break; }
      case MD_BLOCK_LI: { auto *l = (MD_BLOCK_LI_DETAIL *)d; h.out += "<li>"; if(l->is_task) h.out += l->task_mark == ' ' ? "\xE2\x98\x90 " : "\xE2\x98\x91 "; break; }
      case MD_BLOCK_HR: h.out += "<hr>\n"; break;
      case MD_BLOCK_H: h.head = true; h.held.swap(h.out); h.out.clear(); h.plain.clear(); break;
      case MD_BLOCK_CODE: h.out += "<pre class=\"text\"><code>"; break;
      case MD_BLOCK_P: h.out += "<p>"; break;
      case MD_BLOCK_TABLE: h.out += "<table>\n"; break;
      case MD_BLOCK_TR: h.out += "<tr>"; break;
      case MD_BLOCK_TH: case MD_BLOCK_TD:
      {
         MD_ALIGN a = ((MD_BLOCK_TD_DETAIL *)d)->align;
         h.out += t == MD_BLOCK_TH ? "<th" : "<td";
         h.out += a == MD_ALIGN_CENTER ? " class=\"center\">" : a == MD_ALIGN_RIGHT ? " class=\"right\">" : ">";
         break;
      }
      default: break;
   }
   return 0;
}
static int blockOut(MD_BLOCKTYPE t, void *d, void *u)
{
   Html& h = *(Html *)u;
   switch(t)
   {
      case MD_BLOCK_QUOTE: h.out += "</blockquote>\n"; break;
      case MD_BLOCK_UL: h.out += "</ul>\n"; break;
      case MD_BLOCK_OL: h.out += "</ol>\n"; break;
      case MD_BLOCK_LI: h.out += "</li>\n"; break;
      case MD_BLOCK_H:
      {
         S n = number(std::min(6u, ((MD_BLOCK_H_DETAIL *)d)->level + 1)), id = "s-" + wiki_slug(h.plain);      /* h1 is the page's title */
         int k = h.ids[id]++;
         if(k) id += "-" + std::to_string(k + 1);
         h.held += "<h" + n + " id=\"" + id + "\">" + h.out + "</h" + n + ">\n";
         h.out.swap(h.held);
         h.held.clear();
         h.head = false;
         break;
      }
      case MD_BLOCK_CODE: h.out += "</code></pre>\n"; break;
      case MD_BLOCK_P: h.out += "</p>\n"; break;
      case MD_BLOCK_TABLE: h.out += "</table>\n"; break;
      case MD_BLOCK_TR: h.out += "</tr>\n"; break;
      case MD_BLOCK_TH: h.out += "</th>"; break;
      case MD_BLOCK_TD: h.out += "</td>"; break;
      default: break;
   }
   return 0;
}

static int spanIn(MD_SPANTYPE t, void *d, void *u)
{
   Html& h = *(Html *)u;
   if(t == MD_SPAN_IMG) { if(!h.images++) h.alt.clear(); return 0; }
   if(t == MD_SPAN_WIKILINK)
   {
      S to = attribute(((MD_SPAN_WIKILINK_DETAIL *)d)->target), part;
      size_t k = to.find('#');
      if(k != S::npos) { part = "#s-" + wiki_slug(to.substr(k + 1)); to.erase(k); }
      to = wiki_clean(to, 200);
      S slug = wiki_slug(to);
      if(!slug.empty() && h.links) h.links->insert(slug);
      if(h.images) return 0;
      if(slug.empty()) openLink(h, part);
      else if(h.there(slug)) openLink(h, "/wiki/" + slug + part);
      else
      {
         S q; char b[8];
         for(unsigned char c : to) if(isalnum(c)) q += char(c); else { snprintf(b, sizeof b, "%%%02X", c); q += b; }
         openLink(h, "/wiki/" + slug + "?title=" + q, " class=\"missing\"");
      }
      return 0;
   }
   if(h.images) return 0;
   switch(t)
   {
      case MD_SPAN_EM: h.out += "<em>"; break;
      case MD_SPAN_STRONG: h.out += "<strong>"; break;
      case MD_SPAN_DEL: h.out += "<del>"; break;
      case MD_SPAN_CODE: h.out += "<code>"; break;
      case MD_SPAN_A: openLink(h, attribute(((MD_SPAN_A_DETAIL *)d)->href)); break;
      default: break;
   }
   return 0;
}
static int spanOut(MD_SPANTYPE t, void *d, void *u)
{
   Html& h = *(Html *)u;
   if(t == MD_SPAN_IMG)
   {
      if(--h.images) return 0;
      S src = attribute(((MD_SPAN_IMG_DETAIL *)d)->src);
      if(picture(src)) h.out += "<img src=\"" + html_escape(src) + "\" alt=\"" + h.alt + "\" loading=\"lazy\">";
      else { openLink(h, src); h.out += h.alt.empty() ? html_escape(src) : h.alt; closeLink(h); }
      return 0;
   }
   if(h.images) return 0;
   switch(t)
   {
      case MD_SPAN_EM: h.out += "</em>"; break;
      case MD_SPAN_STRONG: h.out += "</strong>"; break;
      case MD_SPAN_DEL: h.out += "</del>"; break;
      case MD_SPAN_CODE: h.out += "</code>"; break;
      case MD_SPAN_A: case MD_SPAN_WIKILINK: closeLink(h); break;
      default: break;
   }
   return 0;
}

static int textIn(MD_TEXTTYPE t, const MD_CHAR *s, MD_SIZE n, void *u)
{
   Html& h = *(Html *)u;
   if(t == MD_TEXT_BR || t == MD_TEXT_SOFTBR) { if(h.images) h.alt += ' '; else h.out += "<br>\n"; return 0; }
   if(t == MD_TEXT_NULLCHAR) return 0;
   S x(s, n);
   if(h.head) h.plain += x;
   if(t != MD_TEXT_ENTITY) x = html_escape(x);         /* an entity is & letters or digits ; and nothing else */
   (h.images ? h.alt : h.out) += x;
   return 0;
}

S Wiki::html(const S& body, std::set<S> *links)
{
   Html h;
   h.links = links;
   h.there = [this](const S& s) { WikiPage *p = find(s); return p && !p->deleted; };
   MD_PARSER p;
   memset(&p, 0, sizeof p);
   p.flags = MD_FLAG_NOHTMLBLOCKS | MD_FLAG_NOHTMLSPANS | MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS | MD_FLAG_WIKILINKS |
             MD_FLAG_PERMISSIVEURLAUTOLINKS | MD_FLAG_PERMISSIVEWWWAUTOLINKS | MD_FLAG_HARD_SOFT_BREAKS;
   p.enter_block = blockIn; p.leave_block = blockOut; p.enter_span = spanIn; p.leave_span = spanOut; p.text = textIn;
   if(md_parse(body.data(), MD_SIZE(body.size()), &p, &h)) return "<pre class=\"text\">" + html_escape(body) + "</pre>\n";
   return h.out;
}

/* ------------------------------------------------------------------ */
/* the files                                                           */
/* ------------------------------------------------------------------ */

static unsigned checksum(const S& s) { unsigned h = 2166136261u; for(unsigned char c : s) h = (h ^ c) * 16777619u; return h; }

S Wiki::fileName(const S& slug) const
{
   /* con.wik, com1.wik: Windows takes those for devices */
   bool device = slug == "con" || slug == "prn" || slug == "aux" || slug == "nul" ||
                 (slug.size() == 4 && isdigit((unsigned char)slug[3]) && (slug.compare(0, 3, "com") == 0 || slug.compare(0, 3, "lpt") == 0));
   return dir + slug + (device ? "_" : "") + ".WIK";
}

static bool readFile(const S& name, S& d)
{
   FILE *f = fopen(name.c_str(), "rb");
   if(!f) return false;
   char b[16384];
   size_t n;
   d.clear();
   while((n = fread(b, 1, sizeof b, f)) > 0) d.append(b, n);
   bool ok = !ferror(f);
   fclose(f);
   return ok;
}

static void apply(WikiPage& p, std::vector<S>& was, const S& what, const S& value)
{
   if(what == "lock") p.locked = value == "1";
   else if(what == "delete") p.deleted = value == "1";
   else if(what == "was") was.push_back(value);
   else if(what == "hide" || what == "show") for(WikiRev& r : p.revs) if(r.num == atoi(value.c_str())) r.hidden = what == "hide";
}

bool Wiki::load(const S& slug, const std::function<void(const S&)>& log)
{
   S d;
   WikiPage p;
   std::vector<S> was;
   p.slug = slug;
   if(!readFile(fileName(slug), d)) { log("wiki: can't read " + fileName(slug)); return false; }
   size_t i = 0;
   while(i < d.size())
   {
      size_t e = d.find("\r\n", i);
      if(e == S::npos) break;
      S l = d.substr(i, e - i);
      int num, used = 0;
      long long when;
      unsigned long bytes;
      unsigned sum;
      char what[16];
      if(sscanf(l.c_str(), "@rev %d %lld %lu %x%n", &num, &when, &bytes, &sum, &used) == 4 && size_t(used) == l.size())
      {
         size_t a = e + 2;
         if(bytes > d.size() || a + bytes + 2 > d.size()) break;
         S block = d.substr(a, bytes);
         size_t h = block.find("\n\n");
         if(checksum(block) != sum || h == S::npos) break;
         WikiRev r;
         r.num = num; r.when = time_t(when); r.at = long(a + h + 2); r.bytes = bytes - h - 2;
         for(size_t k = 0; k < h;)
         {
            size_t z = std::min(h, block.find('\n', k));
            S t = block.substr(k, z - k);
            size_t c = t.find(": ");
            if(c != S::npos) { S n = t.substr(0, c), v = t.substr(c + 2); (n == "title" ? r.title : n == "by" ? r.by : n == "name" ? r.name : r.note) = v; }
            k = z + 1;
         }
         p.body = block.substr(h + 2);
         p.revs.push_back(r);
         i = a + bytes + 2;
      }
      else if(sscanf(l.c_str(), "@set %lld %15s %n", &when, what, &used) == 2 && used > 0 && size_t(used) <= l.size()) { apply(p, was, what, l.substr(size_t(used))); i = e + 2; }
      else break;
   }
   p.size = long(i);
   if(i < d.size())
   {
      /* a power cut while it was written: what's behind is kept beside it, the next change goes over it */
      S bad = fileName(slug) + ".BAD";
      if(FILE *f = fopen(bad.c_str(), "wb")) { fwrite(d.data(), 1, d.size(), f); fclose(f); }
      log("wiki: the end of " + fileName(slug) + " is damaged; a copy is in " + bad);
   }
   if(p.revs.empty()) return false;
   for(const S& w : was) moved[w] = slug;
   pages[slug] = p;
   return true;
}

void Wiki::open(const S& hostDir, const std::function<void(const S&)>& log)
{
   dir = hostDir;
   pages.clear(); moved.clear();
   for(S n : webos_files(dir.substr(0, dir.size() - 1), ".wik"))
   {
      n.erase(n.size() - 4);
      if(!n.empty() && n.back() == '_') n.pop_back();
      n = wiki_fold(n);
      if(!n.empty() && wiki_slug(n) == n) load(n, log);
      else log("wiki: " + n + ".WIK isn't the name of a page");
   }
   for(auto& p : pages) html(p.second.body, &p.second.links);
}

WikiPage *Wiki::find(const S& slug)
{
   auto p = pages.find(slug);
   if(p != pages.end()) return &p->second;
   auto m = moved.find(slug);
   if(m == moved.end()) return nullptr;
   p = pages.find(m->second);
   return p == pages.end() ? nullptr : &p->second;
}

bool Wiki::append(WikiPage& p, const S& s)
{
   S n = fileName(p.slug);
   FILE *f = fopen(n.c_str(), p.revs.empty() ? "wb" : "r+b");
   if(!f) return false;
   bool ok = !fseek(f, p.size, SEEK_SET) && fwrite(s.data(), 1, s.size(), f) == s.size() && !fflush(f);
#ifdef _WIN32
   if(ok) ok = !_commit(_fileno(f));
   if(_chsize(_fileno(f), p.size + (ok ? long(s.size()) : 0))) ok = false;
#else
   if(ok) ok = !fsync(fileno(f));
   if(ftruncate(fileno(f), p.size + (ok ? long(s.size()) : 0))) ok = false;
#endif
   if(fclose(f)) ok = false;
   if(ok) p.size += long(s.size());
   else if(p.revs.empty()) remove(n.c_str());
   return ok;
}

bool Wiki::save(const S& slug, WikiRev r, const S& body)
{
   auto old = pages.find(slug);
   WikiPage p;
   if(old != pages.end()) p = old->second;
   p.slug = slug;
   r.num = p.revs.empty() ? 1 : p.last().num + 1;
   S block = "title: " + r.title + "\nby: " + r.by + "\nname: " + r.name + "\nnote: " + r.note + "\n\n";
   char l[80];
   snprintf(l, sizeof l, "@rev %d %lld %lu %08x\r\n", r.num, (long long)r.when, (unsigned long)(block.size() + body.size()), checksum(block + body));
   r.at = p.size + long(strlen(l) + block.size());
   r.bytes = body.size();
   if(!append(p, l + block + body + "\r\n")) return false;
   p.revs.push_back(r);
   p.body = body;
   p.links.clear();
   html(body, &p.links);
   pages[slug] = p;
   return true;
}

bool Wiki::text(const WikiPage& p, int num, S& body) const
{
   const WikiRev *r = p.rev(num);
   if(!r) return false;
   if(r == &p.last()) { body = p.body; return true; }
   FILE *f = fopen(fileName(p.slug).c_str(), "rb");
   if(!f) return false;
   body.assign(r->bytes, 0);
   bool ok = !fseek(f, r->at, SEEK_SET) && (body.empty() || fread(&body[0], 1, body.size(), f) == body.size());
   fclose(f);
   return ok;
}

bool Wiki::set(WikiPage& p, const S& what, const S& value)
{
   if(!append(p, "@set " + std::to_string((long long)time(nullptr)) + " " + what + " " + value + "\r\n")) return false;
   std::vector<S> was;
   apply(p, was, what, value);
   for(const S& w : was) moved[w] = p.slug;
   return true;
}

bool Wiki::rename(const S& from, const S& to)
{
   auto o = pages.find(from);
   if(o == pages.end() || pages.count(to)) return false;
   if(::rename(fileName(from).c_str(), fileName(to).c_str())) return false;
   WikiPage p = o->second;
   p.slug = to;
   pages.erase(o);
   moved.erase(to);
   for(auto& m : moved) if(m.second == from) m.second = to;
   pages[to] = p;
   return set(pages[to], "was", from);
}

bool Wiki::erase(const S& slug)
{
   if(!pages.count(slug) || remove(fileName(slug).c_str())) return false;
   remove((fileName(slug) + ".BAD").c_str());
   pages.erase(slug);
   for(auto m = moved.begin(); m != moved.end();) if(m->second == slug) m = moved.erase(m); else ++m;
   return true;
}

/* ------------------------------------------------------------------ */
/* the difference between two texts                                    */
/* ------------------------------------------------------------------ */

static std::vector<S> linesOf(const S& t)
{
   std::vector<S> v;
   for(size_t i = 0; i < t.size();) { size_t e = std::min(t.size(), t.find('\n', i)); v.push_back(t.substr(i, e - i)); i = e + 1; }
   return v;
}

std::vector<WikiDiff> wiki_diff(const S& ta, const S& tb, int around)
{
   std::vector<S> a = linesOf(ta), b = linesOf(tb);
   std::vector<WikiDiff> all, out;
   size_t n = a.size(), m = b.size(), s = 0, e = 0;
   while(s < n && s < m && a[s] == b[s]) s++;
   while(e < n - s && e < m - s && a[n - 1 - e] == b[m - 1 - e]) e++;
   for(size_t i = 0; i < s; i++) all.push_back({ ' ', a[i] });
   size_t x = n - s - e, y = m - s - e;
   if(x && y && x * y <= 4000000 && x < 65535 && y < 65535)
   {
      std::vector<uint16_t> c((x + 1) * (y + 1), 0);            /* the longest common part from here on */
      auto at = [&](size_t i, size_t j) -> uint16_t& { return c[i * (y + 1) + j]; };
      for(size_t i = x; i-- > 0;) for(size_t j = y; j-- > 0;) at(i, j) = a[s + i] == b[s + j] ? uint16_t(at(i + 1, j + 1) + 1) : std::max(at(i + 1, j), at(i, j + 1));
      size_t i = 0, j = 0;
      while(i < x || j < y)
         if(i < x && j < y && a[s + i] == b[s + j]) { all.push_back({ ' ', a[s + i] }); i++; j++; }
         else if(i < x && (j == y || at(i + 1, j) >= at(i, j + 1))) all.push_back({ '-', a[s + i++] });
         else all.push_back({ '+', b[s + j++] });
   }
   else                                                         /* too much to compare: the old part, then the new one */
   {
      for(size_t i = 0; i < x; i++) all.push_back({ '-', a[s + i] });
      for(size_t j = 0; j < y; j++) all.push_back({ '+', b[s + j] });
   }
   for(size_t i = n - e; i < n; i++) all.push_back({ ' ', a[i] });

   std::vector<char> show(all.size(), 0);
   for(long i = 0, w = -1000000; i < long(all.size()); i++) { if(all[size_t(i)].kind != ' ') w = i; if(i - w <= around) show[size_t(i)] = 1; }
   for(long i = long(all.size()) - 1, w = 1000000000; i >= 0; i--) { if(all[size_t(i)].kind != ' ') w = i; if(w - i <= around) show[size_t(i)] = 1; }
   size_t la = 1, lb = 1;
   for(size_t i = 0; i < all.size(); i++)
   {
      if(show[i] && (!i || !show[i - 1]))
      {
         size_t ca = 0, cb = 0;
         for(size_t k = i; k < all.size() && show[k]; k++) { ca += all[k].kind != '+'; cb += all[k].kind != '-'; }
         out.push_back({ '@', "@@ -" + std::to_string(ca ? la : la - 1) + "," + std::to_string(ca) + " +" + std::to_string(cb ? lb : lb - 1) + "," + std::to_string(cb) + " @@" });
      }
      if(show[i]) out.push_back(all[i]);
      la += all[i].kind != '+'; lb += all[i].kind != '-';
   }
   return out;
}
