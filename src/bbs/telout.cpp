/*
 * telout.cpp - PB-X: connect the caller to another system
 *
 *   menu function 77  Telnet out    data: host[:port]  or  /addr=host /port=n
 *   menu function 78  RLogin out    data: /addr=host [/port=n] /user=name
 *                                         /pass=word /term=type
 *
 * The /addr= form is Mystic's (menu commands IT and IR), so converted
 * menus keep their data as it was.  @user@ in a value is the caller's
 * name (spaces as they are), @handle@ the handle, @node@ the node number.
 *
 * RLogin sends <0>pass<0>user<0>term<0> - the order Mystic and SyncTERM
 * use, so "client user" carries /pass= and "server user" /user=.
 * Synchronet reads /term=xtrn=CODE as "start door CODE".
 *
 * The caller's bytes go to the remote system as they come (telnet: 0xFF
 * doubled); the remote's output goes straight to the caller.  For telnet
 * PB-X answers the remote's option requests: it will do BINARY, SGA,
 * TTYPE (ANSI) and NAWS (the caller's size) and lets the remote ECHO;
 * everything else is refused.  The link ends when either side hangs up.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "session.hpp"

#include "pbx_net.hpp"

enum { OPT_EOR = 25 };
enum { IAC = 255, DONT = 254, DO = 253, WONT = 252, WILL = 251, SB = 250, SE = 240,
       OPT_BINARY = 0, OPT_ECHO = 1, OPT_SGA = 3, OPT_TTYPE = 24, OPT_NAWS = 31 };

/* "/key=value" from Mystic-style data ('' if missing) */
static std::string
option(const std::string& data, const char *key)
{
   std::string k = std::string("/") + key + "=";
   size_t p = 0;
   for(;;)
   {
      p = data.find('/', p);
      if(p == std::string::npos) return "";
      if(strnicmp(data.c_str() + p, k.c_str(), k.size()) == 0) break;
      p++;
   }
   p += k.size();
   size_t e = data.find(" /", p);
   std::string v = data.substr(p, e == std::string::npos ? std::string::npos : e - p);
   while(!v.empty() && v.back() == ' ') v.pop_back();
   return v;
}

static std::string
expand(std::string v)
{
   struct { const char *k; std::string val; } subst[] = {
      { "@user@",   std::string(user.name) },
      { "@handle@", std::string(user.alias[0] ? user.alias : user.name) },
      { "@node@",   std::to_string(node_number) },
   };
   for(auto& s : subst)
   {
      size_t p;
      /* any case: the converted Mystic menus have @USER@ */
      for(p = 0; p + strlen(s.k) <= v.size(); )
         if(strnicmp(v.c_str() + p, s.k, strlen(s.k)) == 0) { v.replace(p, strlen(s.k), s.val); p += s.val.size(); }
         else p++;
   }
   return v;
}

static bool
sendAll(intptr_t s, const std::string& b)
{
   return pbx_tcp_send(s, b.data(), b.size());
}

/* telnet option handling for the outgoing link */
struct TelnetState
{
   int  st = 0;           /* 0 data, 1 IAC, 2 verb, 3 SB, 4 SB IAC */
   int  verb = 0;
   std::string sb;
   bool us[256] = {};     /* options we do (WILL); answering only changes */
   bool them[256] = {};   /* options the remote does */
   bool refused[256] = {};
   bool nawsSent = false;
   int  prompts = 0;

   bool mud = false;      /* MUD mode: line editing here, GA/EOR prompts kept */

   bool weDo(int o) const   { return o == OPT_BINARY || (o == OPT_SGA && !mud) || o == OPT_TTYPE || o == OPT_NAWS; }
   bool theyMay(int o) const { return o == OPT_ECHO || (o == OPT_SGA && !mud) || o == OPT_BINARY || (mud && o == OPT_EOR); }

   /* answer one option request without ever starting a loop (RFC 1143's
      rule: only reply when the state changes) */
   void option(int o, std::string& out)
   {
      switch(verb)
      {
         case DO:
            if(weDo(o))
            {
               if(!us[o]) { us[o] = true; reply(out, WILL, o); }
               if(o == OPT_NAWS && !nawsSent) { naws(out); nawsSent = true; }
            }
            else if(!refused[o]) { refused[o] = true; reply(out, WONT, o); }
            break;
         case DONT:
            if(us[o]) { us[o] = false; reply(out, WONT, o); }
            break;
         case WILL:
            if(theyMay(o)) { if(!them[o]) { them[o] = true; reply(out, DO, o); } }
            else if(!refused[o]) { refused[o] = true; reply(out, DONT, o); }
            break;
         case WONT:
            if(them[o]) { them[o] = false; reply(out, DONT, o); }
            break;
      }
   }

   void reply(std::string& out, int v, int opt) { out += char(IAC); out += char(v); out += char(opt); }

   void naws(std::string& out)
   {
      PbxConsole *c = pbx_session_console;
      int w = c ? c->termCols() : 80, h = c ? c->termRows() : 24;
      unsigned char b[] = { IAC, SB, OPT_NAWS, (unsigned char)(w >> 8), (unsigned char)w,
                            (unsigned char)(h >> 8), (unsigned char)h, IAC, SE };
      out.append((const char *)b, sizeof b);
   }

   /* feed remote bytes; data for the caller goes to 'data', answers to 'answer' */
   void feed(const unsigned char *p, int n, std::string& data, std::string& answer)
   {
      for(int i = 0; i < n; i++)
      {
         unsigned char c = p[i];
         switch(st)
         {
            case 0:
               if(c == IAC) st = 1; else data += char(c);
               break;
            case 1:
               if(c == IAC) { data += char(IAC); st = 0; }
               else if(c >= WILL && c <= DONT) { verb = c; st = 2; }
               else if(c == SB) { sb.clear(); st = 3; }
               else { if(c == 249 || c == 239) prompts++; st = 0; }   /* GA, EOR: a prompt ended */
               break;
            case 2:
               option(c, answer);
               st = 0;
               break;
            case 3:
               if(c == IAC) st = 4; else sb += char(c);
               break;
            case 4:
               if(c == SE)
               {
                  if(sb.size() >= 2 && (unsigned char)sb[0] == OPT_TTYPE && sb[1] == 1)   /* SEND */
                  {
                     answer += char(IAC); answer += char(SB); answer += char(OPT_TTYPE);
                     answer += char(0); answer += "ANSI";
                     answer += char(IAC); answer += char(SE);
                  }
                  st = 0;
               }
               else { sb += char(c); st = 3; }
               break;
         }
      }
   }
};

static void
link(const char *what, std::string data, bool rlogin)
{
   if(!pbx_session_console) return;
   data = expand(data);

   std::string host = option(data, "addr");
   int port = rlogin ? 513 : 23;
   std::string ps = option(data, "port");
   if(host.empty())                                 /* plain "host[:port]" */
   {
      host = data.substr(0, data.find(' '));
      size_t c = host.rfind(':');
      if(c != std::string::npos && host.find(':') == c) { ps = host.substr(c + 1); host.erase(c); }
   }
   if(!ps.empty()) port = atoi(ps.c_str());
   if(host.empty())
   {
      LOG(1, "%s: no address given", what);
      return;
   }

   pbx_say((char *)S_NET_CONNECTING, { host }); io << char(0xFF);
   LOG(1, "%s to %s:%d", what, host.c_str(), port);

   intptr_t s = pbx_tcp_connect(host.c_str(), port);
   if(s == -1)
   {
      io << S_NET_FAILED << S_PRESS_ENTER_TO_CONTINUE;
      LOG(1, "%s: could not connect to %s:%d", what, host.c_str(), port);
      return;
   }

   PbxConsole *c = pbx_session_console;
   TelnetState tn;
   std::string toRemote;

   /* PB-X: /mud = a MUD (or any line-mode server): the caller types a
      whole line here (with Backspace, and Up/Down for the last lines
      typed) and it is sent with Enter; while the server says it echoes
      (password prompts) the keys aren't shown.  SGA is refused, as MUD
      clients do, so GA/EOR prompt marks keep coming. */
   tn.mud = data.find("/mud") != std::string::npos || data.find("/MUD") != std::string::npos;
   std::string line;
   std::vector<std::string> history;
   int hpos = 0;

   if(rlogin)
   {
      std::string hs;
      hs += char(0); hs += option(data, "pass");
      hs += char(0); hs += option(data, "user");
      hs += char(0); std::string t = option(data, "term"); hs += t.empty() ? "ansi-bbs/115200" : t;
      hs += char(0);
      sendAll(s, hs);
   }
   else
   {
      /* offer what we can do; the remote usually asks first anyway */
      if(tn.mud)
      {
         unsigned char hello[] = { IAC, WILL, OPT_NAWS, IAC, WILL, OPT_TTYPE };
         sendAll(s, std::string((const char *)hello, sizeof hello));
         tn.us[OPT_NAWS] = tn.us[OPT_TTYPE] = true;
      }
      else
      {
         unsigned char hello[] = { IAC, WILL, OPT_NAWS, IAC, WILL, OPT_TTYPE, IAC, DO, OPT_SGA, IAC, DO, OPT_ECHO };
         sendAll(s, std::string((const char *)hello, sizeof hello));
         tn.us[OPT_NAWS] = tn.us[OPT_TTYPE] = true;      /* offered: a DO back only needs the size */
         tn.them[OPT_SGA] = tn.them[OPT_ECHO] = true;
      }
   }

   time_t start = time(nullptr);
   for(;;)
   {
      /* caller -> remote */
      while(c->keyReady())
      {
         int k = c->readKey();
         if(k < 0) goto done;
         if(k > 0xFF)                                 /* a local console key code */
         {
            switch(k)
            {
               case 0x4800: toRemote += "\x1b[A"; break;
               case 0x5000: toRemote += "\x1b[B"; break;
               case 0x4D00: toRemote += "\x1b[C"; break;
               case 0x4B00: toRemote += "\x1b[D"; break;
               case 0x4700: toRemote += "\x1b[H"; break;
               case 0x4F00: toRemote += "\x1b[K"; break;
            }
            continue;
         }
         if(tn.mud && !rlogin)
         {
            bool hidden = tn.them[OPT_ECHO];           /* the server echoes = a password */
            if(k == '\r' || k == '\n')
            {
               if(k == '\n' && line.empty() && !toRemote.empty()) continue;
               for(char ch : line) { toRemote += ch; if((unsigned char)ch == IAC) toRemote += char(IAC); }
               toRemote += "\r\n";
               if(!hidden && !line.empty()) { history.push_back(line); if(history.size() > 50) history.erase(history.begin()); }
               hpos = int(history.size());
               line.clear();
               if(!hidden) c->out("\r\n");
            }
            else if(k == 8 || k == 127)
            {
               if(!line.empty()) { line.pop_back(); if(!hidden) c->out("\b \b"); }
            }
            else if(k == 0x1B)                           /* arrows from the caller: ESC [ A / B */
            {
               int k2 = c->readKey(), k3 = k2 == '[' ? c->readKey() : -1;
               if((k3 == 'A' || k3 == 'B') && !hidden && !history.empty())
               {
                  hpos += (k3 == 'A') ? -1 : 1;
                  if(hpos < 0) hpos = 0;
                  if(hpos > int(history.size())) hpos = int(history.size());
                  for(size_t i = 0; i < line.size(); i++) c->out("\b \b");
                  line = hpos < int(history.size()) ? history[hpos] : "";
                  c->out(line);
               }
            }
            else if(k == 21)                             /* Ctrl-U: clear the line */
            {
               if(!hidden) for(size_t i = 0; i < line.size(); i++) c->out("\b \b");
               line.clear();
            }
            else if(k >= 32 && line.size() < 250)
            {
               line += char(k);
               if(!hidden) c->out(std::string(1, char(k)));
            }
            c->flush();
            continue;
         }
         toRemote += char(k);
         if(!rlogin && k == IAC) toRemote += char(IAC);
      }
      if(!c->carrier()) break;
      if(!toRemote.empty())
      {
         if(!sendAll(s, toRemote)) break;
         toRemote.clear();
      }

      /* remote -> caller */
      {
         unsigned char buf[4096];
         int n = pbx_tcp_recv(s, (char *)buf, sizeof buf, 20);
         if(n < 0) break;                             /* the remote hung up */
         if(n == 0) continue;
         if(rlogin)
         {
            c->out(std::string((const char *)buf, size_t(n)));
         }
         else
         {
            std::string data, answer;
            tn.feed(buf, n, data, answer);
            if(!data.empty()) c->out(data);
            if(!answer.empty() && !sendAll(s, answer)) break;
         }
         c->flush();
      }
   }
done:
   pbx_tcp_close(s);
   LOG(1, "%s to %s ended after %ld minutes", what, host.c_str(), long(time(nullptr) - start) / 60);
   io << S_NET_CLOSED << char(0xFF);
}

void telnet_out(char *data) { link("Telnet", data ? data : "", false); }
void rlogin_out(char *data) { link("RLogin", data ? data : "", true); }
