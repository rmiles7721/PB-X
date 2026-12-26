/*
 * bbslink.cpp - PB-X add-on: the BBSLink door network (menu function 86)
 *
 *       PBX.INI [BBSLink] SysCode, AuthCode, SchemeCode (from bbslink.net),
 *       Host (games.bbslink.net), Port (23)
 *       The BBS asks bbslink.net for a token (GET /token.php?key=<random>),
 *       signs it in (GET /auth.php with X-User, X-System, X-Auth =
 *       md5(AuthCode + token), X-Code = md5(SchemeCode + token), X-Rows,
 *       X-Key, X-Door, X-Token, X-Type, X-Version; the answer is "complete"),
 *       then connects the caller by telnet (menu function 77's link).
 *
 *   data: the door code (e.g. lord, lord2, tw)
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "../common/addontext.hpp"
#include "pbx_net.hpp"
#include "mbedtls/md5.h"
#include <ctime>
#include <random>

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

static int
bbslink(const char *data)
{
   std::string door = data ? data : "";
   while(!door.empty() && door[0] == ' ') door.erase(0, 1);
   door = door.substr(0, door.find(' '));
   std::string sys = addon_setting("BBSLink", "SysCode"), auth = addon_setting("BBSLink", "AuthCode"), scheme = addon_setting("BBSLink", "SchemeCode");
   std::string host = addon_setting("BBSLink", "Host", "games.bbslink.net");
   std::string port = addon_setting("BBSLink", "Port", "23");
   if(sys.empty() || auth.empty() || scheme.empty() || door.empty())
   {
      addon_log("BBSLink: PBX.INI [BBSLink] SysCode / AuthCode / SchemeCode or the door code is missing");
      addon_prompt(PROMPT_NET_NOT_SET_UP, { "BBSLink" }); addon_prompt(PROMPT_PRESS_ENTER);
      return 1;
   }
   static const char chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
   std::random_device rd;
   std::string key;
   for(int i = 0; i < 6; i++) key += chars[rd() % (sizeof chars - 1)];

   addon_prompt(PROMPT_NET_CONNECTING, { "BBSLink" }); H->write("");
   std::string err;
   std::string token = http_get(host, "/token.php?key=" + key, "", err);
   if(token.empty()) { addon_log("BBSLink: no token (" + err + ")"); addon_prompt(PROMPT_NET_FAILED); addon_prompt(PROMPT_PRESS_ENTER); return 1; }
   int cols = 80, rows = 24;
   H->user_screen(&cols, &rows);
   std::string h;
   h += "X-User: " + std::to_string(H->user_record() + 1) + "\r\n";
   h += "X-System: " + sys + "\r\n";
   h += "X-Auth: " + md5hex(auth + token) + "\r\n";
   h += "X-Code: " + md5hex(scheme + token) + "\r\n";
   h += "X-Rows: " + std::to_string(rows) + "\r\n";
   h += "X-Key: " + key + "\r\n";
   h += "X-Door: " + door + "\r\n";
   h += "X-Token: " + token + "\r\n";
   h += "X-Type: PB-X\r\n";
   char ver[40] = "";
   H->config("version", ver, sizeof ver);
   h += S("X-Version: ") + ver + "\r\n";
   std::string ok = http_get(host, "/auth.php?key=" + key, h, err);
   if(ok != "complete")
   {
      addon_log("BBSLink: sign-in refused (" + (ok.empty() ? err : ok.substr(0, 80)) + ")");
      addon_prompt(PROMPT_NET_REFUSED, { "BBSLink" }); addon_prompt(PROMPT_PRESS_ENTER);
      return 1;
   }
   addon_log("BBSLink: door " + door);
   std::string to = host + ":" + port;
   return H->run_function(77, to.c_str()) == 0 ? 0 : 1;
}

static int PBX_ADDON_CALL
a_run(const char *args)
{
   if(!H->write) return 1;
   try { return bbslink(args); }
   catch(...) { addon_log("BBSLINK: ended by an error"); return 1; }
}
static int PBX_ADDON_CALL a_load(const PbxHost *h) { ADDON_NEEDS_NEW("BBSLINK") H = h; return 0; }
static const PbxAddon g_addon = { PBX_ADDON_API, sizeof(PbxAddon), "BBSLINK", "1.0", "BBSLink door network (function 86)", a_load, NULL, NULL, NULL, NULL, a_run };
extern "C" PBX_ADDON_EXPORT const PbxAddon * PBX_ADDON_CALL pbx_addon_entry(void) { return &g_addon; }
