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
#include "oldzip.hpp"
#include "pbx_desc.hpp"

typedef std::string S;
typedef std::vector<S> V;
enum { R_DIZ, R_SDI, R_DESC, R_NFO, R_README_MD, R_README_TXT, R_README, R_ION, R_DOC, R_NO = 99 };
static const size_t OLD_MOST = 1 << 20;                    /* of a file packed by PKZIP 1: its checksum is of all of it */
static const size_t DIZ_LINES = 15;                        /* a longer FILE_ID.DIZ is a manual, not a description */
static const size_t README_LINES = 10;                     /* of a text that wasn't written as a description */

static bool words(const S& l);
static V cut(V v, size_t max);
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
static S letters(const S& s) { S o; for(char c : s) if(isalpha((unsigned char)c)) o += c; return o; }

/* TOP40.DOC in TOP40.ZIP, SMRTPW.DOC in SMRTPW12.ZIP: 0 = the same name, 1 = nearly, -1 = no */
static int
alike(const S& stem, const S& arc)
{
   S a = arc.substr(0, arc.find('.'));
   if(stem == a) return 0;
   S x = letters(stem), y = letters(a);
   if(x.size() > y.size()) std::swap(x, y);
   return x.size() >= 3 && starts(y, x.c_str()) ? 1 : -1;
}

static bool
word(const char *list, const S& w)                         /* one of the words of a list " a b c " */
{
   return !w.empty() && w.find(' ') == S::npos && strstr(list, (" " + w + " ").c_str());
}

static int
rankOf(S n)
{
   while(n.size() > 1 && !isalnum((unsigned char)n[0])) n.erase(0, 1);                          /* !README.1ST */
   size_t d = n.rfind('.');
   S ext = d == S::npos ? "" : n.substr(d + 1), stem = n.substr(0, d);
   if(n == "file_id.diz") return R_DIZ;
   if(n == "desc.sdi") return R_SDI;
   if(n == "descript.ion") return R_ION;
   /* README.COM shows a text on a DOS screen, it isn't one */
   if(word(" exe com bat cmd sh py js c h cpp pas pdf htm html rtf docx wri hlp chm lnk url gif jpg jpeg png bmp ico zip arc lzh gz ps ", ext)) return R_NO;
   bool text = word(" txt doc asc sdi me ", ext) || ext.empty();
   if(ext == "diz" || ext == "sdi" || starts(n, "file_id.") || (text && (starts(n, "file_id") || starts(n, "file-id") || starts(n, "fileid")))) return R_DESC;
   if(text && (stem == "desc" || stem == "descr" || stem == "describe" || (starts(stem, "descrip") && starts("description", stem.c_str())))) return R_DESC;
   if(ext == "nfo") return R_NFO;
   for(const char *m : { "readme", "read.me", "read_me", "read-me", "readthis", "readfirs", "read1st", "read.1st", "read.first", "read.this" })
      if(starts(n, m)) return n == "readme.md" || n == "readme.markdown" ? R_README_MD : n == "readme.txt" ? R_README_TXT : R_README;
   return word(" doc txt asc man ", ext) ? R_DOC : R_NO;
}

/* a text that comes with a program and says nothing about it */
static bool
other(const S& n)
{
   for(const char *m : { "order", "regist", "regform", "licen", "copying", "copyrigh", "whatsnew", "whats", "history", "change", "update", "upgrade", "bugs", "todo", "install", "setup", "vendor", "form", "errata", "faq", "invoice",
                         "sysop.", "warranty", "disclaim", "problem", "contents", "index", "files.", "packing", "support", "address", "bbslist", "revision", "version", "news", "note", "thanks", "credit", "example", "sample", "test.",
                         "validat", "catalog", "ombud", "agree", "terms", "asa.", "asp.", "uc.", "seeya", "usenet", "bbs.", "bbsad", "advert", "member" })
      if(starts(n, m)) return true;
   return false;
}

PbxDizPick::PbxDizPick(const S& a, size_t m, size_t w) : arc(low(a.substr(a.find_last_of("/\\") + 1))), max(m), width(w) {}

bool
PbxDizPick::wants(const S& path)
{
   S p = low(path);
   for(char& c : p) if(c == '\\') c = '/';
   while(starts(p, "./")) p.erase(0, 2);
   S name = p.substr(p.rfind('/') + 1), dir = p.substr(0, p.size() - name.size());
   if(name.empty() || starts(p, "__macosx/") || starts(name, "._")) return false;
   if(!any) root = dir;
   while(!starts(dir, root.c_str())) root.resize(root.size() < 2 || root.rfind('/', root.size() - 2) == S::npos ? 0 : root.rfind('/', root.size() - 2) + 1);
   any = true;
   size_t d = name.rfind('.');
   if(d != S::npos && word(" .exe .com ", name.substr(d)) && programs.size() < 200) programs.push_back(dir + name.substr(0, d));
   cur = path;
   curRank = rankOf(name);
   if(curRank == R_NO || found.size() >= 60) return false;
   if((curRank == R_DOC || curRank == R_NFO) && other(name) && alike(name.substr(0, d), arc) < 0) return false;
   if(curRank == R_DOC) { if(docs.size() < 200) docs.push_back(p); if(docs.size() > 30) return false; }
   return true;
}

void
PbxDizPick::take(const S& t)
{
   V v;
   switch(curRank)
   {
      case R_README_MD: v = pbx_diz_readme(t, true, max, width); break;
      case R_NFO: v = pbx_diz_readme(t, false, max, width, true); break;
      case R_README_TXT:
      case R_README: v = pbx_diz_readme(t, false, max, width); break;
      case R_DESC: if(memchr(t.data(), 0, std::min(t.size(), size_t(1024)))) return; [[fallthrough]];
      case R_DIZ:
      case R_SDI:
         v = pbx_desc_lines(t, max, width);
         /* a whole manual under that name; a drawing stays */
         if(v.size() > (curRank == R_DIZ ? DIZ_LINES : README_LINES) && !pbx_desc_coloured(t) && size_t(std::count_if(v.begin(), v.end(), [](const S& l) { return l.empty() || words(l); })) * 10 > v.size() * 8)
         {
            V s = pbx_diz_readme(t, false, max, width);
            v = s.empty() ? cut(v, README_LINES) : s;
         }
         break;
      case R_ION: v = pbx_diz_ion(t, arc, max, width); break;
      default: v = pbx_diz_readme(t, false, max, width, true);
   }
   if(!v.empty()) found.push_back({ cur, curRank, v });    /* else empty or not a text: the next best */
}

bool PbxDizPick::done() const { return !found.empty() && found.back().rank == R_DIZ && found.back().path.find_first_of("/\\") == S::npos; }

V
PbxDizPick::best(S *from) const
{
   const Found *b = nullptr;
   int least = 1 << 30;
   for(const Found& f : found)
   {
      S p = low(f.path);
      for(char& c : p) if(c == '\\') c = '/';
      while(starts(p, "./")) p.erase(0, 2);
      S name = p.substr(p.rfind('/') + 1), dir = p.substr(0, p.size() - name.size());
      S sub = dir.substr(std::min(dir.size(), root.size()));
      int key = f.rank * 10;
      if(!sub.empty())
      {
         S top = sub.substr(0, sub.find('/'));
         if(sub.size() != top.size() + 1) continue;
         if(!word(" doc docs document documents documentation text txt info man manual manuals disk1 disk.1 disc1 ", top) && alike(top, arc) != 0) continue;
         key += 200;
      }
      if(f.rank == R_DOC)
      {
         size_t d = name.rfind('.');
         S stem = name.substr(0, d);
         int k = alike(stem, arc);
         if(k < 0) for(const S& e : programs) if(e == dir + stem || (starts(e, dir.c_str()) && alike(stem, e.substr(dir.size())) >= 0)) k = 2;
         if(k < 0 && docs.size() == 1) k = 3;
         if(k < 0) continue;
         key += 400 + k * 2 + (name.substr(d) != ".doc");
      }
      if(key < least) { least = key; b = &f; }
   }
   if(from) *from = b ? b->path : S();
   return b ? b->lines : V();
}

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

/* ------------------------------------------- what a description can do without */
static V
tokens(const S& s)
{
   V v;
   for(size_t i = 0; i < s.size(); )
   {
      size_t e = s.find(' ', i);
      if(e == S::npos) e = s.size();
      if(e > i) v.push_back(s.substr(i, e - i));
      i = e + 1;
   }
   return v;
}
static bool upper(char c) { return c >= 'A' && c <= 'Z'; }
static bool digit(char c) { return c >= '0' && c <= '9'; }
static bool digits(const S& s) { return !s.empty() && std::all_of(s.begin(), s.end(), digit); }
static S core(S s) { while(!s.empty() && strchr(".,;:()\"'", s.back())) s.pop_back(); while(!s.empty() && strchr("(\"'", s[0])) s.erase(0, 1); return s; }

/* a phone number */
static bool
phone(const S& s)
{
   bool said = false;
   for(const S& w : tokens(low(s))) said |= word(" phone tel telephone telefon tlf fax voice data modem bbs call hotline support ph ", core(w)) || starts(w, "tel") || starts(w, "phone") || starts(w, "fax");
   for(size_t i = 0; i < s.size(); )
   {
      if(!digit(s[i]) && s[i] != '(' && s[i] != '+') { i++; continue; }
      std::vector<size_t> g;                               /* how long the groups of digits are, what is between them */
      S sep;
      size_t b = i, all = 0;
      char first = 0;
      for(; i < s.size() && (digit(s[i]) || strchr("()+-./ ", s[i])); )
      {
         size_t e = i;
         while(e < s.size() && digit(s[e])) e++;
         if(e > i) { if(g.empty()) first = s[i]; g.push_back(e - i); all += e - i; i = e; }
         else { if(!g.empty() && (sep.size() < g.size() || sep.back() == ' ')) { sep.resize(g.size() - 1, ' '); sep += s[i]; } i++; }
      }
      if(i == b) i++;
      if(g.size() < 2) continue;
      bool drawn = sep.find_first_of("-/)") != S::npos;
      if(s[b] == '+' && all >= 8) return true;
      if(s[b] == '(' && g[0] >= 2 && g[0] <= 5 && sep[0] == ')' && all >= 7) return true;
      for(size_t k = 0; k + 2 < g.size(); k++) if(g[k] == 3 && g[k + 1] == 3 && g[k + 2] == 4 && (said || (sep[k] != ' ' && sep[k + 1] != ' '))) return true;
      if(first == '0' && g[0] >= 2 && g[0] <= 5 && (sep[0] == '-' || sep[0] == '/') && g[1] >= 5) return true;
      if(said && drawn && all >= 7) for(size_t k = 0; k + 1 < g.size(); k++) if(g[k] == 3 && g[k + 1] == 4) return true;
      if(said && drawn && all >= 9 && g.size() > 2) return true;
   }
   return false;
}

/* a postal address, or a part of one */
static bool
address(const S& s)
{
   static const char *street = " street st avenue ave road rd drive dr lane ln boulevard blvd court ct circle cir way place pl parkway pkwy highway hwy terrace trail ";
   static const char *state = " AL AK AZ AR CA CO CT DE DC FL GA HI ID IL IN IA KS KY LA ME MD MA MI MN MS MO MT NE NV NH NJ NM NY NC ND OH OK OR PA RI SC SD TN TX UT VT VA WA WV WI WY PR ";
   S l = low(s);
   V v = tokens(s);
   auto shape = [](const S& w) { S o; for(char c : w) o += digit(c) ? '9' : upper(c) ? 'A' : c; return o; };
   for(const char *p : { "p.o. box", "p.o.box", "po box", "p.o box", "p. o. box", "post office box", "postfach", "postbus", "postboks" })
      if(l.find(p) != S::npos) return true;
   if(v.size() < 6 && v.size() > 1 && low(v[0]) == "box" && digit(v[1][0])) return true;
   if(v.size() > 1 && v.size() < 5 && upper(v[0][0]) && v[v.size() - 2].back() == ',' && word(state, core(v.back()))) return true;     /* Tampa, FL */
   for(size_t i = 0; i < v.size(); i++)
   {
      S w = core(v[i]), next = i + 1 < v.size() ? core(v[i + 1]) : "", f = shape(w), g = shape(next);
      if(digit(w[0]) && w.size() < 7 && (upper(next[0]) || (digit(next[0]) && isalpha((unsigned char)next.back()))))    /* 12 Main St., 1200 N. Oak Tree Road */
         for(size_t k = i + 2; k < v.size() && k < i + 6 && (upper(v[k][0]) || digit(v[k][0])); k++) if(word(street, low(core(v[k])))) return true;
      if((g == "99999" || g == "99999-9999") && (word(state, w) || (w.size() == 4 && w[1] == '.' && word(state, S() + w[0] + w[2])))) return true;
      if((g == "99999" || g == "99999-9999") && i + 2 == v.size() && i && upper(w[0]) && v[i - 1].back() == ',') return true;     /* Reno, Nevada 89501 */
      if((f == "A9A" && g == "9A9") || f == "A9A9A9" || f == "A9A-9A9") return true;                                            /* Canada */
      if(g == "9AA" && (f == "A9" || f == "A99" || f == "AA9" || f == "AA99" || f == "A9A" || f == "AA9A") && i) return true;    /* Britain */
      if((f == "A-9999" || f == "A-99999" || f == "AA-9999" || f == "AA-99999") && upper(next[0])) return true;                 /* D-8000 */
      S n = low(w);
      for(const char *e : { "strasse", "stra\xe1" "e", "str", "straat", "gatan", "laan", "vej", "veien", "weg" })
         if(n.size() > strlen(e) + 2 && n.compare(n.size() - strlen(e), S::npos, e) == 0 && upper(w[0]) && digit(next[0])) return true;
   }
   return false;
}

static bool
contact(const S& s)
{
   if(phone(s) || address(s)) return true;
   for(const S& x : tokens(s))
   {
      S w = core(x);
      size_t a = w.find('@'), c = w.find(',');
      if(a != S::npos && a && w.find('.', a) != S::npos) return true;
      if(c != S::npos && c > 4 && c < 7 && digits(w.substr(0, c)) && w.size() > c + 2 && digits(w.substr(c + 1))) return true;   /* CompuServe */
   }
   return false;
}

/* running text in its sentences */
static V
sentences(const S& p)
{
   V v;
   for(size_t i = 0, e; i < p.size(); i = e)
   {
      for(e = i + 1; e < p.size(); e++)
      {
         if(p[e] != ' ' || !strchr(".!?", p[e - 1])) continue;
         size_t b = p.rfind(' ', e - 1);
         S w = p.substr(b == S::npos ? 0 : b + 1, e - 1 - (b == S::npos ? 0 : b + 1));
         if(p[e - 1] == '.' && (w.size() < 2 || w.find('.') != S::npos || word(" st ave rd dr ln blvd ct mr mrs ms no nr tel ph apt ste inc co ltd box bldg str u.s ", core(low(w))))) continue;       /* P.O., St., J. */
         break;
      }
      v.push_back(bare(p.substr(i, e - i)));
   }
   return v;
}

/* without the ones that have an address or a phone number */
static S
discreet(const S& p)
{
   if(!contact(p)) return p;
   S o;
   for(const S& s : sentences(p)) if(!contact(s)) o += (o.empty() ? "" : " ") + s;
   return o;
}

/* nobody is liable for anything */
static bool
legal(const S& p)
{
   S l = low(p);
   for(const char *w : { "warrant", "liable", "liabilit", "\"as is\"", "'as is'", "at your own risk", "not responsible", "no responsib" })
      if(l.find(w) != S::npos) return true;
   return false;
}

enum { H_NO, H_SKIP, H_END };
/* a line that is only the title of a part: H_END when nothing about the program follows */
static int
heading(const S& line)
{
   S l = low(line);
   while(!l.empty() && !isalnum((unsigned char)l.back())) l.pop_back();
   size_t a = 0;
   while(a < l.size() && !isalpha((unsigned char)l[a])) a++;                                    /* 1.0  - */
   S k = l.substr(a);
   for(const char *r : { "i. ", "ii. ", "i) ", "a. ", "a) ", "section ", "chapter ", "part " }) if(starts(k, r)) { k = bare(k.substr(strlen(r))); break; }
   while(!k.empty() && !isalpha((unsigned char)k[0])) k.erase(0, 1);
   if(k.empty()) return H_SKIP;
   S w;
   for(char c : k) if(isalnum((unsigned char)c) || (c == ' ' && !w.empty() && w.back() != ' ')) w += c;
   while(!w.empty() && w.back() == ' ') w.pop_back();
   if(tokens(w).size() > 5) return H_NO;
   w = "|" + w + "|";
   static const char *skip = "|introduction|intro|overview|general|general information|general description|description|program description|about|about this program|about the program|foreword|preface|"
      "background|purpose|summary|abstract|features|main features|key features|welcome|readme|read me|read me first|readme first|read this|read this first|please read|please read this|readmetxt|readmedoc|readme1st|read me 1st|"
      "documentation|document|docs|doc file|manual|user manual|users manual|user guide|users guide|user documentation|reference manual|program documentation|instructions|notes|note|notice|"
      "important|important notice|warning|attention|shareware|freeware|public domain|release notes|what is it|what is this|what it is|what it does|what does it do|contents|table of contents|index|toc|page|contact|author|the author|address|";
   static const char *end = "|installation|installing|install|setup|requirements|system requirements|hardware requirements|equipment|license|licence|license agreement|disclaimer|warranty|limited warranty|copyright|"
      "registration|how to register|registering|ordering|order form|getting started|quick start|usage|how to use|history|revision history|version history|whats new|changes|file list|packing list|files included|support|technical support|credits|"
      "acknowledgements|acknowledgments|trademarks|legal|legal stuff|distribution|operation|running the program|starting the program|";
   if(strstr(skip, w.c_str())) return H_SKIP;
   if(strstr(end, w.c_str())) return H_END;
   V v = tokens(k);
   size_t d = v[0].rfind('.');
   if(v.size() == 1 && d != S::npos && d && word(" txt doc me exe com zip arc lzh bat 1st asc nfo man pas bas ", v[0].substr(d + 1))) return H_SKIP;   /* a file name */
   return H_NO;
}

/* only somebody's name: John Q. Public, Example Software Inc. */
static bool
person(const S& t)
{
   V v = tokens(t);
   if(v.size() < 2 || v.size() > 5 || t.find_first_of("0123456789:") != S::npos) return false;
   bool initial = false;
   for(const S& x : v)
   {
      S w = core(x);
      if(w.empty() || (!upper(w[0]) && w != "&" && w != "and" && w != "of")) return false;
      initial |= &x != &v[0] && w.size() == 1 && upper(w[0]) && x.back() == '.';
   }
   return initial || word(" inc incorporated corp corporation ltd limited co company software softworks associates enterprises productions publishing consulting computing systems technologies bbs gmbh group ", core(low(v.back())));
}

/* columns: a table, a map, a list of prices */
static bool
columns(const S& line)
{
   S l = bare(line);
   size_t gaps = 0, wide = 0;
   for(size_t i = 0; i < l.size(); )
   {
      if(l[i] != ' ') { i++; continue; }
      size_t e = l.find_first_not_of(' ', i);
      if(e - i > 2) gaps++;
      if(e - i > 3) wide++;
      i = e;
   }
   return wide || gaps > 1 || l.find("....") != S::npos || l.find(". . . .") != S::npos;
}

/* the next line of a running text: "essent-" and "ial" are one word */
static void
append(S& p, const S& l)
{
   if(p.size() > 2 && p.back() == '-' && isalpha((unsigned char)p[p.size() - 2]) && !l.empty() && islower((unsigned char)l[0]))
   {
      size_t b = p.rfind(' ');
      if(!word(" on off self non re multi pre easy user real low high full menu built add stand well so up down two one three single double half all by in out hard soft public ", low(p.substr(b == S::npos ? 0 : b + 1, p.size() - 1 - (b == S::npos ? 0 : b + 1))))) p.pop_back();
      p += l;
   }
   else p += (p.empty() ? "" : " ") + l;
}

/* a text of another kind: a form to fill in, a license, an advertisement, a list of boards, a message */
static bool
foreign(const V& in)
{
   size_t n = 0, phones = 0, head = 0, bytes = 0;
   bool bbs = false;
   for(const S& x : in)
   {
      S l = bare(low(x));
      bytes += l.size();
      if(l.empty()) continue;
      phones += phone(l);
      bbs |= l.find("bbs") != S::npos || l.find("baud") != S::npos;
      if(++n > 15) continue;
      for(const char *h : { "newsgroups:", "from:", "path:", "message-id:", "subject:", "organization:", "lines:", "date:" }) head += starts(l, h);
      if(l.size() < 60)
         for(const char *w : { "registration form", "order form", "license agreement", "licence agreement", "software license", "license to use", "invoice", "bbs list", "list of bbs", "validate" }) if(l.find(w) != S::npos) return true;
   }
   return (phones > 3 && phones * 8 > n) || head > 2 || (phones && bbs && bytes < 1500);
}

/* can this be the line a short list shows?  sure = it isn't from a README, so better none than a strange one */
static bool
title(const S& t, bool sure)
{
   size_t a = 0, n = 0, gaps = 0;
   for(size_t i = 0; i < t.size(); i++)
   {
      if(isalpha((unsigned char)t[i])) a++;
      if(t[i] != ' ') n++;
      else if(i && t[i - 1] != ' ' && t.compare(i, 3, "   ") == 0) gaps++;
   }
   if(a < 3 || a * 2 < n || gaps > 1 || t.back() == ':' || heading(t) != H_NO || contact(t)) return false;
   S l = low(t);
   while(!l.empty() && !isalnum((unsigned char)l[0]) && l[0] != '(') l.erase(0, 1);
   for(const char *p : { "by ", "(c)", "(by", "copyright", "written by", "author", "programmed by", "version ", "ver ", "ver. ", "release ", "rev ", "revision", "revised", "date", "last updat", "last revis", "updated", "page ",
                         "to install", "to run", "to use", "to start", "to print", "to unpack", "to unzip", "to begin", "to get started", "to order", "to register", "to see", "to view", "to read", "to play", "type ", "run ", "copy ",
                         "print ", "please", "thank", "many thank", "special thank", "my thank", "dedicated", "note", "warning", "important", "caution", "attention", "if you", "insert ", "put ", "place ", "before ", "after ", "first,", "see ", "refer to", "make sure", "be sure", "press ",
                         "all rights", "this file", "the file", "these files", "the following", "files ", "contents of", "dear ", "hello", "hi ", "just ", "simply ", "unzip ", "enter ", "you must", "you should", "you need", "send ", "write to", "contact ", "always ", "never ", "do not ", "don't ", "as per ", "as you ", "as requested", "per your", "remember", "in order to", "license",
                         "this license", "i have ", "i've ", "i am ", "i'm ", "we have ", "name", "subject", "from:", "to:", "let me ", "ok", "well,", "sorry", "greetings", "congratulations" })
      if(starts(l, p)) return false;
   V v = tokens(l);
   if(v.size() < 5 && v[0].size() > 2 && l.find_first_of("0123456789") != S::npos)              /* March 3, 1992 */
      for(const char *m : { "january", "february", "march", "april", "may", "june", "july", "august", "september", "october", "november", "december" })
         if(starts(m, core(v[0]).c_str())) return false;
   if(l.find(":\\") != S::npos || l.find("usage:") != S::npos || l.find("syntax:") != S::npos || starts(l, "usage") || starts(l, "syntax")) return false;
   if(t.find_first_of("[<") != S::npos && (starts(l, core(v[0]).c_str()) && v.size() > 1 && strchr("[</-", v[1][0]) && v[1].size() > 1)) return false;    /* SMODEM [port] [speed] */
   if(person(t) || word(" license licence agreement ", core(v.back()))) return false;
   if(!sure) return true;
   bool big = false;
   for(const S& w : v) big |= letters(w).size() > 3;
   return v.size() > 1 && big && !islower((unsigned char)t[0]);
}

/* what is inside a frame: | text |, *** text ***, and s p a c e d letters together */
static S
unframe(const S& line)
{
   auto edge = [](char c) { return (unsigned char)c >= 0xB0 && (unsigned char)c < 0xE0; };
   S l = line;
   for(char& c : l) if(edge(c)) c = '|';
   size_t a = l.find_first_not_of(' '), b = l.size();
   if(a == S::npos) return "";
   auto sign = [&](size_t i) { return l[i] && strchr("|*#=-_~+:<>/\\", l[i]); };
   size_t x = a, y = b;
   while(x < b && (sign(x) || (l[x] == ' ' && x > a))) x++;
   while(y > x && (sign(y - 1) || l[y - 1] == ' ')) y--;
   bool left = x > a && (x == b || l[x - 1] == ' ' || l[a] == '|'), right = y < b;
   if(x >= y) return "";
   if((left && right) || (l[a] == '|') || (left && x - a > 3 && l[a] == l[a + 1])) l = l.substr(x, y - x);
   else if(right && l[b - 1] == '|') l.resize(y);
   V v = tokens(l);
   auto row = [](const S& w)                               /* mmmmmm: a frame whose signs became letters */
   {
      size_t run = 1, most = 1;
      for(size_t i = 1; i < w.size(); i++) { run = w[i] == w[i - 1] ? run + 1 : 1; most = std::max(most, run); }
      return most > 3 && (isalpha((unsigned char)w.back()) || (unsigned char)w.back() >= 0x80) && most * 5 >= w.size() * 3;
   };
   if(std::any_of(v.begin(), v.end(), row))
   {
      l.clear();
      for(const S& w : v) if(!row(w)) l += (l.empty() ? "" : " ") + w;
   }
   if(v.size() > 3 && std::all_of(v.begin(), v.end(), [](const S& w) { return w.size() == 1; }))
   {
      S o;
      l = bare(l);
      for(size_t i = 0; i < l.size(); i++) if(l[i] != ' ') o += l[i]; else if(i > 1 && l[i - 1] == ' ' && l[i - 2] != ' ') o += ' ';
      return o;
   }
   return l;
}

/* a text somebody wrote to be read, not to be listed: its title and what it says first */
/* the part before "Copyright" or "(c) 1991", and no lines that are only that */
static S
owned(const S& l)
{
   S s = low(l);
   size_t p = std::min({ s.find("copyright"), s.find("(c)"), s.find("all rights reserved"), s.find("(tm)") });
   if(p == S::npos) return l;
   S o = l.substr(0, p);
   while(!o.empty() && strchr(" -,;:(.*|\xfa\xf9", o.back())) o.pop_back();
   return o;
}

/* "Copyright 1991 by", not just the word */
static bool
claim(const S& s)
{
   S l = low(s);
   if(l.find("(c)") != S::npos || l.find("all rights reserved") != S::npos) return true;
   for(size_t p = 0; (p = l.find("copyright", p)) != S::npos; )
   {
      p += 9;
      while(p < l.size() && strchr(" ,:", l[p])) p++;
      if(p < l.size() && (digit(l[p]) || starts(l.substr(p, 3), "by "))) return true;
   }
   return false;
}

/* TOOL.EXE  the program: a line of a list of files */
static bool
fileLine(const S& l)
{
   V v = tokens(l);
   if(v.size() && word(" * - ", v[0])) v.erase(v.begin());
   if(v.size() < 2) return false;
   S w = core(v[0]);
   size_t d = w.find('.');
   return d != S::npos && d && d < 9 && w.size() - d > 1 && w.size() - d < 5 && w.find('.', d + 1) == S::npos && std::all_of(w.begin(), w.end(), [](char c) { return isalnum((unsigned char)c) || strchr("._-*?$#!~", c); })
          && std::any_of(w.begin(), w.begin() + long(d), [](char c) { return isalpha((unsigned char)c) || c == '*'; });
}

/* letters of Windows or of DOS?  Accents stand beside plain letters */
static bool
windows(const S& t)
{
   size_t w = 0, d = 0;
   for(size_t i = 1; i + 1 < t.size(); i++)
   {
      unsigned char c = (unsigned char)t[i];
      if(c >= 0xB0 && c < 0xE0 && t[i - 1] == t[i] && t[i + 1] == t[i]) { d++; continue; }        /* a line drawn with it */
      if(c < 0x80 || (!isalpha((unsigned char)t[i - 1]) && !isalpha((unsigned char)t[i + 1]))) continue;
      if((c >= 0xC0 && c != 0xE1 && c != 0xD7 && c != 0xF7) || (c == 0x92 && isalpha((unsigned char)t[i - 1]) && isalpha((unsigned char)t[i + 1]))) w++;
      else if(c <= 0xA5 || c == 0xE1) d++;
   }
   return w > 1 && w > d * 2;
}

static S
fromWindows(const S& t)
{
   static const char *quotes[] = { "'", "'", "\"", "\"", "\xf9", "-", "-" };                      /* 0x91 to 0x97 */
   S o;
   for(char x : t)
   {
      unsigned char c = (unsigned char)x;
      if(c < 0x80) o += x;
      else if(c >= 0x91 && c <= 0x97) o += quotes[c - 0x91];
      else if(c == 0x85) o += "...";
      else if(c >= 0xA0) o += utf8_to_cp437(S() + char(0xC0 | c >> 6) + char(0x80 | (c & 63)));
      else o += ' ';
   }
   return o;
}

static V
plainText(const V& in, size_t max, size_t width, bool sure)
{
   V out;
   bool have = false, body = false, toc = false, before = false;
   auto start = [&](const S& t) { return title(t, sure) && !(before && islower((unsigned char)t[0])); };         /* not in the middle of a sentence */
   if(sure && foreign(in)) return out;
   auto gap = [&] { if(!out.empty() && !out.back().empty()) out.push_back(""); };
   for(size_t i = 0; i < in.size() && out.size() <= max + 1; )
   {
      V b;
      size_t all = 0, table = 0;
      std::vector<size_t> at;
      for(; i < in.size(); i++)
      {
         S l = unframe(pbx_desc_plain(in[i]));
         if(bare(l).empty()) { if(b.empty()) continue; i++; break; }
         all++;
         if(columns(l)) table++;
         if(l.find("....") != S::npos || l.find(". . . .") != S::npos) continue;                        /* Setup ....... 4 */
         if(words(l) && l.find("BEGIN PGP") == S::npos && bare(l)[0] != '@') { b.push_back(l); at.push_back(i); }
      }
      if(b.empty()) continue;
      if(b.size() > 2 && bare(b[0]).size() < 40 && bare(b[1]).size() > 45 && !bullet(bare(b[0])))   /* a title right on top of its text */
      {
         i = at[1];
         b.resize(1);
         all = table = 0;
      }
      if(all > 2 && table * 5 >= all * 2)
      {
         auto t = have ? b.end() : std::find_if(b.begin(), b.end(), [&](const S& l) { return !columns(l) && title(bare(owned(l)), sure); });
         if(t == b.end()) continue;
         b = V(1, *t);                                     /* the title over a table */
      }
      gap();
      if(std::count_if(b.begin(), b.end(), fileLine) > 1)   /* what is in the package */
      {
         if(body) break;
         continue;
      }
      bool list = false, wide = false, runs = b.size() > 1 || bare(b[0]).size() > width;
      for(size_t k = 0; k < b.size(); k++)
      {
         S l = bare(b[k]);
         list |= bullet(l);
         wide |= l.size() > width + 5;
         S w = low(l);
         if(k && (k + 1 == b.size() || l.size() < 40) && (starts(w, "copyright") || starts(w, "(c)") || starts(w, "by "))) list = true;
         if(k + 1 < b.size() && l.size() < 40 && !(l.size() > 24 && islower((unsigned char)bare(b[k + 1])[0]))) runs = false;
      }
      runs |= wide;
      if(runs && !list && heading(b[0]) == H_NO)           /* sentences */
      {
         S p;
         for(const S& l : b) append(p, bare(l));
         if(legal(p) || size_t(std::count_if(p.begin(), p.end(), digit)) > letters(p).size() * 2) continue;
         S o;
         size_t skipped = 0;
         for(const S& s : sentences(p))                    /* "Thank you for trying this." isn't what it is */
         {
            if(contact(s) || claim(s)) continue;
            if(!have && o.empty() && !start(s)) { before = true; if(++skipped > 4) break; continue; }
            o += (o.empty() ? "" : " ") + s;
         }
         p = o;
         if(p.empty()) continue;
         wrap(out, p, width, "");
         have = body = true;
         continue;
      }
      if(b.size() == 1 && word(" contents index toc page ", low(core(tokens(b[0]).back())))) { toc = true; continue; }
      if(toc && b.size() > 1) continue;                    /* the lines of it */
      std::vector<bool> drop(b.size());
      for(size_t k = 0; k < b.size(); k++)
      {
         S o = bare(owned(b[k]));
         if(o.size() < bare(b[k]).size()) { if(have ? o.size() < 4 : !title(o, sure)) { drop[k] = true; continue; } if(!have) b[k] = o; }
         if(!contact(b[k])) continue;
         S rest = discreet(bare(b[k]));
         if(!rest.empty()) { b[k] = rest; continue; }
         drop[k] = true;
         auto brief = [&](size_t j) { S l = bare(b[j]); return l.size() < 40 && (!strchr(".!?", l.back()) || tokens(l).size() < 3); };
         if(!address(b[k])) continue;
         for(size_t j = k + 1; j < b.size() && j < k + 4 && brief(j); j++) drop[j] = true;                    /* the town, the country */
         size_t j = k;                                     /* the name, "Send it to:" */
         if((have || j > 1) && j && brief(j - 1) && b[j - 1].find_first_of("0123456789") == S::npos) drop[--j] = true;
         if(j && bare(b[j - 1]).back() == ':') drop[j - 1] = true;
      }
      size_t in0 = S::npos;
      for(const S& l : b) in0 = std::min(in0, l.find_first_not_of(' '));
      for(size_t k = 0; k < b.size() && out.size() <= max + 1; k++)
      {
         S l = bare(b[k]);
         int h = heading(l);
         if(h == H_END && body) return cut(out, max);
         if(drop[k] || h != H_NO || legal(l)) continue;
         if(!have)
         {
            /* TOP40 - Version 2.0 */
            if(l.size() < 15 && l.find(' ') == S::npos && k + 1 < b.size() && !drop[k + 1] && heading(b[k + 1]) == H_NO && l.size() + bare(b[k + 1]).size() + 3 <= width) l += " - " + bare(b[++k]);
            if(!start(l)) { before = true; continue; }
            have = true;
            wrap(out, l, width, "");
            continue;
         }
         body = true;
         if(bullet(l) || l.size() > width) wrap(out, l, width, "  ");
         else { l = b[k].substr(in0); out.push_back(b.size() < 3 || l.size() > width || l.find_first_not_of(' ') > 8 ? bare(l) : l); }
      }
   }
   while(!out.empty() && (out.back().empty() || (out.size() > 1 && (out.back().back() == ':' || (out.back().back() == '?' && out.back().size() < 50 && out[out.size() - 2].empty()))))) out.pop_back();
   return have ? cut(out, max) : V();
}

V
pbx_diz_readme(const S& raw, bool md, size_t max, size_t width, bool sure)
{
   S t = raw;
   max = std::min(max, README_LINES);
   for(const char *no : { "{\\rtf", "%!PS", "<html", "<HTML", "<!DOC", "<!doc" }) if(starts(t, no)) return {};
   if(t.substr(0, 4096).find("\x8d\n") != S::npos)          /* WordStar: marks in the 8th bit and control characters */
   {
      S o;
      for(char c : t) { c &= 127; if((unsigned char)c >= 32 || strchr("\t\r\n\x1a", c)) { if(c || o.empty()) o += c; } }
      t = o;
      for(size_t i = 0; i < t.size(); )                    /* .PL66 */
      {
         size_t e = t.find('\n', i);
         e = e == S::npos ? t.size() : e + 1;
         if(t[i] == '.' && i + 2 < t.size() && isalpha((unsigned char)t[i + 1]) && isalpha((unsigned char)t[i + 2])) t.erase(i, e - i); else i = e;
      }
   }
   if(starts(t, "\xef\xbb\xbf")) t.erase(0, 3);
   size_t odd = 0, look = std::min(t.size(), size_t(1024));
   for(size_t i = 0; i < look && t[i] != 26; i++)
   {
      if(!t[i]) return {};                                 /* a Word document, a program */
      if((unsigned char)t[i] < 32 && !strchr("\t\r\n\f\x1b\b", t[i])) odd++;
   }
   if(odd > look / 20) return {};
   if(!md && t.find('\x1b') != S::npos)                    /* drawn with ANSI: what is on the screen then */
   {
      S o;
      for(const S& l : pbx_desc_lines(t, 200, 80)) o += pbx_desc_plain(l) + "\n";
      t = o;
   }
   t.resize(std::min(t.size(), t.find('\x1a')));
   t.resize(strlen(t.c_str()));
   if(isUtf8(t)) t = toCp437(t);
   else if(windows(t)) t = fromWindows(t);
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
      for(size_t k; (k = l.find('\t')) != S::npos; ) l.replace(k, 1, md ? 1 : l.size() < 1000 ? 8 - k % 8 : 1, ' ');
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
         if(!words(p) || legal(p) || (p = discreet(p)).empty() || (out.empty() && !title(p, false))) return;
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
            if(!skip && words(head) && heading(head) == H_NO && !contact(head)) { if(out.size() < 3) gap(); wrap(out, head, width, ""); gap(); }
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
   else return plainText(in, max, width, sure);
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
   return !own.empty() ? cut(own, max) : cut(files == 1 ? one : all, std::min(max, README_LINES));
}

/* ------------------------------------------------------------------- ZIP */
V
pbx_diz_zip(const S& file, const S& archive, size_t max, S *from)
{
   PbxDizPick pick(archive, max);
   mz_zip_archive za;
   memset(&za, 0, sizeof za);
   if(!mz_zip_reader_init_file(&za, file.c_str(), 0)) return {};
   for(unsigned i = 0; i < mz_zip_reader_get_num_files(&za) && i < 20000; i++)
   {
      mz_zip_archive_file_stat fs;
      if(!mz_zip_reader_file_stat(&za, i, &fs) || fs.m_is_directory || !pick.wants(fs.m_filename)) continue;
      const bool old = fs.m_method > 0 && fs.m_method < 7;     /* PKZIP 1 */
      mz_zip_reader_extract_iter_state *it = mz_zip_reader_extract_iter_new(&za, i, old ? MZ_ZIP_FLAG_COMPRESSED_DATA : 0);
      if(!it) continue;                                    /* with a password, or packed in a way miniz doesn't know */
      S t(old ? size_t(std::min<mz_uint64>(fs.m_comp_size, OLD_MOST)) : PbxDizPick::MOST, '\0');
      if(t.empty()) { mz_zip_reader_extract_iter_free(it); continue; }
      t.resize(mz_zip_reader_extract_iter_read(it, &t[0], t.size()));
      mz_zip_reader_extract_iter_free(it);
      if(old)
      {
         S packed;
         packed.swap(t);
         if(!pbx_unzip_old(fs.m_method, fs.m_bit_flag, packed, size_t(std::min<mz_uint64>(fs.m_uncomp_size, 1u << 30)), fs.m_crc32, OLD_MOST, t)) continue;
         t.resize(std::min(t.size(), PbxDizPick::MOST));
      }
      pick.take(t);
   }
   mz_zip_reader_end(&za);
   return pick.best(from);
}
