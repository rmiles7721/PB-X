/*
 * import_messages.cpp - pbximport messages: Mystic's message bases into PB-X
 *
 *   pbximport [-D<dir>] messages <Mystic's folder> [-n] [--replace] [--offline] [--area <mystic>=<PB-X>]...
 *
 * Both boards keep messages in JAM files.  Each base is written anew for PB-X:
 * the text and the control lines byte for byte, every message under its own
 * number (reply links and last-read marks go by it), and marked as sent, so
 * that nothing ever goes out again.  Mystic's files are only read.
 * All new files are finished and read back before the first old one moves
 * to DATA\MSGBAK\<date>.
 *
 * Areas find each other by their echo tag; the ones without a tag by name.
 *
 * Nothing it prints or logs comes out of a message.
 *
 * Part of PB-X (GPLv3).
 */
#define Use_MsgBase
#include "pbx_dbglog.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <map>
#include <set>
#include "proboard.hpp"
#include "session.hpp"
#include "jam.hpp"
#include "bbsdata.hpp"
#include "ftncfg.hpp"
#include "ftnarc.hpp"
#include "ftnout.hpp"
#include "tosser.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbximport.hpp"

typedef std::string S;
typedef uint32_t U;
namespace fs = std::filesystem;

static_assert(sizeof(JamFileHeader) == 1024 && sizeof(JamHeader) == 76 && sizeof(JamIndex) == 8 && sizeof(JamLastRead) == 16 && sizeof(JamSubField) == 8, "JAM records");
static const U NONE = 0xFFFFFFFFu;
static const size_t MAXSUB = 60000;                   /* what PB-X can read of a message's control lines */
static const char *EXT[] = { ".JHR", ".JDT", ".JDX", ".JLR" };

/* ---------------------------------------------------------------- files */

/* a file read from front to back with small steps aside: 64-bit places */
struct In
{
   FILE *f = nullptr;
   long long size = 0, at = 0;
   std::vector<char> b;
   ~In() { if(f) fclose(f); }
   static bool seek(FILE *f, long long p, int how)
   {
#ifdef _WIN32
      return _fseeki64(f, p, how) == 0;
#else
      return fseeko(f, off_t(p), how) == 0;
#endif
   }
   long long length()
   {
      if(!seek(f, 0, SEEK_END)) return -1;
#ifdef _WIN32
      return _ftelli64(f);
#else
      return (long long)ftello(f);
#endif
   }
   bool open(const S& p) { f = fopen(p.c_str(), "rb"); if(!f) return false; size = length(); return size >= 0; }
   bool read(long long p, void *to, size_t n)
   {
      if(p < 0 || p + (long long)n > size) return false;
      char *o = (char *)to;
      while(n)
      {
         if(p < at || p >= at + (long long)b.size())
         {
            b.resize(size_t(std::min<long long>(262144, size - p)));
            at = p;
            if(!seek(f, p, SEEK_SET) || fread(b.data(), 1, b.size(), f) != b.size()) { b.clear(); return false; }
         }
         size_t k = std::min(n, b.size() - size_t(p - at));
         memcpy(o, b.data() + size_t(p - at), k);
         o += k; p += (long long)k; n -= k;
      }
      return true;
   }
};

/* a new file, and a sum over all that went in */
struct Out
{
   FILE *f = nullptr;
   S path;
   long long size = 0;
   uint64_t sum = 1469598103934665603ULL;
   bool ok = true;
   static void mix(uint64_t& h, const void *d, size_t n) { const unsigned char *c = (const unsigned char *)d; for(size_t i = 0; i < n; i++) { h ^= c[i]; h *= 1099511628211ULL; } }
   ~Out() { if(f) fclose(f); }
   bool open(const S& p) { path = p; f = fopen(p.c_str(), "wb"); if(f) setvbuf(f, nullptr, _IOFBF, 262144); return ok = f != nullptr; }
   void put(const void *d, size_t n) { if(!n) return; if(!f || fwrite(d, 1, n, f) != n) ok = false; mix(sum, d, n); size += (long long)n; }
   bool close()                                       /* and read it back */
   {
      if(!f) return false;
      if(fclose(f)) ok = false;
      f = nullptr;
      FILE *r = ok ? fopen(path.c_str(), "rb") : nullptr;
      if(!r) return ok = false;
      std::vector<char> b(262144);
      uint64_t h = 1469598103934665603ULL;
      long long n = 0;
      for(size_t k; (k = fread(b.data(), 1, b.size(), r)) > 0; n += (long long)k) mix(h, b.data(), k);
      if(ferror(r)) ok = false;
      fclose(r);
      return ok = ok && h == sum && n == size;
   }
};

/* ---------------------------------------------- Mystic's mbases.dat (records.112 RecMessageBase) */
static const size_t MREC = 768;
enum { B_NAME = 2, B_QWK = 63, B_FILE = 138, B_PATH = 179, B_NETTYPE = 260, B_READACS = 294, B_POSTACS = 325, B_SYSACS = 356, B_NETADDR = 454, B_ORIGIN = 455,
       B_MAX = 508, B_AGE = 512, B_FLAGS = 577, B_TAG = 585 };
enum { MB_REALNAMES = 1, MB_PRIVATE = 0x10 };
enum { NET_LOCAL = 0, NET_ECHO = 1, NET_NEWS = 2, NET_NETMAIL = 3 };

struct Base
{
   S name, file, path, tag, from;                     /* from: the files' path without extension, "" = there are none */
   S qwk, origin, acs[3];                             /* read, post, sysop */
   int net = 0, addr = 0, flags = 0, max = 0, days = 0;      /* 0 = no limit */
   bool mail = false, priv = false;                   /* mail: the callers' own mail */
   int area = 0;                                      /* PB-X's */
};

struct Count { long msgs = 0, gone = 0, bad = 0, unsent = 0, priv = 0, names = 0, nobody = 0, attach = 0, marks = 0, noUser = 0, cut = 0, future = 0; long long bytes = 0; };

struct Job
{
   Base *b = nullptr;
   MsgArea ma;
   S to;                                              /* host path without extension */
   Count n;
};

static S pstr(const S& d, size_t o, size_t max) { size_t n = (unsigned char)d[o]; return bbs_trim(d.substr(o + 1, std::min(n, max))); }

/* the name with this extension, as it is on the disk */
static S
with(const S& base, const char *ext)
{
   S p = base + ext;
#ifndef _WIN32
   if(there(p)) return p;
   fs::path q(p);
   std::error_code ec;
   for(fs::directory_iterator it(q.parent_path(), ec), e; !ec && it != e; it.increment(ec))
      if(low(it->path().filename().string()) == low(q.filename().string())) return it->path().string();
#endif
   return p;
}

/* where a base is: Mystic's folder may be a copy, so only the last folder of Path counts */
static S
find_base(const S& mystic, const Base& b)
{
   S p = b.path;
   while(!p.empty() && (p.back() == '\\' || p.back() == '/')) p.pop_back();
   S last = p.substr(p.find_last_of("\\/:") + 1);
   for(const S& d : { with(mystic + "/" + last, ""), with(mystic + "/msgs", ""), mystic })
      for(const char *e : EXT) if(e != EXT[3] && there(with(d + "/" + b.file, e))) return d + "/" + b.file;
   return "";
}

/* ---------------------------------------------------------------- one base */
struct Names { std::map<S, S> handle; std::set<S> real; std::map<int, S> num; std::map<U, S> crc; };
struct What { bool dry = false, names = true; S tag; U young = 0; std::set<uint64_t> *dupes = nullptr; };

static U crcOf(const S& s) { return U(JamCrc((char *)s.c_str())); }

struct Field { uint16_t id, hi; S d; };

/* one Mystic base into the four files <to>.N??; false + why */
static bool
convert(Job& j, const Names& who, const What& w, S& why)
{
   Count& n = j.n;
   n = Count();
   const Base& b = *j.b;
   In hr, dt, dx, lr;
   Out o[4];
   JamFileHeader fh;
   memset(&fh, 0, sizeof fh);
   fh.signature = JAM_SIGNATURE;
   fh.dateCreated = U(time(nullptr));
   fh.baseMsgNum = 1;
   U changes = 0;
   if(!b.from.empty())
   {
      if(!hr.open(with(b.from, EXT[0])) || !dt.open(with(b.from, EXT[1])) || !dx.open(with(b.from, EXT[2]))) { why = "one of its files is missing or can't be read"; return false; }
      if(!hr.read(0, &fh, sizeof fh) || fh.signature != JAM_SIGNATURE) { why = "its header isn't a JAM one"; return false; }
      changes = fh.modCounter;
      if(dx.size % 8) { why = "its index is cut off"; return false; }
      if(fh.baseMsgNum > 0x3FFFFFFF) { why = "its first message number makes no sense"; return false; }
   }
   const U shift = fh.baseMsgNum ? 0 : 1;             /* PB-X has no message 0 */
   const U base = fh.baseMsgNum + shift, slots = U(dx.size / 8), high = base + slots - 1;
   auto link = [&](U x) { x = x ? x + shift : 0; return x >= base && x <= high ? x : U(0); };
   if(!w.dry) for(int i = 0; i < 4; i++) if(!o[i].open(j.to + ".N" + (EXT[i] + 2))) { why = "can't write " + o[i].path; return false; }
   JamFileHeader nh;
   memset(&nh, 0, sizeof nh);
   nh.signature = JAM_SIGNATURE; nh.dateCreated = fh.dateCreated; nh.modCounter = fh.modCounter + 1; nh.passwordCrc = NONE; nh.baseMsgNum = base;
   o[0].put(&nh, sizeof nh);                          /* activeMsgs: at the end */

   std::vector<char> sub;
   S text;
   for(U i = 0; i < slots; i++)
   {
      JamIndex x, nx = { NONE, NONE };
      JamHeader h;
      auto empty = [&] { o[2].put(&nx, sizeof nx); };
      if(!dx.read((long long)i * 8, &x, sizeof x)) { why = "its index can't be read"; return false; }
      if(x.offset == NONE) { n.gone++; empty(); continue; }
      if(!hr.read(x.offset, &h, sizeof h) || h.signature != JAM_SIGNATURE) { if(x.crc32 == NONE) n.gone++; else n.bad++; empty(); continue; }
      if(h.attribute & JAM_MSG_DELETED) { n.gone++; empty(); continue; }
      if((long long)x.offset + (long long)sizeof h + h.subFieldLen > hr.size || (long long)h.offset + h.txtLen > dt.size) { n.bad++; empty(); continue; }

      /* the control lines: names, addresses, MSGID ... */
      sub.resize(h.subFieldLen);
      if(!hr.read((long long)x.offset + (long long)sizeof h, sub.data(), sub.size())) { why = "it can't be read"; return false; }
      std::vector<Field> fl;
      bool whole = true;
      for(size_t k = 0; k < sub.size(); )
      {
         JamSubField s;
         if(k + sizeof s > sub.size()) { whole = false; break; }
         memcpy(&s, sub.data() + k, sizeof s);
         k += sizeof s;
         if(s.datLen > sub.size() - k) { whole = false; break; }
         fl.push_back({ s.loId, s.hiId, S(sub.data() + k, s.datLen) });
         k += s.datLen;
      }
      auto field = [&](int id) -> S * { for(Field& f : fl) if(f.id == id) return &f.d; return nullptr; };
      if(!whole && !field(JAMID_RECEIVERNAME)) { n.bad++; empty(); continue; }
      if(x.crc32 == NONE && field(JAMID_RECEIVERNAME) && !field(JAMID_RECEIVERNAME)->empty()) { n.gone++; empty(); continue; }     /* PB-X's and others' way to delete */
      if(!whole) n.cut++;
      text.resize(h.txtLen);
      if(h.txtLen && !dt.read(h.offset, &text[0], h.txtLen)) { why = "its text can't be read"; return false; }
      /* PB-X expects these in every message */
      for(int id : { JAMID_SENDERNAME, JAMID_RECEIVERNAME, JAMID_SUBJECT }) if(!field(id)) fl.push_back({ uint16_t(id), 0, S() });
      const bool local = (h.attribute & JAM_MSG_LOCAL) != 0;

      /* the dupe list, before anything is changed */
      if(w.dupes && h.dateWritten >= w.young)
      {
         FtnMsg m;
         m.from = field(JAMID_SENDERNAME)->substr(0, 35); m.to = field(JAMID_RECEIVERNAME)->substr(0, 35); m.subj = field(JAMID_SUBJECT)->substr(0, 71);
         time_t t = time_t(h.dateWritten);
         if(struct tm *g = gmtime(&t))                /* JAM: local time as if it were UTC */
         {
            struct tm l = *g;
            l.tm_isdst = -1;
            m.date = ftn_date(mktime(&l));
         }
         if(S *a = field(JAMID_DADDRESS)) m.dest.parse(*a);
         m.parseText(text);
         if(S *id = field(JAMID_MSGID)) m.kludges.insert(m.kludges.begin(), "MSGID: " + *id);
         w.dupes->insert(ftn_dupe_hash(w.tag, m));
         if(!w.tag.empty()) w.dupes->insert(ftn_dupe_text_hash(w.tag, m));
      }

      /* who it is for: PB-X's mail goes by the real name */
      if(b.mail || (b.net == NET_NETMAIL && !local))
      {
         S *to = field(JAMID_RECEIVERNAME);
         auto it = who.handle.find(low(bbs_trim(*to)));
         if(it != who.handle.end()) { *to = it->second; n.names++; }
         else if(b.mail && !who.real.count(low(bbs_trim(*to)))) n.nobody++;
      }
      if(b.mail && !j.ma.flags)                       /* an area with real names only: the writer finds it by that */
      {
         S *from = field(JAMID_SENDERNAME);
         auto it = who.handle.find(low(bbs_trim(*from)));
         if(it != who.handle.end()) *from = it->second;
      }
      /* PB-X shows 65 characters */
      if(field(JAMID_SUBJECT)->size() > 65) field(JAMID_SUBJECT)->resize(65);
      for(int id : { JAMID_SENDERNAME, JAMID_RECEIVERNAME }) if(field(id)->size() > 35) field(id)->resize(35);
      /* without these PB-X would show an address by chance */
      if(!field(JAMID_OADDRESS)) fl.push_back({ JAMID_OADDRESS, 0, "0:0/0.0" });
      if(!field(JAMID_DADDRESS)) fl.push_back({ JAMID_DADDRESS, 0, "0:0/0.0" });
      size_t len = 0;
      for(const Field& f : fl) len += sizeof(JamSubField) + f.d.size();
      for(int id : { JAMID_SEENBY2D, JAMID_PATH2D, JAMID_TRACE, JAMID_FTSKLUDGE })             /* a monster: the least needed go first */
         for(size_t k = fl.size(); len > MAXSUB && k-- > 0; ) if(fl[k].id == id) { len -= sizeof(JamSubField) + fl[k].d.size(); fl.erase(fl.begin() + long(k)); if(whole) { whole = false; n.cut++; } }
      if(len > MAXSUB) { n.bad++; empty(); continue; }

      if(h.attribute & JAM_MSG_FILEATTACH) n.attach++;
      if(local && !(h.attribute & JAM_MSG_SENT)) n.unsent++;
      h.attribute |= JAM_MSG_SENT;
      if(b.priv) h.attribute |= JAM_MSG_PRIVATE;
      else if(b.net == NET_ECHO && !b.tag.empty() && !local) h.attribute &= ~JAM_MSG_PRIVATE;       /* the whole network has read it; pbxtoss leaves it out, too */
      if(h.attribute & JAM_MSG_PRIVATE) n.priv++;
      h.attribute &= ~(JAM_MSG_TYPELOCAL | JAM_MSG_TYPEECHO | JAM_MSG_TYPENET);
      h.attribute |= j.ma.msgKind == MSG_NET ? JAM_MSG_TYPENET : j.ma.msgKind == MSG_LOCAL ? JAM_MSG_TYPELOCAL : JAM_MSG_TYPEECHO;
      h.messageNumber = base + i;
      /* a writer whose clock was years ahead: the day it came here.  (From 2038 on it would stop the 32-bit PB-X) */
      const U late = U(time(nullptr)) + 2 * 86400u;
      if(h.dateProcessed > late) h.dateProcessed = h.dateWritten <= late ? h.dateWritten : late;
      if(h.dateWritten > late) { h.dateWritten = h.dateProcessed ? h.dateProcessed : late; n.future++; }
      if(h.dateReceived > late) h.dateReceived = 0;
      h.replyTo = link(h.replyTo); h.reply1St = link(h.reply1St); h.replyNext = link(h.replyNext);
      h.subFieldLen = U(len);
      n.msgs++;
      n.bytes += (long long)(sizeof h + len + text.size() + sizeof nx);
      if(w.dry) continue;
      if(o[0].size > 0xF0000000LL || o[1].size > 0xF0000000LL) { why = "it is too big for JAM"; return false; }
      h.offset = U(o[1].size);
      nx.crc32 = crcOf(*field(JAMID_RECEIVERNAME));
      if(nx.crc32 == NONE) nx.crc32 = 0;              /* nobody's name: FFFFFFFF means deleted */
      nx.offset = U(o[0].size);
      o[0].put(&h, sizeof h);
      for(const Field& f : fl)
      {
         JamSubField s;
         s.loId = f.id; s.hiId = f.hi; s.datLen = U(f.d.size());
         o[0].put(&s, sizeof s);
         o[0].put(f.d.data(), f.d.size());
      }
      o[1].put(text.data(), text.size());
      o[2].put(&nx, sizeof nx);
   }

   /* last-read marks: Mystic's go by the user's number, PB-X's by the real name */
   if(!b.from.empty() && lr.open(with(b.from, EXT[3])))
   {
      std::map<S, U> mark;
      for(long long p = 0; p + 16 <= lr.size; p += 16)
      {
         JamLastRead r;
         if(!lr.read(p, &r, sizeof r)) { why = "its last-read marks can't be read"; return false; }
         const S *name = nullptr;
         for(U k : { r.userId, r.userCrc }) if(!name && k && k <= 32000 && who.num.count(int(k))) name = &who.num.at(int(k));
         if(!name && who.crc.count(r.userCrc)) name = &who.crc.at(r.userCrc);
         if(!name) { n.noUser++; continue; }
         U& m = mark[*name];
         const U v = std::max(r.highReadMsg, r.lastReadMsg);
         m = std::max(m, std::min(v ? v + shift : 0, high));
      }
      for(auto& m : mark)
      {
         JamLastRead r = { crcOf(m.first), crcOf(m.first), m.second, m.second };
         o[3].put(&r, sizeof r);
         n.marks++;
      }
   }

   /* somebody wrote in it meanwhile? */
   if(!b.from.empty())
   {
      JamFileHeader now;
      In again;
      if(!again.open(with(b.from, EXT[0])) || !again.read(0, &now, sizeof now) || now.modCounter != changes || again.size != hr.size || dx.length() != dx.size || dt.length() != dt.size)
      { why = "busy"; return false; }
   }
   if(w.dry) return true;
   for(Out& x : o) if(!x.close()) { why = "can't write " + x.path + " (disk full?)"; return false; }
   nh.activeMsgs = U(n.msgs);
   FILE *f = fopen(o[0].path.c_str(), "r+b");
   bool ok = f && fwrite(&nh, sizeof nh, 1, f) == 1;
   if(f && fclose(f)) ok = false;
   if(!ok) why = "can't write " + o[0].path;
   return ok;
}

/* ------------------------------------------------------ what goes with an area's messages */

/* takes the lines out of a pointer file that belong to one of these areas */
static bool
drop_lines(const S& path, const S& bak, const std::set<int>& areas, bool (*mine)(const S&, int))
{
   S d, o;
   if(!bbs_read_file(path, d)) return true;
   for(size_t p = 0; p < d.size(); )
   {
      size_t e = d.find('\n', p);
      e = e == S::npos ? d.size() : e + 1;
      S l = d.substr(p, e - p);
      bool out = false;
      for(int a : areas) if(mine(l, a)) out = true;
      if(!out) o += l;
      p = e;
   }
   if(o == d) return true;
   std::error_code ec;
   fs::copy_file(path, bak + "/" + fs::path(path).filename().string(), ec);
   FILE *f = ec ? nullptr : fopen(path.c_str(), "wb");
   if(!f) return false;
   bool ok = fwrite(o.data(), 1, o.size(), f) == o.size();
   return fclose(f) == 0 && ok;
}

static bool
move_away(const S& path, const S& bak)
{
   if(!there(path)) return true;
   std::error_code ec;
   fs::rename(path, bak + "/" + fs::path(path).filename().string(), ec);
   if(!ec) return true;
   ec.clear();
   fs::copy(path, bak + "/" + fs::path(path).filename().string(), fs::copy_options::recursive, ec);      /* another disk */
   if(!ec) fs::remove_all(path, ec);
   return !ec;
}

/* The lowest level that an access string of Mystic's lets in: "s25" = 25, "" = 0,
   "s25(g1|g3)" = 25.  "g3" asks whether the caller has chosen message group 3: PB-X
   shows an area in its own groups, so that is no matter of access and counts as true.
   | is or, & or nothing is and.  Whatever else there is (one user, a flag, a "not")
   can't be said with a level: it lets nobody in, and `exact` becomes false */
struct Acs
{
   enum { NOBODY = 65535 };
   const S& a;
   size_t i = 0;
   bool exact = true;

   explicit Acs(const S& s) : a(s) {}
   void blanks() { while(i < a.size() && a[i] == ' ') i++; }
   int any()                                            /* x|y|z */
   {
      int l = all();
      for(blanks(); i < a.size() && a[i] == '|'; blanks()) { i++; l = std::min(l, all()); }
      return l;
   }
   int all()                                            /* xyz */
   {
      int l = 0;
      bool some = false;
      for(blanks(); i < a.size() && a[i] != '|' && a[i] != ')'; blanks())
      {
         if(a[i] == '&') { i++; continue; }
         l = std::max(l, one());
         some = true;
      }
      if(!some) { exact = false; return NOBODY; }
      return l;
   }
   int one()
   {
      const char c = char(tolower((unsigned char)a[i++]));
      if(c == '(')
      {
         const int l = any();
         if(i < a.size() && a[i] == ')') { i++; return l; }
         exact = false;
         return NOBODY;
      }
      if(c == '!') { exact = false; blanks(); if(i < a.size()) one(); return NOBODY; }
      const size_t d = i;
      long n = 0;
      for(; i < a.size() && isdigit((unsigned char)a[i]); i++) n = std::min(n * 10 + (a[i] - '0'), 65535L);
      if(c == 's' && i > d) return int(n);
      if(c == 'g' && i > d) return 0;
      exact = false;
      return NOBODY;
   }
   int level()
   {
      blanks();
      if(i == a.size()) return 0;
      const int l = any();
      if(i < a.size()) { exact = false; return NOBODY; }        /* a ")" too many */
      return l;
   }
};

static void fill(char *to, size_t size, const S& s) { memset(to, 0, size); memcpy(to, s.data(), std::min(s.size(), size - 1)); }

/* a new copy of a file of settings beside it; put in place with the messages */
template<class T> static bool
write_new(const S& path, const std::vector<T>& v)
{
   FILE *f = fopen((path + ".new").c_str(), "wb");
   if(!f) return false;
   bool ok = v.empty() || fwrite((const void *)v.data(), sizeof(T), v.size(), f) == v.size();
   return fclose(f) == 0 && ok;
}
template<class T> static void
read_all(const S& path, std::vector<T>& v)
{
   S d;
   bbs_read_file(path, d);
   v.resize(d.size() / sizeof(T));
   if(!v.empty()) memcpy((void *)v.data(), d.data(), v.size() * sizeof(T));
}

static S mb(long long n) { char b[40]; snprintf(b, sizeof b, "%lld MB", (n + 524288) / 1048576); return b; }

int
import_messages(const std::vector<S>& a)
{
   S from;
   bool dry = false, replace = false, offline = false, make = false;
   std::map<S, S> given;
   for(size_t i = 1; i < a.size(); i++)
   {
      if(a[i] == "-n") dry = true;
      else if(a[i] == "--replace") replace = true;
      else if(a[i] == "--offline") offline = true;
      else if(a[i] == "--make-areas") make = true;
      else if(a[i] == "--area" && i + 1 < a.size() && a[i + 1].find('=') != S::npos) { const S& t = a[++i]; given[low(t.substr(0, t.find('=')))] = low(t.substr(t.find('=') + 1)); }
      else if(from.empty() && a[i][0] != '-') from = a[i];
      else { say("!%s?", a[i].c_str()); return 2; }
   }
   if(from.empty()) { say("!which folder is Mystic in?"); return 2; }
   from = bbs_host(from);
   while(from.size() > 1 && (from.back() == '/' || from.back() == '\\')) from.pop_back();

   /* ---- Mystic's areas and callers */
   S dat;
   const S md = there(from + "/mbases.dat") ? from : from + "/data";
   if(!bbs_read_file(md + "/mbases.dat", dat)) { say("!can't read %s", (md + "/mbases.dat").c_str()); return 1; }
   if(dat.empty() || dat.size() % MREC) { say("!mbases.dat isn't Mystic 1.12 A49's: %zu bytes isn't a number of %zu-byte records", dat.size(), MREC); return 1; }
   std::vector<MysticName> people;
   if(!mystic_names(md + "/users.dat", people)) return 1;
   std::vector<Base> bases;
   for(size_t i = 0; i < dat.size() / MREC; i++)
   {
      const S r = dat.substr(i * MREC, MREC);
      Base b;
      b.name = pstr(r, B_NAME, 60); b.file = pstr(r, B_FILE, 40); b.path = pstr(r, B_PATH, 80); b.tag = pstr(r, B_TAG, 40);
      b.net = (unsigned char)r[B_NETTYPE];
      auto num = [&](size_t o, int k) { long v = 0; while(k-- > 0) v = v << 8 | (unsigned char)r[o + size_t(k)]; return v; };
      b.flags = int(num(B_FLAGS, 1)); b.addr = (unsigned char)r[B_NETADDR];
      b.max = int(num(B_MAX, 4) & 0x7FFFFFFF); b.days = int(num(B_AGE, 2));
      if(b.max > 65534) b.max = 0;                    /* 999999 and 65535 days: Mystic's "everything" */
      if(b.days > 65534) b.days = 0;
      b.qwk = pstr(r, B_QWK, 13); b.origin = pstr(r, B_ORIGIN, 50);
      b.acs[0] = pstr(r, B_READACS, 30); b.acs[1] = pstr(r, B_POSTACS, 30); b.acs[2] = pstr(r, B_SYSACS, 30);
      b.mail = i == 0;                                /* Mystic's first base is always the callers' mail */
      b.priv = b.mail || b.net == NET_NETMAIL || (b.flags & MB_PRIVATE);
      if(b.file.empty()) continue;
      b.from = find_base(from, b);
      bases.push_back(b);
   }

   /* ---- PB-X: the callers have to be there, under Mystic's numbers */
   Names who;
   int missing = 0;
   for(const MysticName& p : people)
   {
      User u;
      if(!u.read(p.id - 1) || low(u.name) != low(p.real)) { missing++; continue; }
      who.num[p.id] = u.name;
      who.real.insert(low(p.real));
      who.crc[crcOf(p.real)] = u.name;
   }
   for(const MysticName& p : people)
      if(who.num.count(p.id) && !who.real.count(low(p.handle))) { who.handle[low(p.handle)] = who.num[p.id]; who.crc.emplace(crcOf(p.handle), who.num[p.id]); }
   if(missing)
   {
      say("!%d of Mystic's %zu users aren't in PB-X under their number: import the users first (pbximport users)%s", missing, people.size(), dry ? "" : "; nothing is changed");
      if(!dry) return 3;
   }
   S nodes;
   for(const BbsRow& r : bbs_online()) nodes += (nodes.empty() ? "" : ", ") + r[0];
   if(!nodes.empty() && !offline && !dry)
   {
      say("!somebody is online in PB-X (node %s): stop pbxd first; nothing is changed.  When pbxd is stopped and this is left over from a call that was cut off, add --offline", nodes.c_str());
      return 1;
   }

   /* ---- which area is which: never by number */
   PbxSettings st;
   st.load(bbs_dos.c_str());
   const int mailArea = atoi(st.get("Email", "MailArea", "0").c_str());
   FtnConfig fc;
   const bool ftn = there(bbs_host(bbs_dos + "FTN.INI")) && fc.load(bbs_dos.c_str());
   std::map<int, MsgArea> areas;
   for(int n = 1, top = MsgArea::highAreaNum(); n <= top; n++) { MsgArea ma; if(ma.read(n) && ma.name[0]) areas[n] = ma; }
   auto only = [&](const S& what, auto same) { int f = 0; for(auto& x : areas) if(same(x.second)) { if(f) { say("!two PB-X areas fit Mystic's %s: %d and %d", what.c_str(), f, x.first); return -1; } f = x.first; } return f; };
   auto tagIs = [](const S& t) { return [t](const MsgArea& m) { return low(bbs_trim(m.tag)) == t; }; };
   auto nameIs = [](const S& t) { return [t](const MsgArea& m) { return low(bbs_trim(m.name)) == t; }; };
   int errors = 0;
   std::map<int, const Base *> taken;
   std::set<S> used;
   for(Base& b : bases)
   {
      const S label = b.tag.empty() ? b.name : b.tag;
      for(const S& k : { low(b.tag), low(b.file), low(b.name) })
         if(!k.empty() && given.count(k) && !b.area)
         {
            used.insert(k);
            b.area = only(label, tagIs(given[k]));
            if(!b.area) b.area = only(label, nameIs(given[k]));
            if(!b.area) { say("!--area: PB-X has no area with the tag or name %s", given[k].c_str()); b.area = -1; }
         }
      if(!b.area && b.mail && areas.count(mailArea)) b.area = mailArea;
      if(!b.area && b.net == NET_NETMAIL && ftn && areas.count(fc.netmailArea)) b.area = fc.netmailArea;
      if(!b.area && b.net == NET_LOCAL && low(b.tag) == "dupes" && ftn && areas.count(fc.dupeArea)) b.area = fc.dupeArea;
      if(!b.area && !b.tag.empty()) b.area = only(label, tagIs(low(b.tag)));
      if(!b.area && b.tag.empty()) b.area = only(label, nameIs(low(b.name)));
      if(b.area < 0) { errors++; b.area = 0; continue; }
      if(!b.area) continue;
      if(areas[b.area].msgBaseType != MSGBASE_JAM) { say("!PB-X's area %d (%s) isn't a JAM area", b.area, areas[b.area].name); errors++; }
      if(b.priv && areas[b.area].msgType == MSG_PUB) say("note: %s is private in Mystic, PB-X's area %d is for public messages: its messages come over as private", b.name.c_str(), b.area);
      if(!taken.emplace(b.area, &b).second) { say("!PB-X's area %d (%s) fits two of Mystic's: %s and %s", b.area, areas[b.area].name, taken[b.area]->name.c_str(), b.name.c_str()); errors++; }
   }
   for(auto& g : given) if(!used.count(g.first)) { say("!--area: Mystic has no area with the tag, file or name %s", g.first.c_str()); errors++; }

   /* ---- PB-X's own list of areas: the missing ones, and limits that would clean
      away at the first pbxmaint what has just come over */
   const S areaFile = bbs_host(bbs_dos + "MESSAGES.PB"), groupFile = bbs_host(bbs_dos + "MGROUPS.PB");
   std::vector<_MsgArea> list;
   std::vector<_AreaGroup> groups;
   read_all(areaFile, list);
   read_all(groupFile, groups);
   bool listNew = false, groupsNew = false;
   int madeAreas = 0;
   {
      /* our addresses in Mystic, for the areas that go by one */
      S mc;
      if(!bbs_read_file(from + "/mystic.dat", mc)) bbs_read_file(md + "/mystic.dat", mc);
      auto word = [&](size_t o) { return int((unsigned char)mc[o]) | int((unsigned char)mc[o + 1]) << 8; };
      auto address = [&](int n) { FtnAddr x; const size_t o = 2373 + size_t(n - 1) * 8; if(n >= 1 && n <= 50 && mc.size() >= 4573) { x.zone = word(o); x.net = word(o + 2); x.node = word(o + 4); x.point = word(o + 6); } return x; };
      auto domain = [&](int n) { return n >= 1 && n <= 50 && mc.size() >= 4573 ? pstr(mc, 2823 + size_t(n - 1) * 9, 8) : S(); };
      auto akaOf = [&](const FtnAddr& x) { for(size_t i = 0; i < fc.akas.size(); i++) if(x.zone && fc.akas[i].zone == x.zone && fc.akas[i].net == x.net && fc.akas[i].node == x.node && fc.akas[i].point == x.point) return int(i); return -1; };
      std::set<size_t> newGroups;
      auto group = [&](const S& name, int level) -> int
      {
         size_t i = 0, hole = groups.size();
         for(; i < groups.size(); i++)
         {
            S g(groups[i].name, strnlen(groups[i].name, sizeof groups[i].name));
            if(low(bbs_trim(g)) == low(name))
            {
               /* a group made here is open to whoever may read one of its areas */
               if(newGroups.count(i) && level < groups[i].level) groups[i].level = uint16_t(level);
               return int(i) + 1;
            }
            if(g.empty() && hole == groups.size()) hole = i;
         }
         if(hole >= 255) return 0;
         _AreaGroup g;
         memset((void *)&g, 0, sizeof g);
         fill(g.name, sizeof g.name, name);
         g.level = uint16_t(level);
         if(hole == groups.size()) groups.push_back(g); else groups[hole] = g;
         newGroups.insert(hole);
         groupsNew = true;
         say("new group %d: %s", int(hole) + 1, name.c_str());
         return int(hole) + 1;
      };
      std::set<S> paths, noAka;
      for(auto& x : areas) paths.insert(low(S(x.second.path)));
      if(make && !errors) for(Base& b : bases)
      {
         if(b.area) continue;
         _MsgArea m;
         memset((void *)&m, 0, sizeof m);
         const int n = int(list.size()) + 1;          /* a number that no area had */
         if(n > 10000) { say("!no more than 10000 areas"); errors++; break; }
         m.areaNum = uint16_t(n);
         fill(m.name, sizeof m.name, b.name);
         fill(m.tag, sizeof m.tag, b.tag);
         fill(m.qwkname, sizeof m.qwkname, b.qwk);
         fill(m.origin, sizeof m.origin, b.origin);
         m.msgType = b.priv ? MSG_PVT : MSG_PUB;
         m.msgKind = b.net == NET_NETMAIL ? MSG_NET : b.net == NET_ECHO && !b.tag.empty() ? MSG_ECHO : MSG_LOCAL;
         m.msgBaseType = MSGBASE_JAM;
         m.flags = b.flags & MB_REALNAMES ? 0 : 3;
         int lv[3];
         for(int k = 0; k < 3; k++)
         {
            Acs s(b.acs[k]);
            lv[k] = s.level();
            if(lv[k] == Acs::NOBODY) lv[k] = 255;
            if(!s.exact) say("note: %s: access \"%s\" can't be said with a level alone: %d", b.name.c_str(), b.acs[k].c_str(), lv[k]);
         }
         m.readLevel = uint16_t(lv[0]); m.writeLevel = uint16_t(lv[1]); m.sysopLevel = uint16_t(lv[2] ? lv[2] : 255);
         m.maxMsgs = uint16_t(b.max); m.msgKillDays = uint16_t(b.days);
         S folder = cfg.msgpath[0] ? S(cfg.msgpath) : bbs_dos + "MSGBASE\\", file;
         if(folder.back() != '\\' && folder.back() != '/') folder += '\\';
         for(char c : b.file) file += isalnum((unsigned char)c) || strchr(".-_", c) ? char(toupper((unsigned char)c)) : '_';
         S path = folder + file;
         for(int k = 2; paths.count(low(path)); k++) path = folder + file + "_" + std::to_string(k);
         if(path.size() > 76) { say("!%s: the path is too long: %s", b.name.c_str(), path.c_str()); errors++; continue; }
         paths.insert(low(path));
         fill(m.path, sizeof m.path, path);
         const S net = b.net == NET_LOCAL || b.tag.empty() ? S("Local Bases") : domain(b.addr);
         int g = net.empty() ? 0 : group(net, m.readLevel);
         if(g) m.groups[0] = uint8_t(g); else m.allGroups = true;
         list.push_back(m);
         listNew = true;
         MsgArea ma;
         static_cast<_MsgArea&>(ma) = m;
         ma.msgBase = jamMsgBase;
         areas[n] = ma;
         taken.emplace(n, &b);
         b.area = n;
         madeAreas++;
      }
      for(Base& b : bases)
      {
         if(!b.area || size_t(b.area) > list.size()) continue;
         _MsgArea& m = list[size_t(b.area) - 1];
         const bool strict = m.rcvKillDays || (m.msgKillDays && (!b.days || m.msgKillDays < b.days)) || (m.maxMsgs && (!b.max || m.maxMsgs < b.max));
         if(strict)
         {
            say("area %d %s would clean away what comes over (%d days after reading, %d days, %d messages): now as in Mystic (%d days, %d messages; 0 = no limit)", b.area, m.name, m.rcvKillDays, m.msgKillDays, m.maxMsgs, b.days, b.max);
            m.rcvKillDays = 0; m.msgKillDays = uint16_t(b.days); m.maxMsgs = uint16_t(b.max);
            listNew = true;
         }
         if(!make || m.msgKind != MSG_ECHO) continue;
         const FtnAddr x = address(b.addr);
         const int k = akaOf(x);
         if(k < 0) { if(x.zone) noAka.insert(x.str()); }
         else if(m.aka != k) { m.aka = uint16_t(k); listNew = true; }
      }
      for(const S& x : noAka) say("note: %s isn't among PB-X's addresses yet, so its areas have another one for now.  Once it is, run this again (--make-areas) BEFORE anybody posts there", x.c_str());
      if(madeAreas) say("new areas: %d", madeAreas);
   }

   std::vector<Job> jobs;
   std::map<S, int> paths;
   long there1 = 0;
   for(Base& b : bases)
   {
      if(!b.area) continue;
      Job j;
      j.b = &b; j.ma = areas[b.area];
      j.to = bbs_host(S(j.ma.path) + ".JHR");
      j.to.resize(j.to.size() - 4);
      auto p = paths.emplace(low(j.to), b.area);
      if(!p.second) { say("!PB-X's areas %d and %d have the same files", p.first->second, b.area); errors++; }
      In h;
      JamFileHeader fh;
      if(h.open(with(j.to, ".JHR")) && h.read(0, &fh, sizeof fh) && fh.signature == JAM_SIGNATURE && fh.activeMsgs) { there1 += long(fh.activeMsgs); }
      jobs.push_back(j);
   }
   if(errors) { say("!nothing is changed"); return 1; }
   if(jobs.empty()) { say("!none of Mystic's %zu areas has a partner in PB-X; nothing is changed", bases.size()); return 1; }
   say("Mystic: %zu areas; %zu have their partner in PB-X, with %ld messages in them now", bases.size(), jobs.size(), there1);
   if(there1 && !replace)
   {
      say("!these areas aren't empty.  With --replace the messages in them go into a backup and Mystic's come instead%s", dry ? "" : "; nothing is changed");
      if(!dry) return 3;
   }

   /* ---- not while pbxtoss runs */
   S lock;
   if(ftn && !dry)
   {
      ftn_mkdirs(fc.workDir);
      lock = fc.workDir + "/PBXTOSS";
      if(!ftn_bso_lock(lock)) { say("!pbxtoss is running (%s.bsy); nothing is changed", lock.c_str()); return 1; }
   }
   struct Unlock { const S& l; ~Unlock() { if(!l.empty()) ftn_bso_unlock(l); } } unlock{ lock };

   /* ---- room for it */
   long long need = 0;
   for(Job& j : jobs)
   {
      std::error_code ec;
      if(!dry) ftn_mkdirs(fs::path(j.to).parent_path().string());
      if(!j.b->from.empty()) for(const char *e : EXT) { auto z = fs::file_size(with(j.b->from, e), ec); if(!ec) need += (long long)z; }
   }
   {
      std::error_code ec;
      auto sp = fs::space(fs::path(jobs[0].to).parent_path(), ec);
      if(ec) sp = fs::space(bbs_sys, ec);
      if(!ec)
      {
         say("needs about %s, free are %s", mb(need).c_str(), mb((long long)sp.available).c_str());
         if((long long)sp.available < need + (200LL << 20)) { say("!that isn't enough room%s", dry ? "" : "; nothing is changed"); if(!dry) return 1; }
      }
   }

   /* ---- write all of it beside the old files */
   std::set<uint64_t> dupes;
   auto scrap = [&] { for(Job& j : jobs) for(const char *e : EXT) { std::error_code ec; fs::remove(j.to + ".N" + (e + 2), ec); fs::remove(areaFile + ".new", ec); fs::remove(groupFile + ".new", ec); } };
   const U now = U(time(nullptr));
   const U young = now - U(fc.dupeDays > 0 ? fc.dupeDays : 365) * 86400u;
   Count all;
   for(Job& j : jobs)
   {
      What w;
      w.dry = dry;
      S tag;
      if(j.b->net == NET_ECHO) tag = j.b->tag;        /* also when the echo isn't linked in PB-X yet */
      w.tag = tag; w.young = young;
      if(ftn && (!tag.empty() || j.b->area == fc.netmailArea)) w.dupes = &dupes;
      S why;
      bool ok = false;
      for(int t = 0; t < 3 && !ok; t++) { ok = convert(j, who, w, why); if(!ok && why != "busy") break; }
      if(!ok && why == "busy" && dry) { say("note: Mystic is writing in %s right now", j.b->name.c_str()); ok = true; }
      if(!ok)
      {
         if(why == "busy") why = "Mystic keeps writing in it: stop Mystic first";
         scrap();
         say("!%s: %s; nothing is changed", j.b->name.c_str(), why.c_str());
         return 1;
      }
      const Count& n = j.n;
      S more;
      auto add = [&](long k, const char *t) { if(k) more += ", " + std::to_string(k) + " " + t; };
      add(n.unsent, "were still waiting to be sent"); add(j.b->priv ? 0 : n.priv, "private"); add(n.gone, "deleted ones left out"); add(n.bad, "DAMAGED ones left out");
      add(n.cut, "with fewer control lines"); add(n.future, "dated in the future: now the day they came"); add(n.names, "from handle to real name"); add(n.attach, "with a file (files don't come over)");
      say("%-28.28s -> %3d %-28.28s %7ld messages, %3ld last-read marks%s%s", (j.b->tag.empty() ? j.b->name : j.b->tag).c_str(), j.b->area, j.ma.name, n.msgs, n.marks, more.c_str(),
          j.b->from.empty() ? " (Mystic has no files for it)" : "");
      all.msgs += n.msgs; all.gone += n.gone; all.bad += n.bad; all.unsent += n.unsent; all.marks += n.marks; all.noUser += n.noUser; all.nobody += n.nobody; all.bytes += n.bytes;
   }
   int alone = 0;
   for(const Base& b : bases)
      if(!b.area)
      {
         JamFileHeader fh;
         In h;
         long k = !b.from.empty() && h.open(with(b.from, ".JHR")) && h.read(0, &fh, sizeof fh) ? long(fh.activeMsgs) : 0;
         say("!NOT brought over: Mystic's %s%s%s%s, %ld messages: no such area in PB-X (--make-areas makes it)", b.name.c_str(), b.tag.empty() ? "" : " (", b.tag.c_str(), b.tag.empty() ? "" : ")", k);
         alone++;
      }
   for(auto& x : areas) if(!taken.count(x.first)) say("only in PB-X, not touched: %d %s", x.first, x.second.name);
   if(all.nobody) say("note: %ld letters are to somebody who isn't a user any more: only the sysop sees them", all.nobody);
   if(all.noUser) say("note: %ld last-read marks belong to users who are gone", all.noUser);
   if(all.bad) say("!%ld damaged messages can't come over", all.bad);
   say("total: %ld messages in %zu areas, %s; %ld last-read marks; %ld were still waiting to be sent and won't be", all.msgs, jobs.size(), mb(all.bytes).c_str(), all.marks, all.unsent);
   if(dry) { say("messages: nothing changed (-n)"); return 0; }

   /* ---- the backup is the old files themselves */
   const S data = pbx_data_dir() ? bbs_dos + "DATA\\" : bbs_dos;
   char when[40];
   time_t t = time(nullptr);
   strftime(when, sizeof when, "%Y%m%d-%H%M%S", localtime(&t));
   pbx_mkdir(bbs_host(data + "MSGBAK").c_str());
   S bak = bbs_host(data + "MSGBAK\\" + when);
   for(int i = 2; there(bak); i++) bak = bbs_host(data + "MSGBAK\\" + when + "-" + std::to_string(i));
   std::error_code ec;
   fs::create_directory(bak, ec);
   FILE *lf = ec ? nullptr : fopen((bak + "/AREAS.TXT").c_str(), "wt");
   if(!lf) { scrap(); say("!can't make the backup %s; nothing is changed", bak.c_str()); return 1; }
   if((listNew && !write_new(areaFile, list)) || (groupsNew && !write_new(groupFile, groups)))
   {
      fclose(lf); scrap(); fs::remove_all(bak, ec);
      say("!can't write %s.new; nothing is changed", areaFile.c_str());
      return 1;
   }
   msgbase.close();                                    /* the list of areas, too */
   std::vector<std::pair<S, S>> undo;                  /* now there, was there ("" = new) */
   S trouble;
   for(Job& j : jobs)
      for(const char *e : EXT)
      {
         if(!trouble.empty()) break;
         const S live = with(j.to, e), keep = bak + "/" + std::to_string(j.b->area) + e;
         if(there(live))
         {
            fprintf(lf, "%d%s = %s\n", j.b->area, e, live.c_str());
            fs::rename(live, keep, ec);
            if(ec) { trouble = live; break; }
            undo.push_back({ keep, live });
         }
         fs::rename(j.to + ".N" + (e + 2), live, ec);
         if(ec) { trouble = live; break; }
         undo.push_back({ "", live });
      }
   for(const S *f : { listNew ? &areaFile : nullptr, groupsNew ? &groupFile : nullptr })
      if(f && trouble.empty())
      {
         const S keep = bak + "/" + fs::path(*f).filename().string();
         if(there(*f))
         {
            fprintf(lf, "%s = %s\n", fs::path(*f).filename().string().c_str(), f->c_str());
            fs::rename(*f, keep, ec);
            if(ec) { trouble = *f; break; }
            undo.push_back({ keep, *f });
         }
         fs::rename(*f + ".new", *f, ec);
         if(ec) { trouble = *f; break; }
         undo.push_back({ "", *f });
      }
   if(fclose(lf) && trouble.empty()) trouble = bak + "/AREAS.TXT";
   std::set<int> nums;
   for(Job& j : jobs) nums.insert(j.b->area);
   if(!trouble.empty())
   {
      int bad = 0;
      for(size_t i = undo.size(); i-- > 0; )
      {
         if(undo[i].first.empty()) fs::remove(undo[i].second, ec); else fs::rename(undo[i].first, undo[i].second, ec);
         if(ec) { say("!%s can't be put back; the old one is in %s", undo[i].second.c_str(), bak.c_str()); bad++; }
      }
      scrap();
      if(!bad) fs::remove_all(bak, ec);
      say("!can't replace %s (is a PB-X program still running?)%s", trouble.c_str(), bad ? "" : ": the old messages are back, nothing is changed");
      return 1;
   }

   /* ---- what went by the old numbers starts anew: pointers of the gateways,
      waiting email and attachments of the messages that were there */
   int bad = 0;
   auto first = [](const S& l, int x) { return atoi(l.c_str()) == x && isdigit((unsigned char)l[0]); };
   auto after = [](const S& l, int x) { S k = l.substr(0, l.find(' ')); size_t c = k.rfind(':'); return c != S::npos && k.substr(c + 1) == std::to_string(x); };
   const S news = bbs_host(data + "NEWS"), qwk = bbs_host(data + "QWKNET"), mail = bbs_host(data + "MAIL");
   for(const S& d : { news, qwk, mail }) fs::create_directory(bak + "/" + fs::path(d).filename().string(), ec);
   if(!drop_lines(with(news + "/PBXNEWS", ".PTR"), bak + "/NEWS", nums, first)) bad++;
   if(!drop_lines(with(qwk + "/PBXQWK", ".PTR"), bak + "/QWKNET", nums, after)) bad++;
   if(!drop_lines(with(mail + "/FORWARD", ".PTR"), bak + "/MAIL", nums, first)) bad++;
   for(int n : nums) for(const S& d : { news, qwk }) if(!move_away(with(d + "/A" + std::to_string(n), ".IDS"), bak + "/" + fs::path(d).filename().string())) bad++;
   if(nums.count(mailArea))
   {
      std::vector<S> old = { with(mail + "/QUEUE", ".TXT") };
      for(const S& f : ftn_list_dir(mail)) if(low(f).compare(0, 4, "out_") == 0) old.push_back(mail + "/" + f);
      for(const S& f : old) if(!move_away(f, bak + "/MAIL")) bad++;
   }
   {
      S att = st.get("Email", "AttachDir");
      if(att.empty()) att = bbs_dos + "MAILATT\\";
      att = bbs_host(att);
      std::vector<S> old;
      for(fs::directory_iterator it(att, ec), e; !ec && it != e; it.increment(ec))
      {
         S f = it->path().filename().string();
         size_t u = f.find('_');
         if(u != S::npos && nums.count(atoi(f.c_str())) && std::to_string(atoi(f.c_str())).size() == u) old.push_back(it->path().string());
      }
      if(!old.empty()) fs::create_directory(bak + "/MAILATT", ec);
      for(const S& f : old) if(!move_away(f, bak + "/MAILATT")) bad++;
   }
   if(bad) say("!%d files that go with the old messages (DATA\\NEWS, QWKNET, MAIL, attachments) couldn't be put away: is a PB-X program still running?  Run it again", bad);

   /* ---- the dupe list: mail Mystic has had isn't new when a hub sends it again */
   if(!dupes.empty())
   {
      FtnDupes db;
      const S p = fc.workDir + "/DUPES.DAT";
      bool ok = db.load(p, fc.dupeDays);
      for(uint64_t h : dupes) if(ok) ok = db.add(h);
      if(ok) say("dupe list: %zu entries from the last %d days", dupes.size(), fc.dupeDays);
      else { say("!%s can't be written: run it again, or old mail that comes in again may count as new", p.c_str()); bad++; }
   }
   say("messages: %ld came over; what was there is in %s%s", all.msgs, bak.c_str(), alone ? "; see above for the areas that were NOT brought over" : "");
   return bad ? 1 : 0;
}
