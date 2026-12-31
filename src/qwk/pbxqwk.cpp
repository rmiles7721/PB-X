/*
 * pbxqwk.cpp - PB-X: QWK networking (DOVE-Net and others)
 *
 *   [QWK Hub N]   a hub this board calls: its <HUBID>.QWK comes in, our
 *                 <HUBID>.REP goes out (FTP, or a directory)
 *   [QWK Node N]  a board that calls us: we leave <OURID>.QWK in its
 *                 directory and take its <OURID>.REP from there
 *
 * Packets: the QWK layout by Patrick Y. Lee (128 byte records, 0xE3 line
 * ends), with Synchronet's network lines (@VIA: @MSGID: @REPLY: @TZ:),
 * QWKE's To: From: Subject: lines for long fields, and HEADERS.DAT read when
 * a packet has it.  Settings and use: docs/QWK.md.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <sys/stat.h>

#define Use_MsgBase
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_dbglog.hpp"
#include "pbx_version.h"
#include "article.hpp"
#include "ftnarc.hpp"
#include "ftpclient.hpp"

#ifdef _WIN32
#  include <direct.h>
#  define getcwd _getcwd
#  define chdir _chdir
static const char SEP = '\\';
#else
#  include <unistd.h>
static const char SEP = '/';
#endif

typedef std::string S;
static S g_dir;                                   /* DATA\QWKNET\ */
static bool g_debug = false;
static FILE *g_log = nullptr;

static void say(const char *fmt, ...)
{
   char b[2048];
   va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
   printf("%s\n", b); fflush(stdout);
   pbx_logf(pbx_log_guess(b), "%s", b);
   if(g_log)
   {
      char t[32]; time_t now = time(nullptr);
      strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S ", localtime(&now));
      fprintf(g_log, "%s%s\n", t, b); fflush(g_log);
   }
}

class QuietConsole : public PbxConsole
{
public:
   void out(const S&) override {}
   void log(int level, const char *text) override { if(g_debug) printf("  [pb %d] %s\n", level, text); pbx_logf(PBXL_VERBOSE, "[pb %d] %s", level, text); }
};

static S upperS(S s) { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }
static bool yes(const S& v, bool def) { return v.empty() ? def : strchr("YyTt1", v[0]) != nullptr; }
static bool readFile(const S& p, S& o)
{
   FILE *f = fopen(p.c_str(), "rb");
   if(!f) return false;
   o.clear(); char b[65536]; size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0) o.append(b, n);
   fclose(f);
   return true;
}
static bool writeFile(const S& p, const S& d)
{
   FILE *f = fopen(p.c_str(), "wb");
   if(!f) return false;
   bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
   return fclose(f) == 0 && ok;
}
/* a packet name in either case */
static S findFile(const S& dir, const S& name)
{
   for(const S& n : ftn_list_dir(dir)) if(!strcasecmp(n.c_str(), name.c_str())) return dir + SEP + n;
   return "";
}
static uint32_t crc(const S& s)
{
   uint32_t c = 0xFFFFFFFFu;
   for(unsigned char ch : s) { c ^= ch; for(int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); }
   return ~c;
}

/* ---------------------------------------------------------- settings */
struct Area { int area = 0, conf = 0; S flags; bool flag(char c) const { return flags.find(c) != S::npos; } };
struct Link
{
   bool hub = false;                              /* true: we call it */
   int  num = 0;
   S    section, name, id, host, user, pass, remote, dir, tagline;
   std::vector<Area> areas;
   S key() const { return (hub ? "H" : "N") + std::to_string(num); }
   S title() const { return name.empty() ? id : name; }
};
static S g_ourId;

static std::vector<Link> loadLinks(const PbxSettings& st)
{
   std::vector<Link> v;
   for(int kind = 0; kind < 2; kind++)
      for(int n = 1; n <= 50; n++)
      {
         Link l;
         l.hub = kind == 0; l.num = n;
         l.section = S(l.hub ? "QWK Hub " : "QWK Node ") + std::to_string(n);
         const char *s = l.section.c_str();
         l.id = upperS(trim(st.get(s, "ID")));
         if(l.id.empty()) continue;
         if(!yes(st.get(s, "Enabled"), true)) continue;
         if(l.id.size() > 8 || l.id.find_first_of("\\/:.* ") != S::npos) { say("![%s] ID \"%s\" isn't a packet name (8 characters at most)", s, l.id.c_str()); continue; }
         l.name = st.get(s, "Name"); l.host = trim(st.get(s, "Host")); l.user = st.get(s, "User"); l.pass = st.get(s, "Password");
         l.remote = st.get(s, "RemoteDir"); l.dir = trim(st.get(s, "Directory")); l.tagline = st.get(s, "Tagline", st.get("QWK", "Tagline").c_str());
         while(l.dir.size() > 3 && (l.dir.back() == '\\' || l.dir.back() == '/')) l.dir.pop_back();
         if(l.user.empty()) l.user = g_ourId;
         for(const S& a : st.getAll(s, "Area"))
         {
            Area x; char fl[32] = "";
            if(sscanf(a.c_str(), "%d %d %31s", &x.area, &x.conf, fl) >= 2 && x.area > 0 && x.conf >= 0 && x.conf < 65536)
            { x.flags = lower(fl); l.areas.push_back(x); }
            else say("![%s] Area = %s: write <our area number> <their conference number>", s, a.c_str());
         }
         v.push_back(l);
      }
   return v;
}

/* ------------------------------------- pointers and what came from where */
struct Ptr { long exp = -1, pend = -1; };          /* pend: in a packet that isn't confirmed yet */
static std::map<S, Ptr> g_ptr;
static void loadPtrs()
{
   std::ifstream f(g_dir + "PBXQWK.PTR");
   S k; Ptr p;
   while(f >> k >> p.exp >> p.pend) g_ptr[k] = p;
}
static void savePtrs()
{
   S o;
   for(auto& kv : g_ptr) o += kv.first + " " + std::to_string(kv.second.exp) + " " + std::to_string(kv.second.pend) + "\n";
   S t = g_dir + "PBXQWK.PT$", d = g_dir + "PBXQWK.PTR";
   if(!writeFile(t, o)) { say("!can't write %s", t.c_str()); return; }
   remove(d.c_str());
   rename(t.c_str(), d.c_str());
}
struct Ids                                        /* one file an area: number, link, id, the boards it passed */
{
   S path;
   std::map<long, S> from, id, via;
   std::map<S, long> byId;
   void load(int area)
   {
      path = g_dir + "A" + std::to_string(area) + ".IDS";
      std::ifstream f(path); S l;
      while(std::getline(f, l))
      {
         size_t a = l.find('\t'), b = a == S::npos ? a : l.find('\t', a + 1);
         if(b == S::npos) continue;
         long n = atol(l.c_str());
         from[n] = l.substr(a + 1, b - a - 1); S i = l.substr(b + 1); size_t c = i.find('\t'); if(c != S::npos) { via[n] = i.substr(c + 1); i.resize(c); } id[n] = i; byId[i] = n;
      }
   }
   void add(long n, const S& link, const S& i, const S& v = "")
   {
      from[n] = link; id[n] = i; byId[i] = n; via[n] = v;
      if(FILE *f = fopen(path.c_str(), "ab")) { fprintf(f, "%ld\t%s\t%s\t%s\n", n, link.c_str(), i.c_str(), v.c_str()); fclose(f); }
   }
};
static std::map<int, Ids> g_ids;
static Ids& idsOf(int area) { auto it = g_ids.find(area); if(it == g_ids.end()) { it = g_ids.emplace(area, Ids()).first; it->second.load(area); } return it->second; }

/* ---------------------------------------------------------- messages */
#define QWK_CP437 utf8_to_cp437
#include "qwkpack.hpp"

static bool fromEcho(MsgArea& ma) { return ma.msgKind == MSG_ECHO || ma.msgKind == MSG_PVTECHO; }

static bool inPath(const S& via, const S& id)
{
   S v = "/" + upperS(via) + "/";
   return v.find("/" + upperS(id) + "/") != S::npos;
}

/* ------------------------------------------------------------ export */
/* the new messages for a link as MESSAGES.DAT / .MSG; the pointers' pend is set */
static S makeDat(const Link& l, bool all, bool nothing, int& count)
{
   S first = l.hub ? pad(l.id, 128) : pad("Produced by Qmail...Copyright (c) 1987 by Sparkware.  All rights reserved.", 128);
   S o;
   count = 0;
   for(const Area& a : l.areas)
   {
      MsgArea ma;
      if(!ma.read(a.area) || !ma.msgBase) { say("!area %d ([%s]) doesn't exist", a.area, l.section.c_str()); continue; }
      if(ma.msgKind == MSG_NET) { say("!area %d is a netmail area - skipped", a.area); continue; }
      Ptr& p = g_ptr[l.key() + ":" + std::to_string(a.area)];
      long high = ma.highMsg(), low = ma.lowMsg();
      if(all) p.exp = 0;
      if(nothing || p.exp < 0) { p.exp = p.pend = high; continue; }     /* first run: nothing old */
      if(p.exp > high) p.exp = high;                                     /* the area was renumbered */
      Ids& ids = idsOf(a.area);
      for(long n = std::max(low, p.exp + 1); n <= high; n++)
      {
         Message m;
         if(!m.read(n, a.area) || m.num != n) continue;
         if(m.testFlag(MSGATTR_DELETED) || m.testFlag(MSGATTR_PRIVATE)) continue;
         auto f = ids.from.find(n);
         bool qwk = f != ids.from.end() && f->second != "L", local = m.testFlag(MSGATTR_LOCAL);
         if(qwk && f->second == l.key()) continue;                       /* came from there */
         if(!qwk && !local && fromEcho(ma) && !a.flag('g')) continue;    /* from another kind of network */
         QMsg q;
         readStored(m, q);
         if(ids.via.count(n)) q.via = ids.via[n];
         if(inPath(q.via, l.id)) continue;                               /* it has been there */
         q.conf = a.conf;
         q.via = qwk ? (q.via.empty() ? g_ourId : g_ourId + "/" + q.via) : S();
         if(ids.id.count(n)) q.id = ids.id[n];
         else { q.id = "<" + std::to_string(n) + "." + std::to_string(a.area) + "." + std::to_string(long(mktime(&q.when))) + "@" + lower(g_ourId) + ">"; ids.add(n, "L", q.id); }
         if(m.prev > 0 && ids.id.count(m.prev)) q.reply = ids.id[m.prev];
         if(!qwk)
         {
            for(S& t : q.text) if(!t.compare(0, 4, "--- ")) t = "-+- " + t.substr(4);
            q.text.push_back("---");
            q.text.push_back(" \xFE PB-X \xFE " + (l.tagline.empty() ? trim(cfg.bbsname) : l.tagline));
         }
         count++;
         if(o.empty()) o = first;
         o += packMsg(q, n, count, l.hub);
      }
      p.pend = high;
   }
   return o;
}
static void confirmed(const Link& l)
{
   for(const Area& a : l.areas) { Ptr& p = g_ptr[l.key() + ":" + std::to_string(a.area)]; if(p.pend > p.exp) p.exp = p.pend; }
   savePtrs();
}

static bool zipOne(const S& zip, const S& name, const S& data)
{
   S t = g_dir + "PACK.TMP", err;
   bool ok = writeFile(t, data) && ftn_zip_add(zip, t, name, err);
   remove(t.c_str());
   if(!ok) say("!can't write %s: %s", zip.c_str(), err.c_str());
   return ok;
}
static S controlDat(const Link& l, int count)
{
   time_t t = time(nullptr); char d[40]; strftime(d, sizeof d, "%m-%d-%Y,%H:%M:%S", localtime(&t));
   S c = trim(cfg.bbsname) + "\r\n" + trim(cfg.location) + "\r\n000-000-0000\r\n" + trim(cfg.sysopname) + ", Sysop\r\n00000," + g_ourId + "\r\n" + d +
         "\r\n" + l.id + "\r\n\r\n0\r\n" + std::to_string(count) + "\r\n" + std::to_string(l.areas.empty() ? 0 : l.areas.size() - 1) + "\r\n";
   for(const Area& a : l.areas) { MsgArea ma; S n = ma.read(a.area) ? trim(ma.name) : S("?"); c += std::to_string(a.conf) + "\r\n" + n + "\r\n"; }
   return c + "HELLO\r\nNEWS\r\nGOODBYE\r\n";
}

/* ------------------------------------------------------------ import */
static int import(const Link& l, const S& packet)
{
   S dir = g_dir + "IN", err;
   ftn_mkdirs(dir);
   for(const S& n : ftn_list_dir(dir)) remove((dir + SEP + n).c_str());
   std::vector<S> names;
   if(!ftn_unzip(packet, dir, names, err)) { say("!%s: %s", packet.c_str(), err.empty() ? "not a ZIP packet" : err.c_str()); return -1; }
   S dat, hdr, want = l.hub ? S("MESSAGES.DAT") : g_ourId + ".MSG", p = findFile(dir, want);
   if(p.empty() || !readFile(p, dat)) { say("!%s has no %s", packet.c_str(), want.c_str()); return -1; }
   if(!l.hub && upperS(field(dat, 0, 8)) != g_ourId) { say("!%s is for %s, not for %s", packet.c_str(), field(dat, 0, 8).c_str(), g_ourId.c_str()); return -1; }
   p = findFile(dir, "HEADERS.DAT"); if(!p.empty()) readFile(p, hdr);
   std::vector<QMsg> v = unpack(dat, hdr, !l.hub);
   std::map<int, int> done; std::map<int, int> unknown;
   int dupes = 0, total = 0;
   for(QMsg& q : v)
   {
      const Area *a = nullptr;
      for(const Area& x : l.areas) if(x.conf == q.conf) a = &x;
      if(!a) { unknown[q.conf]++; continue; }
      if(q.priv) { say("  a private message to %s in conference %d isn't taken in", q.to.c_str(), q.conf); continue; }
      if(inPath(q.via, g_ourId)) { dupes++; continue; }
      MsgArea ma;
      if(!ma.read(a->area) || !ma.msgBase) { say("!area %d doesn't exist", a->area); continue; }
      Ids& ids = idsOf(a->area);
      if(q.id.empty())
      {
         S all = lower(q.to + "\1" + q.from + "\1" + q.subj) + std::to_string(long(mktime(&q.when)));
         for(const S& t : q.text) all += t;
         char b[24]; snprintf(b, sizeof b, "#%08lx%08lx", (unsigned long)crc(all), (unsigned long)crc(all + "x"));
         q.id = b;
      }
      for(char& c : q.id) if((unsigned char)c < 32) c = ' ';
      if(ids.byId.count(q.id)) { dupes++; continue; }
      Message msg;
      if(!msg.setArea(a->area)) { say("!area %d can't be opened", a->area); continue; }
      auto put = [](char *d, const S& s, size_t n) { strncpy(d, s.c_str(), n); d[n] = 0; };
      put(msg.from, q.from.empty() ? "?" : q.from, 35); put(msg.to, q.to.empty() ? "All" : q.to, 35); put(msg.subj, q.subj.empty() ? "(no subject)" : q.subj, 65);
      msg.postDate.set(q.when.tm_mday, q.when.tm_mon + 1, q.when.tm_year + 1900);
      msg.postTime.set(q.when.tm_hour, q.when.tm_min, 0);
      if(fromEcho(ma)) msg.attr = MSGATTR_ECHOMAIL | (a->flag('g') ? MSGATTR_LOCAL : MSGATTR_SENT);
      /* the way it came: a hub's packet names the boards before the hub itself */
      S via = q.via.empty() ? l.id : inPath(q.via, l.id) ? q.via : l.id + "/" + q.via;
      for(char& c : via) if((unsigned char)c < 32) c = ' ';
      S body;
      body += "\1RFCID: " + q.id.substr(0, 200) + "\r";
      size_t bytes = 0;
      for(S t : q.text)
      {
         for(char& c : t) if(c == 1) c = ' ';                              /* no control lines from outside */
         if(!t.compare(0, 8, "SEEN-BY:")) t[7] = ';';
         body += t + "\r";
         if((bytes += t.size() + 1) > 60000) { body += "[... the rest was too long ...]\r"; break; }
      }
      if(!writeFile(pbx_msgtmp, body)) { say("!can't write MSGTMP"); return -1; }
      long n = msg.msgBase()->appendMsg(msg);
      remove(pbx_msgtmp.c_str());
      if(n < 1) { say("!writing to area %d failed", a->area); continue; }
      ids.add(n, l.key(), q.id, via.substr(0, 200));
      if(!q.reply.empty() && ids.byId.count(q.reply))
      {
         Message parent, mine;
         if(parent.read(ids.byId[q.reply], a->area) && mine.read(n, a->area)) mine.addReply(parent);
      }
      done[a->area]++; total++;
   }
   for(auto& x : done) say("  area %d: %d new", x.first, x.second);
   for(auto& x : unknown) say("  conference %d: %d messages skipped, [%s] has no Area line for it", x.first, x.second, l.section.c_str());
   say("%s: %d messages read, %d new, %d already here", l.title().c_str(), int(v.size()), total, dupes);
   return total;
}
/* a packet that was read is kept until the next one, a bad one for looking at */
static void putAway(const Link& l, const S& packet, bool ok)
{
   S to = g_dir + (ok ? "LAST_" : "BAD_") + l.key() + (l.hub ? ".QWK" : ".REP"), d;
   if(readFile(packet, d) && writeFile(to, d)) remove(packet.c_str());
}

/* ------------------------------------------------------- one exchange */
static bool exchange(const Link& l, bool all, bool nothing)
{
   int n = 0;
   if(l.hub && !l.host.empty())
   {
      say("%s: calling %s", l.title().c_str(), l.host.c_str());
      Ftp f;
      if(!f.open(l.host, 60) || !f.login(l.user, l.pass) || !f.cwd(l.remote)) { say("!%s: %s", l.title().c_str(), f.err.c_str()); return false; }
      bool ok = true;
      S dat = makeDat(l, all, nothing, n), rep = g_dir + l.id + ".REP", d;
      if(n)
      {
         remove(rep.c_str());
         ok = zipOne(rep, l.id + ".MSG", dat) && readFile(rep, d) && f.put(l.id + ".REP", d);
         if(ok) { say("%s: %d messages sent", l.title().c_str(), n); remove(rep.c_str()); }
         else say("!%s: sending failed: %s", l.title().c_str(), f.err.c_str());
      }
      if(ok) confirmed(l);
      S got, in = g_dir + l.id + ".QWK";
      f.err.clear();
      if(f.get(l.id + ".QWK", got) && !got.empty())
      {
         /* on disk before anything else: the hub thinks we have it */
         if(!writeFile(in, got)) { say("!can't write %s", in.c_str()); ok = false; }
      }
      else if(f.err.empty() || f.err.compare(0, 3, "550") == 0 || f.err.compare(0, 3, "450") == 0) say("%s: no new messages there", l.title().c_str());
      else { say("!%s: getting the packet failed: %s", l.title().c_str(), f.err.c_str()); ok = false; }
      f.quit();
      if(ftn_exists(in)) { bool r = import(l, in) >= 0; putAway(l, in, r); ok = ok && r; }
      return ok;
   }
   if(l.dir.empty()) { say("![%s] has no Host and no Directory", l.section.c_str()); return false; }
   S dir = l.dir;
#ifndef _WIN32
   { char b[1024]; pbx_host_path(dir.c_str(), b, sizeof b); dir = b; }
#endif
   ftn_mkdirs(dir);
   S inName = l.hub ? l.id + ".QWK" : g_ourId + ".REP", outName = l.hub ? l.id + ".REP" : g_ourId + ".QWK";
   bool ok = true;
   S in = findFile(dir, inName);
   if(!in.empty()) { ok = import(l, in) >= 0; putAway(l, in, ok); }
   S out = findFile(dir, outName);
   if(out.empty()) confirmed(l);                      /* the last one was fetched */
   S dat = makeDat(l, all, nothing, n);
   if(n)
   {
      S t = dir + SEP + "PBXQWK.TMP";
      remove(t.c_str());
      bool z = zipOne(t, l.hub ? l.id + ".MSG" : "MESSAGES.DAT", dat) && (l.hub || zipOne(t, "CONTROL.DAT", controlDat(l, n)));
      if(z) { if(!out.empty()) remove(out.c_str()); z = rename(t.c_str(), (dir + SEP + outName).c_str()) == 0; }
      if(z) say("%s: %d messages wait in %s", l.title().c_str(), n, (dir + SEP + outName).c_str());
      else { say("!%s: can't write %s", l.title().c_str(), outName.c_str()); ok = false; }
   }
   else say("%s: nothing new for it", l.title().c_str());
   savePtrs();
   return ok;
}

static int run(int argc, char **argv)
{
   pbx_log_args(argc, argv);
   S sysDir, sysDos, only;
   bool all = false, nothing = false, list = false;
   for(int i = 1; i < argc; i++)
   {
      S a = argv[i];
      if(a.size() > 2 && (a[0] == '-' || a[0] == '/') && toupper((unsigned char)a[1]) == 'D') sysDir = a.substr(2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'S') sysDos = a.substr(2);
      else if(a.size() > 4 && a[0] == '-' && a[1] == 'M')
      {
         S m = a.substr(2); size_t eq = m.find('=');
         if(eq == 1 || (eq == 2 && m[1] == ':')) pbx_map_drive(m[0], m.substr(eq + 1).c_str());
         else if(eq != S::npos) pbx_map_dir(m.substr(0, eq).c_str(), m.substr(eq + 1).c_str());
      }
      else if(a == "-d") g_debug = true;
      else if(a == "-all") all = true;
      else if(a == "-none") nothing = true;
      else if(a == "list") list = true;
      else if(a[0] != '-' && a != "poll") only = upperS(a);
      else if(a != "poll")
      {
         printf("pbxqwk %s - PB-X QWK networking\nusage: pbxqwk [-D<dir>] [poll | list] [<packet id>] [-all | -none]\n"
                "  -all: send every message, -none: mark all as sent\nsettings: pbxcfg, Networks, QWK; docs/QWK.md\n", PBX_VERSION);
         return 0;
      }
   }
   if(sysDir.empty()) { char c[1024]; if(getcwd(c, sizeof c)) sysDir = c; }
   if(!sysDir.empty() && sysDir.back() != '/' && sysDir.back() != '\\') sysDir += SEP;
   if(chdir(sysDir.c_str()) != 0) { fprintf(stderr, "pbxqwk: can't change to %s\n", sysDir.c_str()); return 2; }
#ifdef _WIN32
   if(sysDos.empty()) sysDos = sysDir;
#else
   if(sysDos.empty()) { sysDos = "C:\\PB\\"; pbx_map_dir("C:\\PB", sysDir.c_str()); }
#endif
   if(sysDos.back() != '\\') sysDos += '\\';
   PbxSettings st;
   pbx_set_data_dir(sysDos.c_str());
   st.load(sysDos.c_str());
   pbx_dbg_init(sysDos.c_str(), "PBXQWK");
   S data = pbx_data_dir() ? pbx_data_dir() : sysDir;
   if(data.back() != '/' && data.back() != '\\') data += SEP;
   g_dir = data + "QWKNET" + S(1, SEP);
   ftn_mkdirs(data + "QWKNET");
   g_log = fopen((g_dir + "PBXQWK.LOG").c_str(), "a");
   g_ourId = upperS(trim(st.get("QWK", "BBSID")));
   if(g_ourId.empty() || g_ourId.size() > 8 || g_ourId.find_first_of("\\/:.* ") != S::npos)
   { say("!PBX.INI [QWK] BBSID (this board's packet name, 8 characters at most) isn't set"); return 1; }
   std::vector<Link> links = loadLinks(st);
   if(links.empty()) { say("!No QWK hub or node: add one in pbxcfg (Networks, QWK)"); return 1; }
   if(list)
   {
      for(const Link& l : links) printf("%-4s %-8s %-30s %-30s %d areas\n", l.hub ? "hub" : "node", l.id.c_str(), l.name.c_str(), l.host.empty() ? l.dir.c_str() : l.host.c_str(), int(l.areas.size()));
      return 0;
   }
   static QuietConsole console;
   pbx_session_console = &console;
   strcpy(syspath, sysDos.c_str());
   readconfig();
   pbx_own_msgtmp();
   pbx_session_start(sysDos.c_str());
   netconn_startup();
   S lock = g_dir + "PBXQWK.RUN";
   FtnLock locked(lock);
   if(!locked.ok) { say("!another pbxqwk is running (or left %s.bsy)", lock.c_str()); return 3; }
   loadPtrs();
   int bad = 0, did = 0;
   for(const Link& l : links) if(only.empty() || only == l.id) { did++; if(!exchange(l, all, nothing)) bad++; }
   if(!did) { say("!no hub or node %s", only.c_str()); bad = 1; }
   pbx_session_end();
   if(g_log) fclose(g_log);
   return bad ? 1 : 0;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxqwk", run, argc, argv, [](const std::string& s) { say("%s", s.c_str()); }); }
