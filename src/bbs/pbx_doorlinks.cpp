/*
 * pbx_doorlinks.cpp - PB-X: the BBSLink and DoorParty door networks
 *
 *   menu function 86  BBSLink    data: the door code (e.g. lord, lord2, tw)
 *       PBX.INI [BBSLink] SysCode, AuthCode, SchemeCode (from bbslink.net),
 *       Host (games.bbslink.net), Port (23)
 *       The BBS asks bbslink.net for a token (GET /token.php?key=<random>),
 *       signs it in (GET /auth.php with X-User, X-System, X-Auth =
 *       md5(AuthCode + token), X-Code = md5(SchemeCode + token), X-Rows,
 *       X-Key, X-Door, X-Token, X-Type, X-Version; the answer is "complete"),
 *       then connects the caller by telnet (menu function 77's link).
 *
 *   menu function 87  DoorParty  data: [door code] (sent as the rlogin
 *                                terminal type; empty = DoorParty's menu)
 *       PBX.INI [DoorParty] Username, Password, BbsTag (from DoorParty),
 *       Host (dp.throwbackbbs.com), SshPort (2022), RloginPort (513),
 *       CallerPassword: DoorParty keeps the first password it gets for each
 *       caller and refuses another one later.  Set it to what the board
 *       always sent (Mystic: /PASS=); empty = the caller's name
 *       The BBS logs in to DoorParty's SSH server and tunnels an rlogin
 *       connection through it (as DoorParty's own connector does):
 *       <0>caller password<0>[BbsTag]user<0>term<0>.
 */
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "session.hpp"
#include "pbx_settings.hpp"
#include "pbx_net.hpp"
#include "mbedtls/md5.h"
#include "pbx_sshtunnel.hpp"
#include <string>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <random>

void telnet_out(char *data);

static std::string
md5hex(const std::string& s)
{
   unsigned char h[16];
   mbedtls_md5((const unsigned char *)s.data(), s.size(), h);
   char b[33];
   for(int i = 0; i < 16; i++) snprintf(b + i * 2, 3, "%02x", h[i]);
   return b;
}

/* a plain HTTP GET; the body, or "" (err set) */
static std::string
http_get(const std::string& host, const std::string& path, const std::string& headers, std::string& err)
{
   intptr_t s = pbx_tcp_connect(host.c_str(), 80);
   if(s == -1) { err = "can't connect to " + host; return ""; }
   std::string req = "GET " + path + " HTTP/1.0\r\nHost: " + host + "\r\nUser-Agent: PB-X\r\n" + headers + "Connection: close\r\n\r\n";
   if(!pbx_tcp_send(s, req.data(), req.size())) { pbx_tcp_close(s); err = "send failed"; return ""; }
   std::string all;
   time_t start = time(NULL);
   for(;;)
   {
      char b[4096];
      int n = pbx_tcp_recv(s, b, sizeof b, 200);
      if(n < 0) break;
      if(n > 0) all.append(b, size_t(n));
      if(time(NULL) - start > 20) { err = "no answer"; break; }
   }
   pbx_tcp_close(s);
   size_t h = all.find("\r\n\r\n");
   if(h == std::string::npos) { if(err.empty()) err = "no HTTP answer"; return ""; }
   std::string body = all.substr(h + 4);
   while(!body.empty() && (body.back() == '\n' || body.back() == '\r' || body.back() == ' ')) body.pop_back();
   while(!body.empty() && (body[0] == '\n' || body[0] == '\r' || body[0] == ' ')) body.erase(0, 1);
   return body;
}

void
pbx_bbslink(char *data)
{
   std::string door = data ? data : "";
   while(!door.empty() && door[0] == ' ') door.erase(0, 1);
   door = door.substr(0, door.find(' '));
   PbxSettings st;
   st.load(syspath);
   std::string sys = st.get("BBSLink", "SysCode"), auth = st.get("BBSLink", "AuthCode"), scheme = st.get("BBSLink", "SchemeCode");
   std::string host = st.get("BBSLink", "Host", "games.bbslink.net");
   std::string port = st.get("BBSLink", "Port", "23");
   if(sys.empty() || auth.empty() || scheme.empty() || door.empty())
   {
      LOG(1, "BBSLink: PBX.INI [BBSLink] SysCode / AuthCode / SchemeCode or the door code is missing");
      pbx_say((char *)S_NET_NOT_SET_UP, { "BBSLink" }); io << S_PRESS_ENTER_TO_CONTINUE;
      return;
   }
   static const char chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
   std::random_device rd;
   std::string key;
   for(int i = 0; i < 6; i++) key += chars[rd() % (sizeof chars - 1)];

   pbx_say((char *)S_NET_CONNECTING, { "BBSLink" }); io << char(0xFF);
   std::string err;
   std::string token = http_get(host, "/token.php?key=" + key, "", err);
   if(token.empty()) { LOG(1, "BBSLink: no token (%s)", err.c_str()); io << S_NET_FAILED << S_PRESS_ENTER_TO_CONTINUE; return; }
   int rows = pbx_session_console ? pbx_session_console->termRows() : 24;
   std::string h;
   h += "X-User: " + std::to_string(user_recnr + 1) + "\r\n";
   h += "X-System: " + sys + "\r\n";
   h += "X-Auth: " + md5hex(auth + token) + "\r\n";
   h += "X-Code: " + md5hex(scheme + token) + "\r\n";
   h += "X-Rows: " + std::to_string(rows) + "\r\n";
   h += "X-Key: " + key + "\r\n";
   h += "X-Door: " + door + "\r\n";
   h += "X-Token: " + token + "\r\n";
   h += "X-Type: PB-X\r\n";
   h += "X-Version: " PBX_VERSION "\r\n";
   std::string ok = http_get(host, "/auth.php?key=" + key, h, err);
   if(ok != "complete")
   {
      LOG(1, "BBSLink: sign-in refused (%s)", ok.empty() ? err.c_str() : ok.substr(0, 80).c_str());
      pbx_say((char *)S_NET_REFUSED, { "BBSLink" }); io << S_PRESS_ENTER_TO_CONTINUE;
      return;
   }
   LOG(1, "BBSLink: door %s", door.c_str());
   std::string to = host + ":" + port;
   telnet_out((char *)to.c_str());
}

void
pbx_doorparty(char *data)
{
   std::string term = data ? data : "";
   while(!term.empty() && term[0] == ' ') term.erase(0, 1);
   while(!term.empty() && term.back() == ' ') term.pop_back();
   PbxSettings st;
   st.load(syspath);
   std::string user_ = st.get("DoorParty", "Username"), pass = st.get("DoorParty", "Password"), tag = st.get("DoorParty", "BbsTag");
   std::string host = st.get("DoorParty", "Host", "dp.throwbackbbs.com");
   int sshPort = atoi(st.get("DoorParty", "SshPort", "2022").c_str());
   int rlPort = atoi(st.get("DoorParty", "RloginPort", "513").c_str());
   PbxConsole *c = pbx_session_console;
   if(!c) return;
   if(user_.empty() || pass.empty() || tag.empty())
   {
      LOG(1, "DoorParty: PBX.INI [DoorParty] Username / Password / BbsTag is missing");
      pbx_say((char *)S_NET_NOT_SET_UP, { "DoorParty" }); io << S_PRESS_ENTER_TO_CONTINUE;
      return;
   }
   pbx_say((char *)S_NET_CONNECTING, { "DoorParty" }); io << char(0xFF);
   io.flush();

   std::string err;
   PbxSshTunnel *t = pbx_ssh_tunnel_open(host, sshPort, user_, pass, host, rlPort, err);   /* to DoorParty's rlogin server, through the tunnel */
   if(!t)
   {
      LOG(1, "DoorParty: %s", err.c_str());
      io << S_NET_FAILED << S_PRESS_ENTER_TO_CONTINUE;
      return;
   }
   std::string name = user.name;
   for(char& ch2 : name) if(ch2 == ' ') ch2 = '_';
   std::string hs;
   std::string cpw = st.get("DoorParty", "CallerPassword");
   hs += char(0); hs += cpw.empty() ? name : cpw;
   hs += char(0); hs += "[" + tag + "]" + name;
   hs += char(0); hs += term.empty() ? "ansi" : term;
   hs += char(0);
   pbx_ssh_tunnel_write(t, hs.data(), hs.size());
   LOG(1, "DoorParty%s%s", term.empty() ? "" : ": ", term.c_str());

   time_t start = time(NULL);
   for(;;)
   {
      std::string out;
      while(c->keyReady())
      {
         int k = c->readKey();
         if(k < 0) goto done;
         if(k > 0xFF) continue;
         out += char(k);
      }
      if(!c->carrier()) break;
      if(!out.empty() && !pbx_ssh_tunnel_write(t, out.data(), out.size())) break;
      char b[4096];
      int n = pbx_ssh_tunnel_read(t, b, sizeof b, 20);
      if(n < 0) break;
      if(n > 0) { c->out(std::string(b, size_t(n))); c->flush(); }
   }
done:
   pbx_ssh_tunnel_close(t);
   LOG(1, "DoorParty ended after %ld minutes", long(time(NULL) - start) / 60);
   io << S_NET_CLOSED << char(0xFF);
}
