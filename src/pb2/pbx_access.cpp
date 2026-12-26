/*
 * pbx_access.cpp - PB-X: IP and country allow/deny lists (see pbx_access.hpp)
 */
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include "pbx_access.hpp"
#include "pbx_settings.hpp"

static std::string trim(const std::string& s)
{
   size_t a = 0, b = s.size();
   while(a < b && isspace((unsigned char)s[a])) a++;
   while(b > a && isspace((unsigned char)s[b-1])) b--;
   return s.substr(a, b - a);
}

static std::string upper(std::string s)
{
   for(char& c : s) c = char(toupper((unsigned char)c));
   return s;
}

/* open a file whatever the case of its name (Linux) */
static FILE *openAnyCase(const std::string& dir, const char *name, const char *mode)
{
   std::string n = name;
   FILE *f = fopen((dir + n).c_str(), mode);
   if(!f) { std::string l = n; for(char& c : l) c = char(tolower((unsigned char)c)); f = fopen((dir + l).c_str(), mode); }
   if(!f) f = fopen((dir + upper(n)).c_str(), mode);
   return f;
}

static bool glob(const char *p, const char *s)
{
   for(; *p; p++, s++)
   {
      if(*p == '*')
      {
         while(p[1] == '*') p++;
         if(!p[1]) return true;
         for(; *s; s++) if(glob(p + 1, s)) return true;
         return false;
      }
      if(!*s) return false;
      if(*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*s)) return false;
   }
   return !*s;
}

/* ------------------------------------------------------------------ */

bool
PbxAccess::parseIp(const std::string& ipIn, uint8_t out[16], bool& v6)
{
   std::string ip = ipIn;
   memset(out, 0, 16);
   if(ip.compare(0, 7, "::ffff:") == 0 && ip.find('.') != std::string::npos) ip = ip.substr(7);

   if(ip.find(':') == std::string::npos)                 /* IPv4 */
   {
      v6 = false;
      int part = 0; unsigned v = 0; bool digit = false;
      for(size_t i = 0; i <= ip.size(); i++)
      {
         char c = i < ip.size() ? ip[i] : '.';
         if(c >= '0' && c <= '9') { v = v*10 + unsigned(c - '0'); digit = true; if(v > 255) return false; }
         else if(c == '.') { if(!digit || part > 3) return false; out[part++] = uint8_t(v); v = 0; digit = false; }
         else return false;
      }
      return part == 4;
   }

   v6 = true;
   uint16_t g[8] = {0};
   int before = 0, after = 0; uint16_t aft[8];
   size_t dbl = ip.find("::");
   auto parseGroups = [](const std::string& s, uint16_t *to, int& n) -> bool
   {
      n = 0;
      if(s.empty()) return true;
      size_t i = 0;
      while(i <= s.size())
      {
         size_t j = s.find(':', i); if(j == std::string::npos) j = s.size();
         std::string t = s.substr(i, j - i);
         if(t.empty() || t.size() > 4 || n >= 8) return false;
         unsigned v = 0;
         for(char c : t) { if(!isxdigit((unsigned char)c)) return false; v = v*16 + unsigned(isdigit((unsigned char)c) ? c-'0' : (tolower((unsigned char)c)-'a'+10)); }
         to[n++] = uint16_t(v);
         i = j + 1;
         if(j == s.size()) break;
      }
      return true;
   };
   if(dbl == std::string::npos)
   {
      if(!parseGroups(ip, g, before) || before != 8) return false;
   }
   else
   {
      if(!parseGroups(ip.substr(0, dbl), g, before)) return false;
      if(!parseGroups(ip.substr(dbl + 2), aft, after)) return false;
      if(before + after > 7) return false;
      for(int i = 0; i < after; i++) g[8 - after + i] = aft[i];
   }
   for(int i = 0; i < 8; i++) { out[2*i] = uint8_t(g[i] >> 8); out[2*i+1] = uint8_t(g[i]); }
   return true;
}

bool
PbxAccess::parseRule(const std::string& text, Rule& r)
{
   std::string t = text;
   int bits = -1;
   size_t slash = t.find('/');
   if(slash != std::string::npos) { bits = atoi(t.c_str() + slash + 1); t = t.substr(0, slash); }
   if(!parseIp(t, r.addr, r.v6)) return false;
   int max = r.v6 ? 128 : 32;
   r.bits = (bits < 0 || bits > max) ? max : bits;
   return true;
}

bool
PbxAccess::matches(const std::vector<Rule>& rules, const uint8_t a[16], bool v6)
{
   for(const Rule& r : rules)
   {
      if(r.v6 != v6) continue;
      int full = r.bits / 8, rest = r.bits % 8;
      if(memcmp(r.addr, a, size_t(full))) continue;
      if(rest && ((r.addr[full] ^ a[full]) & (0xFF << (8 - rest)) & 0xFF)) continue;
      return true;
   }
   return false;
}

static void readList(FILE *f, std::vector<std::string>& lines)
{
   char buf[512];
   while(fgets(buf, sizeof buf, f))
   {
      std::string l = buf;
      size_t sc = l.find(';'); if(sc != std::string::npos) l = l.substr(0, sc);
      size_t sp = l.find_first_of(" \t\r\n"); if(sp != std::string::npos) l = l.substr(0, sp);
      l = trim(l);
      if(!l.empty()) lines.push_back(l);
   }
}

/* ------------------------------------------------------------------ */

static uint32_t le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }

void
PbxAccess::load(const std::string& dir, const PbxSettings& s)
{
   allow.clear(); deny.clear(); blockedCountries.clear(); onlyCountries.clear();
   allowPat.clear(); denyPat.clear();
   if(db) { fclose(db); db = nullptr; }

   const char *files[2] = { "ALLOWLIST.TXT", "DENYLIST.TXT" };
   for(int k = 0; k < 2; k++)
   {
      FILE *f = openAnyCase(dir, files[k], "rt");
      if(!f) continue;
      std::vector<std::string> lines;
      readList(f, lines);
      fclose(f);
      for(const std::string& l : lines)
      {
         if(l.find_first_of("*?") != std::string::npos) { (k ? denyPat : allowPat).push_back(l); continue; }
         Rule r;
         if(parseRule(l, r)) (k ? deny : allow).push_back(r);
      }
   }

   /* countries */
   db = openAnyCase(dir, "IPLOCATION.BIN", "rb");
   if(db)
   {
      uint8_t h[29];
      if(fread(h, 1, sizeof h, db) == sizeof h)
      {
         columns = h[1];
         v4count = le32(h + 5);  v4base = le32(h + 9);
         v6count = le32(h + 13); v6base = le32(h + 17);
      }
      if(columns < 2) { fclose(db); db = nullptr; }
   }

   FILE *f = openAnyCase(dir, "IPLOCATION.TXT", "rt");
   if(f)
   {
      char buf[256];
      while(fgets(buf, sizeof buf, f))
      {
         if(buf[0] != 'B' && buf[0] != 'b') continue;
         char code[8];
         if(sscanf(buf + 1, " %7s", code) == 1 && strlen(code) == 2) blockedCountries.push_back(upper(code));
      }
      fclose(f);
   }

   std::string only = upper(s.get("Access", "AllowCountries"));
   for(char& c : only) if(c == ',' || c == ';') c = ' ';
   for(size_t i = 0; i < only.size();)
   {
      while(i < only.size() && only[i] == ' ') i++;
      size_t j = only.find(' ', i); if(j == std::string::npos) j = only.size();
      if(j > i) onlyCountries.push_back(only.substr(i, j - i));
      i = j;
   }

   std::string cb = upper(s.get("Access", "CountryBlock"));
   countryBlock = db && (cb.empty() || cb[0] == 'Y' || cb == "ON" || cb == "1" || cb == "TRUE");
   blockedMessage = s.get("Access", "BlockedMessage");
}

std::string
PbxAccess::country(const std::string& ip) const
{
   if(!db) return "";
   uint8_t a[16]; bool v6;
   if(!parseIp(ip, a, v6)) return "";

   uint32_t rowSize, count, base;
   if(!v6) { rowSize = columns * 4; count = v4count; base = v4base; }
   else    { rowSize = 16 + (columns - 1) * 4; count = v6count; base = v6base; }
   if(!count || !base) return "";

   auto fromOf = [&](uint32_t row, uint8_t key[16], uint32_t *ptr) -> bool
   {
      uint8_t buf[24];
      if(fseek(db, long(base - 1 + row * rowSize), SEEK_SET)) return false;
      size_t need = v6 ? 20 : 8;
      if(fread(buf, 1, need, db) != need) return false;
      memset(key, 0, 16);
      if(!v6) { uint32_t v = le32(buf); key[0] = uint8_t(v >> 24); key[1] = uint8_t(v >> 16); key[2] = uint8_t(v >> 8); key[3] = uint8_t(v); if(ptr) *ptr = le32(buf + 4); }
      else    { for(int i = 0; i < 16; i++) key[i] = buf[15 - i]; if(ptr) *ptr = le32(buf + 16); }
      return true;
   };

   size_t len = v6 ? 16 : 4;
   uint32_t lo = 0, hi = count;
   while(lo <= hi)
   {
      uint32_t mid = (lo + hi) / 2;
      uint8_t from[16], to[16]; uint32_t ptr = 0;
      if(!fromOf(mid, from, &ptr) || !fromOf(mid + 1, to, nullptr)) return "";
      if(memcmp(a, from, len) >= 0 && memcmp(a, to, len) < 0)
      {
         uint8_t n = 0; char code[8] = {0};
         if(fseek(db, long(ptr), SEEK_SET) || fread(&n, 1, 1, db) != 1 || n > 7 || fread(code, 1, n, db) != n) return "";
         std::string c = code;
         return (c == "-") ? "" : c;
      }
      if(memcmp(a, from, len) < 0) { if(!mid) break; hi = mid - 1; }
      else lo = mid + 1;
   }
   return "";
}

bool
PbxAccess::check(const std::string& ip, std::string& why, std::string& cc) const
{
   cc.clear();
   uint8_t a[16]; bool v6 = false;
   bool ok = parseIp(ip, a, v6);
   std::string text = ip;
   if(text.compare(0, 7, "::ffff:") == 0 && text.find('.') != std::string::npos) text = text.substr(7);

   for(const std::string& p : allowPat) if(glob(p.c_str(), text.c_str())) { why = "allow list"; return true; }
   if(ok && matches(allow, a, v6)) { why = "allow list"; return true; }

   for(const std::string& p : denyPat) if(glob(p.c_str(), text.c_str())) { why = "deny list"; return false; }
   if(ok && matches(deny, a, v6)) { why = "deny list"; return false; }

   if(countryBlock)
   {
      cc = country(ip);
      if(!cc.empty())
      {
         for(const std::string& c : blockedCountries) if(c == cc) { why = "country " + cc + " blocked"; return false; }
         if(!onlyCountries.empty())
         {
            bool in = false;
            for(const std::string& c : onlyCountries) if(c == cc) in = true;
            if(!in) { why = "country " + cc + " not allowed"; return false; }
         }
      }
   }
   why.clear();
   return true;
}

PbxAccess::~PbxAccess()
{
   if(db) fclose(db);
}

bool
PbxAccess::inList(const std::string& listIn, const std::string& ip)
{
   std::string list = listIn;
   for(char& c : list) if(c == ',' || c == ';' || c == '\t') c = ' ';
   uint8_t a[16]; bool v6 = false;
   const bool ok = parseIp(ip, a, v6);
   for(size_t p = 0; p < list.size(); )
   {
      size_t e = list.find(' ', p); if(e == std::string::npos) e = list.size();
      std::string t = list.substr(p, e - p);
      p = e + 1;
      if(t.empty()) continue;
      if(t == ip) return true;
      Rule r;
      if(t.find_first_of("*?") != std::string::npos) { if(glob(t.c_str(), ip.c_str())) return true; }
      else if(ok && parseRule(t, r) && matches({ r }, a, v6)) return true;
   }
   return false;
}
