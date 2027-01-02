/*
 * pbx_listed.cpp - PB-X: the day each file came into the list of its area (pbx_listed.hpp)
 *
 * DATA\LISTED\<16 hex digits of the list's path>.TXT:
 *   PBX-LISTED 1 <size of the list> <its time>      as it was when it was read last, or "new" until the first time is done
 *   C:\PB\FILES\FILES.BBS                            the list
 *   20270102 NAME.ZIP                                one line a file; lines are only added, the last one of a name counts
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "pbx_listed.hpp"
#include "pbx_platform.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <vector>
#include <sys/stat.h>

void split_line(char *s, String& fname, Date& date, long& size, int& counter, String& desc, FileArea& fa);

namespace
{
typedef std::string S;
const size_t HEAD = 64;                     /* the first line, with its CR LF: written over in place */
const long LOCK_AT = 0x7FFFFF00L;           /* outside the text, so that reading it is never stopped */

S host(const S& dos)
{
   char b[1024];
   pbx_host_path(dos.c_str(), b, sizeof b);
#ifndef _WIN32
   pbx_resolve_case(b, sizeof b);
#endif
   return b;
}

/* the DATA directory when the board has one (pbx_set_data_dir), the system directory of an old board that hasn't */
S recordDir() { return S((char *)syspath) + (pbx_data_dir() ? "DATA\\LISTED" : "LISTED"); }

S recordPath(FileArea& fa)
{
   unsigned long long h = 14695981039346656037ULL;
   for(const char *p = fa.listpath; *p; p++) { h ^= (unsigned char)toupper((unsigned char)(*p == '/' ? '\\' : *p)); h *= 1099511628211ULL; }
   char n[40];
   snprintf(n, sizeof n, "\\%016llX.TXT", h);
   return recordDir() + n;
}

bool readAll(FILE *f, S& t)
{
   char b[65536];
   size_t n;
   t.clear();
   rewind(f);
   while((n = fread(b, 1, sizeof b, f)) > 0) t.append(b, n);
   return !ferror(f);
}

S head(const char *what)
{
   char b[HEAD + 1];
   snprintf(b, sizeof b, "%-*s\r\n", int(HEAD - 2), (S("PBX-LISTED 1 ") + what).c_str());
   return b;
}

/* the record, open and locked */
struct Record
{
   FILE *f = nullptr;
   S text;
   bool isNew = true;                       /* the first look at this list isn't done */
   S stamp;

   ~Record() { if(f) { pbx_unlock(fileno(f), LOCK_AT, 1); fclose(f); } }

   bool open(FileArea& fa, S& why)
   {
      pbx_mkdir(recordDir().c_str());
      const S p = host(recordPath(fa));
      FILE *c = fopen(p.c_str(), "ab");     /* makes it */
      if(c) fclose(c);
      f = c ? fopen(p.c_str(), "r+b") : nullptr;
      if(!f) { why = "can't write " + p + ": " + strerror(errno); return false; }
      int tries = 0;
      while(pbx_lock(fileno(f), LOCK_AT, 1) != 0)
      {
         if(++tries > 100) { why = p + " is in use"; fclose(f); f = nullptr; return false; }
         pbx_delay(50);
      }
      if(!readAll(f, text)) { why = "can't read " + p; return false; }
      if(text.size() < HEAD || text.compare(0, 13, "PBX-LISTED 1 "))
      {
         if(text.size() >= HEAD) { why = p + " is not a record of PB-X"; return false; }
         text = head("new") + (char *)fa.listpath + "\r\n";
         rewind(f);
         if(fwrite(text.data(), 1, text.size(), f) != text.size() || fflush(f)) { why = "can't write " + p; return false; }
      }
      stamp = text.substr(13, HEAD - 15);
      while(!stamp.empty() && stamp.back() == ' ') stamp.pop_back();
      isNew = stamp == "new";
      return true;
   }

   void days(PbxListedDays& d) const
   {
      size_t i = text.find('\n', HEAD);
      while(i != S::npos && ++i < text.size())
      {
         size_t e = text.find('\n', i);
         if(e == S::npos) break;            /* not written to the end */
         S l = text.substr(i, e - i);
         if(!l.empty() && l.back() == '\r') l.pop_back();
         if(l.size() > 9 && l[8] == ' ') d[pbx_listed_key(l.c_str() + 9)] = atoi(l.substr(0, 8).c_str());
         i = e;
      }
   }

   bool add(const S& lines, S& why)
   {
      if(lines.empty()) return true;
      S t = (text.empty() || text.back() == '\n' ? "" : "\r\n") + lines;
      fseek(f, 0, SEEK_END);
      if(fwrite(t.data(), 1, t.size(), f) != t.size() || fflush(f)) { why = "can't write in DATA\\LISTED"; return false; }
      return true;
   }

   bool done(const S& st, S& why)
   {
      const S h = head(st.c_str());
      rewind(f);
      if(fwrite(h.data(), 1, h.size(), f) != h.size() || fflush(f)) { why = "can't write in DATA\\LISTED"; return false; }
      return true;
   }
};

S dayLine(int day, const S& name) { char b[12]; snprintf(b, sizeof b, "%08d ", day); return b + name + "\r\n"; }
}

std::string pbx_listed_key(const char *name)
{
   S k = name;
   for(char& c : k) if(c >= 'a' && c <= 'z') c -= 'a' - 'A';
   return k;
}

int pbx_day(const Date& d) { Date x = d; return x.ok() ? x.year() * 10000 + x.month() * 100 + x.day() : 0; }

bool pbx_listed(FileArea& fa, PbxListedDays& days, S& why, int *fresh)
{
   days.clear();
   why.clear();
   if(fresh) *fresh = 0;
   struct stat st;
   const S list = host((char *)fa.listpath);
   const bool there = stat(list.c_str(), &st) == 0;
   if(!there)
   {
      S dir = (char *)fa.filepath;
      while(dir.size() > 3 && dir.back() == '\\') dir.pop_back();
      struct stat sd;
      if(stat(host(dir).c_str(), &sd)) { why = "no folder " + dir; return false; }        /* a drive that is off: its files aren't new when it is back */
   }
   Record r;
   const bool kept = r.open(fa, why);
   if(r.f) r.days(days);
   char now[48] = "none";
   if(there) snprintf(now, sizeof now, "%lld %lld", (long long)st.st_size, (long long)st.st_mtime);
   if(kept && r.stamp == now) return true;
   if(!there)
   {
      if(!kept) return false;
      return !r.isNew || r.done(now, why);      /* an empty area: what comes is new.  A list that is gone: nothing changes */
   }
   S t;
   FILE *f = fopen(list.c_str(), "rb");
   if(!f || !readAll(f, t)) { if(f) fclose(f); why = "can't read " + list; return false; }
   fclose(f);
   t = t.substr(0, t.find('\x1a'));
   Date today(TODAY), latest(TODAY);
   latest++;
   S more;
   for(size_t i = 0, e; i < t.size(); i = e + 1)
   {
      e = t.find('\n', i);
      if(e == S::npos) e = t.size();
      S l = t.substr(i, e - i);
      while(!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
      if(l.empty() || (unsigned char)l[0] <= ' ' || strchr("-;*+|!", l[0])) continue;
      const size_t n = l[0] == '"' ? l.find('"', 1) : l.find_first_of(" \t");
      const S name = l[0] == '"' ? l.substr(1, n == S::npos ? n : n - 1) : l.substr(0, n), key = pbx_listed_key(name.c_str());
      if(name.empty() || days.count(key)) continue;
      int day = pbx_day(today);
      if(!kept) { days[key] = day; continue; }
      if(r.isNew)
      {
         std::vector<char> b(l.begin(), l.end());
         b.push_back(0);
         String fn, desc;
         Date d;
         long size;
         int counter;
         split_line(b.data(), fn, d, size, counter, desc, fa);
         day = pbx_day(d);
         if(day > pbx_day(latest)) day = 0;                       /* a date in the future is a wrong one */
      }
      else if(fresh) ++*fresh;
      days[key] = day;
      more += dayLine(day, name);
   }
   return kept && r.add(more, why) && r.done(now, why);
}

bool pbx_listed_again(FileArea& fa, const char *name, S& why)
{
   Record r;
   if(!r.open(fa, why)) return false;
   return r.add(dayLine(pbx_day(Date(TODAY)), name), why);
}
