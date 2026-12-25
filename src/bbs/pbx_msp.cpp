/*
 * pbx_msp.cpp - PB-X: menu function 93, a message to someone on another BBS
 * (RFC 1312; Synchronet's inter-BBS instant messages)
 *
 *   93               pick a board from PBX.INI [MSP] BBS = <name>;<host>
 *   93 <host>        that board
 * Its active users (port 11) are shown first.  With [MSP] AnyHost = Yes a
 * caller can also type user@host.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "proboard.hpp"
#include "pbx_msgc.hpp"
#include "pbx_net.hpp"
#include "pbx_prompt.hpp"
#include "pbx_settings.hpp"
#include <chrono>
#include <string>
#include <vector>

/* everything the other side says, up to 5 seconds */
static std::string
answer(intptr_t s, size_t max)
{
   std::string o; char b[1024];
   auto t0 = std::chrono::steady_clock::now();
   while(o.size() < max && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(5))
   {
      int n = pbx_tcp_recv(s, b, sizeof b, 250);
      if(n < 0) break;
      o.append(b, size_t(n));
   }
   return o;
}
static void split(const std::string& a, std::string& host, int& port)
{
   host = a;
   size_t c = a.rfind(':');
   if(c != std::string::npos && a.find(':') == c) { host = a.substr(0, c); port = atoi(a.c_str() + c + 1); }
}

void
pbx_msp(char *data)
{
   PbxSettings st;
   st.load(syspath);
   std::string on = st.get("MSP", "Enabled", "No"), any = st.get("MSP", "AnyHost", "No"), at, who, name;
   if(on.empty() || toupper((unsigned char)on[0]) != 'Y') { pbx_say(S_MSP_OFF, {}); return; }
   if(data) at = data;
   while(!at.empty() && at[0] == ' ') at.erase(0, 1);
   name = at;
   if(at.empty())
   {
      std::vector<std::string> b = st.getAll("MSP", "BBS");
      bool free = !any.empty() && toupper((unsigned char)any[0]) == 'Y';
      pbx_say(S_MSP_HEAD, {});
      linecounter(4);
      int n = 0;
      for(const std::string& l : b) { size_t c = l.find(';'); pbx_say(S_MSP_ROW, { std::to_string(++n), l.substr(0, c), c == std::string::npos ? l : l.substr(c + 1) }); if(linecounter()) break; }
      std::string a = pbx_mc_ask(free ? S_MSP_ASK_ANY : S_MSP_ASK, 60, "");
      if(a.empty()) return;
      int k = a.find_first_not_of("0123456789") == std::string::npos ? atoi(a.c_str()) : 0;
      if(k >= 1 && k <= int(b.size())) { size_t c = b[size_t(k - 1)].find(';'); name = b[size_t(k - 1)].substr(0, c); at = c == std::string::npos ? name : b[size_t(k - 1)].substr(c + 1); }
      else if(free && a.find('.') != std::string::npos) { size_t c = a.rfind('@'); if(c != std::string::npos) { who = a.substr(0, c); a.erase(0, c + 1); } name = at = a; }
      else return;
   }
   std::string host; int port = 18;
   split(at, host, port);
   if(who.empty())
   {
      pbx_say(S_MSP_ASKING, { name });
      intptr_t s = pbx_tcp_connect(host.c_str(), port == 18 ? 11 : port - 7);
      if(s >= 0)
      {
         std::string l = answer(s, 8000), line;
         pbx_tcp_close(s);
         for(char c : l)
         {
            if(c == '\n') { pbx_mc_raw(line); io << "\r\n"; line.clear(); if(linecounter()) break; }
            else if((unsigned char)c >= 32 && line.size() < size_t(pbx_mc_cols() - 1)) line += c;
         }
      }
      else pbx_say(S_MSP_NOLIST, { name });
      who = pbx_mc_ask(S_MSP_ASK_WHO, 40, "");
      if(who.empty()) return;
   }
   std::string text = pbx_mc_ask(S_MSP_ASK_TEXT, 250, "");
   if(text.empty()) return;
   std::string from = user.alias[0] ? (char *)user.alias : (char *)user.name, m = "B", sig = from + "@" + cfg.bbsname;
   for(const std::string& f : { who, std::string(), text, from, "Node " + std::to_string(node_number), std::to_string(long(time(nullptr))), sig }) { m += f; m += '\0'; }
   intptr_t s = pbx_tcp_connect(host.c_str(), port);
   if(s < 0) { pbx_say(S_MSP_FAILED, { name }); return; }
   std::string r;
   if(pbx_tcp_send(s, m.data(), m.size())) r = answer(s, 200);
   pbx_tcp_close(s);
   std::string why;
   for(size_t i = 1; i < r.size() && r[i]; i++) if((unsigned char)r[i] >= 32) why += r[i];
   if(!r.empty() && r[0] == '+') { LOG(2, "Instant message to %s at %s", who.c_str(), host.c_str()); pbx_say(S_MSP_SENT, { who, name }); }
   else if(!r.empty()) pbx_say(S_MSP_REFUSED, { who, why });
   else pbx_say(S_MSP_FAILED, { name });
}
