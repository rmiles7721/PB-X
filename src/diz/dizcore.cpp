/*
 * dizcore.cpp - see dizcore.hpp.  Copyright (C) 2026 PB-X contributors.  GPL 3.
 *
 * All of it is a stranger's text: what comes out is text and colours only
 * (pbx_desc.hpp).
 */
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include "article.hpp"                                     /* utf8_to_cp437 */
#include "dizcore.hpp"
#include "miniz.h"
#include "pbx_desc.hpp"

typedef std::string S;
typedef std::vector<S> V;
enum { R_DIZ, R_SDI, R_NFO, R_README_MD, R_README_TXT, R_README, R_ION, R_NO = 99 };

static S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static bool blank(char c) { return c == ' ' || c == '\t'; }
static S bare(const S& s)
{
   size_t a = 0, b = s.size();
   while(a < b && blank(s[a])) a++;
   while(b > a && blank(s[b - 1])) b--;
   return s.substr(a, b - a);
}
static bool starts(const S& s, const char *p) { return s.compare(0, strlen(p), p) == 0; }

PbxArcKind
pbx_arc_kind(const S& file)
{
   FILE *f = fopen(file.c_str(), "rb");
   if(!f) return ARC_NONE;
   unsigned char b[512];
   size_t n = fread(b, 1, sizeof b, f);
   fclose(f);
   auto is = [&](size_t at, const char *m, size_t len) { return n >= at + len && !memcmp(b + at, m, len); };
   if(is(0, "PK\3\4", 4)) return ARC_ZIP;
   if(n > 21 && b[2] == '-' && (b[3] == 'l' || b[3] == 'p') && b[6] == '-' && b[20] <= 3) return ARC_LHA;
   if(is(0, "\x1f\x8b", 2) || is(0, "BZh", 3) || is(0, "\xfd" "7zXZ", 6) || is(0, "7z\xbc\xaf\x27\x1c", 6) || is(257, "ustar", 5)) return ARC_OTHER;
   if(n == sizeof b && b[0])                               /* a tar from before "ustar": its checksum */
   {
      unsigned sum = 0, want = 0;
      for(size_t i = 0; i < n; i++) sum += i >= 148 && i < 156 ? ' ' : b[i];
      for(size_t i = 148; i < 156; i++) if(b[i] >= '0' && b[i] <= '7') want = want * 8 + b[i] - '0';
      if(sum == want) return ARC_OTHER;
   }
   if(is(0, "MZ", 2))                                      /* a ZIP that unpacks itself */
   {
      mz_zip_archive za;
      memset(&za, 0, sizeof za);
      if(mz_zip_reader_init_file(&za, file.c_str(), 0)) { mz_zip_reader_end(&za); return ARC_ZIP; }
   }
   return ARC_NONE;
}

/* ------------------------------------------------------------ which file */
static int
rankOf(const S& n)
{
   size_t d = n.rfind('.');
   S ext = d == S::npos ? "" : n.substr(d + 1);
   if(n == "file_id.diz") return R_DIZ;
   if(n == "desc.sdi") return R_SDI;
   if(ext == "nfo" && n.size() > 4) return R_NFO;
   if(n == "descript.ion") return R_ION;
   if(!starts(n, "readme") && !starts(n, "read.me") && !starts(n, "read_me")) return R_NO;
   if(n == "readme.md" || n == "readme.markdown") return R_README_MD;
   if(n == "readme.txt") return R_README_TXT;
   /* README.COM shows a text on a DOS screen, it isn't one */
   static const char *no = " exe com bat cmd sh py js c h cpp pas pdf htm html rtf docx wri hlp chm lnk url gif jpg jpeg png bmp ico zip gz ";
   return !ext.empty() && strstr(no, (" " + ext + " ").c_str()) ? R_NO : R_README;
}

PbxDizPick::PbxDizPick(const S& a, size_t m, size_t w) : arc(low(a.substr(a.find_last_of("/\\") + 1))), max(m), width(w) {}

bool
PbxDizPick::wants(const S& path)
{
   S p = low(path);
   for(char& c : p) if(c == '\\') c = '/';
   while(starts(p, "./")) p.erase(0, 2);
   int depth = int(std::count(p.begin(), p.end(), '/'));
   curRank = rankOf(p.substr(p.rfind('/') + 1));
   if(curRank == R_NO) return false;
   cur = (curRank == R_ION ? 100000 : 0) + std::min(depth, 999) * 100 + curRank;
   return cur < best;
}

void
PbxDizPick::take(const S& t)
{
   V v;
   switch(curRank)
   {
      case R_README_MD: v = pbx_diz_readme(t, true, max, width); break;
      case R_README_TXT:
      case R_README: v = pbx_diz_readme(t, false, max, width); break;
      case R_ION: v = pbx_diz_ion(t, arc, max, width); break;
      default: v = pbx_desc_lines(t, max, width);
   }
   if(v.empty()) return;                                   /* empty or not a text: the next best */
   lines = v;
   best = cur;
}

bool PbxDizPick::done() const { return best == R_DIZ; }     /* a FILE_ID.DIZ at the top */

/* ---------------------------------------------------------------- README */
static bool
isUtf8(const S& s)                                         /* with at least one character that isn't ASCII */
{
   bool any = false;
   for(size_t i = 0; i < s.size(); )
   {
      unsigned char c = (unsigned char)s[i++];
      if(c < 0x80) continue;
      int n = c >= 0xF0 && c < 0xF5 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
      if(!n) return false;
      for(; n; n--, i++)
      {
         if(i >= s.size()) return any;                     /* cut off by MOST */
         if(((unsigned char)s[i] & 0xC0) != 0x80) return false;
      }
      any = true;
   }
   return any;
}

static S
toCp437(const S& s)
{
   S t;
   for(size_t i = 0; i < s.size(); )                       /* without emoji: they would all be "?" */
   {
      unsigned char c = (unsigned char)s[i];
      size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
      if(i + n > s.size()) break;
      unsigned u = n == 3 ? ((c & 15u) << 12) | (((unsigned char)s[i + 1] & 63u) << 6) | ((unsigned char)s[i + 2] & 63u) : 0;
      if(n < 4 && !(u >= 0x2600 && u < 0x27C0) && u != 0xFE0F && u != 0xFEFF && u != 0x200D) t.append(s, i, n);
      i += n;
   }
   return utf8_to_cp437(t);
}

static void
replaceAll(S& s, const char *a, const char *b)
{
   for(size_t p = 0; (p = s.find(a, p)) != S::npos; p += strlen(b)) s.replace(p, strlen(a), b);
}

/* one line of Markdown without its marks */
static S
unmark(const S& l)
{
   S o;
   for(size_t i = 0; i < l.size(); i++)
   {
      char c = l[i], n = i + 1 < l.size() ? l[i + 1] : 0;
      if(c == '\\' && n && ispunct((unsigned char)n)) { o += n; i++; continue; }
      if(c == '!' && n == '[') { o += '\1'; continue; }                          /* a picture: gone with its text */
      if(c == ']' && (n == '(' || n == '['))                                     /* [text](address), [text][1] */
      {
         size_t e = l.find(n == '(' ? ')' : ']', i + 2), a = o.rfind('[');
         if(e != S::npos && a != S::npos)
         {
            if(a && o[a - 1] == '\1') o.erase(a - 1); else o.erase(a, 1);
            i = e;
            continue;
         }
      }
      if(c == '<' && (isalpha((unsigned char)n) || n == '/'))                    /* a tag; <https://...> stays */
      {
         size_t e = l.find('>', i);
         if(e != S::npos)
         {
            S in = l.substr(i + 1, e - i - 1);
            if(in.find("://") != S::npos && in.find(' ') == S::npos) o += in;
            i = e;
            continue;
         }
      }
      if(c == '`' || (c == '*' && (n != ' ' || (i && l[i - 1] != ' '))) || (c == '_' && n == '_')) { if(c == '_') i++; continue; }
      o += c;
   }
   replaceAll(o, "\1", "");
   replaceAll(o, "&nbsp;", " "); replaceAll(o, "&lt;", "<"); replaceAll(o, "&gt;", ">"); replaceAll(o, "&quot;", "\""); replaceAll(o, "&amp;", "&");
   return o;
}

static bool
bullet(const S& t)
{
   if(t.size() > 2 && strchr("-*+\xf9\xfa\x07", t[0]) && t[0] && t[1] == ' ') return true;
   size_t i = 0;
   while(i < t.size() && isdigit((unsigned char)t[i])) i++;
   return i && i < 3 && i + 1 < t.size() && (t[i] == '.' || t[i] == ')') && t[i + 1] == ' ';
}

/* letters and digits, or only a line drawn with signs? */
static bool
words(const S& l)
{
   size_t a = 0, n = 0;
   for(char c : l) if(!blank(c)) { n++; if(isalnum((unsigned char)c) || ((unsigned char)c >= 0x80 && (unsigned char)c < 0xB0)) a++; }
   return a && a * 3 >= n;
}

static void
wrap(V& out, const S& para, size_t width, const S& next)
{
   S l;
   for(size_t i = 0; i < para.size(); )
   {
      size_t e = para.find(' ', i);
      if(e == S::npos) e = para.size();
      S w = para.substr(i, e - i);
      i = e + 1;
      if(w.empty()) continue;
      if(!l.empty() && l != next && l.size() + 1 + w.size() > width) { out.push_back(l); l = next; }
      while(w.size() > width - next.size()) { if(!l.empty() && l != next) { out.push_back(l); l = next; } out.push_back(l + w.substr(0, width - next.size())); w.erase(0, width - next.size()); l = next; }
      l += (l.empty() || l == next ? "" : " ") + w;
   }
   if(!l.empty() && l != next) out.push_back(l);
}

/* not more than max lines, ended where a sentence ends */
static V
cut(V v, size_t max)
{
   while(!v.empty() && v.back().empty()) v.pop_back();
   if(v.size() <= max) return v;
   v.resize(max);
   for(size_t i = max; i-- > max / 2; )
      for(size_t k = v[i].size(); k--; )
         if(strchr(".!?", v[i][k]) && v[i][k] && k > 3 && !isdigit((unsigned char)v[i][k - 1]) && (k + 1 == v[i].size() || v[i][k + 1] == ' '))
         {
            v[i].resize(k + 1);
            v.resize(i + 1);
            return v;
         }
   while(!v.empty() && v.back().empty()) v.pop_back();
   if(!v.empty()) { if(v.back().size() > 57) v.back().resize(57); v.back() += "..."; }
   return v;
}

V
pbx_diz_readme(const S& raw, bool md, size_t max, size_t width)
{
   S t = raw;
   if(starts(t, "\xef\xbb\xbf")) t.erase(0, 3);
   size_t odd = 0, look = std::min(t.size(), size_t(1024));
   for(size_t i = 0; i < look && t[i] != 26; i++)
   {
      if(!t[i]) return {};                                 /* a Word document, a program */
      if((unsigned char)t[i] < 32 && !strchr("\t\r\n\f\x1b\b", t[i])) odd++;
   }
   if(odd > look / 20) return {};
   if(!md && t.find('\x1b') != S::npos) return pbx_desc_lines(t, max, width);     /* drawn with ANSI */
   t.resize(std::min(t.size(), t.find('\x1a')));
   t.resize(strlen(t.c_str()));
   if(isUtf8(t)) t = toCp437(t);
   if(md)
   {
      for(size_t a; (a = t.find("<!--")) != S::npos; )
      {
         size_t e = t.find("-->", a);
         t.erase(a, e == S::npos ? e : e + 3 - a);
      }
   }
   V in;
   for(size_t i = 0; i < t.size(); )
   {
      size_t e = t.find_first_of("\r\n", i);
      if(e == S::npos) e = t.size();
      S l = t.substr(i, e - i);
      size_t b = l.find_last_not_of(" \t");
      l.resize(b == S::npos ? 0 : b + 1);
      for(char& c : l) if(c == '\t') c = ' ';
      in.push_back(l);
      i = e + 1 + (e + 1 < t.size() && t[e] == '\r' && t[e + 1] == '\n');
   }
   V out;
   auto gap = [&] { if(!out.empty() && !out.back().empty()) out.push_back(""); };
   if(md)
   {
      S para;
      bool fence = false, body = false, item = false, skip = false;
      size_t first = 0;
      auto flush = [&] {
         S p = bare(pbx_desc_plain(unmark(para)));
         para.clear();
         if(!words(p)) return;
         wrap(out, p, width, item ? "  " : "");
         body = true;
      };
      if(!in.empty() && in[0] == "---") { for(size_t i = 1; i < in.size(); i++) if(in[i] == "---") { first = i + 1; break; } }     /* settings of a web site */
      for(size_t i = first; i < in.size() && out.size() <= max + 1; i++)
      {
         S l = bare(in[i]);
         if(starts(l, "```") || starts(l, "~~~")) { flush(); fence = !fence; continue; }
         if(fence) continue;
         while(!l.empty() && l[0] == '>') l = bare(l.substr(1));
         bool under = i + 1 < in.size() && !l.empty() && para.empty() && !in[i + 1].empty() && in[i + 1].find_first_not_of('=') == S::npos;
         if(starts(l, "[!") && l.back() == ']') continue;   /* [!NOTE] */
         size_t h = l.find_first_not_of('#');
         if(under || (h != S::npos && h > 0 && h < 7 && l[h] == ' '))
         {
            flush();
            if(body) break;                                /* title and introduction are enough */
            S head = bare(pbx_desc_plain(unmark(under ? l : l.substr(h))));
            while(!head.empty() && (head.back() == '#' || head.back() == ' ')) head.pop_back();
            S k = low(head);
            skip = k.find("contents") != S::npos || k == "toc";
            item = false;
            if(!skip && words(head)) { if(out.size() < 3) gap(); wrap(out, head, width, ""); gap(); }
            if(under) i++;
            continue;
         }
         if(skip || (l.size() > 3 && l[0] == '[' && l.find("]: ") != S::npos)) continue;
         if(l.empty() || l[0] == '|') { flush(); if(!item) gap(); item = false; continue; }
         if(bullet(l))
         {
            flush();
            item = true;
            if(!isdigit((unsigned char)l[0])) l[0] = '-';
         }
         para += (para.empty() ? "" : " ") + l;
      }
      flush();
      if(out.size() == 1 && !body) return cut(out, max);   /* only a title */
   }
   else
   {
      for(size_t i = 0; i < in.size() && out.size() <= max + 1; )
      {
         if(in[i].empty()) { gap(); i++; continue; }
         size_t e = i;
         bool wide = false;
         while(e < in.size() && !in[e].empty()) wide |= bare(in[e++]).size() > width;
         S para, ind;
         auto flush = [&] { if(!para.empty()) wrap(out, para, width, ind); para.clear(); };
         for(; i < e; i++)
         {
            S l = pbx_desc_plain(in[i]);
            if(!words(l)) continue;
            if(!wide) { out.push_back(l.size() > width ? bare(l) : l); continue; }
            if(bullet(bare(l))) { flush(); ind = "  "; }
            else if(para.empty()) ind = "";
            para += (para.empty() ? "" : " ") + bare(l);
         }
         flush();
      }
   }
   return cut(out, max);
}

/* ---------------------------------------------------------- DESCRIPT.ION */
/* lines "name description".  The one about the archive itself; without it all
   of them, with the names */
V
pbx_diz_ion(const S& raw, const S& archive, size_t max, size_t width)
{
   if(memchr(raw.data(), 0, std::min(raw.size(), size_t(1024)))) return {};
   S t = isUtf8(raw) ? toCp437(raw) : raw;
   V all, one, own;
   size_t files = 0;
   for(size_t i = 0; i < t.size(); )
   {
      size_t e = t.find_first_of("\r\n\x1a", i);
      if(e == S::npos) e = t.size();
      S l = bare(t.substr(i, e - i));
      if(e < t.size() && t[e] == 26) i = t.size(); else i = e + 1;
      S name;
      size_t p;
      if(l.empty()) continue;
      if(l[0] == '"') { p = l.find('"', 1); if(p == S::npos) continue; name = l.substr(1, p - 1); p++; }
      else { p = l.find_first_of(" \t"); if(p == S::npos) continue; name = l.substr(0, p); }
      S d = l.substr(p);
      size_t x = d.find('\4');                             /* what other programs keep behind it */
      if(x != S::npos) d.resize(x);
      V part;
      for(size_t a = 0; a != S::npos; )                    /* \n = a new line */
      {
         size_t b = d.find("\\n", a);
         S s = bare(pbx_desc_plain(d.substr(a, b == S::npos ? b : b - a)));
         if(!s.empty()) part.push_back(s);
         a = b == S::npos ? b : b + 2;
      }
      if(part.empty()) continue;
      if(low(name) == low(archive) || name == ".") { for(auto& s : part) wrap(own, s, width, ""); continue; }
      if(all.size() > max) continue;
      files++;
      if(files == 1) for(auto& s : part) wrap(one, s, width, "");
      S j = pbx_desc_plain(name) + ":";
      for(auto& s : part) j += " " + s;
      wrap(all, j, width, "  ");
   }
   return cut(!own.empty() ? own : files == 1 ? one : all, max);
}

/* ------------------------------------------------------------------- ZIP */
V
pbx_diz_zip(const S& file, const S& archive, size_t max)
{
   PbxDizPick pick(archive, max);
   mz_zip_archive za;
   memset(&za, 0, sizeof za);
   if(!mz_zip_reader_init_file(&za, file.c_str(), 0)) return {};
   for(unsigned i = 0; i < mz_zip_reader_get_num_files(&za) && i < 20000; i++)
   {
      mz_zip_archive_file_stat fs;
      if(!mz_zip_reader_file_stat(&za, i, &fs) || fs.m_is_directory || !pick.wants(fs.m_filename)) continue;
      mz_zip_reader_extract_iter_state *it = mz_zip_reader_extract_iter_new(&za, i, 0);
      if(!it) continue;                                    /* with a password, or packed in a way miniz doesn't know */
      S t(PbxDizPick::MOST, '\0');
      t.resize(mz_zip_reader_extract_iter_read(it, &t[0], t.size()));
      mz_zip_reader_extract_iter_free(it);
      pick.take(t);
   }
   mz_zip_reader_end(&za);
   return pick.lines;
}
