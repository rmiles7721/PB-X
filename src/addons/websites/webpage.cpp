/*
 * webpage.cpp - see webpage.hpp
 * Copyright (C) 2026-2027 PB-X contributors.  GPL 3.
 */
#include "webpage.hpp"
#include "webtables.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#ifdef _WIN32
#  include <windows.h>
#else
#  include <dirent.h>
#  include <sys/stat.h>
#endif

typedef std::string S;
typedef unsigned char uc;

static S low(S s) { for(char& c : s) c = char(tolower((uc)c)); return s; }
static S trimmed(const S& s)
{
   size_t a = s.find_first_not_of(" \t\r\n\f"), b = s.find_last_not_of(" \t\r\n\f");
   return a == S::npos ? S() : s.substr(a, b - a + 1);
}
static bool starts(const S& s, const char *w) { return s.compare(0, strlen(w), w) == 0; }

/* ---- UTF-8 */
static void put8(S& o, unsigned long u)
{
   if(u < 0x80) o += char(u);
   else if(u < 0x800) { o += char(0xC0 | (u >> 6)); o += char(0x80 | (u & 63)); }
   else if(u < 0x10000) { o += char(0xE0 | (u >> 12)); o += char(0x80 | ((u >> 6) & 63)); o += char(0x80 | (u & 63)); }
   else if(u < 0x110000) { o += char(0xF0 | (u >> 18)); o += char(0x80 | ((u >> 12) & 63)); o += char(0x80 | ((u >> 6) & 63)); o += char(0x80 | (u & 63)); }
}
/* the character at i, which moves on; 0xFFFFFFFF = not UTF-8 (one byte skipped) */
static unsigned long get8(const S& s, size_t& i)
{
   uc c = uc(s[i++]);
   if(c < 0x80) return c;
   int n = c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 0;
   if(!n || i + size_t(n) > s.size()) return 0xFFFFFFFFUL;
   unsigned long u = c & (0x3F >> n);
   for(int k = 0; k < n; k++) { uc d = uc(s[i + size_t(k)]); if((d & 0xC0) != 0x80) return 0xFFFFFFFFUL; u = u << 6 | (d & 63); }
   i += size_t(n);
   return u;
}
static bool valid8(const S& s, bool cut)
{
   for(size_t i = 0; i < s.size(); ) if(get8(s, i) == 0xFFFFFFFFUL) return cut && i + 4 > s.size();
   return true;
}
static unsigned long win1252(unsigned long u)
{
   static const unsigned short w[32] = { 0x20AC,0x81,0x201A,0x192,0x201E,0x2026,0x2020,0x2021,0x2C6,0x2030,0x160,0x2039,0x152,0x8D,0x17D,0x8F,
                                         0x90,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x2DC,0x2122,0x161,0x203A,0x153,0x9D,0x17E,0x178 };
   return u >= 0x80 && u < 0xA0 ? w[u - 0x80] : u;
}
static S from1252(const S& s) { S o; for(char c : s) put8(o, win1252(uc(c))); return o; }
static S from437(const S& s) { S o; for(char c : s) put8(o, uc(c) < 0x80 ? uc(c) : WEB_CP437[uc(c) - 0x80]); return o; }

static void put437(S& o, unsigned long u)
{
   if(u == 0xFFFFFFFFUL || u == 0xFFFD) { o += '?'; return; }
   if(u < 32 || u == 127) return;
   if(u < 127) { o += char(u); return; }
   if(u == 0xA0) { o += ' '; return; }
   if(u == 0xAD || (u >= 0x200B && u <= 0x200F) || (u >= 0x300 && u < 0x370) || u == 0x2060 || u == 0xFEFF || (u >= 0xFE00 && u < 0xFE10)) return;
   static std::map<unsigned, uc> back;
   if(back.empty()) for(unsigned i = 0; i < 127; i++) back[WEB_CP437[i]] = uc(128 + i);
   auto b = back.find(unsigned(u));
   if(b != back.end()) { o += char(b->second); return; }
   auto *e = WEB_FOLD + sizeof WEB_FOLD / sizeof *WEB_FOLD;
   auto *f = std::lower_bound(WEB_FOLD, e, u, [](decltype(*WEB_FOLD)& a, unsigned long v) { return a.code < v; });
   if(f != e && f->code == u) o += f->text; else o += '?';
}
S web_cp437(const S& s)
{
   S o;
   for(size_t i = 0; i < s.size(); ) { unsigned long u = get8(s, i); put437(o, u == '\t' || u == '\n' || u == '\r' ? ' ' : u); }
   return o;
}

/* ---- the files */
#ifdef _WIN32
static std::wstring wide(const S& s, UINT cp)
{
   int n = MultiByteToWideChar(cp, cp == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0, s.data(), int(s.size()), nullptr, 0);
   if(n <= 0) return L"";
   std::wstring w(size_t(n), 0);
   MultiByteToWideChar(cp, 0, s.data(), int(s.size()), &w[0], n);
   return w;
}
static S narrow(const wchar_t *w)
{
   int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
   if(n <= 1) return "";
   S s(size_t(n), 0);
   WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
   s.resize(size_t(n) - 1);
   return s;
}
/* \\?\C:\...: long names work, and Windows doesn't read anything into a name ("NUL", "..", dots at its end) */
static std::wstring native(const S& root, const S& rel)
{
   std::wstring r = wide(root, CP_UTF8), full(4096, 0);
   if(r.empty()) r = wide(root, CP_ACP);
   DWORD n = GetFullPathNameW(r.c_str(), DWORD(full.size()), &full[0], nullptr);
   if(!n || n >= full.size()) return L"";
   full.resize(n);
   while(!full.empty() && full.back() == L'\\') full.pop_back();
   if(full.compare(0, 4, L"\\\\?\\") == 0) ;
   else if(full.compare(0, 2, L"\\\\") == 0) full = L"\\\\?\\UNC" + full.substr(1);
   else full = L"\\\\?\\" + full;
   if(!rel.empty())
   {
      std::wstring w = wide(rel, CP_UTF8);
      if(w.empty()) w = wide(rel, 1252);
      for(wchar_t& c : w) if(c == L'/') c = L'\\';
      full += L"\\" + w;
   }
   else full += L"\\";
   return full;
}
int WebSite::kind(S& rel) const
{
   /* every folder on the way: a junction or link would lead out of the site */
   for(size_t i = 0; !rel.empty(); )
   {
      i = rel.find('/', i);
      DWORD a = GetFileAttributesW(native(root, rel.substr(0, i)).c_str());
      if(a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_REPARSE_POINT)) return NONE;
      if(i == S::npos) return a & FILE_ATTRIBUTE_DIRECTORY ? DIR_ : FILE_;
      i++;
   }
   DWORD a = GetFileAttributesW(native(root, "").c_str());
   return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) ? DIR_ : NONE;
}
static std::vector<WebEntry> entries(const S& root, const S& rel, size_t most, bool links)
{
   std::vector<WebEntry> v;
   std::wstring w = native(root, rel);
   if(w.empty()) return v;
   if(w.back() != L'\\') w += L'\\';
   WIN32_FIND_DATAW d;
   HANDLE h = FindFirstFileW((w + L"*").c_str(), &d);
   if(h == INVALID_HANDLE_VALUE) return v;
   do
   {
      if(!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L"..") || (!links && (d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))) continue;
      v.push_back({ narrow(d.cFileName), (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 });
   }
   while(v.size() < most && FindNextFileW(h, &d));
   FindClose(h);
   return v;
}
bool WebSite::read(const S& rel0, S& data, size_t most, bool& cut) const
{
   S rel = rel0;
   data.clear(); cut = false;
   if(kind(rel) != FILE_) return false;
   HANDLE h = CreateFileW(native(root, rel).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
   if(h == INVALID_HANDLE_VALUE) return false;
   DWORD size = GetFileSize(h, nullptr), got = 0;
   size_t want = size == INVALID_FILE_SIZE || size > most ? most : size;
   cut = size > most;
   data.resize(want);
   bool ok = !want || ReadFile(h, &data[0], DWORD(want), &got, nullptr);
   CloseHandle(h);
   data.resize(got);
   return ok;
}
#else
static S native(const S& root, const S& rel) { return rel.empty() ? root : root + "/" + rel; }
static std::vector<WebEntry> entries(const S& root, const S& rel, size_t most, bool links)
{
   std::vector<WebEntry> v;
   DIR *d = opendir(native(root, rel).c_str());
   if(!d) return v;
   while(dirent *e = readdir(d))
   {
      S n = e->d_name;
      if(n == "." || n == ".." || v.size() >= most) continue;
      struct stat st;
      S p = native(root, rel) + "/" + n;
      if(links ? stat(p.c_str(), &st) : lstat(p.c_str(), &st)) continue;
      if(S_ISDIR(st.st_mode) || S_ISREG(st.st_mode)) v.push_back({ n, S_ISDIR(st.st_mode) });
   }
   closedir(d);
   return v;
}
int WebSite::kind(S& rel) const
{
   struct stat st;
   S done;
   int k = !stat(root.c_str(), &st) && S_ISDIR(st.st_mode) ? DIR_ : NONE;
   for(size_t i = 0; k && !rel.empty() && i != S::npos; )
   {
      if(k != DIR_) return NONE;
      size_t e = rel.find('/', i);
      S n = rel.substr(i, e == S::npos ? S::npos : e - i), p = done.empty() ? n : done + "/" + n;
      if(lstat(native(root, p).c_str(), &st))               /* another case, as Windows finds it */
      {
         bool have = false;
         for(auto& x : entries(root, done, 100000, false)) if(low(x.name) == low(n)) { p = done.empty() ? x.name : done + "/" + x.name; have = true; break; }
         if(!have || lstat(native(root, p).c_str(), &st)) return NONE;
      }
      k = S_ISDIR(st.st_mode) ? DIR_ : S_ISREG(st.st_mode) ? FILE_ : NONE;
      done = p;
      i = e == S::npos ? e : e + 1;
   }
   if(k) rel = done;
   return k;
}
bool WebSite::read(const S& rel0, S& data, size_t most, bool& cut) const
{
   S rel = rel0;
   data.clear(); cut = false;
   if(kind(rel) != FILE_) return false;
   FILE *f = fopen(native(root, rel).c_str(), "rb");
   if(!f) return false;
   char b[65536]; size_t n;
   while(data.size() <= most && (n = fread(b, 1, sizeof b, f)) > 0) data.append(b, n);
   fclose(f);
   if(data.size() > most) { data.resize(most); cut = true; }
   return true;
}
#endif

static bool byName(const WebEntry& a, const WebEntry& b) { return a.dir != b.dir ? a.dir : low(a.name) < low(b.name); }
std::vector<WebEntry> WebSite::list(const S& rel0, size_t most) const
{
   S rel = rel0;
   std::vector<WebEntry> v;
   if(kind(rel) != DIR_) return v;
   for(auto& e : entries(root, rel, most, false)) if(!isHidden(e.name) && (e.dir || isPage(e.name))) v.push_back(e);
   std::sort(v.begin(), v.end(), byName);
   return v;
}
std::vector<WebEntry> web_folders(const S& folder)
{
   std::vector<WebEntry> v;
   for(auto& e : entries(folder, "", 5000, true)) if(e.dir && !WebSite::isHidden(e.name)) v.push_back(e);
   std::sort(v.begin(), v.end(), byName);
   return v;
}

static S extension(const S& name)
{
   size_t d = name.find_last_of("./");
   return d == S::npos || name[d] == '/' ? S() : low(name.substr(d + 1));
}
bool WebSite::isPage(const S& name)
{
   static const std::set<S> no = { "gif","jpg","jpeg","jpe","png","bmp","ico","svg","webp","tif","tiff","pcx","avif","psd","css","js","mjs","json","map","xml","rss","atom","rdf",
      "zip","gz","tgz","bz2","xz","7z","rar","arj","lha","lzh","arc","zoo","ace","tar","z","iso","img","exe","com","dll","msi","cab","sys","bin","dat","deb","rpm","apk","jar","class","swf",
      "pdf","doc","docx","xls","xlsx","ppt","pptx","rtf","ps","eps","wav","mp3","mp2","ogg","flac","mid","midi","mod","s3m","xm","it","au","ra","ram","rm","aif","aiff","m4a","wma",
      "avi","mpg","mpeg","mp4","mov","wmv","webm","flv","mkv","woff","woff2","ttf","otf","eot","wasm","torrent","ics","vcf","tmp","lnk","db" };
   return !no.count(extension(name));
}
bool WebSite::isHidden(const S& name)
{
   S n = low(name.substr(name.rfind('/') == S::npos ? 0 : name.rfind('/') + 1));
   return n.empty() || n[0] == '.' || starts(n, "hts-") || n == "cookies.txt" || n == "backblue.gif" || n == "fade.gif" || n == "thumbs.db" || n == "desktop.ini" || n == "wget-log";
}

bool WebSite::clean(const S& path, S& rel)
{
   std::vector<S> v;
   S n;
   for(size_t i = 0; i <= path.size(); i++)
   {
      char c = i < path.size() ? path[i] : '/';
      if(c != '/' && c != '\\')
      {
         if(uc(c) < 32 || c == 127) return false;
#ifdef _WIN32
         if(strchr("<>\"|?*:", c)) return false;                            /* ':' = a drive, or a second stream of a file */
#endif
         n += c; continue;
      }
      if(n == "..") { if(!v.empty()) v.pop_back(); }                       /* never above the site's folder, as in a browser */
      else if(!n.empty() && n != ".") v.push_back(n);
      n.clear();
   }
   rel.clear();
   for(auto& x : v) { if(isHidden(x)) return false; rel += (rel.empty() ? "" : "/") + x; }
   return rel.size() < 2000;
}

S WebSite::index(const S& dir) const
{
   static const char *n[] = { "index.html", "index.htm", "index.shtml", "index.php.html", "index.php", "index.asp.html", "index.asp", "index.aspx", "index.cgi", "default.html", "default.htm",
                              "default.asp.html", "default.asp", "default.aspx", "welcome.html", "welcome.htm", "home.html", "home.htm", "main.html", "main.htm", "index.txt" };
   auto v = entries(root, dir, 20000, false);
   for(const char *x : n) for(auto& e : v) if(!e.dir && low(e.name) == x) return dir.empty() ? e.name : dir + "/" + e.name;
   return "";
}
/* a page or folder; a folder's index goes first */
bool WebSite::pageAt(S rel, Target& t) const
{
   int k = kind(rel);
   if(k == NONE) return false;
   if(k == DIR_) { S i = index(rel); t.file = i.empty() ? rel : i; }
   else t.file = rel;
   return t.found = true;
}
static S unpercent(const S& s)
{
   S o;
   for(size_t i = 0; i < s.size(); i++)
      if(s[i] == '%' && i + 2 < s.size() && isxdigit(uc(s[i + 1])) && isxdigit(uc(s[i + 2]))) { o += char(strtol(s.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2; }
      else o += s[i];
   return o;
}
/* path and query as they are in an address -> the file a mirroring program made of it */
bool WebSite::lookup(const S& path, const S& query, Target& t) const
{
   S plain = unpercent(path);
   std::vector<S> names;
   if(!query.empty())
   {
      for(const S& q : { query, unpercent(query) })
         for(const char *sep : { "@", "?" })                               /* wget for Windows, wget */
            for(const char *end : { "", ".html", ".htm" }) names.push_back(plain + sep + q + end);
   }
   S e = extension(plain);
   bool program = e == "php" || e == "php3" || e == "asp" || e == "aspx" || e == "cgi" || e == "pl" || e == "jsp" || e == "cfm" || e == "dll" || e == "exe";
   if(query.empty() || !program)                                           /* page.php?id=5 isn't page.php */
   {
      names.push_back(plain);
      if(plain.find('?') != S::npos) { S a = plain; std::replace(a.begin(), a.end(), '?', '@'); names.push_back(a); names.push_back(a + ".html"); }
      if(path != plain) names.push_back(path);                             /* a file with %20 in its name */
      if(!plain.empty() && plain.back() != '/') { names.push_back(plain + ".html"); names.push_back(plain + ".htm"); }
   }
   for(auto& n : names)
   {
      S rel;
#ifdef _WIN32
      S m = n;
      size_t at = m.find('?');
      if(at != S::npos) continue;
      for(char& c : m) if(strchr("<>\"|*", c)) c = '_';                    /* as HTTrack names them */
      if(clean(m, rel) && pageAt(rel, t)) return true;
#else
      if(clean(n, rel) && pageAt(rel, t)) return true;
#endif
   }
   return false;
}

static bool address(const S& a, S& host, S& path)                         /* http://host/path, //host/path */
{
   S l = low(a.substr(0, 8));
   size_t p = starts(l, "http://") ? 7 : starts(l, "https://") ? 8 : starts(l, "//") ? 2 : 0;
   if(!p) return false;
   size_t e = a.find_first_of("/?#\\", p);
   host = low(a.substr(p, e == S::npos ? S::npos : e - p));
   if(host.rfind('@') != S::npos) host = host.substr(host.rfind('@') + 1);
   host = host.substr(0, host.find(':'));
   path = e == S::npos ? S("/") : a[e] == '/' || a[e] == '\\' ? a.substr(e) : "/" + a.substr(e);
   return true;
}
WebSite::Target WebSite::find(const S& from, const S& base, const S& href0) const
{
   Target t;
   S href = trimmed(href0), host, path;
   href.erase(std::remove_if(href.begin(), href.end(), [](char c) { return uc(c) < 32; }), href.end());
   size_t h = href.find('#');
   S anchor;
   if(h != S::npos) { anchor = unpercent(href.substr(h + 1)); href = href.substr(0, h); }
   t.anchor = anchor;
   if(href.empty()) { if(h == S::npos) return t; t.file = from; t.found = true; return t; }
   if(!address(href, host, path))
   {
      size_t c = href.find_first_of(":/?\\");
      if(c != S::npos && href[c] == ':') return t;                         /* mailto:, javascript:, c: ... */
      if(!base.empty() && href[0] != '/' && href[0] != '\\')
      {
         S b = base.substr(0, base.find_first_of("?#")), bh, bp;
         if(address(b, bh, bp)) { host = bh; path = bp.substr(0, bp.rfind('/') + 1) + href; }
      }
   }
   S query, p = host.empty() ? href : path;
   size_t q = p.find('?');
   if(q != S::npos) { query = p.substr(q + 1); p = p.substr(0, q); }
   size_t s1 = from.find('/');
   S top = s1 == S::npos ? S() : from.substr(0, s1);                       /* the folder of this host, when the mirror has one for each */
   std::vector<S> in;
   if(!host.empty())
   {
      S bare = starts(host, "www.") ? host.substr(4) : host;
      for(const S& x : { host, "www." + bare, bare }) { S d = x; if(kind(d) == DIR_) in.push_back(d + p); }
      if(in.empty())
      {
         S r = low(root.substr(root.find_last_of("/\\") + 1));             /* the site's own folder has the host's name */
         if(r == host || r == bare || r == "www." + bare) in.push_back(p);
      }
   }
   else if(p.empty()) in.push_back(from);                                  /* "?page=2" */
   else if(p[0] == '/' || p[0] == '\\') { if(!top.empty() && top.find('.') != S::npos) in.push_back(top + p); in.push_back(p); }
   else in.push_back(from.substr(0, from.rfind('/') == S::npos ? 0 : from.rfind('/') + 1) + p);
   for(auto& x : in) if(lookup(x, query, t)) break;
   if(t.found) { S k = t.file; if(!isPage(t.file) && kind(k) == FILE_) t.found = false; }
   return t;
}

S WebSite::start() const
{
   S dir;
   for(int i = 0; i < 12; i++)
   {
      S x = index(dir);
      if(!x.empty()) return x;
      auto v = list(dir);
      if(v.size() != 1) return dir;
      x = dir.empty() ? v[0].name : dir + "/" + v[0].name;
      if(!v[0].dir) return x;
      dir = x;
   }
   return dir;
}

/* ---- HTML */
static S entities(const S& s)
{
   static std::map<S, unsigned> names;
   if(names.empty()) for(auto& x : WEB_NAMES) names[x.name] = x.code;
   if(s.find('&') == S::npos) return s;
   S o;
   for(size_t i = 0; i < s.size(); i++)
   {
      if(s[i] != '&') { o += s[i]; continue; }
      size_t e = i + 1;
      if(e < s.size() && s[e] == '#')
      {
         bool hex = e + 1 < s.size() && (s[e + 1] == 'x' || s[e + 1] == 'X');
         size_t a = e + (hex ? 2 : 1), b = a;
         unsigned long u = 0;
         while(b < s.size() && b - a < 8 && (hex ? isxdigit(uc(s[b])) : isdigit(uc(s[b])))) { u = u * (hex ? 16 : 10) + (unsigned long)(isdigit(uc(s[b])) ? s[b] - '0' : tolower(uc(s[b])) - 'a' + 10); b++; }
         if(b == a) { o += '&'; continue; }
         u = win1252(u);
         if(u >= 32 || u == 9 || u == 10 || u == 13) put8(o, u == 127 || u > 0x10FFFF || (u >= 0xD800 && u < 0xE000) ? '?' : u);
         i = b < s.size() && s[b] == ';' ? b : b - 1;
         continue;
      }
      while(e < s.size() && e - i < 10 && isalnum(uc(s[e]))) e++;
      auto f = names.find(s.substr(i + 1, e - i - 1));
      if(f == names.end() || (f->second > 255 && (e >= s.size() || s[e] != ';'))) { o += '&'; continue; }   /* "&copy 1997" counts, "&sum=3" doesn't */
      if((e >= s.size() || s[e] != ';') && e < s.size() && s[e] == '=') { o += '&'; continue; }
      put8(o, f->second);
      i = e < s.size() && s[e] == ';' ? e : e - 1;
   }
   return o;
}

typedef std::map<S, S> Attrs;
/* the tag at i ("<"), which moves behind it; its name, "/p" for an end */
static S tag(const S& h, size_t& i, Attrs& a)
{
   a.clear();
   size_t p = i + 1, n = h.size();
   S name;
   if(p < n && h[p] == '/') name += h[p++];
   while(p < n && !isspace(uc(h[p])) && h[p] != '>' && h[p] != '/') name += char(tolower(uc(h[p++])));
   while(p < n && h[p] != '>')
   {
      if(isspace(uc(h[p])) || h[p] == '/') { p++; continue; }
      size_t s = p;
      while(p < n && !isspace(uc(h[p])) && h[p] != '=' && h[p] != '>' && (h[p] != '/' || p == s)) p++;
      if(p == s) { p++; continue; }
      S key = low(h.substr(s, p - s)), val;
      while(p < n && isspace(uc(h[p]))) p++;
      if(p < n && h[p] == '=')
      {
         p++;
         while(p < n && isspace(uc(h[p]))) p++;
         if(p < n && (h[p] == '"' || h[p] == '\''))
         {
            size_t e = h.find(h[p], p + 1);
            if(e == S::npos) { p++; continue; }
            val = h.substr(p + 1, e - p - 1); p = e + 1;
         }
         else { s = p; while(p < n && !isspace(uc(h[p])) && h[p] != '>') p++; val = h.substr(s, p - s); }
      }
      if(!a.count(key)) a[key] = entities(val);
   }
   i = p < n ? p + 1 : n;
   return name;
}

namespace {
struct Maker
{
   WebPage& p; const WebSite& site; S file, base;
   bool open = false, space = false, inTitle = false, gap = false, cell = false;
   int pre = 0, head = 0, link = 0, linkNo = 0, quote = 0, preCol = 0;
   bool linkUsed = false, ext = false;
   S linkName, title;
   std::vector<int> lists;                                 /* 0 = ul, n = the next number of an ol */
   S mark;
   std::map<S, WebSite::Target> seen;

   Maker(WebPage& pg, const WebSite& s, const S& f) : p(pg), site(s), file(f) {}
   int indent() const { return std::min(int(lists.size()) * 2 + quote * 2, 12); }

   WebBlock& block()
   {
      if(!open)
      {
         p.blocks.push_back({ pre ? WebBlock::PRE : WebBlock::WORDS, indent(), gap, mark, {} });
         open = true; gap = false; mark.clear(); space = false; cell = false; preCol = 0;
      }
      return p.blocks.back();
   }
   void flush(bool wantGap = false)
   {
      open = false; space = cell = false;
      if(wantGap) gap = true;
   }
   void word(const S& t, int style, int ln, bool glue = false)
   {
      WebBlock& b = block();
      if(cell) { if(!b.words.empty()) b.words.push_back({ "\xB3", WS_DIM, 0, true }); cell = false; space = true; }
      b.words.push_back({ t, style, ln, space && !glue });
      space = false;
   }
   void number() { if(linkNo && !linkUsed) { linkUsed = true; word("[" + std::to_string(linkNo) + "]", WS_NUMBER, linkNo); } }
   int style() const { return linkNo ? WS_LINK : ext ? WS_DIM : head ? WS_HEAD : WS_TEXT; }
   void text(const S& t8)
   {
      if(inTitle) { title += t8; return; }
      if(pre) { preText(t8); return; }
      S w;
      for(size_t i = 0; i < t8.size(); )
      {
         unsigned long u = get8(t8, i);
         bool sp = u == ' ' || u == '\n' || u == '\r' || u == '\t' || u == '\f' || u == 0xA0;
         if(!sp) put437(w, u);
         if((sp || i >= t8.size()) && !w.empty()) { number(); word(w, style(), linkNo); w.clear(); }
         if(sp) space = true;
      }
   }
   void preText(const S& t8)
   {
      S w;
      auto put = [&] { if(!w.empty()) { number(); space = false; word(w, style(), linkNo); w.clear(); } };
      for(size_t i = 0; i < t8.size(); )
      {
         unsigned long u = get8(t8, i);
         if(u == '\r') continue;
         if(u == '\n') { put(); if(!open) block(); open = false; preCol = 0; continue; }
         if(u == '\t') { do { w += ' '; preCol++; } while(preCol % 8); if(!open) { int c = preCol; block(); preCol = c; } continue; }
         if(!open) block();
         put437(w, u); preCol++;
      }
      put();
   }
   const WebSite::Target& target(const S& href)
   {
      auto f = seen.find(href);
      if(f == seen.end()) f = seen.emplace(href, site.find(file, base, href)).first;
      return f->second;
   }
   void startLink(const S& href, const S& name)
   {
      endLink();
      const WebSite::Target& t = target(href);
      linkUsed = false; linkName = name;
      if(t.found) { p.links.push_back({ t.file, t.anchor }); linkNo = int(p.links.size()); }
      else ext = true;
      link = 1;
   }
   void endLink()
   {
      if(linkNo && !linkUsed)                              /* a link without words: a picture without a description */
      {
         const WebLink& l = p.links[size_t(linkNo) - 1];
         S n = linkName.empty() ? l.file.substr(l.file.rfind('/') == S::npos ? 0 : l.file.rfind('/') + 1) : linkName;
         S c = trimmed(web_cp437(n));
         number(); word(c.empty() ? S("...") : c, WS_LINK, linkNo);
      }
      link = linkNo = 0; ext = false; linkUsed = false; linkName.clear();
   }
   void oneLink(const S& href, const S& name)              /* a frame, an area of a picture */
   {
      if(trimmed(href).empty() || !target(href).found) return;
      endLink(); flush();
      startLink(href, name); endLink(); flush();
   }
   void anchor(const S& n) { if(!n.empty() && !p.anchors.count(n)) p.anchors[n] = p.blocks.size() - (open ? 1 : 0); }

   void run(const S& h)
   {
      static const std::set<S> GAP = { "p", "table", "blockquote", "figure", "dl", "pre", "h1", "h2", "h3", "h4", "h5", "h6", "form", "article", "section", "listing", "xmp" },
         BLOCK = { "div", "header", "footer", "nav", "main", "aside", "dt", "tr", "fieldset", "figcaption", "center", "address", "details", "summary", "caption", "legend", "frameset", "noframes" },
         SKIP = { "script", "style", "select", "textarea", "svg", "math", "template", "object", "canvas", "button", "datalist" };
      Attrs a;
      for(size_t i = 0; i < h.size(); )
      {
         if(h[i] != '<' || i + 1 >= h.size() || !(isalpha(uc(h[i + 1])) || strchr("/!?", h[i + 1])))
         {
            size_t e = h.find('<', i + 1);
            if(e == S::npos) e = h.size();
            text(entities(h.substr(i, e - i)));
            i = e;
            continue;
         }
         if(h.compare(i, 4, "<!--") == 0)
         {
            size_t e = h.find("-->", i + 4);
            if(e == S::npos) e = h.find('>', i);            /* a comment nobody closed */
            i = e == S::npos ? h.size() : h[e] == '>' ? e + 1 : e + 3;
            continue;
         }
         if(h[i + 1] == '!' || h[i + 1] == '?') { size_t e = h.find('>', i); i = e == S::npos ? h.size() : e + 1; continue; }
         S t = tag(h, i, a);
         bool end = t[0] == '/';
         S n = end ? t.substr(1) : t;
         if(!end && SKIP.count(n))
         {
            size_t e = i;                                  /* to its end tag, in any case of letters */
            for(;;)
            {
               e = h.find("</", e);
               if(e == S::npos) break;
               if(low(h.substr(e + 2, n.size())) == n) break;
               e += 2;
            }
            if(e != S::npos) i = e;
            continue;                                      /* without one only the tag goes */
         }
         if(n == "title") { inTitle = !end && title.empty(); continue; }
         if(inTitle && (n == "body" || n == "/head" || n == "head")) inTitle = false;
         if(!end) { auto d = a.find("id"); if(d != a.end()) { if((GAP.count(n) || BLOCK.count(n) || n == "li") && !pre) flush(); anchor(d->second); } }
         if(n == "base") { if(a.count("href")) base = a["href"]; }
         else if(n == "meta")
         {
            S c = a["content"];
            if(low(a["http-equiv"]) == "refresh" && atoi(c.c_str()) <= 5)
            {
               size_t u = low(c).find("url");
               if(u != S::npos && (u = c.find('=', u)) != S::npos) { S r = trimmed(c.substr(u + 1)); if(r.size() > 1 && (r[0] == '"' || r[0] == '\'')) r = r.substr(1, r.size() - 2); p.refresh = r; }
            }
         }
         else if(n == "a")
         {
            if(end) endLink();
            else
            {
               if(a.count("name")) anchor(a["name"]);
               if(a.count("href")) startLink(a["href"], a.count("title") ? a["title"] : S());
            }
         }
         else if(n == "img")
         {
            S alt = trimmed(web_cp437(a["alt"]));
            if(!alt.empty()) { bool s = space; number(); space = s && !linkNo; word("[" + alt.substr(0, 60) + "]", linkNo ? WS_LINK : WS_DIM, linkNo); space = true; }
         }
         else if(n == "area") { if(!end && a.count("href")) { bool o = pre; if(!o) oneLink(a["href"], !a["alt"].empty() ? a["alt"] : a["title"]); } }
         else if(n == "frame" || n == "iframe") { if(!end && a.count("src")) oneLink(a["src"], !a["title"].empty() ? a["title"] : a["name"]); }
         else if(n == "br") { if(pre) { if(!open) block(); open = false; } else { if(!open && !p.blocks.empty()) gap = true; flush(); } }
         else if(n == "hr") { flush(); p.blocks.push_back({ WebBlock::RULE, 0, false, "", {} }); }
         else if(n == "ul" || n == "ol" || n == "menu" || n == "dir")
         {
            flush(lists.empty() || (end && lists.size() == 1));
            if(!end) lists.push_back(n == "ol" ? std::max(1, atoi(a["start"].c_str())) : 0);
            else if(!lists.empty()) lists.pop_back();
         }
         else if(n == "li")
         {
            flush();
            mark.clear();
            if(!end) { if(lists.empty() || !lists.back()) mark = "\xF9 "; else mark = std::to_string(lists.back()++) + ". "; }
         }
         else if(n == "dd") { flush(); if(!end) { lists.push_back(0); gap = false; block(); lists.pop_back(); } }
         else if(n == "td" || n == "th") { if(!end && open) cell = true; if(n == "th") head = end ? std::max(0, head - 1) : head + 1; }
         else if(n == "b" || n == "strong") head = end ? std::max(0, head - 1) : head + 1;
         else if(n == "pre" || n == "listing" || n == "xmp" || n == "plaintext")
         {
            flush(true);
            pre = end ? 0 : 1;
            if(!end && i < h.size() && h[i] == '\r') i++;
            if(!end && i < h.size() && h[i] == '\n') i++;
         }
         else if(GAP.count(n) || BLOCK.count(n))
         {
            if(pre && n != "table" && n[0] != 'h') continue;
            flush(GAP.count(n) != 0);
            if(n == "blockquote") quote = end ? std::max(0, quote - 1) : quote + 1;
            if(n[0] == 'h' && n.size() == 2) head = end ? 0 : 1;
            if(n == "tr" || n == "table") head = 0;
         }
      }
      endLink();
      p.title = trimmed(web_cp437(title));
      size_t d;
      while((d = p.title.find("  ")) != S::npos) p.title.erase(d, 1);
   }
};
}

void WebPage::html(const WebSite& s, const S& file, const S& utf8) { Maker(*this, s, file).run(utf8); }
void WebPage::plain(const S& utf8) { WebSite none; Maker m(*this, none, ""); m.pre = 1; m.text(utf8); }
void WebPage::folder(const WebSite& s, const S& rel)
{
   title = web_cp437("/" + rel);
   WebSite::Target t;
   if(!rel.empty())
   {
      size_t i = rel.rfind('/');
      links.push_back({ i == S::npos ? S() : rel.substr(0, i), "" });
      blocks.push_back({ WebBlock::WORDS, 0, false, "", { { "[1]", WS_NUMBER, 1, false }, { "..", WS_LINK, 1, false } } });
   }
   for(auto& e : s.list(rel))
   {
      links.push_back({ rel.empty() ? e.name : rel + "/" + e.name, "" });
      int n = int(links.size());
      blocks.push_back({ WebBlock::WORDS, 0, false, "", { { "[" + std::to_string(n) + "]", WS_NUMBER, n, false }, { web_cp437(e.name) + (e.dir ? "/" : ""), WS_LINK, n, false } } });
   }
}

void WebPage::layout(int width, bool numbers)
{
   lines.clear(); blockLine.clear();
   if(width < 10) width = 10;
   auto blank = [&] { if(!lines.empty() && !lines.back().text.empty()) lines.push_back({}); };
   auto add = [&](WebLine& l, const S& t, int st, int ln)
   {
      if(!l.segs.empty() && l.segs.back().style == st && l.segs.back().link == ln && l.segs.back().col + l.segs.back().len == int(l.text.size())) l.segs.back().len += int(t.size());
      else l.segs.push_back({ int(l.text.size()), int(t.size()), st, ln });
      l.text += t;
   };
   const WebBlock *last = nullptr;
   for(auto& b : blocks)
   {
      bool preAfter = b.kind == WebBlock::PRE && last && last->kind == WebBlock::PRE && !b.gap;
      if(b.gap && !preAfter) blank();
      blockLine.push_back(lines.size());
      last = &b;
      if(b.kind == WebBlock::RULE) { WebLine l; add(l, S(size_t(width), '\xC4'), WS_DIM, 0); lines.push_back(l); continue; }
      if(b.kind == WebBlock::PRE)
      {
         WebLine l;
         for(auto& w : b.words)
         {
            if(w.style == WS_NUMBER && !numbers) continue;
            for(size_t i = 0; i < w.text.size(); )
            {
               if(int(l.text.size()) >= width) { if(w.text.find_first_not_of(' ', i) == S::npos) break; lines.push_back(l); l = WebLine(); }
               size_t n = std::min(w.text.size() - i, size_t(width) - l.text.size());
               add(l, w.text.substr(i, n), w.style, w.link);
               i += n;
            }
         }
         if(l.text.find_first_not_of(' ') == S::npos) { if(lines.size() > 1 && lines.back().text.empty() && lines[lines.size() - 2].text.empty()) continue; l = WebLine(); }
         lines.push_back(l);
         continue;
      }
      if(b.words.empty() && b.mark.empty()) continue;
      int in = b.mark.empty() ? b.indent : std::max(0, b.indent - 2);      /* the mark stands in the list's own two columns */
      if(width < 60) in /= 2;
      int hang = in + int(b.mark.size());
      WebLine l;
      auto fresh = [&](bool first) { l = WebLine(); if(in) add(l, S(size_t(in), ' '), WS_TEXT, 0); if(first) { if(!b.mark.empty()) add(l, b.mark, WS_DIM, 0); } else if(hang > in) add(l, S(size_t(hang - in), ' '), WS_TEXT, 0); };
      fresh(true);
      bool any = false;
      const auto& W = b.words;
      for(size_t i = 0; i < W.size(); )
      {
         size_t e = i;                                     /* pieces without a space between them stay together */
         int len = 0;
         do { if(W[e].style != WS_NUMBER || numbers) len += int(W[e].text.size()); e++; } while(e < W.size() && !W[e].space);
         if(any && int(l.text.size()) + 1 + len > width) { lines.push_back(l); fresh(false); any = false; }
         else if(any) { const WebWord& v = W[i - 1]; bool same = v.link && v.link == W[i].link; add(l, " ", same ? W[i].style : int(WS_TEXT), same ? W[i].link : 0); }
         for(; i < e; i++)
         {
            if(W[i].style == WS_NUMBER && !numbers) continue;
            for(size_t k = 0; k < W[i].text.size(); )
            {
               if(int(l.text.size()) >= width) { lines.push_back(l); fresh(false); }
               size_t n = std::min(W[i].text.size() - k, size_t(width) - l.text.size());
               add(l, W[i].text.substr(k, n), W[i].style, W[i].link);
               k += n; any = true;
            }
         }
      }
      lines.push_back(l);
   }
   while(!lines.empty() && lines.back().text.empty()) lines.pop_back();
}

int WebPage::lineOf(const S& anchor) const
{
   if(anchor.empty()) return -1;
   if(low(anchor) == "top" && !anchors.count(anchor)) return 0;
   auto a = anchors.find(anchor);
   if(a == anchors.end() || blockLine.empty()) return -1;
   return int(a->second < blockLine.size() ? blockLine[a->second] : lines.size());
}

bool web_load(const WebSite& s, const S& rel0, WebPage& p, bool& cut)
{
   p = WebPage();
   cut = false;
   S rel = rel0, d;
   int k = s.kind(rel);
   if(k == WebSite::DIR_) { p.folder(s, rel); return true; }
   if(k != WebSite::FILE_ || !WebSite::isPage(rel) || !s.read(rel, d, 4000000, cut)) return false;
   S cs;
   if(starts(d, "\xEF\xBB\xBF")) { d.erase(0, 3); cs = "utf-8"; }
   else if(starts(d, "\xFF\xFE") || starts(d, "\xFE\xFF"))  /* UTF-16 */
   {
      size_t lo = d[0] == '\xFF' ? 0 : 1;
      S o;
      unsigned long hi = 0;
      for(size_t i = 2; i + 1 < d.size(); i += 2)
      {
         unsigned long u = uc(d[i + lo]) | (unsigned long)uc(d[i + 1 - lo]) << 8;
         if(u >= 0xD800 && u < 0xDC00) { hi = u; continue; }
         if(u >= 0xDC00 && u < 0xE000) { if(hi) put8(o, 0x10000 + ((hi - 0xD800) << 10) + (u - 0xDC00)); hi = 0; continue; }
         put8(o, u);
      }
      d = o; cs = "utf-8";
   }
   S top = low(d.substr(0, 4096)), e = extension(rel);
   if(top.find('\0') != S::npos) return false;             /* a program, a picture ... */
   bool isHtml = e == "html" || e == "htm" || e == "shtml" || e == "xhtml";
   if(!isHtml) for(const char *m : { "<!doctype html", "<html", "<head", "<body", "<title", "<frameset" }) if(top.find(m) != S::npos) isHtml = e != "txt";
   if(cs.empty() && isHtml)
   {
      size_t m = top.find("charset");
      if(m != S::npos) { m = top.find_first_not_of(" =\"'", m + 7); if(m != S::npos) cs = top.substr(m, top.find_first_of(" \"'>;/", m) - m); }
   }
   if(cs != "utf-8" || !valid8(d, cut)) d = valid8(d, cut) ? d : cs == "cp437" || cs == "ibm437" || (!isHtml && cs.empty()) ? from437(d) : from1252(d);
   if(isHtml) p.html(s, rel, d);
   else { size_t z = d.find('\x1A'); if(z != S::npos) d.resize(z); p.plain(d); }
   if(p.title.empty()) p.title = web_cp437(rel);
   return true;
}
