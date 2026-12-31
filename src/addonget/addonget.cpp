/*
 * addonget.cpp - PB-X: add-ons from GitHub, for pbxcfg
 *
 * A repository has zips in its folder "addons" (INDEX.TXT there may describe
 * them: a zip's name, then its text) and in its releases.  From a zip these
 * are installed:
 *   NAME.DLL (NAME.so on Linux), NAME.SET            -> ADDONS
 *   files in a folder NAME, NAME = an add-on in it   -> ADDONS/NAME
 *   *.PEX                                            -> PEX
 *   files its PBXADDON.INI names (docs/ADDONS.md)    -> where that says, one of
 *                                                       ADDONS PEX DATA TXTFILES
 *                                                       JS/MODS ZGAMES PBX.INI
 * Settings that are there already stay; the new ones are put next to them as
 * *.NEW.  Of programs for both kinds of PB-X (32/64-bit) the right one is
 * taken; a zip without one is refused, and so is a download that doesn't match
 * GitHub's checksum.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "addonget.hpp"
#include "../addons/tgrelay/http.hpp"
#include "../addons/tgrelay/minijson.hpp"
#include "pbx_platform.h"
#include "mbedtls/sha1.h"
#include "mbedtls/sha256.h"
#include "miniz.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
typedef std::string S;
static S up(S s) { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }
static bool ends(const S& s, const char *e) { size_t n = strlen(e); return s.size() >= n && s.compare(s.size() - n, n, e) == 0; }

bool
addon_repo_name(S& r)
{
   while(!r.empty() && strchr(" /", r.back())) r.pop_back();
   size_t g = r.find("github.com/");
   if(g != S::npos) r = r.substr(g + 11);
   size_t s = r.find('/');
   if(s == S::npos || s == 0) return false;
   size_t s2 = r.find('/', s + 1);
   if(s2 != S::npos) r.resize(s2);
   if(ends(r, ".git")) r.resize(r.size() - 4);
   for(char c : r) if(!isalnum((unsigned char)c) && !strchr("-_./", c)) return false;
   return r.size() > s + 1 && r.find("..") == S::npos;
}

static bool
get(const S& url, S& reply, S& err)
{
   S u = url;
   for(int hop = 0; hop < 5; hop++)
   {
      int status = 0;
      if(!http_post(u, "", 120, status, reply, err)) return false;
      if(status == 200) return true;
      if(status == 404) err = "not found (404)";
      else if(status == 403 || status == 429) err = "GitHub wants us to wait (" + std::to_string(status) + ")";
      else err = "the server answered " + std::to_string(status);
      return false;
   }
   return false;
}

/* the zips in the repository's folder "addons"; false = it has none, or no answer (err) */
static bool
list_folder(const S& api, const S& repo, std::vector<AddonAsset>& v, S& err)
{
   S t;
   if(!get((api.empty() ? "https://api.github.com" : api) + "/repos/" + repo + "/contents/addons", t, err)) return false;
   mj::Value j;
   if(!mj::parse(t, j) || j.type != mj::Value::Array) { err = "unexpected answer"; return false; }
   S index;
   for(const mj::Value& a : j.a)
   {
      if(a["type"].s != "file") continue;
      AddonAsset x;
      x.name = a["name"].s; x.url = a["download_url"].s; x.size = long(a["size"].num()); x.gitsha = a["sha"].s;
      if(x.url.compare(0, 8, "https://") != 0 && api.empty()) continue;
      if(up(x.name) == "INDEX.TXT" && x.size < 100000) index = x.url;
      if(!ends(up(x.name), ".ZIP") || x.size > 100000000L) continue;
      v.push_back(x);
   }
   S words, e, l;
   if(!v.empty() && !index.empty() && get(index, words, e))
      for(char c : words + "\n")
      {
         if(c != '\n') { if((unsigned char)c >= 32) l += c; continue; }
         size_t k = l.find(' ');
         if(k != S::npos)
            for(AddonAsset& x : v) if(up(x.name) == up(l.substr(0, k))) { size_t q = l.find_first_not_of(' ', k); if(q != S::npos) x.text = l.substr(q, 60); }
         l.clear();
      }
   return !v.empty();
}

bool
addon_list(const S& api, const S& repo, std::vector<AddonAsset>& v, S& err)
{
   S t, e1;
   v.clear();
   bool folder = list_folder(api, repo, v, e1);
   if(!get((api.empty() ? "https://api.github.com" : api) + "/repos/" + repo + "/releases?per_page=10", t, err)) return folder;
   mj::Value j;
   if(!mj::parse(t, j) || j.type != mj::Value::Array) { err = "unexpected answer"; return folder; }
   for(const mj::Value& r : j.a)
   {
      if(r["draft"].truthy()) continue;
      for(const mj::Value& a : r["assets"].a)
      {
         AddonAsset x;
         x.name = a["name"].s; x.tag = r["tag_name"].s; x.url = a["browser_download_url"].s; x.size = long(a["size"].num());
         S d = a["digest"].s;
         if(d.compare(0, 7, "sha256:") == 0) x.sha256 = d.substr(7);
         if(!ends(up(x.name), ".ZIP") || x.size > 100000000L) continue;
         if(up(x.name).compare(0, 4, "PBX-") == 0) continue;            // PB-X itself, not an add-on
         if(x.url.compare(0, 8, "https://") != 0 && api.empty()) continue;
         v.push_back(x);
      }
   }
   if(v.empty()) { err = "it has no .zip files in a folder addons or in its releases"; return false; }
   return true;
}

/* 32 or 64 for a Windows or Linux program, 0 = not one for this system */
static int
bits(const S& d)
{
#ifdef _WIN32
   if(d.size() < 0x40 || d.compare(0, 2, "MZ") != 0) return 0;
   unsigned o = (unsigned char)d[0x3C] | (unsigned char)d[0x3D] << 8 | (unsigned char)d[0x3E] << 16;
   if(o + 6 > d.size() || d.compare(o, 4, S("PE\0\0", 4)) != 0) return 0;
   unsigned m = (unsigned char)d[o + 4] | (unsigned char)d[o + 5] << 8;
   return m == 0x14C ? 32 : m == 0x8664 ? 64 : 0;
#else
   if(d.size() < 20 || d.compare(0, 4, "\x7f" "ELF") != 0) return 0;
   return d[4] == 1 ? 32 : d[4] == 2 ? 64 : 0;
#endif
}
#ifdef _WIN32
static const char LIB[] = ".DLL";
#else
static const char LIB[] = ".SO";
#endif

static S content(mz_zip_archive& z, int i)
{
   size_t n = 0;
   char *p = (char *)mz_zip_reader_extract_to_heap(&z, mz_uint(i), &n, 0);
   S d = p ? S(p, n) : S();
   mz_free(p);
   return d;
}
static S native(S p)
{
#ifndef _WIN32
   char b[4096]; snprintf(b, sizeof b, "%s", p.c_str());
   pbx_resolve_case(b, sizeof b); p = b;
#endif
   return p;
}
static bool there(const S& p) { struct stat s; return stat(native(p).c_str(), &s) == 0; }

static S trim(S s)
{
   while(!s.empty() && strchr(" \t\r", s.back())) s.pop_back();
   size_t k = s.find_first_not_of(" \t");
   return k == S::npos ? S() : s.substr(k);
}
static S read_file(const S& p)
{
   S d; char b[4096]; size_t n;
   if(FILE *f = fopen(native(p).c_str(), "rb")) { while((n = fread(b, 1, sizeof b, f)) > 0) d.append(b, n); fclose(f); }
   return d;
}

/* PBXADDON.INI: [Files] name in the zip (or FOLDER/x, all of a folder: FOLDER and a star) = folder;  [Install] Note = text to show afterwards */
struct Rule { S from, to; };
static bool
manifest(const S& text, std::vector<Rule>& rules, std::vector<S>& notes, S& err)
{
   S l, sec;
   for(char c : text + "\n")
   {
      if(c != '\n') { l += c; continue; }
      S t = trim(l); l.clear();
      if(t.empty() || t[0] == ';') continue;
      if(t[0] == '[') { sec = up(t); continue; }
      size_t e = t.find('=');
      if(e == S::npos) continue;
      S k = trim(t.substr(0, e)), v = trim(t.substr(e + 1));
      if(sec == "[INSTALL]" && up(k) == "NOTE") { if(notes.size() < 6) notes.push_back(v.substr(0, 66)); continue; }
      if(sec != "[FILES]") continue;
      v = trim(v.substr(0, v.find(';')));
      std::replace(k.begin(), k.end(), '\\', '/'); std::replace(v.begin(), v.end(), '\\', '/');
      while(!v.empty() && v.back() == '/') v.pop_back();
      S u = up(v);
      bool ok = false;
      for(const char *w : { "ADDONS", "PEX", "DATA", "TXTFILES", "JS/MODS", "ZGAMES" }) ok = ok || u == w || u.compare(0, strlen(w) + 1, S(w) + "/") == 0;
      S part;
      for(char c2 : v + "/")
      {
         if(c2 != '/') { part += c2; if((unsigned char)c2 < 32 || strchr(":*?\"<>|", c2)) ok = false; continue; }
         if(part.empty() || part[0] == '.' || part.back() == '.' || part.back() == ' ') ok = false;
         part.clear();
      }
      if(u == "PBX.INI") ok = true;
      if(!ok) { err = "it wants to put files in a place that isn't allowed: " + v; return false; }
      rules.push_back({ up(k), u });
   }
   return true;
}

/* the sections of an INI text that the board's PBX.INI doesn't have */
static S
new_sections(const S& have, const S& add)
{
   std::vector<S> old;
   S l, out;
   for(char c : have + "\n") if(c == '\n') { S t = trim(l); if(!t.empty() && t[0] == '[') old.push_back(up(t.substr(0, t.find(']') + 1))); l.clear(); } else l += c;
   bool take = false;
   for(char c : add + "\n")
   {
      if(c != '\n') { l += c; continue; }
      S t = trim(l);
      if(!t.empty() && t[0] == '[') take = std::find(old.begin(), old.end(), up(t.substr(0, t.find(']') + 1))) == old.end();
      if(take && !(t.empty() && ends(out, "\r\n\r\n"))) out += t + "\r\n";
      l.clear();
   }
   return out;
}
static S pbx_ini(const S& sysDir) { return there(sysDir + "DATA/PBX.INI") || !there(sysDir + "PBX.INI") ? sysDir + "DATA/PBX.INI" : sysDir + "PBX.INI"; }

bool
addon_open(AddonPack& p, const S& sysDir, S& err)
{
   mz_zip_archive z;
   memset(&z, 0, sizeof z);
   p.files.clear(); p.left.clear(); p.addons.clear(); p.diz.clear(); p.notes.clear(); p.same = 0;
   if(!mz_zip_reader_init_mem(&z, p.data.data(), p.data.size(), 0)) { err = "not a zip file"; return false; }
   struct End { mz_zip_archive& z; ~End() { mz_zip_reader_end(&z); } } end = { z };
   int n = int(mz_zip_reader_get_num_files(&z));
   if(n > 2000) { err = "too many files in it"; return false; }
   std::vector<std::vector<S>> path((size_t)n);
   std::vector<char> skip((size_t)n, 0);              /* programs for the other kind of PB-X */
   std::vector<Rule> rules;
   std::vector<S> wrong;
   S why;
   unsigned long long total = 0;
   for(int i = 0; i < n; i++)
   {
      mz_zip_archive_file_stat f;
      if(!mz_zip_reader_file_stat(&z, mz_uint(i), &f)) { err = "damaged zip"; return false; }
      if(f.m_is_directory) continue;
      if((total += f.m_uncomp_size) > 300000000ULL) { err = "too large unpacked"; return false; }
      S name = f.m_filename, part;
      std::replace(name.begin(), name.end(), '\\', '/');
      bool ok = true;
      std::vector<S> v;
      for(char c : name + "/")
      {
         if(c != '/') { part += c; ok = ok && (unsigned char)c >= 32 && !strchr(":*?\"<>|", c); continue; }
         if(part.empty() || part == "." || part == ".." || part.back() == '.' || part.back() == ' ') ok = false;
         v.push_back(part); part.clear();
      }
      if(!ok) { err = "a file name in it isn't allowed: " + name; return false; }
      path[(size_t)i] = v;
      S base = up(v.back());
      if(ends(base, LIB))
      {
         int b = bits(content(z, i));
         S name1 = base.substr(0, base.size() - strlen(LIB));
         if(b != int(sizeof(void *)) * 8)
         {
            skip[(size_t)i] = 1; wrong.push_back(name1);
            why = !b ? v.back() + " isn't a program for this system" : v.back() + " is " + std::to_string(b) + "-bit; this PB-X is " + std::to_string(sizeof(void *) * 8) + "-bit";
         }
         else if(std::find(p.addons.begin(), p.addons.end(), name1) != p.addons.end()) skip[(size_t)i] = 1;
         else p.addons.push_back(name1);
      }
#ifndef _WIN32
      if(ends(base, ".DLL")) { skip[(size_t)i] = 1; wrong.push_back(base.substr(0, base.size() - 4)); why = v.back() + " is for Windows"; }
#endif
      if(base == "PBXADDON.INI" && !manifest(content(z, i), rules, p.notes, err)) return false;
      if(base == "FILE_ID.DIZ" && p.diz.empty())
      {
         S d = content(z, i), l;
         for(char c : d + "\n") if(c == '\n') { if(p.diz.size() < 8) p.diz.push_back(l.substr(0, 60)); l.clear(); } else if((unsigned char)c >= 32) l += c;
      }
   }
   for(const S& w : wrong) if(std::find(p.addons.begin(), p.addons.end(), w) == p.addons.end()) { err = why; return false; }
   for(int i = 0; i < n; i++)
   {
      std::vector<S>& v = path[(size_t)i];
      if(v.empty() || skip[(size_t)i] || up(v.back()) == "PBXADDON.INI") continue;
      S base = up(v.back()), full;
      for(auto& x : v) full += (full.empty() ? "" : "/") + x;
      AddonFile f;
      f.from = full; f.index = i;
      for(const Rule& q : rules)
      {
         S u = up(full), rest;
         bool dir = ends(q.from, "/*");
         if(dir ? u.compare(0, q.from.size() - 1, q.from, 0, q.from.size() - 1) != 0 : u != q.from) continue;
         rest = dir ? full.substr(q.from.size() - 1) : v.back();
         f.merge = q.to == "PBX.INI";
         f.to = f.merge ? q.to : q.to + "/" + rest;
         break;
      }
      if(!f.to.empty())
      {
         S d = content(z, i);
         if(f.merge ? new_sections(read_file(pbx_ini(sysDir)), d).empty() : there(sysDir + f.to) && read_file(sysDir + f.to) == d) { p.same++; continue; }
         f.keep = !f.merge && !ends(base, ".JS") && !ends(base, ".PY") && !ends(base, ".PEX") && !ends(base, ".DLL") && !ends(base, ".SO") && there(sysDir + f.to);
      }
      else if(ends(base, LIB))
#ifdef _WIN32
         f.to = "ADDONS/" + base;
#else
         f.to = "ADDONS/" + v.back();
#endif
      else if(ends(base, ".PEX")) f.to = "PEX/" + base;
      else if(ends(base, ".SET") && std::find(p.addons.begin(), p.addons.end(), base.substr(0, base.size() - 4)) != p.addons.end()) f.to = "ADDONS/" + base;
      else
         for(size_t k = 0; k + 1 < v.size() && f.to.empty(); k++)
            if(std::find(p.addons.begin(), p.addons.end(), up(v[k])) != p.addons.end())
            {
               f.to = "ADDONS/" + up(v[k]);
               for(size_t m = k + 1; m < v.size(); m++) f.to += "/" + v[m];
               f.keep = !ends(base, ".PY") && there(sysDir + f.to);
            }
      if(f.to.empty()) p.left.push_back(full); else p.files.push_back(f);
   }
   if(p.files.empty() && p.same) { err = "everything in it is installed already"; return false; }
   if(p.files.empty()) { err = "there is no add-on or PEX in it"; return false; }
   return true;
}

bool
addon_fetch(const AddonAsset& a, AddonPack& p, const S& sysDir, S& err)
{
   if(!get(a.url, p.data, err)) return false;
   if(!a.sha256.empty())
   {
      unsigned char h[32];
      char x[65];
      mbedtls_sha256((const unsigned char *)p.data.data(), p.data.size(), h, 0);
      for(int i = 0; i < 32; i++) snprintf(x + i * 2, 3, "%02x", h[i]);
      if(up(a.sha256) != up(x)) { err = "the download is damaged (SHA-256)"; return false; }
   }
   if(!a.gitsha.empty())                                   /* what git calls the file: SHA-1 of "blob <size>\\0" and the file */
   {
      S d = "blob " + std::to_string(p.data.size()) + S(1, '\0') + p.data;
      unsigned char h[20];
      char x[41];
      mbedtls_sha1((const unsigned char *)d.data(), d.size(), h);
      for(int i = 0; i < 20; i++) snprintf(x + i * 2, 3, "%02x", h[i]);
      if(up(a.gitsha) != up(x)) { err = "the download is damaged (git checksum)"; return false; }
   }
   return addon_open(p, sysDir, err);
}

bool
addon_install(const AddonPack& p, const S& sysDir, S& err)
{
   mz_zip_archive z;
   memset(&z, 0, sizeof z);
   if(!mz_zip_reader_init_mem(&z, p.data.data(), p.data.size(), 0)) { err = "not a zip file"; return false; }
   struct End { mz_zip_archive& z; ~End() { mz_zip_reader_end(&z); } } end = { z };
   for(const AddonFile& f : p.files)
   {
      S d = content(z, f.index);
      S rel = f.to;
      if(f.merge)
      {
         S ini = pbx_ini(sysDir), have = read_file(ini), more = new_sections(have, d);
         if(more.empty()) continue;
         ini = native(ini);
         FILE *b = fopen((ini + ".OLD").c_str(), "wb");
         bool ok = b && fwrite(have.data(), 1, have.size(), b) == have.size();
         if(b) ok = fclose(b) == 0 && ok;
         FILE *o = ok ? fopen(ini.c_str(), "ab") : NULL;
         more = (have.empty() || have.back() == '\n' ? "\r\n" : "\r\n\r\n") + more;
         ok = o && fwrite(more.data(), 1, more.size(), o) == more.size();
         if(o) ok = fclose(o) == 0 && ok;
         if(!ok) { err = "can't write " + ini; return false; }
         continue;
      }
      S dir = sysDir;
      for(size_t k = 0; (k = rel.find('/', k)) != S::npos; k++)
      {
         dir = native(sysDir + rel.substr(0, k));
#ifdef _WIN32
         mkdir(dir.c_str());
#else
         mkdir(dir.c_str(), 0755);
#endif
      }
      S to = native(sysDir + rel);
      if(f.keep) to += ".NEW";
      else if(there(to))                                   /* one in use can be renamed, not overwritten */
      {
         S old = to + ".OLD";
         remove(old.c_str());
         for(int i = 1; there(old) && i < 50; i++) { old = to + ".OLD" + std::to_string(i); remove(old.c_str()); }
         if(rename(to.c_str(), old.c_str()) != 0) { err = "can't replace " + to; return false; }
      }
      FILE *o = fopen(to.c_str(), "wb");
      bool ok = o && fwrite(d.data(), 1, d.size(), o) == d.size();
      if(o) ok = fclose(o) == 0 && ok;
      if(!ok) { err = "can't write " + to; return false; }
   }
   return true;
}
