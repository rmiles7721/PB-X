/*
 * servers.cpp - pbxmail's SMTP (RFC 5321, AUTH RFC 4954, STARTTLS RFC 3207)
 * and POP3 (RFC 1939, STLS RFC 2595) servers
 */
#include "ftnaddr.hpp"
#include "pbx_dbglog.hpp"
#include "mailcore.hpp"
#include "article.hpp"
#include "netconn.hpp"
#include <cerrno>
#include <ctime>
#include <map>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <thread>

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
   typedef int socklen_t;
#  define CLOSESOCK closesocket
#else
#  include <sys/socket.h>
#  include <netdb.h>
#  include <unistd.h>
#  include <netinet/in.h>
#  include <arpa/inet.h>
#  define CLOSESOCK ::close
#endif

bool forward_is_reply_address(const std::string& addr);
bool netmail_gate_address(const std::string& address, std::string& name, FtnAddr& to);
int netmail_gate(const std::vector<std::string>& lines, const std::string& rcpt);
bool forward_handle_reply(const std::vector<std::string>& lines, const std::string& rcpt);

std::atomic<bool> g_mailStop(false);
std::atomic<bool> g_kickQueue(false);

static std::string
unb64(const std::string& s)
{
   std::string o;
   int val = 0, bits = -8;
   for(unsigned char c : s)
   {
      int d;
      if(c >= 'A' && c <= 'Z') d = c - 'A';
      else if(c >= 'a' && c <= 'z') d = c - 'a' + 26;
      else if(c >= '0' && c <= '9') d = c - '0' + 52;
      else if(c == '+') d = 62;
      else if(c == '/') d = 63;
      else continue;
      val = (val << 6) | d;
      bits += 6;
      if(bits >= 0) { o += char((val >> bits) & 0xFF); bits -= 8; }
   }
   return o;
}

static std::string
b64e(const std::string& s)
{
   static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   std::string o;
   int val = 0, bits = -6;
   for(unsigned char c : s) { val = (val << 8) + c; bits += 8; while(bits >= 0) { o += T[(val >> bits) & 63]; bits -= 6; } }
   if(bits > -6) o += T[((val << 8) >> (bits + 8)) & 63];
   while(o.size() % 4) o += '=';
   return o;
}

bool mail_tls_ready();
void imap_session(long long sock, std::string peer, bool tls);
void jmap_session(long long sock, std::string peer, bool tls);

static bool
tlsReady()
{
   return !g_mail().certFile.empty() && !g_mail().keyFile.empty();
}

/* "<a@b>" from "MAIL FROM:<a@b> SIZE=1" */
static std::string
pathArg(const std::string& s)
{
   size_t l = s.find('<'), r = s.find('>', l);
   if(l == std::string::npos || r == std::string::npos)
   {
      size_t c = s.find(':');
      std::string v = c == std::string::npos ? "" : trim(s.substr(c + 1));
      return v.substr(0, v.find(' '));
   }
   return trim(s.substr(l + 1, r - l - 1));
}

/* AUTH PLAIN / LOGIN; returns the BBS user or "" */
static std::string
authenticate(NetConn& c, const std::string& args, bool smtp)
{
   std::string mech = lower(trim(args.substr(0, args.find(' '))));
   std::string rest = args.find(' ') == std::string::npos ? "" : trim(args.substr(args.find(' ') + 1));
   std::string user, pw, l;
   const char *cont = smtp ? "334 " : "+ ";
   if(mech == "plain")
   {
      if(rest.empty()) { c.writeLine(std::string(cont)); if(!c.readLine(rest)) return ""; }
      std::string d = unb64(rest);
      size_t a = d.find('\0'), b = d.find('\0', a + 1);
      if(a == std::string::npos || b == std::string::npos) return "";
      user = d.substr(a + 1, b - a - 1); pw = d.substr(b + 1);
   }
   else if(mech == "login")
   {
      c.writeLine(std::string(cont) + b64e("Username:"));
      if(!c.readLine(l)) return "";
      user = unb64(l);
      c.writeLine(std::string(cont) + b64e("Password:"));
      if(!c.readLine(l)) return "";
      pw = unb64(l);
   }
   else return "";
   std::string u = mail_find_user(user);
   if(u.empty() || !mail_check_password(u, pw))
   {
      mail_log("failed login as %s from %s", user.c_str(), c.peer().c_str());
      std::this_thread::sleep_for(std::chrono::seconds(2));
      return "";
   }
   return u;
}

enum { SM_MX = 0, SM_SUBMISSION = 1, SM_SMTPS = 2 };

static void
smtpSession(long long sock, std::string peer, int mode)
{
   NetConn c;
   c.attach(sock, 300);
   c.setPeer(peer);
   if(mode == SM_SMTPS && !c.startServerTls(g_mail().certFile, g_mail().keyFile)) { mail_log("SMTPS %s: %s", peer.c_str(), c.error().c_str()); return; }
   bool mustAuth = mode != SM_MX;               /* RFC 6409: submission is for logged-in users */
   std::string l, from, authUser, heloName = "unknown";
   std::vector<std::pair<std::string, std::string>> rcpt;      // address, local user ("" = relay)
   bool helo = false;
   c.writeLine("220 " + g_mail().domain + " ESMTP PB-X pbxmail");
   while(c.readLine(l))
   {
      std::string u = lower(l.substr(0, l.find(' ')));
      std::string arg = l.find(' ') == std::string::npos ? "" : trim(l.substr(l.find(' ') + 1));
      if(u == "ehlo" || u == "helo")
      {
         helo = true; from.clear(); rcpt.clear();
         if(!arg.empty()) heloName = arg.substr(0, 100);
         if(u == "helo") { c.writeLine("250 " + g_mail().domain); continue; }
         c.writeLine("250-" + g_mail().domain + " hello " + peer);
         c.writeLine("250-SIZE " + std::to_string(g_mail().maxSizeKB * 1024));
         c.writeLine("250-8BITMIME");
         if(tlsReady() && !c.isTls()) c.writeLine("250-STARTTLS");
         if(c.isTls() || !g_mail().authNeedsTls) c.writeLine("250-AUTH PLAIN LOGIN");
         c.writeLine("250 ENHANCEDSTATUSCODES");
      }
      else if(u == "starttls" && tlsReady() && !c.isTls())
      {
         c.writeLine("220 2.0.0 Ready to start TLS");
         if(!c.startServerTls(g_mail().certFile, g_mail().keyFile)) { mail_log("SMTP %s: %s", peer.c_str(), c.error().c_str()); return; }
         helo = false; from.clear(); rcpt.clear(); authUser.clear();
      }
      else if(u == "auth")
      {
         if(!authUser.empty()) { c.writeLine("503 5.5.1 Already authenticated"); continue; }
         if(!c.isTls() && g_mail().authNeedsTls) { c.writeLine("538 5.7.11 Encryption required for requested authentication mechanism"); continue; }
         authUser = authenticate(c, arg, true);
         c.writeLine(authUser.empty() ? "535 5.7.8 Authentication failed" : "235 2.7.0 Authentication successful");
      }
      else if(u == "mail")
      {
         if(!helo) { c.writeLine("503 5.5.1 EHLO first"); continue; }
         if(mustAuth && authUser.empty()) { c.writeLine("530 5.7.0 Authentication required"); continue; }
         from = pathArg(arg);
         rcpt.clear();
         c.writeLine("250 2.1.0 OK");
      }
      else if(u == "rcpt")
      {
         if(!helo) { c.writeLine("503 5.5.1 EHLO first"); continue; }
         std::string to = pathArg(arg);
         std::string local = mail_find_user(to), who;
         FtnAddr net;
         if(forward_is_reply_address(to)) { rcpt.push_back({ to, "\1reply" }); c.writeLine("250 2.1.5 OK"); }
         else if(!local.empty()) { rcpt.push_back({ to, local }); c.writeLine("250 2.1.5 OK"); }
         else if(netmail_gate_address(to, who, net)) { rcpt.push_back({ to, "\1netmail" }); c.writeLine("250 2.1.5 OK"); }
         else if(!authUser.empty() && to.find('@') != std::string::npos)
         {
            MailIdentity me;
            std::string why;
            if(!mail_sender(authUser, me, why)) c.writeLine("550 5.7.1 " + why);
            else { rcpt.push_back({ to, "" }); c.writeLine("250 2.1.5 OK, will relay"); }
         }
         else if(to.find('@') != std::string::npos && lower(to.substr(to.rfind('@') + 1)) == g_mail().domain)
            c.writeLine("550 5.1.1 No such user here");
         else c.writeLine("554 5.7.1 Relaying denied (log in first)");
      }
      else if(u == "data")
      {
         if(rcpt.empty()) { c.writeLine("503 5.5.1 No recipients"); continue; }
         c.writeLine("354 End data with <CR><LF>.<CR><LF>");
         c.setDebugQuiet(true);                       /* the message text isn't logged */
         std::vector<std::string> lines;
         size_t bytes = 0;
         bool tooBig = false, ok = false;
         while(c.readLine(l))
         {
            if(l == ".") { ok = true; break; }
            if(!l.empty() && l[0] == '.') l.erase(0, 1);
            bytes += l.size() + 2;
            if(bytes > size_t(g_mail().maxSizeKB) * 1024) tooBig = true;
            else lines.push_back(l);
         }
         c.setDebugQuiet(false);
         if(pbx_dbg_on()) pbx_dbg("%s message text: %zu lines, %zu bytes%s", c.peer().c_str(), lines.size(), bytes, tooBig ? " (too big)" : "");
         if(!ok) return;
         if(tooBig) { c.writeLine("552 5.3.4 Message too big"); rcpt.clear(); continue; }
         /* RFC 5321 4.4: a Received line */
         time_t now = time(NULL);
         lines.insert(lines.begin(), "Received: from " + heloName + " (" + peer + ") by " + g_mail().domain + " (PB-X pbxmail); " + format_date(now));
         /* spam and virus checks (no spam check for our own logged-in users) */
         {
            std::vector<std::string> to;
            for(auto& r : rcpt) to.push_back(r.first);
            FilterResult fr = mail_filter(lines, peer, from, to, heloName, authUser.empty());
            if(fr.virus)
            {
               mail_log("SMTP %s: virus %s from %s refused", peer.c_str(), fr.virusName.c_str(), from.c_str());
               c.writeLine("554 5.7.1 Message refused: it contains a virus (" + fr.virusName + ")");
               rcpt.clear(); from.clear();
               continue;
            }
            if(fr.reject)
            {
               mail_log("SMTP %s: spam (score %.1f) from %s refused", peer.c_str(), fr.score, from.c_str());
               c.writeLine("550 5.7.1 Message refused as spam");
               rcpt.clear(); from.clear();
               continue;
            }
            if(fr.tempfail) { c.writeLine("451 4.7.1 Try again later"); rcpt.clear(); from.clear(); continue; }
            if(fr.checked) mail_tag_spam(lines, fr);
         }
         std::string err;
         bool all = true, queued = false, refused = false;
         std::vector<std::string> ours = lines;       /* the netmail gate (DKIM) and replies to forwarded mail need it as it came */
         if(!authUser.empty()) mail_use_handles(ours, authUser);
         for(auto& r : rcpt)
         {
            if(r.second == "\1netmail")
            {
               int k = netmail_gate(lines, r.first);
               if(k == 0) refused = true;
               if(k < 0) all = false;
               continue;
            }
            bool good = r.second == "\1reply" ? (forward_handle_reply(lines, r.first), true) :
                        r.second.empty() ? mail_queue_outgoing(ours, authUser, r.first, err) :
                        authUser.empty() ? mail_receive(ours, r.second, err) : mail_deliver(ours, r.second, err);
            if(!good) { all = false; mail_log("!SMTP %s: %s", r.first.c_str(), err.c_str()); }
            if(r.second.empty()) queued = true;
         }
         if(refused && rcpt.size() == 1) c.writeLine("550 5.7.1 You can't send netmail through this system");
         else c.writeLine(all ? "250 2.0.0 OK" : "451 4.3.0 Couldn't store the message, try later");
         if(queued) g_kickQueue = true;
         rcpt.clear(); from.clear();
      }
      else if(u == "rset") { from.clear(); rcpt.clear(); c.writeLine("250 2.0.0 OK"); }
      else if(u == "noop") c.writeLine("250 2.0.0 OK");
      else if(u == "vrfy") c.writeLine("252 2.5.2 Cannot VRFY user");
      else if(u == "quit") { c.writeLine("221 2.0.0 Bye"); return; }
      else c.writeLine("502 5.5.2 Command not implemented");
   }
}

static void
pop3Session(long long sock, std::string peer, bool implicitTls)
{
   NetConn c;
   c.attach(sock, 600);
   c.setPeer(peer);
   if(implicitTls && !c.startServerTls(g_mail().certFile, g_mail().keyFile)) { mail_log("POP3S %s: %s", peer.c_str(), c.error().c_str()); return; }
   std::string l, user, authed;
   std::vector<BbsMail> box;
   std::vector<bool> del;
   c.writeLine("+OK PB-X pbxmail POP3 ready");
   auto sizeOf = [&](size_t i) { return mail_to_rfc(box[i], mail_address_of(authed)).size(); };
   while(c.readLine(l))
   {
      std::string u = lower(l.substr(0, l.find(' ')));
      std::string arg = l.find(' ') == std::string::npos ? "" : trim(l.substr(l.find(' ') + 1));
      if(u == "capa")
      {
         c.writeLine("+OK Capability list follows");
         bool loginOk = c.isTls() || !g_mail().authNeedsTls;
         if(loginOk) { c.writeLine("USER"); c.writeLine("SASL PLAIN LOGIN"); }
         c.writeLine("UIDL"); c.writeLine("TOP");
         if(tlsReady() && !c.isTls()) c.writeLine("STLS");
         c.writeLine(".");
         continue;
      }
      if(u == "quit")
      {
         int n = 0;
         for(size_t i = 0; i < box.size(); i++) if(del[i] && mail_delete(box[i].num)) n++;
         if(n) mail_log("POP3 %s: %d message(s) removed", authed.c_str(), n);
         c.writeLine("+OK Bye");
         return;
      }
      if(authed.empty())
      {
         std::string who;
         if(u == "stls" && tlsReady() && !c.isTls())
         {
            c.writeLine("+OK Begin TLS");
            if(!c.startServerTls(g_mail().certFile, g_mail().keyFile)) return;
            continue;
         }
         if((u == "user" || u == "pass" || u == "auth") && !c.isTls() && g_mail().authNeedsTls)
         { c.writeLine("-ERR [SYS/PERM] Encryption required - use STLS first"); continue; }
         if(u == "user") { user = arg; c.writeLine("+OK"); continue; }
         if(u == "pass")
         {
            who = mail_find_user(user);
            if(who.empty() || !mail_check_password(who, arg))
            {
               mail_log("failed POP3 login as %s from %s", user.c_str(), peer.c_str());
               std::this_thread::sleep_for(std::chrono::seconds(2));
               c.writeLine("-ERR Invalid login");
               continue;
            }
         }
         else if(u == "auth")
         {
            who = authenticate(c, arg, false);
            if(who.empty()) { c.writeLine("-ERR Invalid login"); continue; }
         }
         else { c.writeLine("-ERR Log in first"); continue; }
         authed = who;
         box = mail_list(authed);
         del.assign(box.size(), false);
         mail_log("POP3 login %s from %s (%u message(s))", authed.c_str(), peer.c_str(), unsigned(box.size()));
         c.writeLine("+OK Logged in");
         continue;
      }
      long n = atol(arg.c_str());
      bool valid = n >= 1 && size_t(n) <= box.size() && !del[n - 1];
      if(u == "stat")
      {
         size_t cnt = 0, bytes = 0;
         for(size_t i = 0; i < box.size(); i++) if(!del[i]) { cnt++; bytes += sizeOf(i); }
         c.writeLine("+OK " + std::to_string(cnt) + " " + std::to_string(bytes));
      }
      else if(u == "list" || u == "uidl")
      {
         auto item = [&](size_t i) { return std::to_string(i + 1) + " " +
                     (u == "list" ? std::to_string(sizeOf(i)) : std::to_string(g_mail().mailArea) + "." + std::to_string(box[i].num)); };
         if(!arg.empty()) { if(valid) c.writeLine("+OK " + item(n - 1)); else c.writeLine("-ERR No such message"); continue; }
         c.writeLine("+OK");
         for(size_t i = 0; i < box.size(); i++) if(!del[i]) c.writeLine(item(i));
         c.writeLine(".");
      }
      else if(u == "retr" || u == "top")
      {
         if(!valid) { c.writeLine("-ERR No such message"); continue; }
         long top = -1;
         if(u == "top") { size_t sp = arg.find(' '); top = sp == std::string::npos ? 0 : atol(arg.c_str() + sp + 1); }
         std::string d = mail_to_rfc(box[n - 1], mail_address_of(authed));
         c.writeLine("+OK");
         std::string o;
         size_t i = 0;
         bool body = false;
         long bl = 0;
         while(i < d.size())
         {
            size_t e = d.find("\r\n", i);
            std::string x = d.substr(i, e == std::string::npos ? std::string::npos : e - i);
            if(body && top >= 0 && bl++ >= top) break;
            if(x.empty()) body = true;
            if(!x.empty() && x[0] == '.') x = "." + x;
            o += x + "\r\n";
            if(e == std::string::npos) break;
            i = e + 2;
         }
         o += ".\r\n";
         c.writeAll(o);
      }
      else if(u == "dele")
      {
         if(!valid) { c.writeLine("-ERR No such message"); continue; }
         del[n - 1] = true;
         c.writeLine("+OK Marked");
      }
      else if(u == "rset") { del.assign(box.size(), false); c.writeLine("+OK"); }
      else if(u == "noop") c.writeLine("+OK");
      else c.writeLine("-ERR Unknown command");
   }
}

/* listen on port (all addresses, IPv6 + IPv4, or the [Email] Listen one) */
static std::vector<long long>
listenOn(int port, int& inUse)
{
   std::vector<long long> socks;
   struct addrinfo hints, *res = nullptr;
   memset(&hints, 0, sizeof hints);
   hints.ai_family = AF_UNSPEC;
   hints.ai_socktype = SOCK_STREAM;
   hints.ai_flags = AI_PASSIVE;
   char ps[16];
   snprintf(ps, sizeof ps, "%d", port);
   if(getaddrinfo(g_mail().listen.empty() ? NULL : g_mail().listen.c_str(), ps, &hints, &res) != 0) return socks;
   for(struct addrinfo *a = res; a; a = a->ai_next)
   {
      long long s = (long long)socket(a->ai_family, a->ai_socktype, a->ai_protocol);
      if(s < 0) continue;
      int one = 1;
#ifdef _WIN32
      /* PB-X: on Windows SO_REUSEADDR lets a second pbxmail listen on a port
         that's already in use; SO_EXCLUSIVEADDRUSE makes that bind fail */
      setsockopt((SOCKET)s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);
#else
      setsockopt((int)s, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
#endif
#ifdef IPV6_V6ONLY
      if(a->ai_family == AF_INET6) setsockopt((int)s, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&one, sizeof one);
#endif
      if(bind((int)s, a->ai_addr, (socklen_t)a->ai_addrlen) != 0 || ::listen((int)s, 16) != 0)
      {
#ifdef _WIN32
         const int e = WSAGetLastError();
         if(e == WSAEADDRINUSE || e == WSAEACCES) inUse++;
#else
         if(errno == EADDRINUSE || errno == EACCES) inUse++;
#endif
         CLOSESOCK((int)s);
         continue;
      }
      socks.push_back(s);
   }
   freeaddrinfo(res);
   return socks;
}

static std::string
peerOf(struct sockaddr_storage& sa)
{
   char h[64] = "?";
   if(sa.ss_family == AF_INET) inet_ntop(AF_INET, &((struct sockaddr_in *)&sa)->sin_addr, h, sizeof h);
   else if(sa.ss_family == AF_INET6) inet_ntop(AF_INET6, &((struct sockaddr_in6 *)&sa)->sin6_addr, h, sizeof h);
   return h;
}

/* a client in a thread of its own: an error ends his session, not the mail server */
template<class F, class A> static void
session(F f, long long c, const std::string& peer, A how)
{
   std::thread([=] {
      try { f(c, peer, how); }
      catch(const std::exception& e) { mail_log("!%s: session ended: %s", peer.c_str(), e.what()); }
      catch(...) { mail_log("!%s: session ended with an error", peer.c_str()); }
   }).detach();
}

/* run the servers until g_mailStop; tick() is called about every second */
bool
mail_serve(const std::function<void()>& tick)
{
   netconn_startup();
   enum { K_SMTP, K_SUB, K_SMTPS, K_POP3, K_POP3S, K_IMAP, K_IMAPS, K_JMAP, K_JMAPS };
   struct L { long long s; int kind; };
   std::vector<L> ls;
   struct P { int port; int kind; const char *what; bool needTls; };
   struct Open { int port = 0; bool part = false; bool said = false; time_t tried = 0; std::string where; };      /* what each kind listens on; 0 = nothing */
   std::map<int, Open> open;
   int wanted = 0;
   const MailCfg *cfgOf = nullptr;
   auto shut = [&](int kind) {
      for(size_t i = 0; i < ls.size(); ) if(ls[i].kind == kind) { CLOSESOCK((int)ls[i].s); ls.erase(ls.begin() + long(i)); } else i++;
   };
   /* the ports as the settings have them now; a session that is on stays */
   auto ports = [&] {
      const MailCfg& m = g_mail();
      const bool fresh = cfgOf != &m;
      cfgOf = &m;
      const P want[] = { { m.smtpPort, K_SMTP, "SMTP", false }, { m.submissionPort, K_SUB, "SMTP submission", false },
                         { m.smtpsPort, K_SMTPS, "SMTPS (TLS)", true }, { m.pop3Port, K_POP3, "POP3", false },
                         { m.pop3sPort, K_POP3S, "POP3S (TLS)", true }, { m.imapPortS, K_IMAP, "IMAP", false },
                         { m.imapsPort, K_IMAPS, "IMAPS (TLS)", true }, { m.jmapPort, K_JMAP, "JMAP (HTTP)", false },
                         { m.jmapsPort, K_JMAPS, "JMAP (HTTPS)", true } };
      const time_t now = time(NULL);
      wanted = 0;
      if(fresh)                                       /* first let go of what another one may want */
         for(const P& p : want)
         {
            Open& o = open[p.kind];
            o.said = false;
            o.tried = 0;
            if(o.port && (p.port != o.port || o.where != m.listen || (p.needTls && !tlsReady())))
            {
               shut(p.kind);
               mail_log("%s: port %d closed", p.what, o.port);
               o.port = 0;
               o.part = false;
            }
         }
      for(const P& p : want)
      {
         if(p.port <= 0) continue;
         wanted++;
         Open& o = open[p.kind];
         if((o.port && !o.part) || now - o.tried < 30) continue;
         o.tried = now;
         if(p.needTls && !tlsReady())
         {
            if(!o.said) mail_log("!%s port %d needs CertFile and KeyFile - not started", p.what, p.port);
            o.said = true;
            continue;
         }
         int inUse = 0, have = 0;                     /* what is open already is in use, too */
         for(const L& x : ls) have += x.kind == p.kind;
         std::vector<long long> got = listenOn(p.port, inUse);
         const bool was = o.part;
         o.part = inUse > have && have + int(got.size()) > 0;
         if(was)
         {
            for(long long s : got) ls.push_back({ s, p.kind });
            if(!o.part) mail_log("%s: port %d answers on all addresses now", p.what, p.port);
            continue;
         }
         if(got.empty())
         {
            if(!o.said) mail_log("!can't listen on port %d (%s), trying again every 30 seconds", p.port, p.what);
            o.said = true;
            continue;
         }
         o.port = p.port;
         o.where = m.listen;
         for(long long s : got) ls.push_back({ s, p.kind });
         mail_log("%s on port %d%s", p.what, p.port, p.needTls ? "" : tlsReady() ? (p.kind == K_POP3 ? " (STLS)" : p.kind == K_JMAP ? "" : " (STARTTLS)") : "");
         if(o.part) mail_log("!port %d is in use by another program for some addresses, trying those again every 30 seconds", p.port);
      }
   };
   ports();
   if(ls.empty() && wanted) { mail_log("!can't listen on the mail ports"); return false; }
   while(!g_mailStop)
   {
      fd_set rs;
      FD_ZERO(&rs);
      long long mx = 0;
      for(auto& x : ls) { FD_SET((unsigned)x.s, &rs); if(x.s > mx) mx = x.s; }
      struct timeval tv = { 1, 0 };
      int r = ls.empty() ? 0 : select(int(mx + 1), &rs, NULL, NULL, &tv);
      if(ls.empty()) std::this_thread::sleep_for(std::chrono::seconds(1));
      if(r > 0)
         for(auto& x : ls)
         {
            if(!FD_ISSET((unsigned)x.s, &rs)) continue;
            struct sockaddr_storage sa;
            socklen_t sl = sizeof sa;
            long long c = (long long)accept((int)x.s, (struct sockaddr *)&sa, &sl);
            if(c < 0) continue;
            std::string peer = peerOf(sa);
            switch(x.kind)
            {
               case K_SMTP:  session(smtpSession, c, peer, (int)SM_MX); break;
               case K_SUB:   session(smtpSession, c, peer, (int)SM_SUBMISSION); break;
               case K_SMTPS: session(smtpSession, c, peer, (int)SM_SMTPS); break;
               case K_POP3:  session(pop3Session, c, peer, false); break;
               case K_POP3S: session(pop3Session, c, peer, true); break;
               case K_IMAP:  session(imap_session, c, peer, false); break;
               case K_IMAPS: session(imap_session, c, peer, true); break;
               case K_JMAP:  session(jmap_session, c, peer, false); break;
               case K_JMAPS: session(jmap_session, c, peer, true); break;
            }
         }
      tick();
      ports();
   }
   for(auto& x : ls) CLOSESOCK((int)x.s);
   return true;
}

std::string
mail_unb64(const std::string& s)
{
   return unb64(s);
}

bool
mail_tls_ready()
{
   return tlsReady();
}

/* AUTHENTICATE for IMAP (continuations are "+ ") */
std::string
mail_authenticate_imap(NetConn& c, const std::string& mech, const std::string& initial)
{
   return authenticate(c, mech + (initial.empty() ? "" : " " + initial), false);
}
