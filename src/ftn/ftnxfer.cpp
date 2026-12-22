/*
 * ftnxfer.cpp - moving mail without binkp, as Mystic's echomail node
 * "Session type" does, and Mystic's per-node crash limiter.
 *
 *   Directory  our mail for the link is copied to DirOut; what the link
 *              leaves in DirIn comes into our (secure) inbound.
 *   FTP        our mail is uploaded to FtpOutDir on the link's FTP server;
 *              what is in FtpInDir is downloaded into our inbound and
 *              removed there (RFC 959; passive mode, EPSV RFC 2428 / PASV).
 *
 * "Our mail for the link" is what binkd would send: the BSO (FTS-5005)
 * netmail packets (*.?ut, sent as <8 hex>.pkt) and flow files (*.?lo,
 * every flavour - there is no "call" to wait for), plus the link's file
 * box.  Flow-file prefixes: ^/- delete after sending, # truncate, ~/!
 * already sent / skip.
 */
#include "ftnxfer.hpp"
#include "ftnarc.hpp"
#include "ftnout.hpp"
#include "netconn.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

#ifdef _WIN32
static const char SEP = '\\';
#else
static const char SEP = '/';
#endif

static std::string
baseName(const std::string& p)
{
   size_t s = p.find_last_of("/\\");
   return s == std::string::npos ? p : p.substr(s + 1);
}

static std::string
dirOf(const std::string& p)
{
   size_t s = p.find_last_of("/\\");
   return s == std::string::npos ? "." : p.substr(0, s);
}

static bool
readFile(const std::string& p, std::string& d)
{
   FILE *f = fopen(p.c_str(), "rb");
   if(!f) return false;
   d.clear();
   char b[16384];
   size_t k;
   while((k = fread(b, 1, sizeof b, f)) > 0) d.append(b, k);
   fclose(f);
   return true;
}

static bool
writeFile(const std::string& p, const std::string& d)
{
   FILE *f = fopen(p.c_str(), "wb");
   if(!f) return false;
   bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
   return fclose(f) == 0 && ok;
}

static bool
copyFile(const std::string& from, const std::string& to)
{
   std::string d;
   return readFile(from, d) && writeFile(to, d);
}

/* a name not yet used in dir (name, then name with a counter before the extension) */
static std::string
freeName(const std::string& dir, const std::string& name)
{
   std::string p = dir + SEP + name;
   if(!ftn_exists(p)) return p;
   size_t dot = name.rfind('.');
   std::string stem = dot == std::string::npos ? name : name.substr(0, dot), ext = dot == std::string::npos ? "" : name.substr(dot);
   for(int i = 1; i < 10000; i++)
   {
      p = dir + SEP + stem + "_" + std::to_string(i) + ext;
      if(!ftn_exists(p)) return p;
   }
   return dir + SEP + name;
}

static std::string
pktName()
{
   static unsigned long n = 0;
   char b[16];
   snprintf(b, sizeof b, "%08lx.pkt", ((unsigned long)time(NULL) + n++) & 0xffffffffUL);
   return b;
}

/* ------------------------------------------------------- the outbound */

struct OutItem
{
   std::string path, sendAs;
   char how = 0;              // '^' delete, '#' truncate, 0 keep
   std::string flo;           // the flow file it came from ("" = a packet / file box file)
   bool sent = false;
};

static const char FLAVOURS[] = "cdfhio";   // crash direct normal(f/o) hold immediate

static std::vector<OutItem>
outboundOf(const FtnConfig& c, const FtnLink& l, std::vector<std::string>& flos, std::vector<std::string>& pkts)
{
   std::vector<OutItem> v;
   std::string base = ftn_link_bso_base(c, l);
   for(const char *f = FLAVOURS; *f; f++)
   {
      std::string pk = base + "." + (*f == 'f' ? 'o' : *f) + "ut";
      if(*f != 'o' && ftn_exists(pk) && std::find(pkts.begin(), pkts.end(), pk) == pkts.end())
      {
         pkts.push_back(pk);
         OutItem it;
         it.path = pk; it.sendAs = pktName(); it.how = '^';
         v.push_back(it);
      }
      std::string flo = base + "." + *f + "lo";
      if(*f == 'o' || !ftn_exists(flo)) continue;
      flos.push_back(flo);
      FILE *fp = fopen(flo.c_str(), "rt");
      if(!fp) continue;
      char line[1024];
      while(fgets(line, sizeof line, fp))
      {
         std::string s = line;
         while(!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
         if(s.empty() || s[0] == '~' || s[0] == '!') continue;
         OutItem it;
         if(s[0] == '^' || s[0] == '-') { it.how = '^'; s.erase(0, 1); }
         else if(s[0] == '#') { it.how = '#'; s.erase(0, 1); }
         else if(s[0] == '@') s.erase(0, 1);
         if(!ftn_exists(s)) continue;
         it.path = s; it.sendAs = baseName(s); it.flo = flo;
         v.push_back(it);
      }
      fclose(fp);
   }
   if(l.fileBox != FB_NONE)
   {
      std::string box = c.fileBoxOf(l);
      for(const std::string& n : ftn_list_dir(box))
      {
         OutItem it;
         it.path = box + SEP + n; it.sendAs = n; it.how = '^';
         v.push_back(it);
      }
   }
   return v;
}

/* after sending: delete / truncate what was sent; flow files keep only what wasn't */
static void
finish(std::vector<OutItem>& items, const std::vector<std::string>& flos)
{
   for(OutItem& it : items)
   {
      if(!it.sent) continue;
      if(it.how == '^') remove(it.path.c_str());
      else if(it.how == '#') { FILE *f = fopen(it.path.c_str(), "wb"); if(f) fclose(f); }
   }
   for(const std::string& flo : flos)
   {
      std::string keep;
      for(OutItem& it : items)
         if(it.flo == flo && !it.sent) keep += std::string(it.how ? 1 : 0, it.how) + it.path + "\r\n";
      if(keep.empty()) remove(flo.c_str());
      else writeFile(flo, keep);
   }
}

/* ------------------------------------------------------ crash limiter */

int
ftn_crash_limit(const FtnConfig& c, const FtnLink& l, std::string& log)
{
   if(l.crashLimitKB <= 0) return 0;
   std::string base = ftn_link_bso_base(c, l);
   int moved = 0;
   for(const char *f = "cdfi"; *f; f++)
   {
      std::string flo = base + "." + *f + "lo";
      FILE *fp = fopen(flo.c_str(), "rt");
      if(!fp) continue;
      std::string keep, hold;
      char line[1024];
      while(fgets(line, sizeof line, fp))
      {
         std::string s = line;
         while(!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
         if(s.empty()) continue;
         std::string path = s[0] == '^' || s[0] == '-' || s[0] == '#' || s[0] == '~' || s[0] == '!' || s[0] == '@' ? s.substr(1) : s;
         long sz = ftn_file_size(path);
         if(s[0] != '~' && sz > long(l.crashLimitKB) * 1024L)
         {
            hold += s + "\r\n";
            moved++;
            log += "crash limiter: " + path + " (" + std::to_string(sz / 1024) + " KB) waits for " + l.addr.str() + " to call\n";
         }
         else keep += s + "\r\n";
      }
      fclose(fp);
      if(hold.empty()) continue;
      if(keep.empty()) remove(flo.c_str()); else writeFile(flo, keep);
      std::string old, hlo = base + ".hlo";
      readFile(hlo, old);
      writeFile(hlo, old + hold);
   }
   return moved;
}

/* ------------------------------------------------------- Directory */

bool
ftn_dir_exchange(const FtnConfig& c, const FtnLink& l, std::string& log)
{
   std::string base = ftn_link_bso_base(c, l);
   ftn_mkdirs(dirOf(base));
   if(!ftn_bso_lock(base)) { log += l.addr.str() + " is busy\n"; return false; }
   bool ok = true;
   int out = 0, in = 0;
   if(!l.dirOut.empty())
   {
      ftn_mkdirs(l.dirOut);
      std::vector<std::string> flos, pkts;
      std::vector<OutItem> items = outboundOf(c, l, flos, pkts);
      for(OutItem& it : items)
      {
         std::string to = freeName(l.dirOut, it.sendAs);
         if(copyFile(it.path, to)) { it.sent = true; out++; }
         else { ok = false; log += "can't copy " + it.path + " to " + l.dirOut + "\n"; }
      }
      finish(items, flos);
   }
   if(!l.dirIn.empty())
   {
      ftn_mkdirs(c.inbound);
      for(const std::string& n : ftn_list_dir(l.dirIn))
      {
         std::string from = l.dirIn + SEP + n, to = freeName(c.inbound, n);
         if(rename(from.c_str(), to.c_str()) != 0 && !(copyFile(from, to) && remove(from.c_str()) == 0))
         { ok = false; log += "can't move " + from + "\n"; continue; }
         in++;
      }
   }
   ftn_bso_unlock(base);
   log += l.addr.str() + " (directory): " + std::to_string(out) + " sent, " + std::to_string(in) + " received\n";
   return ok;
}

/* ------------------------------------------------------------ FTP */

class Ftp
{
public:
   std::string err, host;
   bool open(const std::string& hostPort, int timeout)
   {
      host = hostPort;
      int port = 21;
      size_t c = hostPort.rfind(':');
      if(c != std::string::npos && hostPort.find(']') == std::string::npos && hostPort.find(':') == c)
      { host = hostPort.substr(0, c); port = atoi(hostPort.c_str() + c + 1); }
      to = timeout;
      if(!ctl.open(host, port, false, timeout)) { err = ctl.error(); return false; }
      return reply() / 100 == 2;
   }
   /* the reply code (multi-line replies read whole); 0 on a broken connection */
   int reply()
   {
      std::string l;
      if(!ctl.readLine(l)) { err = ctl.error(); return 0; }
      last = l;
      if(l.size() >= 4 && l[3] == '-')
      {
         std::string code = l.substr(0, 3);
         while(ctl.readLine(l)) if(l.size() >= 4 && l.compare(0, 3, code) == 0 && l[3] == ' ') break;
      }
      int code = atoi(last.substr(0, 3).c_str());
      if(code >= 400) err = last;
      return code;
   }
   int cmd(const std::string& c) { if(!ctl.writeLine(c)) { err = ctl.error(); return 0; } return reply(); }
   bool login(const std::string& user, const std::string& pw)
   {
      int r = cmd("USER " + (user.empty() ? std::string("anonymous") : user));
      if(r == 331 || r == 332) r = cmd("PASS " + pw);
      if(r / 100 != 2) { err = "login refused: " + last; return false; }
      return cmd("TYPE I") / 100 == 2;
   }
   bool cwd(const std::string& d) { return d.empty() || cmd("CWD " + d) / 100 == 2; }
   /* a data connection (EPSV, then PASV); the reply's address is not trusted (NAT): the control host is used */
   bool data(NetConn& d)
   {
      int port = 0;
      if(cmd("EPSV") == 229)
      {
         size_t a = last.find("(|||");
         if(a != std::string::npos) port = atoi(last.c_str() + a + 4);
      }
      if(!port && cmd("PASV") == 227)
      {
         size_t a = last.find('(');
         int h[6];
         if(a != std::string::npos && sscanf(last.c_str() + a + 1, "%d,%d,%d,%d,%d,%d", &h[0], &h[1], &h[2], &h[3], &h[4], &h[5]) == 6)
            port = h[4] * 256 + h[5];
      }
      if(!port) { err = "no passive mode: " + last; return false; }
      if(!d.open(host, port, false, to)) { err = d.error(); return false; }
      return true;
   }
   bool list(std::vector<std::string>& names)
   {
      NetConn d;
      if(!data(d)) return false;
      int r = cmd("NLST");
      if(r == 450 || r == 550) { d.close(); err.clear(); return true; }      /* empty */
      if(r / 100 != 1) { d.close(); return false; }
      std::string all;
      d.readAll(all);
      d.close();
      if(reply() / 100 != 2) return false;
      size_t i = 0;
      while(i < all.size())
      {
         size_t e = all.find('\n', i);
         std::string n = all.substr(i, e == std::string::npos ? std::string::npos : e - i);
         if(!n.empty() && n.back() == '\r') n.pop_back();
         n = baseName(n);
         if(!n.empty() && n != "." && n != "..") names.push_back(n);
         if(e == std::string::npos) break;
         i = e + 1;
      }
      return true;
   }
   bool get(const std::string& name, std::string& out)
   {
      NetConn d;
      if(!data(d)) return false;
      if(cmd("RETR " + name) / 100 != 1) { d.close(); return false; }
      bool ok = d.readAll(out);
      d.close();
      return reply() / 100 == 2 && ok;
   }
   bool put(const std::string& name, const std::string& bytes)
   {
      NetConn d;
      if(!data(d)) return false;
      if(cmd("STOR " + name) / 100 != 1) { d.close(); return false; }
      bool ok = d.writeAll(bytes);
      d.close();
      return reply() / 100 == 2 && ok;
   }
   void quit() { cmd("QUIT"); ctl.close(); }
private:
   NetConn ctl;
   std::string last;
   int to = 60;
};

bool
ftn_ftp_exchange(const FtnConfig& c, const FtnLink& l, std::string& log)
{
   std::string base = ftn_link_bso_base(c, l);
   ftn_mkdirs(dirOf(base));
   if(!ftn_bso_lock(base)) { log += l.addr.str() + " is busy\n"; return false; }
   if(!l.ftpPassive) log += l.addr.str() + ": active FTP isn't supported, passive mode is used\n";
   Ftp f;
   int out = 0, in = 0;
   bool ok = f.open(l.ftpHost, l.timeoutSec > 0 ? l.timeoutSec : 60) && f.login(l.ftpUser, l.ftpPass);
   if(ok)
   {
      std::vector<std::string> flos, pkts;
      std::vector<OutItem> items = outboundOf(c, l, flos, pkts);
      if(!items.empty())
      {
         if(!f.cwd(l.ftpOutDir)) ok = false;
         for(OutItem& it : items)
         {
            if(!ok) break;
            std::string d;
            if(!readFile(it.path, d)) continue;
            if(f.put(it.sendAs, d)) { it.sent = true; out++; }
            else ok = false;
         }
         finish(items, flos);
      }
      if(ok && (l.ftpInDir.empty() || f.cwd(l.ftpInDir)))
      {
         std::vector<std::string> names;
         if(f.list(names))
         {
            ftn_mkdirs(c.inbound);
            for(const std::string& n : names)
            {
               std::string d;
               if(!f.get(n, d)) { ok = false; break; }
               std::string to = freeName(c.inbound, n), tmp = to + ".tmp";
               if(!writeFile(tmp, d) || rename(tmp.c_str(), to.c_str()) != 0) { ok = false; log += "can't write " + to + "\n"; break; }
               in++;
               if(f.cmd("DELE " + n) / 100 != 2) log += l.addr.str() + ": couldn't remove " + n + " on the FTP server\n";
            }
         }
         else ok = false;
      }
      else if(ok) ok = false;
      f.quit();
   }
   ftn_bso_unlock(base);
   log += l.addr.str() + " (FTP " + l.ftpHost + "): " + std::to_string(out) + " sent, " + std::to_string(in) + " received" +
          (ok ? "" : " - " + f.err) + "\n";
   return ok;
}
