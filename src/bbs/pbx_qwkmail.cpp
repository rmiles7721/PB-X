/*
 * pbx_qwkmail.cpp - PB-X: QWK mail packets for callers (menu function 98):
 *
 *   98 download    the new messages of the caller's areas (the combined /
 *                  new scan selection) as <BBSID>.QWK
 *   98 upload      a reply packet, <BBSID>.REP
 *
 * With the caller's setting "qwke" (function 94) the packet has QWKE's lines
 * for names and subjects longer than 25 characters and TOREADER.EXT; REP
 * packets with them are always taken.  Conference numbers are the area numbers.
 * QWK.PEX, ProBoard's own, stays as it is.
 */
#define Use_MsgBase
#define _FILE_OFFSET_BITS 64
#include "pbx_version.h"
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <ctime>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_platform.h"
#include "pbx_msgc.hpp"
#include "pbx_callerset.hpp"
#include "pbx_qwkpacket.hpp"
#include "miniz.h"

typedef std::string S;
static S trim(S s)
{
   while(!s.empty() && strchr(" \t\r\n", s.back())) s.pop_back();
   size_t k = s.find_first_not_of(" \t");
   return k == S::npos ? S() : s.substr(k);
}
static S lower(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static bool yes(const S& v, bool def) { return v.empty() ? def : strchr("YyTt1", v[0]) != nullptr; }
static void say(const char *fmt, unsigned long n) { LOG(1, (char *)fmt, n); }
#ifdef _WIN32
#  define strncasecmp _strnicmp
#endif
#define QWK_CP437(x) (x)
#include "../qwk/qwkpack.hpp"

S
pbx_qwk_id()
{
   S s;
   for(char c : S(cfg.QWKid)) if(isalnum((unsigned char)c)) s += char(toupper((unsigned char)c));
   if(s.empty()) for(char c : S(cfg.bbsname)) if(isalnum((unsigned char)c) && s.size() < 8) s += char(toupper((unsigned char)c));
   return s.empty() ? "PBXBBS" : s.substr(0, 8);
}

/* the node's own folder for packets, emptied; dos = as ProBoard names it */
static bool
work_dir(S& dos, S& host)
{
   dos = S(syspath) + "NODE" + std::to_string(node_number) + "\\QWK\\";
   char h[1024];
   pbx_host_path(dos.c_str(), h, sizeof h);
   host = h;
   for(size_t i = 3; i < host.size(); i++) if(host[i] == '/' || host[i] == '\\') pbx_mkdir(host.substr(0, i).c_str());
   std::vector<S> old;
   { DirScan d((char *)(dos + "*.*").c_str()); for(; int(d); d++) old.push_back((char *)d.name()); }
   for(auto& n : old) unlink((char *)(host + n).c_str());
   return !host.empty();
}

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

static bool
to_caller(const S& to)
{
   return !stricmp(to.c_str(), user.name) || (user.alias[0] && !stricmp(to.c_str(), user.alias));
}

/* the new messages of `user` as the packet zip (a host path); 1 made, 0 nothing
   new, -1 it can't be made.  each: called for every area that has some */
int
pbx_qwk_make(const S& zip, PbxQwkMade& made, const std::function<void(const S&, long)>& each)
{
   made = PbxQwkMade();
   bool qwke = pbx_caller_set(PBX_SET_QWKE);
   S id = pbx_qwk_id(), dat = pad("Produced by Qmail...Copyright (c) 1987 by Sparkware.  All rights reserved.", 128);
   S personal, areas, ext;
   std::map<int, S> ndx;
   std::map<int, long>& upto = made.upto;
   long &total = made.total, &mine = made.mine;
   long maxAll = user.qwkMaxMsgs ? user.qwkMaxMsgs : 5000, maxArea = user.qwkMaxMsgsPerArea ? user.qwkMaxMsgsPerArea : 1000;
   int nareas = 0;
   for(int a = 1; a <= MsgArea::highAreaNum(); a++)
   {
      MsgArea ma;
      if(!ma.read(a) || !ma.name[0] || !pbx_mc_can_read(ma)) continue;
      S nm = trim(ma.name);
      areas += std::to_string(a) + "\r\n" + (qwke ? nm : nm.substr(0, 13)) + "\r\n";
      nareas++;
      bool sel = user.combinedBoards.connected(a) || pbx_mc_mandatory(ma);
      if(qwke) ext += "AREA " + std::to_string(a) + (sel ? " a" : " ") + (pbx_mc_can_write(ma) ? "" : "R") + "\r\n";
      if(!sel || total >= maxAll) continue;
      long last = ma.lastRead(user_recnr), high = ma.highMsg(), here = 0;
      for(long n = last + 1; n <= high && here < maxArea && total < maxAll; n++)
      {
         Message m;
         if(!m.read(n, a) || m.num != n) continue;
         if((m.attr & MSGATTR_DELETED) || !m.readAccess()) continue;
         QMsg q;
         readStored(m, q);
         q.conf = a;
         q.priv = (m.attr & MSGATTR_PRIVATE) != 0;
         if(!qwke) { q.to = q.to.substr(0, 25); q.from = q.from.substr(0, 25); q.subj = q.subj.substr(0, 25); }
         S rec = msbin(long(dat.size() / 128 + 1)) + char(a & 255);
         ndx[a] += rec;
         if(to_caller(trim(m.to))) { personal += rec; mine++; }
         total++; here++;
         dat += packMsg(q, n, total, false);
         upto[a] = n;
      }
      if(here < maxArea && total < maxAll && high > last && upto.count(a)) upto[a] = high;
      if(here && each) each(nm, here);
   }
   if(!total) return 0;

   time_t t = time(nullptr);
   char d[40];
   strftime(d, sizeof d, "%m-%d-%Y,%H:%M:%S", localtime(&t));
   S up = user.name;
   for(char& c : up) c = char(toupper((unsigned char)c));
   S control = trim(cfg.bbsname) + "\r\n" + trim(cfg.location) + "\r\n000-000-0000\r\n" + trim(cfg.sysopname) + ", Sysop\r\n00000," + id + "\r\n" + d +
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
   add("DOOR.ID", "DOOR = PB-X\r\nVERSION = " PBX_VERSION "\r\nSYSTEM = PB-X\r\nMIXEDCASE = YES\r\n");
   if(qwke) add("TOREADER.EXT", "ALIAS " + S(user.alias) + "\r\n" + ext);
   if(!ok) { LOG("QWK: can't make %s", zip.c_str()); return -1; }
   LOG(1, "QWK packet: %ld messages%s", total, qwke ? " (QWKE)" : "");
   return 1;
}

/* the packet arrived: its messages count as read */
void
pbx_qwk_mark(const PbxQwkMade& made)
{
   for(auto& x : made.upto) { MsgArea ma; if(ma.read(x.first) && ma.lastRead(user_recnr) < x.second) ma.setLastRead(user_recnr, x.second); }
}

static void
qwk_download()
{
   S dos, host, id = pbx_qwk_id();
   work_dir(dos, host);
   S zip = host + id + ".QWK";
   PbxQwkMade made;
   io << "\r\n";
   int r = pbx_qwk_make(zip, made, [](const S& nm, long here) { pbx_say((char *)S_QWK_SCAN, { nm, std::to_string(here) }); io.flush(); });
   if(!r) { io << S_QWK_NOTHING << S_PRESS_ENTER_TO_CONTINUE; return; }
   if(r < 0) return;
   pbx_say((char *)S_QWK_READY, { std::to_string(made.total), std::to_string(made.mine), id + ".QWK" });
   download((char *)("/F=" + dos + id + ".QWK /T /I /N /D").c_str());
   io << S_QWK_SET_READ;
   if(io.ask(1)) pbx_qwk_mark(made);
   unlink((char *)zip.c_str());
}

/* one message of a reply packet; false: no access, no such area */
static bool
post(const QMsg& q)
{
   MsgArea ma;
   if(q.conf < 1 || !ma.read(q.conf) || !ma.name[0] || !pbx_mc_can_write(ma) || ma.msgKind == MSG_NET) return false;
   Message msg(q.conf);
   strncpy(msg.from, ma.flags == 3 && user.alias[0] ? user.alias : user.name, sizeof msg.from - 1);
   strncpy(msg.to, q.to.empty() ? "All" : q.to.c_str(), sizeof msg.to - 1);
   strncpy(msg.subj, q.subj.c_str(), sizeof msg.subj - 1);
   if(ma.msgType == MSG_PVT || (ma.msgType == MSG_BOTH && q.priv)) msg.attr |= MSGATTR_PRIVATE;
   unlink("MSGTMP");
   FILE *f = fopen("MSGTMP", "wb");
   if(!f) return false;
   for(const S& l : q.text) fprintf(f, "%s\r\n", l.c_str());
   fclose(f);
   msg.postDate.today();
   msg.postTime.now();
   long nr = msg.add();
   unlink("MSGTMP");
   if(nr < 1) return false;
   user.msgsPosted++;
   return true;
}

/* a reply packet (a host path): 1 taken, 0 not a packet, -1 for another board */
int
pbx_qwk_take(const S& file, long& posted, long& refused)
{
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
   if(stricmp(trim(field(dat, 0, 8)).c_str(), pbx_qwk_id().c_str())) { LOG(1, "QWK: %s is a reply packet for another board", file.c_str()); return -1; }
   for(const QMsg& q : unpack(dat, headers, true)) (post(q) ? posted : refused)++;
   LOG(1, "QWK replies: %ld posted, %ld refused", posted, refused);
   return 1;
}

static void
qwk_upload()
{
   S dos, host, id = pbx_qwk_id();
   work_dir(dos, host);
   upload((char *)(dos + " /D /N").c_str());
   std::vector<S> got;
   { DirScan d((char *)(dos + "*.*").c_str()); for(; int(d); d++) got.push_back((char *)d.name()); }
   long posted = 0, refused = 0;
   bool any = false;
   for(auto& n : got) if(pbx_qwk_take(host + n, posted, refused) > 0) any = true;
   for(auto& n : got) unlink((char *)(host + n).c_str());
   if(!any) { pbx_say((char *)S_QWK_NO_REP, { id }); return; }
   pbx_say((char *)S_QWK_POSTED, { std::to_string(posted), std::to_string(refused) });
}

void
pbx_qwk_mail(char *data)
{
   S d = lower(trim(data ? data : ""));
   if(d.compare(0, 6, "upload") == 0) qwk_upload();
   else if(d.empty() || d.compare(0, 8, "download") == 0) qwk_download();
   else LOG("Function 98: \"%.40s\" is not download or upload", d.c_str());
}
