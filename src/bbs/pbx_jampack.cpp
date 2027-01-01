/*
 * pbx_jampack.cpp - PB-X: upkeep of JAM message bases (pbxmaint messages,
 * docs/MAINT.md): purge, pack, link.
 *
 * Packing: the new files are written next to the old ones first (.PHR .PDT
 * .PDX), without a lock.  Then, under JAM's own lock and only when nobody has
 * the base open and nothing changed meanwhile, they are copied over the old
 * ones.  A flag file names the base while that copy runs: after a power
 * failure jam_recover() does the copy again.  A message keeps its number, so
 * last-read marks, reply links and the pointers of pbxtoss and pbxqwk stay
 * right.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include <fcntl.h>
#include <sys/stat.h>
#include "pbx_jampack.hpp"
#ifdef _WIN32
#  include <io.h>
#  include <share.h>
#  include <sys/locking.h>
#  include <windows.h>
#  define SEEK64 _lseeki64
#  define READ _read
#  define WRITE _write
#  define CLOSE _close
#else
#  include <dirent.h>
#  include <unistd.h>
#  define SEEK64 lseek
#  define READ ::read
#  define WRITE ::write
#  define CLOSE ::close
#endif

typedef std::string S;
typedef uint32_t U;

#pragma pack(push, 1)
struct FileHdr { U sig, created, mod, active, pw, base; uint8_t rest[1000]; };
struct Hdr
{
   U sig; uint16_t rev, res;
   U subLen, timesRead, msgidCrc, replyCrc, replyTo, reply1, replyNext, written, received, processed, num, attr, attr2, off, len, pw, cost;
};
struct Idx { U crc, off; };
struct Sub { uint16_t id, hi; U len; };
#pragma pack(pop)
static_assert(sizeof(FileHdr) == 1024 && sizeof(Hdr) == 76 && sizeof(Idx) == 8, "JAM records");
static const U SIG = 0x004D414A, NONE = 0xFFFFFFFFu, DELETED = 0x80000000u;

/* one file by its descriptor: shared with everybody, 64-bit positions */
struct Fd
{
   int h = -1;
   ~Fd() { shut(); }
   void shut() { if(h >= 0) CLOSE(h); h = -1; }
   bool open(const S& p)
   {
#ifdef _WIN32
      h = _sopen(p.c_str(), _O_RDWR | _O_BINARY, _SH_DENYNO);
#else
      h = ::open(p.c_str(), O_RDWR);
#endif
      return h >= 0;
   }
   long long size() { return SEEK64(h, 0, SEEK_END); }
   bool read(long long at, void *b, size_t n)
   {
      if(SEEK64(h, at, SEEK_SET) != at) return false;
      char *c = (char *)b;
      while(n) { int k = int(READ(h, c, unsigned(std::min(n, size_t(1) << 20)))); if(k <= 0) return false; c += k; n -= size_t(k); }
      return true;
   }
   bool write(long long at, const void *b, size_t n)
   {
      if(SEEK64(h, at, SEEK_SET) != at) return false;
      const char *c = (const char *)b;
      while(n) { int k = int(WRITE(h, c, unsigned(std::min(n, size_t(1) << 20)))); if(k <= 0) return false; c += k; n -= size_t(k); }
      return true;
   }
   bool cut(long long n)
   {
#ifdef _WIN32
      return _chsize_s(h, n) == 0;
#else
      return ftruncate(h, n) == 0;
#endif
   }
   bool commit()
   {
#ifdef _WIN32
      return _commit(h) == 0;
#else
      return fsync(h) == 0;
#endif
   }
};

/* JAM's lock: the first byte of the header file */
struct Lock
{
   Fd& f; bool on = false;
   explicit Lock(Fd& x) : f(x)
   {
      for(int i = 0; i < 100 && !on; i++)
      {
#ifdef _WIN32
         _lseek(f.h, 0, SEEK_SET);
         on = _locking(f.h, _LK_NBLCK, 1) == 0;
         if(!on) Sleep(100);
#else
         struct flock l; memset(&l, 0, sizeof l); l.l_type = F_WRLCK; l.l_whence = SEEK_SET; l.l_len = 1;
         on = fcntl(f.h, F_SETLK, &l) == 0;
         if(!on) usleep(100000);
#endif
      }
   }
   ~Lock()
   {
      if(!on || f.h < 0) return;
#ifdef _WIN32
      _lseek(f.h, 0, SEEK_SET);
      _locking(f.h, _LK_UNLCK, 1);
#else
      struct flock l; memset(&l, 0, sizeof l); l.l_type = F_UNLCK; l.l_whence = SEEK_SET; l.l_len = 1;
      fcntl(f.h, F_SETLK, &l);
#endif
   }
};

/* the name with this extension, as it is on the disk */
static S
file(const S& base, const char *ext)
{
   S p = base + ext;
#ifndef _WIN32
   struct stat st;
   if(!stat(p.c_str(), &st)) return p;
   size_t sl = p.rfind('/');
   S dir = sl == S::npos ? "." : p.substr(0, sl), want = p.substr(sl == S::npos ? 0 : sl + 1);
   if(DIR *d = opendir(dir.c_str()))
   {
      while(dirent *e = readdir(d)) if(!strcasecmp(e->d_name, want.c_str())) { p = dir + "/" + e->d_name; break; }
      closedir(d);
   }
#endif
   return p;
}

/* somebody has this file open.  On Windows that counts this program too: ask before opening it */
static bool
in_use(const S& p)
{
#ifdef _WIN32
   HANDLE h = CreateFileA(p.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
   if(h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_SHARING_VIOLATION;
   CloseHandle(h);
   return false;
#else
   struct stat want, st;
   if(stat(p.c_str(), &want)) return false;
   bool found = false;
   DIR *d = opendir("/proc");
   if(!d) return false;
   while(dirent *e = readdir(d))
   {
      if(!isdigit((unsigned char)e->d_name[0]) || atoi(e->d_name) == getpid()) continue;
      S fd = S("/proc/") + e->d_name + "/fd";
      if(DIR *q = opendir(fd.c_str()))
      {
         while(dirent *x = readdir(q))
            if(!stat((fd + "/" + x->d_name).c_str(), &st) && st.st_ino == want.st_ino && st.st_dev == want.st_dev) found = true;
         closedir(q);
      }
      if(found) break;
   }
   closedir(d);
   return found;
#endif
}

struct Base
{
   Fd hr, dt, dx;
   FileHdr fh;
   std::vector<Idx> idx;
   long long hrSize = 0, dtSize = 0, dxSize = 0;
   bool open(const S& base, S& why)
   {
      if(!hr.open(file(base, ".JHR")) || !dt.open(file(base, ".JDT")) || !dx.open(file(base, ".JDX"))) { why = "it can't be opened"; return false; }
      return true;
   }
   bool load(S& why)
   {
      hrSize = hr.size(); dtSize = dt.size(); dxSize = dx.size();
      if(!hr.read(0, &fh, sizeof fh) || fh.sig != SIG) { why = "its header is damaged"; return false; }
      idx.resize(size_t(dxSize / 8));
      if(!idx.empty() && !dx.read(0, idx.data(), idx.size() * 8)) { why = "its index can't be read"; return false; }
      return true;
   }
   bool header(size_t i, Hdr& h) { return idx[i].off != NONE && (long long)idx[i].off + (long long)sizeof h <= hrSize && hr.read(idx[i].off, &h, sizeof h) && h.sig == SIG; }
};

bool
jam_scan(const S& base, std::vector<JamMsgInfo>& v, S& why)
{
   v.clear();
   Base b;
   if(!b.open(base, why)) return false;
   Lock l(b.hr);
   if(!l.on) { why = "it is locked"; return false; }
   if(!b.load(why)) return false;
   for(size_t i = 0; i < b.idx.size(); i++)
   {
      Hdr h;
      if(b.idx[i].crc == NONE || !b.header(i, h) || (h.attr & DELETED)) continue;
      JamMsgInfo m;
      m.num = long(b.fh.base + i); m.written = h.written; m.received = h.received; m.processed = h.processed; m.attribute = h.attr;
      v.push_back(m);
   }
   return true;
}

bool
jam_deleted(const S& base, std::vector<JamGone>& v, S& why)
{
   v.clear();
   Base b;
   if(!b.open(base, why)) return false;
   Lock l(b.hr);
   if(!l.on) { why = "it is locked"; return false; }
   if(!b.load(why)) return false;
   for(size_t i = 0; i < b.idx.size(); i++)
   {
      Hdr h;
      if(b.idx[i].crc != NONE || !b.header(i, h) || !(h.attr & DELETED) || h.num != b.fh.base + U(i)) continue;
      const long long at = (long long)b.idx[i].off + (long long)sizeof h;
      if(h.subLen > 1000000 || at + (long long)h.subLen > b.hrSize) continue;
      std::vector<char> s(h.subLen + 1);
      if(h.subLen && !b.hr.read(at, s.data(), h.subLen)) continue;
      JamGone g;
      g.num = long(h.num); g.written = h.written; g.processed = h.processed; g.local = h.attr & 1;
      for(size_t p = 0; p + sizeof(Sub) <= h.subLen;)
      {
         Sub x;
         memcpy(&x, s.data() + p, sizeof x);
         p += sizeof x;
         if(x.len > h.subLen - p) break;
         if(x.id == 2) g.from.assign(s.data() + p, x.len);           /* the sender's name */
         if(x.id == 4) g.msgid.assign(s.data() + p, x.len);
         p += x.len;
      }
      v.push_back(g);
   }
   return true;
}

long
jam_delete(const S& base, const std::vector<long>& nums, S& why)
{
   if(nums.empty()) return 0;
   Base b;
   if(!b.open(base, why)) return 0;
   Lock l(b.hr);
   if(!l.on) { why = "it is locked"; return 0; }
   if(!b.load(why)) return 0;
   long n = 0;
   for(long num : nums)
   {
      size_t i = size_t(num - long(b.fh.base));
      Hdr h;
      if(num < long(b.fh.base) || i >= b.idx.size() || b.idx[i].crc == NONE || !b.header(i, h) || (h.attr & DELETED)) continue;
      h.attr |= DELETED;
      h.len = 0;
      if(!b.hr.write(b.idx[i].off, &h, sizeof h)) { why = "it can't be written"; break; }
      b.idx[i].crc = NONE;
      if(!b.dx.write((long long)i * 8, &b.idx[i], 8)) { why = "its index can't be written"; break; }
      if(b.fh.active) b.fh.active--;
      n++;
   }
   if(n) { b.fh.mod++; b.hr.write(0, &b.fh, sizeof b.fh); }
   return n;
}

/* the new file over the old one, in the same file (others may have it open) */
static bool
over(const S& from, Fd& to)
{
   FILE *f = fopen(from.c_str(), "rb");
   if(!f) return false;
   std::vector<char> b(1 << 20);
   long long at = 0;
   size_t k;
   bool ok = true;
   while(ok && (k = fread(b.data(), 1, b.size(), f)) > 0) { ok = to.write(at, b.data(), k); at += (long long)k; }
   if(ferror(f)) ok = false;
   fclose(f);
   return ok && to.cut(at) && to.commit();
}

static void drop(const S& base) { for(const char *e : { ".PHR", ".PDT", ".PDX" }) remove((base + e).c_str()); }

int
jam_pack(const S& base, const S& flag, JamPacked& p, S& why, bool dry)
{
   p = JamPacked();
   for(int tries = 0; tries < 3; tries++)
   {
      const bool used = in_use(file(base, ".JHR"));
      Base b;
      if(!b.open(base, why)) return -1;
      if(!b.load(why)) return -1;
      p.live = p.dropped = 0;
      p.before = b.hrSize + b.dtSize + b.dxSize;
      /* what stays, and whether there is anything to win */
      long long need = 1024;
      size_t lead = 0;
      bool seen = false;
      std::vector<Hdr> hs(b.idx.size());
      std::vector<char> keep(b.idx.size(), 0);
      long long text = 0;
      for(size_t i = 0; i < b.idx.size(); i++)
      {
         if(b.idx[i].crc == NONE) { if(!seen) lead++; p.dropped++; continue; }
         if(!b.header(i, hs[i])) { why = "message " + std::to_string(b.fh.base + i) + " is damaged"; return -1; }
         if(hs[i].attr & DELETED) { if(!seen) lead++; p.dropped++; continue; }
         if((long long)b.idx[i].off + (long long)sizeof(Hdr) + hs[i].subLen > b.hrSize || (long long)hs[i].off + hs[i].len > b.dtSize)
         { why = "message " + std::to_string(b.fh.base + i) + " is damaged"; return -1; }
         keep[i] = 1; seen = true; p.live++;
         need += (long long)sizeof(Hdr) + hs[i].subLen;
         text += hs[i].len;
      }
      p.after = need + text + (long long)(b.idx.size() - lead) * 8;
      if(p.after >= p.before) return 0;
      if(used) { why = "somebody has it open"; return -1; }
      if(dry) return 1;

      /* the new files */
      FILE *hr = fopen((base + ".PHR").c_str(), "wb"), *dt = fopen((base + ".PDT").c_str(), "wb"), *dx = fopen((base + ".PDX").c_str(), "wb");
      bool ok = hr && dt && dx;
      FileHdr fh = b.fh;
      fh.active = U(p.live); fh.mod++; fh.base += U(lead);
      if(ok) ok = fwrite(&fh, sizeof fh, 1, hr) == 1;
      long long hat = 1024, tat = 0;
      std::vector<char> buf;
      for(size_t i = lead; ok && i < b.idx.size(); i++)
      {
         Idx x = { NONE, NONE };
         if(keep[i])
         {
            Hdr h = hs[i];
            x.crc = b.idx[i].crc; x.off = U(hat);
            buf.resize(size_t(h.subLen) + h.len);
            if((h.subLen && !b.hr.read((long long)b.idx[i].off + (long long)sizeof h, buf.data(), h.subLen)) || (h.len && !b.dt.read(h.off, buf.data() + h.subLen, h.len))) { ok = false; break; }
            h.off = U(tat);
            ok = fwrite(&h, sizeof h, 1, hr) == 1 && (!h.subLen || fwrite(buf.data(), h.subLen, 1, hr) == 1) && (!h.len || fwrite(buf.data() + h.subLen, h.len, 1, dt) == 1);
            hat += (long long)sizeof h + h.subLen; tat += h.len;
         }
         if(ok) ok = fwrite(&x, sizeof x, 1, dx) == 1;
      }
      for(FILE *f : { hr, dt, dx }) if(f && fclose(f)) ok = false;
      if(!ok || hat != need || tat != text) { drop(base); why = "the new files can't be written (disk full?)"; return -1; }

      /* now over the old ones */
      bool changed = false;
      b.hr.shut(); b.dt.shut(); b.dx.shut();
      if(in_use(file(base, ".JHR"))) { drop(base); why = "somebody has it open"; return -1; }
      if(!b.open(base, why)) { drop(base); return -1; }
      {
         Lock l(b.hr);
         if(!l.on) { drop(base); why = "it is locked"; return -1; }
         FileHdr now;
         changed = !b.hr.read(0, &now, sizeof now) || memcmp(&now, &b.fh, sizeof now) || b.hr.size() != b.hrSize || b.dt.size() != b.dtSize || b.dx.size() != b.dxSize;
         if(!changed)
         {
            FILE *f = fopen(flag.c_str(), "wb");
            if(!f || fprintf(f, "%s\n", base.c_str()) < 0 || fclose(f)) { drop(base); why = "can't write " + flag; return -1; }
            if(!over(base + ".PDT", b.dt) || !over(base + ".PDX", b.dx) || !over(base + ".PHR", b.hr))
            { why = "the new files can't be copied over the old ones; it is tried again at the next start"; return -1; }
            remove(flag.c_str());
         }
      }
      drop(base);
      if(!changed) return 1;
   }
   why = "it keeps changing";
   return -1;
}

bool
jam_recover(const S& flag, S& msg)
{
   FILE *f = fopen(flag.c_str(), "rb");
   if(!f) return false;
   char b[1100] = "";
   if(!fgets(b, sizeof b, f)) b[0] = 0;
   fclose(f);
   S base = b, why;
   while(!base.empty() && (base.back() == '\n' || base.back() == '\r')) base.pop_back();
   struct stat st;
   Base x;
   if(base.empty() || stat((base + ".PHR").c_str(), &st) || stat((base + ".PDT").c_str(), &st) || stat((base + ".PDX").c_str(), &st))
   {
      msg = "packing " + base + " was cut off, and its new files are gone";
      remove(flag.c_str());
      return true;
   }
   if(!x.open(base, why)) { msg = "!packing " + base + " was cut off: " + why; return true; }
   {
      Lock l(x.hr);
      if(!l.on || !over(base + ".PDT", x.dt) || !over(base + ".PDX", x.dx) || !over(base + ".PHR", x.hr)) { msg = "!packing " + base + " was cut off and can't be finished now"; return true; }
      remove(flag.c_str());
   }
   drop(base);
   msg = "packing " + base + " was cut off; it is finished now";
   return true;
}

static S
subject(S s, bool& re)
{
   re = false;
   for(;;)
   {
      size_t a = s.find_first_not_of(" \t");
      s = a == S::npos ? S() : s.substr(a);
      if(s.size() >= 3 && tolower((unsigned char)s[0]) == 'r' && tolower((unsigned char)s[1]) == 'e')
      {
         size_t k = 2;
         if(s[k] == '[' || s[k] == '^') { while(k < s.size() && s[k] != ':') k++; }                /* Re[2]: Re^2: */
         if(k < s.size() && s[k] == ':') { s.erase(0, k + 1); re = true; continue; }
      }
      break;
   }
   while(!s.empty() && s.back() == ' ') s.pop_back();
   for(char& c : s) c = char(tolower((unsigned char)c));
   return s;
}

long
jam_link(const S& base, S& why, bool dry)
{
   Base b;
   if(!b.open(base, why)) return -1;
   Lock l(b.hr);
   if(!l.on) { why = "it is locked"; return -1; }
   if(!b.load(why)) return -1;
   const size_t n = b.idx.size();
   struct M { Hdr h; S id, reply, subj; bool re = false; long parent = -1, first = -1, next = -1, last = -1; };
   std::vector<M> m(n);
   std::vector<char> live(n, 0);
   std::unordered_map<S, size_t> ids;
   std::vector<char> sf;
   for(size_t i = 0; i < n; i++)
   {
      if(b.idx[i].crc == NONE || !b.header(i, m[i].h) || (m[i].h.attr & DELETED)) continue;
      live[i] = 1;
      U len = m[i].h.subLen;
      if((long long)b.idx[i].off + (long long)sizeof(Hdr) + len > b.hrSize) continue;
      sf.resize(len);
      if(len && !b.hr.read((long long)b.idx[i].off + (long long)sizeof(Hdr), sf.data(), len)) continue;
      for(size_t k = 0; k + sizeof(Sub) <= sf.size(); )
      {
         Sub s;
         memcpy(&s, sf.data() + k, sizeof s);
         k += sizeof s;
         if(s.len > sf.size() - k) break;
         S d(sf.data() + k, s.len);
         k += s.len;
         if(s.id == 4) m[i].id = d; else if(s.id == 5) m[i].reply = d; else if(s.id == 6) m[i].subj = subject(d, m[i].re);
      }
      if(!m[i].id.empty()) ids[m[i].id] = i;
   }
   std::unordered_map<S, size_t> last;                       /* subject -> the newest message with it so far */
   for(size_t i = 0; i < n; i++)
   {
      if(!live[i]) continue;
      long p = -1;
      auto it = m[i].reply.empty() ? ids.end() : ids.find(m[i].reply);
      if(it != ids.end() && it->second != i) p = long(it->second);
      else if(m[i].h.replyTo >= b.fh.base && m[i].h.replyTo - b.fh.base < n && live[m[i].h.replyTo - b.fh.base] && m[i].h.replyTo - b.fh.base < i) p = long(m[i].h.replyTo - b.fh.base);
      else if(m[i].re && !m[i].subj.empty()) { auto s = last.find(m[i].subj); if(s != last.end()) p = long(s->second); }
      m[i].parent = p;
      if(!m[i].subj.empty()) last[m[i].subj] = i;
   }
   /* an answer that came before its question is fine, a circle isn't */
   std::vector<size_t> seen(n, 0);                           /* the walk that came by here, from 1 */
   for(size_t i = 0; i < n; i++)
      for(long a = long(i); a >= 0 && (!seen[size_t(a)] || seen[size_t(a)] == i + 1); a = m[size_t(a)].parent)
      {
         seen[size_t(a)] = i + 1;
         const long q = m[size_t(a)].parent;
         if(q >= 0 && seen[size_t(q)] == i + 1) { m[size_t(a)].parent = -1; break; }
      }
   for(size_t i = 0; i < n; i++)
   {
      long p = m[i].parent;
      if(p < 0) continue;
      M& q = m[size_t(p)];
      if(q.first < 0) q.first = long(i); else m[size_t(q.last)].next = long(i);
      q.last = long(i);
   }
   long changed = 0;
   auto num = [&](long i) { return i < 0 ? U(0) : U(b.fh.base + U(i)); };
   for(size_t i = 0; i < n; i++)
   {
      if(!live[i]) continue;
      Hdr& h = m[i].h;
      if(h.replyTo == num(m[i].parent) && h.reply1 == num(m[i].first) && h.replyNext == num(m[i].next)) continue;
      h.replyTo = num(m[i].parent); h.reply1 = num(m[i].first); h.replyNext = num(m[i].next);
      changed++;
      if(!dry && !b.hr.write(b.idx[i].off, &h, sizeof h)) { why = "it can't be written"; return -1; }
   }
   if(changed && !dry) { b.fh.mod++; b.hr.write(0, &b.fh, sizeof b.fh); }
   return changed;
}
