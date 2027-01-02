/*
 * pbxmail.cpp - PB-X's mail server (as Synchronet's mail server does it):
 * every BBS user (level MinLevel and up) is <name>@<Domain>; mail for them
 * goes into the email message area; they read it on the BBS or with a mail
 * program (POP3); mail written on the BBS to Internet addresses goes out
 * through the relay.
 *
 *   pbxmail [-D<dir>] server     SMTP + POP3, the send queue (run from pbxd [Services])
 *   pbxmail [-D<dir>] send       send the queue once
 *   pbxmail [-D<dir>] users      list the users' addresses
 *   pbxmail [-D<dir>] notices    email callers about echomail for them, once (echonotice.cpp)
 *   pbxmail [-D<dir>] held       mail kept for users without a verified address
 *   pbxmail [-D<dir>] checkmx <domain>   what direct delivery would do (MX, DANE, MTA-STS)
 *   pbxmail [-D<dir>] dkimkey | dkimcheck   the DKIM key and its DNS record (dkim.cpp)
 *
 * Settings: PBX.INI [Email]; see docs/EMAIL.md.  GPLv3, part of PB-X.
 */
#include "pbx_dbglog.hpp"
#include "pbx_reload.hpp"
#include "pbx_watch.hpp"
#include "pbx_dbglog.hpp"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <ctime>
#include <string>
#include <unistd.h>
#include "mailcore.hpp"
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"

extern std::atomic<bool> g_mailStop;
extern std::atomic<bool> g_kickQueue;
bool mail_serve(const std::function<void()>& tick);
int  mail_fetch();                        /* imap.cpp */
void mail_purge_attachments();            /* imap.cpp */
int  forward_scan();                      /* forward.cpp */
int  echo_notices(bool now);               /* echonotice.cpp */
bool forward_is_reply_address(const std::string& addr);
bool forward_handle_reply(const std::vector<std::string>& lines, const std::string& rcpt);

#ifdef _WIN32
static const char SEP = '\\';
#else
static const char SEP = '/';
#endif

class QuietConsole : public PbxConsole
{
public:
   void out(const std::string&) override {}
   void log(int, const char *) override {}
};

static void
onSignal(int)
{
   g_mailStop = true;
}

static int
run(int argc, char **argv)
{
   pbx_log_args(argc, argv);                          /* PB-X: --log=<level> */
   std::string sysDir, sysDos, command;
   for(int i = 1; i < argc; i++)
   {
      std::string a = argv[i];
      if(a.size() > 2 && (a[0] == '-' || a[0] == '/') && toupper((unsigned char)a[1]) == 'D') sysDir = a.substr(2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'S') sysDos = a.substr(2);
      else if(a == "-h" || a == "-?" || a == "/?")
      {
         printf("pbxmail - PB-X mail server\nusage: pbxmail [-D<dir>] server | send | fetch | forward | notices | purge | users | held | checkmx <domain> | dkimkey | dkimcheck\n"
                "settings: PBX.INI [Email]; see docs/EMAIL.md\n");
         return 0;
      }
      else if(command.empty()) command = a;
   }
   if(command.empty()) command = "server";
   if(sysDir.empty()) { char cwd[1024]; if(getcwd(cwd, sizeof cwd)) sysDir = cwd; }
   if(!sysDir.empty() && sysDir.back() != '/' && sysDir.back() != '\\') sysDir += SEP;
   if(chdir(sysDir.c_str()) != 0) { fprintf(stderr, "pbxmail: can't change to %s\n", sysDir.c_str()); return 2; }
#ifdef _WIN32
   if(sysDos.empty()) sysDos = sysDir;
#else
   if(sysDos.empty()) { sysDos = "C:\\PB\\"; pbx_map_dir("C:\\PB", sysDir.c_str()); }
#endif
   if(sysDos.back() != '\\') sysDos += '\\';
   pbx_set_data_dir(sysDos.c_str());
   auto hostOf = [](const std::string& p) {
      char h[1024];
      pbx_host_path(p.c_str(), h, sizeof h);
#ifndef _WIN32
      pbx_resolve_case(h, sizeof h);
#endif
      return std::string(h);
   };
   PbxWatch watch;                                    /* before they are read */
   watch.add(hostOf(sysDos + "CONFIG.PRO"));
   PbxSettings st;
   st.load(sysDos.c_str());
   watch.add(st.path);
   st.load(sysDos.c_str());
   pbx_dbg_init(sysDos.c_str(), "PBXMAIL");
   pbx_logf(PBXL_NORMAL, "pbxmail start: system %s, command \"%s\"", sysDir.c_str(), command.c_str());
   std::string data = pbx_data_dir() ? pbx_data_dir() : sysDir;
   if(data.back() != '/' && data.back() != '\\') data += SEP;
   std::string err;
   strcpy(syspath, sysDos.c_str());
   {
      MailCfg *m = new MailCfg;
      if(!m->load(st, data, err)) { fprintf(stderr, "pbxmail: %s\n", err.c_str()); return 2; }
      g_mailCfg = m;
   }

   static QuietConsole console;
   pbx_session_console = &console;
   strcpy(syspath, sysDos.c_str());
   readconfig();
   pbx_own_msgtmp();
   pbx_session_start(sysDos.c_str());
   pbx_set_old_user_dir(cfg.msgpath);
   User::setDir(cfg.msgpath);                     /* (was syspath: no user was ever found on a board with a message folder) */

   if(command == "users")
   {
      long n = User::numUsers();
      User u;
      for(long r = 0; r < n; r++)
      {
         if(!u.read(r) || (u.uFlags & UFLAG_DELETED) || !u.name[0]) continue;
         MailIdentity id;
         std::string why;
         bool ok = mail_identity(u.name, id, why);
         const bool verified = mail_internet_ok(u.name, why);
         printf("%-36s %s%s%s\n", u.name, ok ? id.addr.c_str() : u.alias[0] ? "(the handle can't be an address, or another caller has it: no Internet mail out)" : "(no handle: no Internet mail out)",
                u.level < g_mail().minLevel ? "  (level too low: no mail)" : "",
                verified ? "" : "  (address not verified: no Internet mail)");
      }
      return 0;
   }
   if(command == "checkmx")
   {
      std::string dom;
      for(int i = 1; i < argc; i++) { std::string a = argv[i]; if(a != "checkmx" && a[0] != '-') dom = a; }
      if(dom.empty()) { fprintf(stderr, "usage: pbxmail checkmx <domain or address>\n"); return 2; }
      return direct_check(dom);
   }
   if(command == "dkimkey") return dkim_make_key();
   if(command == "dkimcheck") return dkim_check();
   if(command == "send") { int n = mail_send_queue(); mail_log("%d message(s) sent", n); return 0; }
   if(command == "held") { int n = mail_release_held(true); mail_log("%d kept message(s) delivered", n); return 0; }
   if(command == "purge") { mail_purge_attachments(); return 0; }
   if(command == "forward") { int n = forward_scan(); mail_log("%d message(s) forwarded", n); return 0; }
   if(command == "notices") { int n = echo_notices(true); mail_log("%d notice(s) sent", n); return 0; }
   if(command == "fetch") { int n = mail_fetch(); mail_log("%d message(s) fetched", n); return n < 0 ? 1 : 0; }
   if(command != "server") { fprintf(stderr, "pbxmail: unknown command %s\n", command.c_str()); return 2; }

   signal(SIGINT, onSignal);
   signal(SIGTERM, onSignal);
   std::string stop = g_mail().workDir + SEP + "PBXMAIL.STOP";
   remove(stop.c_str());
   mail_log("PB-X pbxmail: %s, mail area %d", g_mail().domain.c_str(), g_mail().mailArea);
   time_t lastQueue = 0, lastFetch = 0, lastPurge = 0, lastForward = 0, lastNotice = 0;
   bool ok = mail_serve([&]
   {
      time_t now = time(NULL);
      if(const unsigned w = watch.poll())             /* pbxcfg has saved others (docs/SETTINGS.md) */
      {
         std::lock_guard<std::mutex> l(g_pbLock);
         if(w & 1) pbx_reload_config();
         PbxSettings fresh;
         MailCfg *m = new MailCfg;
         std::string why = "PBX.INI can't be read";
         if(fresh.load(sysDos.c_str()) && m->load(fresh, data, why) && m->portsOk(why))
         {
            pbx_log_reload(sysDos.c_str());
            g_mailCfg = m;
            direct_new_settings();
            mail_log("new settings: %s, mail area %d", m->domain.c_str(), m->mailArea);
         }
         else { delete m; mail_log("!the new settings can't be used (%s), the ones from before stay", why.c_str()); }
         for(int i = 0; i < 2; i++) if(w & (1u << i)) watch.still(i);     /* written again meanwhile: once more */
      }
      std::string sendNow = g_mail().workDir + SEP + "SENDNOW.SEM";       /* the BBS queued something urgent (a validation code) */
      if(access(sendNow.c_str(), 0) == 0) { remove(sendNow.c_str()); g_kickQueue = true; }
      if(g_kickQueue || now - lastQueue >= g_mail().retryMinutes * 60L || lastQueue == 0)
      {
         g_kickQueue = false;
         lastQueue = now;
         mail_send_queue();
      }
      if(!g_mail().imapHost.empty() && now - lastFetch >= g_mail().imapPoll) { lastFetch = now; mail_fetch(); }
      if(now - lastPurge >= 3600) { lastPurge = now; mail_purge_attachments(); direct_check_ca(); }
      if(now - lastForward >= 10) { lastForward = now; mail_release_held(); forward_scan(); }
      if(now - lastNotice >= 60 || now < lastNotice) { lastNotice = now; echo_notices(false); }
      if(access(stop.c_str(), 0) == 0) { remove(stop.c_str()); g_mailStop = true; }
   });
   mail_log("pbxmail stopped");
   return ok ? 0 : 1;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxmail", run, argc, argv); }
