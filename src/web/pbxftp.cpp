/*
 * pbxftp.cpp - PB-X: the FTP server ([FTP] in PBX.INI, docs/FTP.md).  pbxd
 * starts it and keeps it running.
 *
 *   /                      the file area groups, Uploads, <BBSID>.QWK
 *   /<group>/<area>/       the files of an area the caller has access to
 *   /Uploads/              new files are put here
 *   <BBSID>.REP            put in / : the caller's QWK replies
 *
 * Login: the caller's BBS name and password; TLS with AUTH TLS.  A board of
 * [QWK Node N] logs in with its ID and Password and sees only its Directory.
 * Everything else, folders of the computer included, doesn't exist here.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_MsgBase
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>
#include <sys/stat.h>
#include "ftpos.hpp"
#include "netconn.hpp"
#include "proboard.hpp"
#include "pbx_access.hpp"
#include "pbx_dbglog.hpp"
#include "pbx_areaorder.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_msgc.hpp"
#include "pbx_upload.hpp"
#include "pbx_addon_host.hpp"
#include "pbx_netaddr.hpp"
#include "../addons/qwkmenu/qwkcaller.hpp"
#include "ansiscreen.hpp"
#include "bbsdata.hpp"
#include "pbx_dbglog.hpp"
#include "pbx_reload.hpp"
#include "pbx_watch.hpp"
#include "bbsfiles.hpp"
#include "session.hpp"
#ifdef _WIN32
#  include <direct.h>
#  define chdir _chdir
#else
#  include <unistd.h>
#endif
#undef min
#undef max

typedef std::string S;
extern int num_limits;

static std::mutex g_bbs;                          /* the message / user code: one at a time */
static std::atomic<bool> g_stop(false);

struct FtpSettings
{
   int port = 21, pasvFrom = 60000, pasvTo = 60100, most = 20, perAddress = 3, level = 0, uploadArea = 0, idle = 300;
   bool tlsOnly = false, qwk = true, uploads = true;
   int uploadLevel = 0;
   long long uploadMost = 50LL << 20;
   S pasvAddress, cert, key, logFile, name, tmpDos, tmp;
};
/* the ones in use.  New ones are a new object; the old one stays, calls may still be reading it */
static std::atomic<const FtpSettings *> g_settings(new FtpSettings);
static const FtpSettings& g() { return *g_settings; }

static bool yes(const S& v, bool d) { return v.empty() ? d : strchr("YyTt1", v[0]) != nullptr; }
static S lower(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static S upper(S s) { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }
static bool same(const S& a, const S& b) { return lower(a) == lower(b); }
static S U(const S& s) { return cp437_to_utf8_web(s); }

static void flog(const char *fmt, ...)
{
   static std::mutex mx;
   char b[800], t[32];
   va_list va; va_start(va, fmt); vsnprintf(b, sizeof b, fmt, va); va_end(va);
   for(char *p = b; *p; p++) if((unsigned char)*p < 32) *p = '?';       /* nothing a visitor sends can fake a line */
   time_t now = time(nullptr);
   std::lock_guard<std::mutex> l(mx);
   strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S", localtime(&now));
   if(FILE *f = fopen(g().logFile.c_str(), "ab")) { fprintf(f, "%s  %s\r\n", t, b); fclose(f); }
}

/* ------------------------------------------------- boards of a QWK network */

struct QwkBoard { S id, password, dir; };
static bool qwkBoard(const S& login, QwkBoard& b)
{
   PbxSettings st;
   st.load(bbs_dos.c_str());
   for(int n = 1; n <= 50; n++)
   {
      S sec = "QWK Node " + std::to_string(n);
      b.id = upper(bbs_trim(st.get(sec.c_str(), "ID")));
      b.password = st.get(sec.c_str(), "Password");
      b.dir = bbs_trim(st.get(sec.c_str(), "Directory"));
      if(b.id.empty() || b.password.empty() || b.dir.empty() || !yes(st.get(sec.c_str(), "Enabled"), true) || !same(b.id, login)) continue;
      if(b.dir.back() != '\\') b.dir += '\\';
      return true;
   }
   return false;
}

/* the same time whether the first or the last letter is wrong */
static bool equalSecret(const S& a, const S& b)
{
   unsigned char d = a.size() != b.size();
   for(size_t i = 0; i < a.size(); i++) d |= (unsigned char)(a[i] ^ (b.empty() ? 0 : b[i % b.size()]));
   return d == 0;
}

/* wrong logins from one address: after 10 in 15 minutes it waits */
static std::mutex g_failMx;
static std::map<S, std::vector<time_t>> g_fails;
static bool tooMany(const S& ip)
{
   std::lock_guard<std::mutex> l(g_failMx);
   auto& v = g_fails[ip];
   time_t now = time(nullptr);
   v.erase(std::remove_if(v.begin(), v.end(), [&](time_t t) { return now - t > 900; }), v.end());
   return v.size() >= 10;
}
static void failedLogin(const S& ip) { std::lock_guard<std::mutex> l(g_failMx); if(g_fails.size() > 5000) g_fails.clear(); g_fails[ip].push_back(time(nullptr)); }

/* * and ? */
static bool match(const char *p, const char *s)
{
   for(; *p; p++, s++)
   {
      if(*p == '*') { while(*p == '*') p++; if(!*p) return true; for(; *s; s++) if(match(p, s)) return true; return false; }
      if(!*s || (*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*s))) return false;
   }
   return !*s;
}

/* ------------------------------------------------------------- a caller */

class Session
{
public:
   Session(long long s, const S& peer) : ip(peer), sock(s) { c.attach(s, g().idle); c.setMaxLine(4096); local = ftpos_local(s); }
   ~Session() { closePassive(); if(!packet.empty()) remove(packet.c_str()); }
   void run();

private:
   enum Kind { NONE, ROOT, GROUP, AREA, UPLOADS, PACKET, REPLIES, FILE_, BOARD };
   struct Dir { S name; std::vector<std::pair<S, int>> areas; };       /* a group and its areas */
   struct Place { Kind kind = NONE; int group = -1, area = -1; S name; };
   struct Item { S name; bool dir; long long size; time_t when; };

   NetConn c;
   S ip, local;
   long long sock;
   S login, who, mark;                 /* what USER said; the caller's name */
   long record = -1;
   bool in = false, board = false, secretData = false, quit = false;
   QwkBoard node;
   int wrong = 0;
   std::vector<Dir> tree;
   bool mayPut = false;
   std::vector<S> cwd;
   long long rest = 0;
   long long passive = -1;             /* a listening socket */
   S activeIp; int activePort = 0;
   S packet;                           /* the QWK packet made for this call */
   PbxQwkMade made;
   bool packetTried = false;

   void say(int code, const S& t) { c.writeLine(std::to_string(code) + " " + t); }
   void closePassive() { if(passive >= 0) { ftpos_close(passive); passive = -1; } activePort = 0; }
   bool openData(NetConn& d);
   void doLogin(const S& pw);
   void makeTree();
   bool me() { FileArea::close(); return become(record, who, mark, g().level); }     /* g_bbs held.  close: areas as they are now, not from the file's buffer */
   Place find(S path, std::vector<S> *full = nullptr);
   bool list(const Place& p, const S& pattern, std::vector<Item>& out);
   void sendList(const S& cmd, S arg);
   void get(const S& arg);
   void put(const S& arg);
   bool makePacket();
   bool stat(const Place& p, Item& it, S& host, const char **no = nullptr, long long from = 0);
   bool sendFile(NetConn& d, const S& host, long long from, long long& sent);
   bool aborted();
   void passiveCmd(bool extended, const S& arg);
   void activeCmd(bool extended, const S& arg);
   void putReplies(const S& temp);
   void putUpload(const S& temp, const S& name, long long size);
   S path() const { S p; for(const S& x : cwd) p += "/" + x; return p.empty() ? "/" : p; }
};

static S cleanName(const S& cp437)
{
   S o;
   for(char ch : cp437) o += (unsigned char)ch < 32 || ch == 127 ? ' ' : strchr("/\\:*?\"<>|", ch) ? '-' : ch;
   o = bbs_trim(o);
   while(!o.empty() && (o[0] == '.' || o[0] == '-')) o.erase(0, 1);
   o = bbs_trim(o);
   return U(o.empty() ? "Area" : o);
}

/* what this caller may see, once a call */
void Session::makeTree()
{
   tree.clear();
   std::map<int, size_t> at;
   for(int a : pbx_fileareas_by_name())
   {
      FileArea fa;
      if(!fa.read(a) || !fa.name[0] || !fa.filepath[0] || !canGet(fa)) continue;
      int n = fa.allGroups ? 0 : fa.groups[0];
      if(!at.count(n))
      {
         S name;
         if(n)
         {
            _AreaGroup gr;
            if(FILE *f = fopen(bbs_host(S(syspath) + "FGROUPS.PB").c_str(), "rb"))
            {
               if(!fseek(f, long(n - 1) * long(sizeof gr), SEEK_SET) && fread(&gr, sizeof gr, 1, f) == 1) name = S(gr.name, strnlen(gr.name, sizeof gr.name));
               fclose(f);
            }
         }
         name = cleanName(bbs_trim(name).empty() ? "General" : name);
         for(const Dir& d : tree) if(same(d.name, name)) { name += " " + std::to_string(n); break; }
         if(same(name, "Uploads")) name += " group";
         at[n] = tree.size();
         tree.push_back({ name, {} });
      }
      auto& v = tree[at[n]].areas;
      S name = cleanName(bbs_trim(fa.name));
      for(auto& x : v) if(same(x.first, name)) { name += " " + std::to_string(a); break; }
      v.push_back({ name, a });
   }
   std::sort(tree.begin(), tree.end(), [](const Dir& a, const Dir& b) { return lower(a.name) < lower(b.name); });
   mayPut = g().uploads && user.level >= g().uploadLevel;
}

void Session::doLogin(const S& pw0)
{
   if(login.empty()) { say(503, "Say USER first"); return; }
   if(tooMany(ip)) { say(421, "Too many wrong logins, try again later"); quit = true; return; }
   S name = bbs_trim(utf8_to_cp437_web(login)), pw = utf8_to_cp437_web(pw0);
   if(qwkBoard(name, node))
   {
      if(equalSecret(pw, node.password))
      {
         in = board = true; who = node.id;
         flog("%s: QWK board %s logged in%s", ip.c_str(), who.c_str(), c.isTls() ? " (TLS)" : "");
         say(230, "Hello " + who);
         return;
      }
      failedLogin(ip);
      flog("%s: wrong password for the QWK board %s", ip.c_str(), node.id.c_str());
      std::this_thread::sleep_for(std::chrono::seconds(1));
      say(530, "Login incorrect");
      if(++wrong >= 3) quit = true;
      return;
   }
   if(name.size() > 35 || pw.size() > 100) name.clear();
   User u;
   bool found = false;
   {
      std::lock_guard<std::mutex> l(g_bbs);
      char n[36]; snprintf(n, sizeof n, "%s", name.c_str());
      found = !name.empty() && (u.search(n) || u.search(n, TRUE, FALSE, TRUE)) && !(u.uFlags & UFLAG_DELETED);
   }
   bool ok = false;
   S code;
   if(found)
   {
      ok = u.checkPassword(pw.c_str());                      /* slow on purpose: not under the lock */
      if(!ok && pw.size() > 7 && pw[pw.size() - 7] == ' ' && pw.find_first_not_of("0123456789", pw.size() - 6) == S::npos)
      {                                                      /* "password 123456": with the code of the two-factor login */
         code = pw.substr(pw.size() - 6);
         ok = u.checkPassword(pw.substr(0, pw.size() - 7).c_str());
      }
   }
   else { User x; x.setPassword("nobody"); }                 /* the same time when there's no such user */
   if(ok && mayLogin(u, g().level))
   {
      std::lock_guard<std::mutex> l(g_bbs);
      user = u; user_recnr = u.record;
      int tfa = pbx_2fa_state();
      if(tfa == 2) { say(530, "Set up the two-factor login on the BBS first"); quit = true; return; }
      if(tfa == 1 && (code.empty() || !pbx_2fa_code_ok(code)))
      {
         flog("%s: %s: no or wrong two-factor code", ip.c_str(), u.name);
         failedLogin(ip);
         say(530, "Two-factor login: type your password, a space and the 6-digit code");
         if(++wrong >= 3) quit = true;
         return;
      }
      if(u.failedLogins) { User w; if(w.read(u.record)) { w.setFailedLogins(0); w.write(FALSE); } }
      who = u.name; record = u.record; mark = pwMark(u); in = true;
      if(!me()) { in = false; say(530, "Login incorrect"); return; }
      makeTree();
      flog("%s: %s logged in%s", ip.c_str(), who.c_str(), c.isTls() ? " (TLS)" : "");
      say(230, "Hello " + U(who));
      return;
   }
   failedLogin(ip);
   if(ok) flog("%s: %s may not log in here (level, locked or local only)", ip.c_str(), u.name);
   else
   {
      flog("%s: wrong login as \"%s\"", ip.c_str(), name.c_str());
      if(found)
      {
         std::lock_guard<std::mutex> l(g_bbs);
         user = u; user_recnr = u.record;
         msgbase.open();
         try { pbx_count_wrong_password(); } catch(...) {}
         msgbase.close();
      }
   }
   std::this_thread::sleep_for(std::chrono::seconds(1));
   say(530, "Login incorrect");
   if(++wrong >= 3) quit = true;
}

/* what a path means; full = the parts as they are written here */
Session::Place Session::find(S p, std::vector<S> *full)
{
   std::vector<S> v;
   if(p.empty() || p[0] != '/') v = cwd;
   for(size_t i = 0; i < p.size(); )
   {
      size_t e = p.find('/', i); if(e == S::npos) e = p.size();
      S x = p.substr(i, e - i);
      i = e + 1;
      if(x.empty() || x == ".") continue;
      if(x == "..") { if(!v.empty()) v.pop_back(); continue; }
      v.push_back(x);
   }
   Place r;
   if(v.empty()) r.kind = board ? BOARD : ROOT;
   else if(board) { if(v.size() == 1) { r.kind = FILE_; r.name = v[0]; } }
   else
   {
      S id = pbx_qwk_id();
      for(size_t i = 0; i < tree.size(); i++) if(same(tree[i].name, v[0])) { r.group = int(i); v[0] = tree[i].name; }
      if(r.group >= 0)
      {
         if(v.size() == 1) r.kind = GROUP;
         else
         {
            for(size_t i = 0; i < tree[size_t(r.group)].areas.size(); i++) if(same(tree[size_t(r.group)].areas[i].first, v[1])) { r.area = int(i); v[1] = tree[size_t(r.group)].areas[i].first; }
            if(r.area >= 0) { r.kind = v.size() == 2 ? AREA : v.size() == 3 ? FILE_ : NONE; if(v.size() == 3) r.name = v[2]; }
         }
      }
      else if(same(v[0], "Uploads") && mayPut) { v[0] = "Uploads"; r.kind = v.size() <= 2 ? UPLOADS : NONE; if(v.size() == 2) r.name = v[1]; }
      else if(v.size() == 1 && g().qwk && same(v[0], id + ".QWK")) { r.kind = PACKET; r.name = id + ".QWK"; }
      else if(v.size() == 1 && g().qwk && same(v[0], id + ".REP")) { r.kind = REPLIES; r.name = id + ".REP"; }
   }
   if(full) *full = v;
   return r;
}

/* the packets are made as the QWKMENU add-on makes them, through the add-on interface */
static const PbxHost *board_host()
{
   static PbxHost h;
   pbx_addon_exception = nullptr;
   if(h.size) return &h;
   h.api = PBX_ADDON_API; h.size = sizeof h; h.program = "pbxftp";
   h.log = [](const char *t) { LOG((char *)"%s", t); };
   pbx_addon_board_host(h);
   return &h;
}

/* the caller's packet, made when it is asked for the first time.  false: nothing new */
bool Session::makePacket()
{
   if(!packet.empty()) return true;
   if(packetTried) return false;
   packetTried = true;
   std::lock_guard<std::mutex> l(g_bbs);
   if(!me()) return false;
   static std::atomic<int> nr(0);
   S p = g().tmp + "q" + std::to_string(++nr) + ".zip";
   int r = 0;
   msgbase.open();
   try { r = qwk_make(board_host(), p, made, nullptr); } catch(...) { r = -1; }
   msgbase.close();
   if(r > 0) packet = p; else remove(p.c_str());
   return r > 0;
}

/* a file: its size and date, and where it is.  no: why it can't be had now */
bool Session::stat(const Place& p, Item& it, S& host, const char **no, long long from)
{
   it.dir = false; it.size = 0; it.when = 0;
   if(p.kind == PACKET)
   {
      if(!makePacket()) return false;
      struct ::stat st;
      if(::stat(packet.c_str(), &st)) return false;
      it.name = p.name; it.size = st.st_size; it.when = st.st_mtime; host = packet;
      return true;
   }
   if(p.kind != FILE_) return false;
   if(board)
   {
      if(p.name.find_first_of("\\:*?\"<>|") != S::npos) return false;
      host = bbs_host(node.dir + p.name);
      struct ::stat st;
      if(::stat(host.c_str(), &st) || (st.st_mode & S_IFMT) != S_IFREG) return false;
      it.name = p.name; it.size = st.st_size; it.when = st.st_mtime;
      return true;
   }
   std::lock_guard<std::mutex> l(g_bbs);
   FileArea fa;
   if(!me() || !fa.read(tree[size_t(p.group)].areas[size_t(p.area)].second) || !canGet(fa)) return false;
   S want = utf8_to_cp437_web(p.name);
   for(const Entry& e : fileList(fa))
      if(same(e.name, want))
      {
         host = filePath(fa, e.name, it.size, it.when);
         if(host.empty()) return false;
         it.name = e.name;                                   /* code page 437, for the counts */
         if(no) *no = downloadRefused(fa, e.name, std::max(0LL, it.size - from));
         return true;
      }
   return false;
}

bool Session::list(const Place& p, const S& pattern, std::vector<Item>& out)
{
   auto add = [&](const S& n, bool dir, long long size, time_t when) { if(pattern.empty() || match(pattern.c_str(), n.c_str())) out.push_back({ n, dir, size, when }); };
   time_t now = time(nullptr);
   switch(p.kind)
   {
      case ROOT:
         for(const Dir& d : tree) add(d.name, true, 0, now);
         if(mayPut) add("Uploads", true, 0, now);
         if(g().qwk) { Place q; q.kind = PACKET; q.name = pbx_qwk_id() + ".QWK"; Item it; S h; if(stat(q, it, h)) add(it.name, false, it.size, it.when); }
         return true;
      case GROUP:
         for(auto& a : tree[size_t(p.group)].areas) add(a.first, true, 0, now);
         return true;
      case AREA:
      {
         std::lock_guard<std::mutex> l(g_bbs);
         FileArea fa;
         if(!me() || !fa.read(tree[size_t(p.group)].areas[size_t(p.area)].second) || !canGet(fa)) return false;
         for(const Entry& e : fileList(fa)) { long long n; time_t t; if(!filePath(fa, e.name, n, t).empty()) add(U(e.name), false, n, t); }
         return true;
      }
      case BOARD:
         for(const S& n : ftpos_files(bbs_host(node.dir)))
         {
            struct ::stat st;
            if(!::stat(bbs_host(node.dir + n).c_str(), &st) && (st.st_mode & S_IFMT) == S_IFREG) add(n, false, st.st_size, st.st_mtime);
         }
         return true;
      case UPLOADS: return p.name.empty();
      case PACKET: case FILE_:
      {
         Item it; S h;
         if(!stat(p, it, h)) return false;
         add(p.kind == FILE_ && !board ? U(it.name) : it.name, false, it.size, it.when);
         return true;
      }
      default: return false;
   }
}

/* ------------------------------------------------------ data connections */

static bool privateIp(const S& a)
{
   int x = 0, y = 0;
   if(sscanf(a.c_str(), "%d.%d.", &x, &y) != 2) return true;                 /* IPv6: no address is told */
   return x == 10 || x == 127 || (x == 192 && y == 168) || (x == 172 && y >= 16 && y < 32) || (x == 169 && y == 254);
}

void Session::passiveCmd(bool extended, const S& arg)
{
   closePassive();
   if(extended && same(arg, "ALL")) { say(200, "OK"); return; }
   int port = 0;
   passive = ftpos_listen_range(local, g().pasvFrom, g().pasvTo, port);
   if(passive < 0) { flog("no free passive port in %d-%d", g().pasvFrom, g().pasvTo); say(425, "No free port, try again"); return; }
   if(extended) { say(229, "Entering Extended Passive Mode (|||" + std::to_string(port) + "|)"); return; }
   S a = local;
   if(a.find(':') != S::npos) { closePassive(); say(425, "Use EPSV"); return; }
   if(!g().pasvAddress.empty() && !privateIp(ip)) { S r = ftpos_resolve4(g().pasvAddress); if(!r.empty()) a = r; }
   for(char& ch : a) if(ch == '.') ch = ',';
   say(227, "Entering Passive Mode (" + a + "," + std::to_string(port / 256) + "," + std::to_string(port % 256) + ")");
}

void Session::activeCmd(bool extended, const S& arg)
{
   closePassive();
   S a; int port = 0;
   if(extended)
   {
      char dl = arg.empty() ? '|' : arg[0];
      std::vector<S> v; size_t i = 1;
      while(i <= arg.size()) { size_t e = arg.find(dl, i); if(e == S::npos) break; v.push_back(arg.substr(i, e - i)); i = e + 1; }
      if(v.size() >= 3) { a = v[1]; port = atoi(v[2].c_str()); }
   }
   else
   {
      int h[6];
      if(sscanf(arg.c_str(), "%d,%d,%d,%d,%d,%d", h, h + 1, h + 2, h + 3, h + 4, h + 5) == 6)
      { a = std::to_string(h[0]) + "." + std::to_string(h[1]) + "." + std::to_string(h[2]) + "." + std::to_string(h[3]); port = h[4] * 256 + h[5]; }
   }
   /* only back to the caller: this server never connects to somebody else for him */
   if(a != ip || port < 1024 || port > 65535) { say(500, "Only your own address, port 1024 and up.  Better use passive mode"); return; }
   activeIp = a; activePort = port;
   say(200, "OK");
}

bool Session::openData(NetConn& d)
{
   if(passive < 0 && !activePort) { say(425, "Use PASV or EPSV first"); return false; }
   say(150, "Here it comes");
   long long s = -1;
   if(passive >= 0)
      for(int i = 0; i < 30 && s < 0; i++)
      {
         S from;
         s = ftpos_accept(passive, 1000, from);
         if(s >= 0 && from != ip) { ftpos_close(s); s = -1; }               /* somebody else's */
      }
   else s = ftpos_connect(activeIp, activePort, 15);
   closePassive();
   if(s < 0) { say(425, "No data connection"); return false; }
   d.attach(s, 120);
   d.setDebugQuiet(true);
   if(secretData && !d.startServerTls(g().cert, g().key)) { say(425, "TLS failed on the data connection"); return false; }
   return true;
}

/* ABOR while a file goes by */
bool Session::aborted()
{
   if(!c.readable(0)) return false;
   S l;
   if(!c.readLine(l)) { quit = true; return true; }
   S t; for(char ch : l) if((unsigned char)ch < 0xF0) t += ch;
   return same(bbs_trim(t).substr(0, 4), "ABOR");
}

bool Session::sendFile(NetConn& d, const S& host, long long from, long long& sent)
{
   sent = 0;
   FILE *f = fopen(host.c_str(), "rb");
   if(!f) return false;
   bool ok = !from || !ftpos_seek(f, from);
   S buf(65536, 0);
   int n = 0;
   while(ok)
   {
      size_t k = fread(&buf[0], 1, buf.size(), f);
      if(!k) { ok = !ferror(f); break; }
      if(!d.writeAll(buf.substr(0, k)) || (++n % 16 == 0 && aborted())) { ok = false; break; }
      sent += (long long)k;
   }
   fclose(f);
   return ok;
}

/* --------------------------------------------------------------- commands */

void Session::sendList(const S& cmd, S arg)
{
   if(cmd == "LIST" || cmd == "NLST")
      while(!arg.empty() && arg[0] == '-') { size_t e = arg.find(' '); arg = e == S::npos ? "" : bbs_trim(arg.substr(e)); }
   S pattern;
   size_t sl = arg.rfind('/');
   S last = sl == S::npos ? arg : arg.substr(sl + 1);
   if(last.find_first_of("*?") != S::npos) { pattern = last; arg = sl == S::npos ? "" : arg.substr(0, sl + 1); }
   Place p = find(arg);
   std::vector<Item> v;
   if(!list(p, pattern, v)) { closePassive(); say(550, "No such folder"); return; }
   S o;
   time_t now = time(nullptr);
   for(const Item& i : v)
   {
      char t[40], b[200];
      if(cmd == "NLST") { o += i.name + "\r\n"; continue; }
      if(cmd == "MLSD")
      {
         strftime(t, sizeof t, "%Y%m%d%H%M%S", gmtime(&i.when));
         if(i.dir) o += S("type=dir;modify=") + t + ";perm=el; " + i.name + "\r\n";
         else o += "type=file;size=" + std::to_string(i.size) + ";modify=" + t + ";perm=r; " + i.name + "\r\n";
         continue;
      }
      static const char *mon[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
      struct tm tm = *localtime(&i.when);
      if(now - i.when > 180L * 86400 || i.when > now + 86400) snprintf(t, sizeof t, "%s %2d  %d", mon[tm.tm_mon], tm.tm_mday, tm.tm_year + 1900);
      else snprintf(t, sizeof t, "%s %2d %02d:%02d", mon[tm.tm_mon], tm.tm_mday, tm.tm_hour, tm.tm_min);
      snprintf(b, sizeof b, "%s 1 pbx pbx %12lld %s ", i.dir ? "drwxr-xr-x" : "-rw-r--r--", i.size, t);
      o += b + i.name + "\r\n";
   }
   NetConn d;
   if(!openData(d)) return;
   bool ok = d.writeAll(o);
   d.close();
   if(ok) say(226, "Done"); else say(426, "The data connection broke");
}

void Session::get(const S& arg)
{
   long long from = rest;
   rest = 0;
   Place p = find(arg);
   Item it; S host;
   const char *no = nullptr;
   if(!stat(p, it, host, &no, from)) { closePassive(); say(550, p.kind == PACKET ? "No new messages" : "No such file"); return; }
   if(no)
   {
      closePassive();
      S n = no;
      say(550, n == "NotNow" ? "No downloads at this hour" : n == "DailyLimit" ? "This file goes over your download limit for today" : "Please upload something first");
      return;
   }
   if(from > it.size) { closePassive(); say(551, "The file isn't that long"); return; }
   NetConn d;
   if(!openData(d)) return;
   long long sent = 0;
   bool ok = sendFile(d, host, from, sent);
   d.close();
   if(sent)
   {
      std::lock_guard<std::mutex> l(g_bbs);
      if(p.kind == FILE_ && !board && me())
      {
         int area = tree[size_t(p.group)].areas[size_t(p.area)].second;
         FileArea fa;
         if(fa.read(area)) bookDownload(fa, area, it.name, sent);           /* what went out counts, broken off or not */
      }
      if(p.kind == PACKET && ok && me())
      {
         msgbase.open();
         try { qwk_mark(board_host(), made); } catch(...) {}
         msgbase.close();
         remove(packet.c_str()); packet.clear(); packetTried = false;
      }
   }
   if(board && ok && same(it.name, pbx_qwk_id() + ".QWK")) remove(host.c_str());      /* pbxqwk: gone = it arrived */
   flog("%s: %s downloads %s, %lld bytes%s", ip.c_str(), who.c_str(), it.name.c_str(), sent, ok ? "" : ", broken off");
   if(ok) say(226, "Done"); else say(426, "Broken off");
}

void Session::putReplies(const S& temp)
{
   long posted = 0, refused = 0;
   int r = 0;
   {
      std::lock_guard<std::mutex> l(g_bbs);
      if(!me()) { say(550, "Please log in again"); quit = true; return; }
      msgbase.open();
      try { r = qwk_take(board_host(), temp, posted, refused); } catch(...) {}
      msgbase.close();
      User u;
      if(posted && u.read(record)) { u.msgsPosted += uint32_t(posted); u.write(FALSE); }
   }
   if(r <= 0) { say(550, r ? "That packet is for another board" : "That is not a reply packet"); return; }
   flog("%s: %s QWK replies: %ld posted, %ld refused", ip.c_str(), who.c_str(), posted, refused);
   say(226, std::to_string(posted) + " messages posted, " + std::to_string(refused) + " refused");
}

void Session::putUpload(const S& temp, const S& name, long long size)
{
   S virus, base = temp.substr(temp.find_last_of("/\\") + 1);
   S dir, list, area;
   bool noScan;
   { std::lock_guard<std::mutex> l(g_bbs); FileArea::close(); noScan = uploadPlace(g().uploadArea, dir, list, area) && pbx_no_scan(dir); }
   int scan = noScan ? 0 : scanUpload(temp, g().tmpDos + base, virus);
   std::lock_guard<std::mutex> l(g_bbs);
   if(!me() || !uploadPlace(g().uploadArea, dir, list, area)) { say(550, "No uploads"); return; }
   if(uploadDupe(dir, name)) { say(550, "That file is here already"); return; }
   if(scan)
   {
      flog("%s: %s uploads %s: refused %s", ip.c_str(), who.c_str(), name.c_str(), virus.c_str());
      uploadRefused(temp, dir, list, name, scan < 0 ? S("not scanned") : virus);
      say(550, scan < 0 ? "The virus scanner doesn't answer, try again later" : "The virus scanner refused that file");
      return;
   }
   /* the unpacker goes by the extension */
   S named = g().tmpDos + "d_" + base + "_" + name;
   std::vector<S> desc;
   if(!rename(temp.c_str(), bbs_host(named).c_str())) { desc = pbx_file_description(named.c_str()); rename(bbs_host(named).c_str(), temp.c_str()); }
   if(desc.empty()) desc.push_back("(uploaded by FTP, no description)");
   int r = uploadStore(temp, dir, list, name, desc, "", size, "ftp");
   if(!r) { say(451, "The file can't be stored"); return; }
   flog("%s: %s uploads %s (%lld bytes)%s", ip.c_str(), who.c_str(), name.c_str(), size, r == 2 ? ", it waits for approval" : "");
   say(226, r == 2 ? "Thank you.  New files are looked at first, then they are in the list" : "Thank you");
}

void Session::put(const S& arg)
{
   rest = 0;
   Place p = find(arg);
   S name;
   bool toBoard = board && p.kind == FILE_;
   if(toBoard)
   {
      if(!same(p.name, pbx_qwk_id() + ".REP")) { closePassive(); say(553, "Only " + pbx_qwk_id() + ".REP"); return; }
   }
   else if(p.kind == UPLOADS && !p.name.empty())
   {
      name = uploadName(p.name);
      std::lock_guard<std::mutex> l(g_bbs);
      S dir, list, area;
      if(!me() || !uploadPlace(g().uploadArea, dir, list, area)) { closePassive(); say(550, "No uploads"); return; }
      if(uploadDupe(dir, name)) { closePassive(); say(550, "That file is here already"); return; }
      if(dos_getdiskfreespace(toupper(dir[0]) - 'A' + 1) < 1024L * cfg.uploadspace) { closePassive(); say(452, "The disk is full"); return; }
   }
   else if(p.kind != REPLIES) { closePassive(); say(553, mayPut ? "Put files in /Uploads" : "No uploads"); return; }

   static std::atomic<int> nr(0);
   std::random_device rd;
   char b[40]; snprintf(b, sizeof b, "up%d_%08x.tmp", ++nr, unsigned(rd()));
   S temp = g().tmp + b;
   struct Temp { S f; ~Temp() { remove(f.c_str()); } } gone = { temp };     /* what wasn't moved goes */
   FILE *f = fopen(temp.c_str(), "wb");
   if(!f) { closePassive(); say(451, "Can't write"); return; }
   NetConn d;
   if(!openData(d)) { fclose(f); return; }
   long long size = 0;
   bool ok = true, big = false;
   std::vector<char> buf(65536);
   for(int n = 0;; n++)
   {
      int k = d.readSome(buf.data(), int(buf.size()));
      if(k == 0) break;
      if(k < 0 || fwrite(buf.data(), 1, size_t(k), f) != size_t(k)) { ok = false; break; }
      size += k;
      if(size > g().uploadMost) { big = true; break; }
      if(n % 16 == 15 && aborted()) { ok = false; break; }
   }
   d.close();
   if(fclose(f)) ok = false;
   if(big) { say(552, "Too big: " + std::to_string(g().uploadMost >> 20) + " MB at most"); return; }
   if(!ok) { say(426, "Broken off"); return; }
   if(!size) { say(550, "An empty file"); return; }
   if(toBoard)
   {
      S to = bbs_host(node.dir + pbx_qwk_id() + ".REP");
      struct ::stat st;
      if(!::stat(to.c_str(), &st)) { say(450, "The last packet is still here, try again later"); return; }      /* nothing gets lost */
      if(!moveFile(temp, to)) { say(451, "Can't store the packet"); return; }
      flog("%s: QWK board %s sent %s.REP (%lld bytes)", ip.c_str(), who.c_str(), pbx_qwk_id().c_str(), size);
      say(226, "Thank you");
   }
   else if(p.kind == REPLIES) putReplies(temp);
   else putUpload(temp, name, size);
}

void Session::run()
{
   bool haveTls = !g().cert.empty() && !g().key.empty();
   say(220, g().name + " FTP");
   S l;
   while(!quit && !g_stop && c.readLine(l))
   {
      S t; for(char ch : l) if((unsigned char)ch < 0xF0 || !t.empty()) t += ch;                  /* telnet codes in front of ABOR */
      size_t k = t.find(' ');
      S cmd = upper(t.substr(0, k)), arg = k == S::npos ? "" : t.substr(k + 1);
      if(cmd != "PASS" && arg.find('\0') != S::npos) { say(501, "No"); continue; }

      if(cmd == "QUIT") { say(221, "Bye"); break; }
      if(cmd == "NOOP") { say(200, "OK"); continue; }
      if(cmd == "SYST") { say(215, "UNIX Type: L8"); continue; }
      if(cmd == "FEAT")
      {
         S f = "211-Features\r\n UTF8\r\n EPSV\r\n EPRT\r\n PASV\r\n SIZE\r\n MDTM\r\n REST STREAM\r\n MLST type*;size*;modify*;perm*;\r\n TVFS\r\n";
         if(haveTls) f += " AUTH TLS\r\n PBSZ\r\n PROT\r\n";
         c.writeAll(f + "211 End\r\n");
         continue;
      }
      if(cmd == "AUTH")
      {
         if(!haveTls) { say(502, "No certificate"); continue; }
         if(c.isTls()) { say(503, "It is on already"); continue; }
         if(!same(arg, "TLS") && !same(arg, "SSL") && !same(arg, "TLS-C")) { say(504, "Only TLS"); continue; }
         say(234, "Go ahead");
         if(!c.startServerTls(g().cert, g().key)) { flog("%s: %s", ip.c_str(), c.error().c_str()); break; }
         in = board = false; login.clear();
         continue;
      }
      if(cmd == "PBSZ") { say(c.isTls() ? 200 : 503, c.isTls() ? "PBSZ=0" : "AUTH TLS first"); continue; }
      if(cmd == "PROT")
      {
         if(!c.isTls()) { say(503, "AUTH TLS first"); continue; }
         if(same(arg, "P")) { secretData = true; say(200, "Data connections use TLS"); }
         else if(same(arg, "C") && !g().tlsOnly) { secretData = false; say(200, "Data connections don't use TLS"); }
         else say(536, "Only P");
         continue;
      }
      if(cmd == "USER")
      {
         if(g().tlsOnly && !c.isTls()) { say(530, "This server needs TLS: use AUTH TLS (explicit FTP over TLS)"); continue; }
         if(in) { say(530, "You are logged in already"); continue; }
         login = arg;
         say(331, "Your password");
         continue;
      }
      if(cmd == "PASS") { if(in) say(202, "You are logged in already"); else doLogin(arg); continue; }
      if(cmd == "OPTS") { say(same(arg.substr(0, 4), "UTF8") || same(arg.substr(0, 4), "MLST") ? 200 : 501, "OK"); continue; }
      if(cmd == "CLNT" || cmd == "ALLO") { say(200, "OK"); continue; }
      if(cmd == "HELP") { say(214, "Log in with your name and password of the BBS"); continue; }
      if(cmd == "ABOR") { closePassive(); say(226, "Nothing to stop"); continue; }
      if(!in) { say(530, "Log in first: USER and PASS"); continue; }
      if(g().tlsOnly && !secretData && (cmd == "LIST" || cmd == "NLST" || cmd == "MLSD" || cmd == "RETR" || cmd == "STOR")) { closePassive(); say(522, "Data connections need TLS: PROT P"); continue; }

      if(cmd == "PWD" || cmd == "XPWD") { S p = path(), q; for(char ch : p) { q += ch; if(ch == '"') q += '"'; } say(257, "\"" + q + "\""); }
      else if(cmd == "CWD" || cmd == "XCWD" || cmd == "CDUP" || cmd == "XCUP")
      {
         std::vector<S> v;
         Place p = find(cmd[cmd.size() - 1] == 'P' && cmd != "XCWD" ? S("..") : arg, &v);
         if(p.kind == ROOT || p.kind == GROUP || p.kind == AREA || p.kind == BOARD || (p.kind == UPLOADS && p.name.empty())) { cwd = v; say(250, path()); }
         else say(550, "No such folder");
      }
      else if(cmd == "TYPE") say(!arg.empty() && strchr("AaIiLl", arg[0]) ? 200 : 504, "OK");           /* every file goes as it is */
      else if(cmd == "MODE") say(same(arg, "S") ? 200 : 504, "Stream");
      else if(cmd == "STRU") say(same(arg, "F") ? 200 : 504, "File");
      else if(cmd == "PASV") passiveCmd(false, "");
      else if(cmd == "EPSV") passiveCmd(true, arg);
      else if(cmd == "PORT") activeCmd(false, arg);
      else if(cmd == "EPRT") activeCmd(true, arg);
      else if(cmd == "LIST" || cmd == "NLST" || cmd == "MLSD") sendList(cmd, arg);
      else if(cmd == "RETR") get(arg);
      else if(cmd == "STOR") put(arg);
      else if(cmd == "REST") { rest = std::max(0LL, atoll(arg.c_str())); say(350, "From " + std::to_string(rest)); continue; }
      else if(cmd == "SIZE" || cmd == "MDTM" || cmd == "MLST")
      {
         Place p = find(arg);
         Item it; S h;
         if(cmd == "MLST" && (p.kind == ROOT || p.kind == GROUP || p.kind == AREA || p.kind == BOARD || (p.kind == UPLOADS && p.name.empty()))) { c.writeAll("250-Listing\r\n type=dir;perm=el; " + arg + "\r\n250 End\r\n"); continue; }
         if(!stat(p, it, h)) { say(550, "No such file"); continue; }
         char m[20]; strftime(m, sizeof m, "%Y%m%d%H%M%S", gmtime(&it.when));
         if(cmd == "SIZE") say(213, std::to_string(it.size));
         else if(cmd == "MDTM") say(213, m);
         else c.writeAll("250-Listing\r\n type=file;size=" + std::to_string(it.size) + ";modify=" + m + ";perm=r; " + arg + "\r\n250 End\r\n");
      }
      else if(cmd == "STAT") say(211, "OK");
      else if(cmd == "DELE" || cmd == "RNFR" || cmd == "RNTO" || cmd == "MKD" || cmd == "XMKD" || cmd == "RMD" || cmd == "XRMD" || cmd == "APPE" || cmd == "SITE" || cmd == "STOU") say(550, "Not here");
      else say(502, "I don't know that");
   }
   if(in) flog("%s: %s left", ip.c_str(), who.c_str());
}

/* ---------------------------------------------------------- who may connect */

static bool allowed(const S& ip)
{
   static std::mutex mx;
   std::lock_guard<std::mutex> l(mx);
   PbxSettings st;
   st.load(bbs_dos.c_str());
   PbxAccess acc;
   acc.load(bbs_data, st);
   S why, cc;
   if(!acc.check(ip, why, cc)) { flog("%s: blocked (%s)", ip.c_str(), why.c_str()); return false; }
   int calls = atoi(st.get("Access", "FloodCalls", "0").c_str()), secs = atoi(st.get("Access", "FloodSeconds", "60").c_str());
   if(calls < 1 || why == "allow list") return true;
   static std::map<S, std::deque<time_t>> recent;
   time_t now = time(nullptr);
   if(recent.size() > 5000) recent.clear();
   const S group = pbx_ip_group(ip);
   auto& q = recent[group];
   q.push_back(now);
   while(!q.empty() && now - q.front() > secs) q.pop_front();
   if(int(q.size()) <= calls) return true;
   if(FILE *f = fopen((bbs_data + "DENYLIST.TXT").c_str(), "at"))
   {
      char t[32]; strftime(t, sizeof t, "%Y-%m-%d %H:%M", localtime(&now));
      fprintf(f, "%s ; PB-X flood ban %s (%d FTP calls in %d s)\n", group.c_str(), t, int(q.size()), secs);
      fclose(f);
   }
   recent.erase(group);
   flog("%s: banned (too many calls) and added to DENYLIST.TXT", ip.c_str());
   return false;
}

static void onSignal(int) { g_stop = true; }

/* at the start, and when pbxcfg has saved others */
static void useSettings(const PbxSettings& st)
{
   FtpSettings n;
   auto get = [&](const char *k, const char *d) { return bbs_trim(st.get("FTP", k, d)); };
   auto num = [&](const char *k, int d) { S v = get(k, ""); return v.empty() ? d : atoi(v.c_str()); };
   n.port = num("Port", 21);
   const int notPort = n.port < 1 || n.port > 65535 ? n.port : 0;
   const bool badPort = n.port < 1 || n.port > 65535;
   if(badPort) n.port = g().port;
   if(sscanf(get("PassivePorts", "60000-60100").c_str(), "%d-%d", &n.pasvFrom, &n.pasvTo) == 1) n.pasvTo = n.pasvFrom + 100;
   if(n.pasvFrom < 1024 || n.pasvTo > 65535 || n.pasvTo < n.pasvFrom) { n.pasvFrom = 60000; n.pasvTo = 60100; }
   n.pasvAddress = get("PassiveAddress", "");
   n.tlsOnly = yes(get("RequireTLS", ""), false);
   n.most = std::max(1, num("MaxCalls", 20));
   n.perAddress = std::max(1, num("PerAddress", 3));
   n.level = num("Level", 0);
   n.qwk = yes(get("QWK", ""), true);
   n.uploads = yes(get("Uploads", ""), true);
   n.uploadLevel = num("UploadLevel", 0);
   n.uploadArea = num("UploadArea", 0);
   n.uploadMost = (long long)std::max(1, num("MaxUploadMB", 50)) << 20;
   n.idle = std::max(30, num("IdleMinutes", 5) * 60);
   n.name = cfg.bbsname[0] ? U(cfg.bbsname) : S("PB-X BBS");
   /* the certificate of [Certificate], as pbxd uses it */
   {
      auto there = [](const S& p) { struct stat s; return !p.empty() && !stat(p.c_str(), &s); };
      S cert = st.get("Certificate", "CertFile"), key = st.get("Certificate", "KeyFile"), dir = st.get("Certificate", "Folder");
      if(cert.empty()) cert = st.get("Email", "CertFile");
      if(key.empty()) key = st.get("Email", "KeyFile");
      if(!cert.empty() && !key.empty()) { n.cert = bbs_host(cert); n.key = bbs_host(key); }
      else
      {
         S d = dir.empty() ? bbs_data + "CERTS" : bbs_host(dir);
         if(d.back() != '/' && d.back() != '\\') d += '/';
         n.cert = d + "fullchain.pem"; n.key = d + "domain.key";
      }
      if(!there(n.cert) || !there(n.key)) n.cert = n.key = "";
   }
   pbx_mkdir((bbs_dos + "LOGS").c_str());
   n.logFile = bbs_host(bbs_dos + "LOGS\\FTP.LOG");
   n.tmpDos = bbs_dos + "UPLOADS\\FTP\\";
   n.tmp = bbs_host(bbs_dos + "UPLOADS\\FTP") + "/";
   g_settings = new FtpSettings(n);
   if(badPort) flog("%d is not a port (1 to 65535): port %d is used", notPort, n.port);
}

static void started(const char *how, int port)
{
   flog("pbxftp %s on port %d, passive ports %d-%d%s", how, port, g().pasvFrom, g().pasvTo, g().cert.empty() ? ", no TLS (no certificate)" : g().tlsOnly ? ", TLS only" : ", TLS");
}

int main(int argc, char **argv)
{
   pbx_log_args(argc, argv);
   S sysDir, dosDir;
   for(int i = 1; i < argc; i++)
   {
      S a = argv[i];
      if(a.size() > 2 && a[0] == '-' && a[1] == 'D') sysDir = a.substr(2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'S') dosDir = a.substr(2);
      else { printf("pbxftp - PB-X's FTP server.  pbxd starts it ([FTP] in PBX.INI, docs/FTP.md).\n  -D<folder of PB-X>\n"); return 0; }
   }
   S why;
   if(!bbs_start(sysDir, dosDir, "PBXFTP", why)) { fprintf(stderr, "pbxftp: %s\n", why.c_str()); return 2; }
   PbxWatch watch;                       /* before they are read */
   watch.add(bbs_host(bbs_dos + "CONFIG.PRO"));
   watch.add(bbs_host(bbs_dos + "LIMITS.PRO"));
   {
      PbxSettings st;
      watch.add(st.load(bbs_dos.c_str()) ? st.path : bbs_data + "PBX.INI");
      st.load(bbs_dos.c_str());
      useSettings(st);
   }
   if(g().tlsOnly && g().cert.empty()) { flog("RequireTLS, but there is no certificate: not started"); return 4; }
   pbx_read_limits();
   if(num_limits < 1) num_limits = 1;
   /* its own folder for MSGTMP and what is on its way */
   pbx_mkdir((bbs_dos + "UPLOADS").c_str());
   pbx_mkdir((bbs_dos + "UPLOADS\\FTP").c_str());
   for(const S& n : ftpos_files(g().tmp)) remove((g().tmp + n).c_str());                   /* left over from a crash */
   if(chdir(g().tmp.c_str())) { fprintf(stderr, "pbxftp: can't use %s\n", g().tmp.c_str()); return 2; }
   msgbase.close();

   netconn_startup();
   signal(SIGINT, onSignal);
   signal(SIGTERM, onSignal);
   int inUse = 0;                        /* more than 0: another program has the port for IPv4 or IPv6 */
   std::vector<long long> ls = ftpos_listen_all(g().port, &inUse);
   if(ls.empty()) { flog("can't use port %d", g().port); return 3; }
   int port = g().port;                  /* the one that is open */
   started("started", port);
   auto half = [&] { if(inUse) flog("port %d is in use by another program for IPv4 or IPv6, only the other one is answered; trying again every 30 seconds", port); };
   half();
   time_t tried = 0, certLook = time(nullptr);
   static std::mutex mx;
   static std::map<S, int> here;
   static std::atomic<int> busy(0);
   while(!g_stop)
   {
      const unsigned w = watch.poll();
      const time_t now = time(nullptr);
      const bool cert = g().cert.empty() && now - certLook >= 300;       /* there may be one by now */
      if(w || cert)
      {
         std::lock_guard<std::mutex> l(g_bbs);
         certLook = now;
         if(w & 1) pbx_reload_config();
         if(w & 2) pbx_read_limits();
         PbxSettings st;
         if(st.load(bbs_dos.c_str()))
         {
            useSettings(st);
            if(w)
            {
               pbx_log_reload(bbs_dos.c_str());
               started("has new settings", g().port);
               if(g().tlsOnly && g().cert.empty()) flog("RequireTLS, but there is no certificate: nobody can log in");
               tried = 0;
            }
         }
         for(int i = 0; i < 3; i++) if(w & (1u << i)) watch.still(i);     /* written again meanwhile: once more */
      }
      if(g().port != port && now - tried >= 30)         /* another port: the old one closes when the new one is open; calls that are on stay */
      {
         tried = now;
         int taken = 0;
         std::vector<long long> fresh = ftpos_listen_all(g().port, &taken);
         if(taken) { for(long long s : fresh) ftpos_close(s); fresh.clear(); }           /* all of it, or the old one stays */
         if(fresh.empty()) flog("can't use port %d, it stays on port %d for now", g().port, port);
         else
         {
            for(long long s : ls) ftpos_close(s);
            ls.swap(fresh);
            port = g().port;
            inUse = 0;
            flog("now on port %d", port);
         }
      }
      if(inUse && g().port == port && now - tried >= 30)
      {
         tried = now;
         int taken = 0;
         for(long long s : ftpos_listen_all(port, &taken)) ls.push_back(s);
         if(taken <= int(ls.size()) && ls.size() > 1) { inUse = 0; flog("port %d answers on IPv4 and IPv6 now", port); }
      }
      S ip;
      long long s = ftpos_accept_any(ls, 1000, ip);
      if(s < 0) continue;
      if(!allowed(ip)) { ftpos_close(s); continue; }
      bool full;
      { std::lock_guard<std::mutex> l(mx); full = busy >= g().most || here[pbx_ip_group(ip)] >= g().perAddress; if(!full) { here[pbx_ip_group(ip)]++; busy++; } }
      if(full)
      {
         NetConn x; x.attach(s, 5); x.writeLine("421 Too many connections, try again later");
         continue;
      }
      std::thread([s, ip] {
         try { Session x(s, ip); x.run(); } catch(std::exception& e) { flog("%s: %s", ip.c_str(), e.what()); } catch(...) {}
         std::lock_guard<std::mutex> l(mx);
         const S group = pbx_ip_group(ip);
         if(--here[group] <= 0) here.erase(group);
         busy--;
      }).detach();
   }
   for(long long s : ls) ftpos_close(s);
   flog("pbxftp ended");
   return 0;
}
