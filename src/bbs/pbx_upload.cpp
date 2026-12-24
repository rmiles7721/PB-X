/*
 * pbx_upload.cpp - PB-X: what happens to an uploaded file (ul.cpp), and what a
 * file search finds (listfile.cpp)
 *
 *  - names that could mean something to a command line are changed
 *  - a virus scan by ClamAV (clamd, INSTREAM), before the scanner command of
 *    pbxcfg, File Transfer
 *  - the description from inside the archive: FILE_ID.DIZ, else DESC.SDI,
 *    else the first lines of an .NFO or README
 *  - #tags
 * Settings: PBX.INI [Uploads], docs/UPLOADS.md
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_LinkedList
#include "proboard.hpp"
#include "pbx_net.hpp"
#include "pbx_platform.h"
#include "pbx_prompt.hpp"
#include "pbx_msgc.hpp"
#include "pbx_settings.hpp"
#include "pbx_upload.hpp"
#include "miniz.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <string>
#include <vector>

typedef std::string S;
static S hostOf(const char *dos) { char h[1024]; pbx_host_path(dos, h, sizeof h);
#if !defined(PBX_WINDOWS)
   pbx_resolve_case(h, sizeof h);                  /* COOL.ZIP is cool.zip on this disk */
#endif
   return h; }
static S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }

/* the name as it is kept: letters, digits and . _ - # ~ + @ = , only.  It came
   from the caller's computer and ends up in command lines (the scanner, doors) */
S
pbx_safe_name(const S& n)
{
   S o;
   for(char c : n) o += isalnum((unsigned char)c) || strchr("._-#~+@=,", c) || (unsigned char)c > 127 ? c : '_';
   while(!o.empty() && (o[0] == '-' || o[0] == '.')) o[0] = '_';
   while(!o.empty() && o.back() == '.') o.back() = '_';
   return o.empty() ? "FILE" : o;
}
/* renames it on disk when needed; the name it has now */
S
pbx_safe_upload(const char *dosDir, const char *name)
{
   S n = pbx_safe_name(name);
   if(n == name) return n;
   S dir = dosDir, from = hostOf((dir + name).c_str()), to = hostOf((dir + n).c_str());
   for(int i = 1; i < 100; i++)
   {
      FILE *f = fopen(to.c_str(), "rb");
      if(!f) break;
      fclose(f);
      size_t d = n.rfind('.');
      n = pbx_safe_name(name);
      n.insert(d == S::npos ? n.size() : n.rfind('.'), "_" + std::to_string(i));
      to = hostOf((dir + n).c_str());
   }
   if(rename(from.c_str(), to.c_str()) != 0)       /* never kept under a name like that */
   {
      LOG(1, "Upload \"%s\" can't be renamed: removed", name);
      remove(from.c_str());
      return n;
   }
   LOG(1, "Upload \"%s\" renamed to %s", name, n.c_str());
   return n;
}

/* 0 clean (or not scanned), 1 infected (name in virus), -1 rejected because the scanner can't be reached */
int
pbx_virus_scan(const char *dosFile, S& virus)
{
   PbxSettings st;
   st.load(syspath);
   S which = low(st.get("Uploads", "VirusScan", "ClamAV"));
   if(which != "clamav") return 0;
   bool must = low(st.get("Uploads", "WithoutScanner", "Keep")) == "reject";
   S host = st.get("Uploads", "ClamAV", "127.0.0.1:3310");
   int port = 3310;
   size_t c = host.rfind(':');
   if(c != S::npos) { port = atoi(host.c_str() + c + 1); host.resize(c); }
   FILE *f = fopen(hostOf(dosFile).c_str(), "rb");
   if(!f)
   {
      LOG(1, "Upload %s not scanned: can't be opened", dosFile);
      return must ? -1 : 0;
   }
   intptr_t s = pbx_tcp_connect(host.c_str(), port);
   if(s < 0)
   {
      fclose(f);
      LOG(1, "Upload %s not scanned: ClamAV at %s:%d doesn't answer", dosFile, host.c_str(), port);
      return must ? -1 : 0;
   }
   bool ok = pbx_tcp_send(s, "zINSTREAM\0", 10);
   std::vector<char> b(65536);
   size_t n;
   while(ok && (n = fread(b.data() + 4, 1, b.size() - 4, f)) > 0)
   {
      b[0] = char(n >> 24); b[1] = char(n >> 16); b[2] = char(n >> 8); b[3] = char(n);
      ok = pbx_tcp_send(s, b.data(), n + 4);
   }
   fclose(f);
   pbx_tcp_send(s, "\0\0\0\0", 4);
   S a;
   auto t0 = std::chrono::steady_clock::now();
   while(a.find('\0') == S::npos && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(120))
   {
      int r = pbx_tcp_recv(s, b.data(), 1000, 500);
      if(r < 0) break;
      a.append(b.data(), size_t(r));
   }
   pbx_tcp_close(s);
   a.resize(strlen(a.c_str()));
   if(a.size() > 6 && a.compare(a.size() - 6, 6, " FOUND") == 0)
   {
      size_t p = a.find(": ");
      virus = p == S::npos ? a : a.substr(p + 2, a.size() - p - 8);
      LOG(1, "Upload %s: ClamAV found %s", dosFile, virus.c_str());
      return 1;
   }
   if(a.size() > 2 && a.compare(a.size() - 2, 2, "OK") == 0) return 0;
   LOG(1, "Upload %s not scanned: ClamAV answered \"%s\"", dosFile, a.c_str());        /* e.g. larger than its limit */
   return must ? -1 : 0;
}

/* ------------------------------------------------------- description */
static std::vector<S>
cleanLines(const S& t, size_t maxLines, size_t width)
{
   std::vector<S> v;
   S l;
   auto end = [&]() {
      while(!l.empty() && l.back() == ' ') l.pop_back();
      if(!(l.empty() && (v.empty() || v.back().empty()))) v.push_back(l.substr(0, width));
      l.clear();
   };
   for(size_t i = 0; i < t.size() && v.size() < maxLines; i++)
   {
      unsigned char c = (unsigned char)t[i];
      if(c == 26 || !c) break;
      if(c == 27)                                            /* an ANSI code: left out */
      {
         if(i + 1 < t.size() && t[i + 1] == '[') { i += 2; while(i < t.size() && !isalpha((unsigned char)t[i])) i++; }
         continue;
      }
      if(c == '\n') end();
      else if(c == '\t') l += ' ';
      else if(c >= 32 && c != 127) l += char(c);
   }
   if(!l.empty() && v.size() < maxLines) end();
   while(!v.empty() && v.back().empty()) v.pop_back();
   return v;
}

std::vector<S>
pbx_file_description(const char *dosFile)
{
   std::vector<S> none;
   PbxSettings st;
   st.load(syspath);
   if(low(st.get("Uploads", "Description", "Yes")) == "no") return none;
   size_t max = size_t(std::max(1, atoi(st.get("Uploads", "DescriptionLines", "12").c_str())));
   S path = hostOf(dosFile), text;
   mz_zip_archive za;
   memset(&za, 0, sizeof za);
   if(mz_zip_reader_init_file(&za, path.c_str(), 0))
   {
      int best = -1, rank = 99;
      for(unsigned i = 0; i < mz_zip_reader_get_num_files(&za) && i < 20000; i++)
      {
         mz_zip_archive_file_stat fs;
         if(!mz_zip_reader_file_stat(&za, i, &fs) || fs.m_is_directory || fs.m_uncomp_size > 200000) continue;
         S n = low(fs.m_filename);
         size_t sl = n.find_last_of("/\\");
         bool sub = sl != S::npos;
         if(sub) n.erase(0, sl + 1);
         int r = n == "file_id.diz" ? 0 : n == "desc.sdi" ? 1 : n.size() > 4 && n.substr(n.size() - 4) == ".nfo" ? 2
               : n.compare(0, 6, "readme") == 0 || n.compare(0, 7, "read.me") == 0 ? 3 : 99;
         if(r < 99 && sub) r += 10;
         if(r < rank) { rank = r; best = int(i); }
      }
      if(best >= 0)
      {
         size_t n = 0;
         if(void *p = mz_zip_reader_extract_to_heap(&za, unsigned(best), &n, 0)) { text.assign((char *)p, n); mz_free(p); }
      }
      mz_zip_reader_end(&za);
   }
   else
   {
      /* other archives: a program that writes FILE_ID.DIZ to standard output, e.g. 7z e -so "%s" file_id.diz */
      S cmd = st.get("Uploads", "Unpack");
      size_t at = cmd.find("%s");
      S n = low(dosFile);
      size_t d = n.rfind('.');
      S ext = d == S::npos ? "" : n.substr(d + 1);
      if(at != S::npos && strstr(" 7z rar arj lha lzh tar tgz gz ", (" " + ext + " ").c_str()) && !ext.empty())
      {
         cmd.replace(at, 2, "\"" + path + "\"");
#ifdef _WIN32
         FILE *p = _popen(("\"" + cmd + " 2>nul\"").c_str(), "rb");
#else
         FILE *p = popen((cmd + " 2>/dev/null").c_str(), "r");
#endif
         if(p)
         {
            char b[4096]; size_t k;
            while(text.size() < 200000 && (k = fread(b, 1, sizeof b, p)) > 0) text.append(b, k);
#ifdef _WIN32
            _pclose(p);
#else
            pclose(p);
#endif
         }
      }
   }
   return cleanLines(text, max, 60);
}

/* ------------------------------------------------------------- tags */
/* "#utils ANSI, door" -> "#utils #ansi #door" */
S
pbx_tags(const S& in)
{
   S o, w;
   for(char c : in + " ")
      if(isalnum((unsigned char)c) || c == '-' || c == '_') w += char(tolower((unsigned char)c));
      else { if(!w.empty() && w.size() <= 20) o += (o.empty() ? "#" : " #") + w; w.clear(); }
   return o;
}

/* -------------------------------------------------- file search words */
/* word word = both, "two words" = as written, -word = without, #tag = that tag */
void
PbxQuery::parse(const S& q)
{
   terms.clear();
   for(size_t i = 0; i < q.size(); )
   {
      if(q[i] == ' ') { i++; continue; }
      Term t;
      if(q[i] == '-' && i + 1 < q.size() && q[i + 1] != ' ') { t.no = true; i++; }
      if(q[i] == '"') { size_t e = q.find('"', i + 1); t.s = low(q.substr(i + 1, e == S::npos ? e : e - i - 1)); i = e == S::npos ? q.size() : e + 1; }
      else { size_t e = q.find(' ', i); t.s = low(q.substr(i, e == S::npos ? e : e - i)); i = e == S::npos ? q.size() : e; }
      t.tag = t.s.size() > 1 && t.s[0] == '#';
      if(!t.s.empty()) terms.push_back(t);
   }
}
bool
PbxQuery::match(const S& text) const
{
   S l = low(text);
   bool any = false;
   for(const Term& t : terms)
   {
      bool f = false;
      for(size_t p = 0; (p = l.find(t.s, p)) != S::npos; p++)
      {
         size_t e = p + t.s.size();
         if(!t.tag || e >= l.size() || !(isalnum((unsigned char)l[e]) || l[e] == '-' || l[e] == '_')) { f = true; break; }
      }
      if(f == t.no) return false;
      any = true;
   }
   return any;
}
