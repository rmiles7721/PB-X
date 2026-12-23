/*
 * pbx_emailval.cpp - PB-X: e-mail validation (Mystic -V), menu function 84
 *
 *   84 [level]   asks for the caller's e-mail address (their saved one is the
 *                default), mails them a code through pbxmail (the email area,
 *                PBX.INI [Email]), and asks for it (3 tries).  Right: the
 *                address is marked validated (DATA\USERX\<n>.INI Email /
 *                EmailValidated) and, with a level in the data, a caller
 *                below that level is raised to it (Mystic "-V 25").
 * Prompts 474-481 (Mystic 547-552 and two of PB-X's own).
 */
#include "proboard.hpp"
#include "pbx_platform.h"
#include "pbx_msgc.hpp"
#include "pbx_settings.hpp"
#include "msgbase.hpp"
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>

std::string pbx_userx_get(const std::string& key, const std::string& def);
void pbx_userx_set(const std::string& key, const std::string& value);

static std::string
trimS(std::string s)
{
   while(!s.empty() && s.back() == ' ') s.pop_back();
   size_t i = s.find_first_not_of(' ');
   return i == std::string::npos ? "" : s.substr(i);
}

static bool
good_address(const std::string& a)
{
   size_t at = a.find('@');
   if(at == std::string::npos || at == 0 || a.find('@', at + 1) != std::string::npos) return false;
   if(a.find(' ') != std::string::npos) return false;
   size_t dot = a.find('.', at);
   return dot != std::string::npos && dot > at + 1 && dot + 1 < a.size();
}

bool
pbx_email_validated()
{
   std::string a = pbx_userx_get("Email", ""), v = pbx_userx_get("EmailValidated", "");
   return !a.empty() && !strcasecmp(a.c_str(), v.c_str());
}

/* the code goes out as a private message in the email area (pbxmail sends it) */
static bool
queue_code(const std::string& to, const std::string& code)
{
   PbxSettings st;
   st.load(syspath);
   int area = atoi(st.get("Email", "MailArea", "0").c_str());
   if(area <= 0 || st.get("Email", "Domain").empty()) return false;
   Message msg;
   if(!msg.setArea(area)) return false;
   snprintf(msg.from, sizeof msg.from, "%s", cfg.sysopname);
   snprintf(msg.to, sizeof msg.to, "%s", to.c_str());
   snprintf(msg.subj, sizeof msg.subj, "%s", "Your e-mail validation code");
   msg.attr = MSGATTR_PRIVATE;
   FILE *f = fopen("MSGTMP", "wb");
   if(!f) return false;
   fprintf(f, "Hello %s,\r\n\r\nYour e-mail validation code for %s is:\r\n\r\n    %s\r\n\r\n"
              "Type it in on the BBS to validate this address.\r\n", user.name, cfg.bbsname, code.c_str());
   fclose(f);
   pbx_msg_add_kludges.push_back("TO-ADDR: " + to);
   msg.postDate.today();
   msg.postTime.now();
   long n = msg.add();
   unlink("MSGTMP");
   if(n < 1) return false;
   msg.msgBase()->close();               /* written out now, so pbxmail sees it */
   /* tell pbxmail to send now rather than at its next queue run */
   const char *dd = pbx_data_dir();
   std::string sem;
   if(dd) sem = std::string(dd) + "MAIL";
   else { char host[1024]; pbx_host_path(FileName(syspath, "MAIL"), host, sizeof host); sem = host; }
#ifdef _WIN32
   sem += "\\SENDNOW.SEM";
#else
   sem += "/SENDNOW.SEM";
#endif
   if(FILE *s = fopen(sem.c_str(), "wb")) fclose(s);
   return true;
}

void
pbx_validate_email(char *data)
{
   int level = data ? atoi(data) : 0;
   std::string cur = pbx_userx_get("Email", "");
   if(pbx_email_validated())
   {
      if(level > 0 && user.level < level) user.level = uint16_t(level);
      pbx_mc_info({ cur });
      io << S_EV_ALREADY;
      return;
   }
   std::string addr = trimS(pbx_mc_ask(S_EV_ASK_EMAIL, 60, cur.c_str()));
   if(addr.empty()) return;
   if(!good_address(addr)) { io << S_MB_BAD_ADDRESS; return; }
   pbx_userx_set("Email", addr);

   std::random_device rd;
   char code[8];
   snprintf(code, sizeof code, "%06u", unsigned(rd() % 1000000u));
   pbx_mc_info({ addr });
   io << S_EV_SENDING;
   if(!queue_code(addr, code)) { io << S_EV_SEND_FAILED; LOG(1, "E-mail validation: can't send to %s", addr.c_str()); return; }
   io << S_EV_SENT;
   LOG(1, "E-mail validation code sent to %s", addr.c_str());
   for(int tries = 0; tries < 3; tries++)
   {
      std::string in = trimS(pbx_mc_ask(S_EV_ASK_CODE, 10, ""));
      if(in.empty()) break;
      if(in == code)
      {
         pbx_userx_set("EmailValidated", addr);
         if(level > 0 && user.level < level) { user.level = uint16_t(level); LOG(1, "E-mail validated: level raised to %d", level); }
         else LOG(1, "E-mail validated");
         io << S_EV_OK;
         return;
      }
   }
   LOG(1, "E-mail validation failed");
   io << S_EV_FAILED;
}
