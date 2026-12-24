/*
 * ftpclient.hpp - a small passive-mode FTP client (RFC 959, EPSV RFC 2428)
 * for pbxbink and pbxqwk
 */
#pragma once
#include "netconn.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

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
         { size_t sl = n.find_last_of("/\\"); if(sl != std::string::npos) n.erase(0, sl + 1); }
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
