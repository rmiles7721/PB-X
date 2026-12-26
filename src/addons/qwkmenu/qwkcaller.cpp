/*
 * qwkcaller.cpp - a caller's QWK packets: made and taken through PbxHost, so the
 * QWKMENU add-on (menu function 98) and pbxftp use the same code
 *
 * With the caller's setting "qwke" (menu function 94) the packet has QWKE's lines
 * for names and subjects longer than 25 characters and TOREADER.EXT; REP
 * packets with them are always taken.  Conference numbers are the area numbers.
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>
#include "qwkcaller.hpp"
#include "miniz.h"

typedef std::string S;
static const PbxHost *H;
static S trim(S s)
{
   while(!s.empty() && strchr(" \t\r\n", s.back())) s.pop_back();
   size_t k = s.find_first_not_of(" \t");
   return k == S::npos ? S() : s.substr(k);
}
static S lower(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static bool yes(const S& v, bool def) { return v.empty() ? def : strchr("YyTt1", v[0]) != nullptr; }
static void note(const S& s) { if(H->log) H->log(s.c_str()); }
static void say(const char *fmt, unsigned long n) { char b[200]; snprintf(b, sizeof b, fmt, n); note(S("QWK: ") + b); }
#ifdef _WIN32
#  define strncasecmp _strnicmp
#endif
#define QWK_CP437(x) (x)
#define QWK_NO_BOARD
#include "../../qwk/qwkpack.hpp"

static S config(const char *w) { char b[200]; H->config(w, b, sizeof b); return b; }
static S caller(const char *w) { char b[200]; H->user_text(w, b, sizeof b); return b; }
static long number(const char *w) { long v = 0; H->user_get(w, &v); return v; }

/* a number as the .NDX files have it: Microsoft Basic's 4-byte float */
static S
msbin(long v)
{
   S r(4, '\0');
   if(v <= 0) return r;
   int e;
   double m = frexp(double(v), &e);                          /* v = m * 2^e, m = 0.5 .. 1 */
   uint32_t f = uint32_t(ldexp(m, 24)) & 0x7FFFFF;
   r[0] = char(f & 255); r[1] = char(f >> 8 & 255); r[2] = char(f >> 16 & 127); r[3] = char(e + 128);
   return r;
}

/* the new messages of the caller as the packet zip (a host path); 1 made, 0 nothing
   new, -1 it can't be made.  each: called for every area that has some */
int
qwk_make(const PbxHost *h, const S& zip, PbxQwkMade& made, const std::function<void(const S&, long)>& each)
{
   H = h;
   made = PbxQwkMade();
   bool qwke = number("qwke") != 0;
   S me = lower(caller("name")), alias = lower(caller("alias"));
   S id = config("qwkid"), dat = pad("Produced by Qmail...Copyright (c) 1987 by Sparkware.  All rights reserved.", 128);
   S personal, areas, ext;
   std::map<int, S> ndx;
   std::map<int, long>& upto = made.upto;
   long &total = made.total, &mine = made.mine;
   long maxAll = number("qwkmax") > 0 ? number("qwkmax") : 5000, maxArea = number("qwkareamax") > 0 ? number("qwkareamax") : 1000;
   int nareas = 0;
   for(int a = 1; a <= H->area_count(); a++)
   {
      PbxArea ma; ma.size = sizeof ma;
      if(H->area_get(a, &ma) || !ma.can_read) continue;
      S nm = ma.name;
      areas += std::to_string(a) + "\r\n" + (qwke ? nm : nm.substr(0, 13)) + "\r\n";
      nareas++;
      if(qwke) ext += "AREA " + std::to_string(a) + (ma.selected ? " a" : " ") + (ma.can_write ? "" : "R") + "\r\n";
      if(!ma.selected || total >= maxAll) continue;
      long here = 0;
      for(long n = ma.last_read + 1; n <= ma.high && here < maxArea && total < maxAll; n++)
      {
         PbxMsg m; m.size = sizeof m;
         if(H->msg_read(a, n, &m)) continue;
         QMsg q;
         q.conf = a; q.priv = m.is_private != 0;
         q.to = m.to; q.from = m.from; q.subj = m.subject;
         memset(&q.when, 0, sizeof q.when);
         q.when.tm_year = m.year - 1900; q.when.tm_mon = m.month - 1; q.when.tm_mday = m.day; q.when.tm_hour = m.hour; q.when.tm_min = m.minute;
         for(const char *p = m.text; *p; )
         {
            const char *e = strstr(p, "\r\n");
            q.text.push_back(e ? S(p, size_t(e - p)) : S(p));
            if(!e) break;
            p = e + 2;
         }
         while(!q.text.empty() && trim(q.text.back()).empty()) q.text.pop_back();
         if(!qwke) { q.to = q.to.substr(0, 25); q.from = q.from.substr(0, 25); q.subj = q.subj.substr(0, 25); }
         S rec = msbin(long(dat.size() / 128 + 1)) + char(a & 255);
         ndx[a] += rec;
         S to = lower(trim(m.to));
         if(to == me || (!alias.empty() && to == alias)) { personal += rec; mine++; }
         total++; here++;
         dat += packMsg(q, n, total, false);
         upto[a] = n;
      }
      if(here < maxArea && total < maxAll && ma.high > ma.last_read && upto.count(a)) upto[a] = ma.high;
      if(here && each) each(nm, here);
   }
   if(!total) return 0;

   time_t t = time(nullptr);
   char d[40];
   strftime(d, sizeof d, "%m-%d-%Y,%H:%M:%S", localtime(&t));
   S up = caller("name");
   for(char& c : up) c = char(toupper((unsigned char)c));
   S control = config("bbsname") + "\r\n" + config("location") + "\r\n000-000-0000\r\n" + config("sysop") + ", Sysop\r\n00000," + id + "\r\n" + d +
               "\r\n" + up + "\r\n\r\n0\r\n" + std::to_string(total) + "\r\n" + std::to_string(nareas - 1) + "\r\n" + areas + "HELLO\r\nNEWS\r\nGOODBYE\r\n";
   remove(zip.c_str());
   bool ok = true;
   auto add = [&](const S& name, const S& data) {
      if(ok) ok = mz_zip_add_mem_to_archive_file_in_place(zip.c_str(), name.c_str(), data.data(), data.size(), nullptr, 0, 6) != 0;
   };
   add("CONTROL.DAT", control);
   add("MESSAGES.DAT", dat);
   for(auto& x : ndx) { char n[24]; snprintf(n, sizeof n, "%03d.NDX", x.first); add(n, x.second); }
   if(!personal.empty()) add("PERSONAL.NDX", personal);
   add("DOOR.ID", "DOOR = PB-X\r\nVERSION = " + config("version") + "\r\nSYSTEM = PB-X\r\nMIXEDCASE = YES\r\n");
   if(qwke) add("TOREADER.EXT", "ALIAS " + caller("alias") + "\r\n" + ext);
   if(!ok) { note("QWK: can't make " + zip); return -1; }
   note("QWK packet: " + std::to_string(total) + " messages" + (qwke ? " (QWKE)" : ""));
   return 1;
}

/* the packet arrived: its messages count as read */
void
qwk_mark(const PbxHost *h, const PbxQwkMade& made)
{
   for(auto& x : made.upto)
   {
      PbxArea a; a.size = sizeof a;
      if(!h->area_get(x.first, &a) && a.last_read < x.second) h->set_last_read(x.first, x.second);
   }
}

/* one message of a reply packet; false: no access, no such area */
static bool
post(const QMsg& q)
{
   PbxArea a; a.size = sizeof a;
   if(H->area_get(q.conf, &a) || !a.can_write || a.kind == 1) return false;
   PbxMsg m;
   memset(&m, 0, sizeof m);
   m.size = sizeof m; m.area = q.conf; m.is_private = q.priv;
   strncpy(m.to, q.to.empty() ? "All" : q.to.c_str(), sizeof m.to - 1);
   strncpy(m.subject, q.subj.c_str(), sizeof m.subject - 1);
   S text;
   for(const S& l : q.text) text += l + "\r\n";
   m.text = text.c_str();
   return H->msg_post(&m) > 0;
}

/* a reply packet (a host path): 1 taken, 0 not a packet, -1 for another board */
int
qwk_take(const PbxHost *h, const S& file, long& posted, long& refused)
{
   H = h;
   mz_zip_archive z;
   memset(&z, 0, sizeof z);
   if(!mz_zip_reader_init_file(&z, file.c_str(), 0)) return 0;
   S dat, headers;
   for(unsigned i = 0; i < mz_zip_reader_get_num_files(&z); i++)
   {
      mz_zip_archive_file_stat st;
      if(!mz_zip_reader_file_stat(&z, i, &st) || st.m_is_directory || st.m_uncomp_size > 20000000) continue;
      S f = lower(st.m_filename);
      size_t dot = f.rfind('.');
      bool msg = dot != S::npos && f.substr(dot) == ".msg", hd = f == "headers.dat";
      if(!msg && !hd) continue;
      size_t len = 0;
      if(void *p = mz_zip_reader_extract_to_heap(&z, i, &len, 0)) { (msg ? dat : headers).assign((char *)p, len); mz_free(p); }
   }
   mz_zip_reader_end(&z);
   if(dat.size() < 256) return 0;
   if(lower(trim(field(dat, 0, 8))) != lower(config("qwkid"))) { note("QWK: " + file + " is a reply packet for another board"); return -1; }
   for(const QMsg& q : unpack(dat, headers, true)) (post(q) ? posted : refused)++;
   note("QWK replies: " + std::to_string(posted) + " posted, " + std::to_string(refused) + " refused");
   return 1;
}
