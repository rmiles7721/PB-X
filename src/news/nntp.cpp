/*
 * nntp.cpp - see nntp.hpp
 */
#include <cstdlib>
#include "nntp.hpp"

bool
Nntp::command(const std::string& cmd, int& code, bool secret)
{
   code = 0;
   if(debug && log) log("cmd: " + (secret ? cmd.substr(0, cmd.find(' ', 9)) + " ****" : cmd));
   if(!conn.writeLine(cmd)) { err = conn.error(); return false; }
   if(!conn.readLine(reply)) { err = conn.error(); return false; }
   if(debug && log) log("rsp: " + reply);
   code = atoi(reply.c_str());
   return true;
}

bool
Nntp::commandAuth(const std::string& cmd, int& code)
{
   if(!command(cmd, code)) return false;
   if((code == 480 || code == 450) && !user.empty())
   {
      if(!login(user, pass)) return false;
      return command(cmd, code);
   }
   return true;
}

bool
Nntp::readMulti(std::vector<std::string>& lines)
{
   lines.clear();
   std::string l;
   for(;;)
   {
      if(!conn.readLine(l)) { err = conn.error(); return false; }
      if(l == ".") return true;
      if(!l.empty() && l[0] == '.') l.erase(0, 1);
      lines.push_back(l);
   }
}

bool
Nntp::connect(const std::string& host, int port, bool tls, int timeoutSec, bool verify, const std::string& caFile)
{
   if(!conn.open(host, port, tls, timeoutSec, verify, caFile)) { err = conn.error(); return false; }
   if(!conn.readLine(reply)) { err = conn.error(); conn.close(); return false; }
   if(debug && log) log("rsp: " + reply);
   int code = atoi(reply.c_str());
   if(code != 200 && code != 201) { err = "server said: " + reply; conn.close(); return false; }
   return true;
}

bool
Nntp::login(const std::string& u, const std::string& p)
{
   user = u; pass = p;
   if(u.empty()) return true;
   int code;
   if(!command("AUTHINFO USER " + u, code)) return false;
   if(code == 281) return true;
   if(code != 381) { err = "login refused: " + reply; return false; }
   if(!command("AUTHINFO PASS " + p, code, true)) return false;
   if(code != 281) { err = "login refused: " + reply; return false; }
   return true;
}

bool
Nntp::modeReader()
{
   int code;
   return command("MODE READER", code) && (code == 200 || code == 201 || code == 500 || code == 502 || code == 480);
}

void
Nntp::quit()
{
   int code;
   if(conn.isOpen()) command("QUIT", code);
   conn.close();
}

bool
Nntp::group(const std::string& name, long& count, long& first, long& last)
{
   int code;
   if(!commandAuth("GROUP " + name, code)) return false;
   if(code != 211) { err = reply; return false; }
   count = first = last = 0;
   const char *p = reply.c_str() + 3;
   count = strtol(p, (char **)&p, 10);
   first = strtol(p, (char **)&p, 10);
   last  = strtol(p, (char **)&p, 10);
   return true;
}

bool
Nntp::overview(long first, long last, std::vector<long>& nums)
{
   nums.clear();
   int code;
   std::string range = std::to_string(first) + "-" + std::to_string(last);
   if(!commandAuth("XOVER " + range, code)) return false;
   if(code != 224)
   {
      if(!commandAuth("OVER " + range, code)) return false;
      if(code != 224) { err = reply; return false; }
   }
   std::vector<std::string> lines;
   if(!readMulti(lines)) return false;
   for(auto& l : lines) { long n = atol(l.c_str()); if(n > 0) nums.push_back(n); }
   return true;
}

bool
Nntp::article(long num, std::vector<std::string>& lines)
{
   int code;
   if(!commandAuth("ARTICLE " + std::to_string(num), code)) return false;
   if(code != 220) { err = reply; lines.clear(); return code >= 400 && code < 500 ? false : false; }
   return readMulti(lines);
}

bool
Nntp::post(const std::vector<std::string>& lines)
{
   int code;
   if(!commandAuth("POST", code)) return false;
   if(code != 340) { err = "POST refused: " + reply; return false; }
   std::string data;
   for(auto& l : lines) data += (l.size() && l[0] == '.' ? "." : "") + l + "\r\n";
   data += ".\r\n";
   if(!conn.writeAll(data)) { err = conn.error(); return false; }
   if(!conn.readLine(reply)) { err = conn.error(); return false; }
   if(debug && log) log("rsp: " + reply);
   code = atoi(reply.c_str());
   if(code != 240) { err = "post failed: " + reply; return false; }
   return true;
}

bool
Nntp::listActive(const std::string& wildmat, std::vector<std::string>& lines)
{
   int code;
   if(!commandAuth(wildmat.empty() ? "LIST ACTIVE" : "LIST ACTIVE " + wildmat, code)) return false;
   if(code != 215) { err = reply; return false; }
   return readMulti(lines);
}

bool
Nntp::listNewsgroups(const std::string& wildmat, std::vector<std::string>& lines)
{
   int code;
   if(!commandAuth(wildmat.empty() ? "LIST NEWSGROUPS" : "LIST NEWSGROUPS " + wildmat, code)) return false;
   if(code != 215) { err = reply; return false; }
   return readMulti(lines);
}
