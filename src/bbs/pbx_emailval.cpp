/*
 * pbx_emailval.cpp - PB-X: e-mail validation (Mystic -V), menu function 84
 *
 *   84 [level]   asks for the caller's e-mail address (their saved one is the
 *                default), mails them a code through pbxmail (the email area,
 *                PBX.INI [Email]), and asks for it (3 tries).  Right: the
 *                address is marked validated (DATA\USERX\<n>.INI Email /
 *                EmailValidated) and, with a level in the data, a caller
 *                below that level is raised to it (Mystic "-V 25").  Without a
 *                level: PBX.INI [Email] VerifiedLevel.
 * Prompts 474-481 (Mystic 547-552 and two of PB-X's own).
 */
#include "proboard.hpp"
#include "pbx_valtpl.hpp"
#include "pbx_prompt.hpp"
#include "pbx_platform.h"
#include "pbx_msgc.hpp"
#include "pbx_settings.hpp"
#include "pbx_socialflag.hpp"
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

bool
pbx_good_address(const std::string& a)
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
   return user.email[0] && (user.pbxFlags & PBXU_VERIFIED);
}

/* the address was checked: the record's mark and the flag menus can ask for
   (PBX.INI [Login] VerifiedFlag, V) */
static void
set_verified(User& u, bool on)
{
   PbxSettings st;
   st.load(syspath);
   pbx_mark_verified(st, u, on);
}

/* the address and its mark are written now, not when the call ends: pbxmail goes by them.
   An address this call didn't set is never written over the one in the record: the record's
   counts (it was changed on the web page meanwhile, or this copy lost it) */
static void
save_address()
{
   User u;
   if(user_recnr < 0 || !u.read(user_recnr) || stricmp(u.name, user.name)) return;
   if(!(user.pbxDirty & 2) && stricmp(u.email, user.email))
   {
      user.setEmail(u.email);
      set_verified(user, u.email[0] && (u.pbxFlags & PBXU_VERIFIED));
   }
   u.setEmail(user.email);
   u.setPbxFlag(PBXU_VERIFIED, (user.pbxFlags & PBXU_VERIFIED) != 0);
   u.setPbxFlag(PBXU_SOCIALASKED, (user.pbxFlags & PBXU_SOCIALASKED) != 0);
   u.aFlags = user.aFlags;
   u.level = user.level;
   if(u.write(FALSE)) user.pbxDirty &= uint8_t(~2);
   updatemenu = TRUE;                                 /* the menu he is in has other items now */
}

/* before 12-24 the address was in DATA\USERX\<n>.INI: into the user's record */
void
pbx_email_from_userx()
{
   if(user.email[0]) return;
   std::string a = pbx_userx_get("Email", ""), v = pbx_userx_get("EmailValidated", "");
   if(a.empty()) return;
   user.setEmail(a.c_str());
   if(!strcasecmp(a.c_str(), v.c_str())) set_verified(user, true);
}
void
pbx_set_email(const std::string& a)
{
   if(!strcasecmp(a.c_str(), user.email)) return;
   user.setEmail(a.c_str());
   set_verified(user, false);
   save_address();
}

/* before a question for the address: whose mail to let through.  All our mail comes from that domain
   (the codes from postmaster@, callers' mail from their own address) */
void
pbx_whitelist_hint()
{
   PbxSettings st;
   st.load(syspath);
   const std::string domain = trimS(st.get("Email", "Domain"));
   if(domain.empty() || atoi(st.get("Email", "MailArea", "0").c_str()) <= 0) return;
   pbx_mc_info({ domain });
   io << S_EV_WHITELIST;
}

/* the code goes out as a private message in the email area (pbxmail sends it) */
static bool
queue_code(const std::string& to, const std::string& code, const char *subject, const char *body)
{
   PbxSettings st;
   st.load(syspath);
   int area = atoi(st.get("Email", "MailArea", "0").c_str());
   if(area <= 0 || st.get("Email", "Domain").empty()) return false;
   Message msg;
   if(!msg.setArea(area)) return false;
   snprintf(msg.from, sizeof msg.from, "%s", cfg.sysopname);
   snprintf(msg.to, sizeof msg.to, "%s", to.c_str());
   snprintf(msg.subj, sizeof msg.subj, "%s", subject);
   msg.attr = MSGATTR_PRIVATE;
   FILE *f = fopen("MSGTMP", "wb");
   if(!f) return false;
   fputs(pbx_fill(body, { user.name, cfg.bbsname, code }).c_str(), f);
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

/* the caller confirmed the address: the template for it (pbxcfg, Validate
   Template Editor, "Email confirmed"), else the level of the menu function.
   A caller who has a higher level already keeps what he has. */
static void
validated(int level)
{
   File f;
   pbx_valtpl t;
   bool have = false;
   if(f.open(FileName(syspath, "TEMPLATE.PB")))
   {
      while(!have && f.read(&t, sizeof t) == int(sizeof t)) have = t.desc[0] && !t.deleted && t.onEmail == 1;
      f.close();
   }
   int to = have && t.secLevel ? t.secLevel : level;
   if(to <= 0 || user.level >= to) return;
   if(have)
   {
      t.secLevel = uint16_t(to);
      pbx_valtpl_apply(user, t);
      if(t.comment[0]) { t.comment[sizeof t.comment - 1] = 0; snprintf(user.comment, sizeof user.comment, "%s", t.comment); }
      if(t.subscribe)
      {
         Date d(TODAY);
         d += t.subscribe;
         user.expDate = d;
      }
      t.desc[sizeof t.desc - 1] = 0;
      LOG(1, "E-mail validated: template \"%s\", level %d", t.desc, to);
   }
   else
   {
      user.level = uint16_t(to);
      LOG(1, "E-mail validated: level raised to %d", to);
   }
}

/* ------------------------------------------- social media (pbx_socialflag.hpp) */
static bool
social_question(const PbxSettings& st)
{
   io << S_SOCIAL_WHY << S_SOCIAL_ASK;
   const bool on = io.ask(0);                         /* a hang-up ends the call here: asked again next time */
   pbx_set_social(st, user, on);
   save_address();
   LOG(1, "Social media: %s", on ? "yes" : "no");
   io << (on ? S_SOCIAL_YES : S_SOCIAL_NO);
   return on;
}

/* once, as soon as the address is verified; at the login for who was already */
void
pbx_social_first()
{
   PbxSettings st;
   st.load(syspath);
   if(user_recnr < 0 || (user.uFlags & UFLAG_GUEST) || !pbx_email_validated()) return;
   if(!user.aFlags.getflag(pbx_verified_flag(st))) { user.aFlags.setflag(pbx_verified_flag(st)); save_address(); }     /* another letter since */
   if(!pbx_social_asks(st) || (user.pbxFlags & PBXU_SOCIALASKED) || pbx_has_social(st, user.aFlags)) return;
   if(!pbx_social_flag(st)) { LOG(1, "PBX.INI [Login] SocialFlag is the same letter as VerifiedFlag: nobody is asked"); return; }
   social_question(st);
}

/* menu function 94 "social [on | off]" */
void
pbx_social_setting(const std::string& arg)
{
   PbxSettings st;
   st.load(syspath);
   if(user.uFlags & UFLAG_GUEST) return;
   const bool has = pbx_has_social(st, user.aFlags), on = arg.empty() ? !has : !stricmp(arg.c_str(), "on") || !stricmp(arg.c_str(), "yes") || arg == "1";
   if(on && !has)
   {
      if(!pbx_social_flag(st)) { LOG(1, "PBX.INI [Login] SocialFlag is the same letter as VerifiedFlag: it can't be switched on"); return; }
      if(!pbx_email_validated())
      {
         io << S_SOCIAL_VERIFY << S_MB_VERIFY_ASK;
         if(!io.ask(1)) return;
         const bool asks = pbx_social_asks(st);
         pbx_validate_email(nullptr);                 /* asks about social media itself when it may */
         if(asks || !pbx_email_validated()) return;
      }
      social_question(st);
      return;
   }
   pbx_set_social(st, user, on);
   save_address();
   std::string onoff = S_SETTING_ONOFF;
   const size_t c = onoff.find(',');
   if(c != std::string::npos) onoff = on ? onoff.substr(0, c) : onoff.substr(c + 1);
   pbx_say((char *)S_SETTING_CHANGED, { (char *)S_SOCIAL_NAME, onoff });
   LOG(2, "Social media: %s", on ? "On" : "Off");
}

void
pbx_validate_email(char *data)
{
   int level = data ? atoi(data) : 0;
   PbxSettings st;
   st.load(syspath);
   if(level <= 0) level = atoi(st.get("Email", "VerifiedLevel", "0").c_str());
   std::string cur = user.email;
   if(pbx_email_validated())
   {
      validated(level);
      save_address();
      pbx_mc_info({ cur });
      io << S_EV_ALREADY;
      return;
   }
   pbx_whitelist_hint();
   std::string addr = trimS(pbx_mc_ask(S_EV_ASK_EMAIL, 60, cur.c_str()));
   if(addr.empty()) return;
   if(!pbx_good_address(addr)) { io << S_MB_BAD_ADDRESS; return; }
   if(!pbx_internet_address(addr)) { io << S_EV_OWN_ADDRESS; return; }      /* the code would come to the mailbox here */
   pbx_set_email(addr);

   std::random_device rd;
   char code[8];
   snprintf(code, sizeof code, "%06u", unsigned(rd() % 1000000u));
   pbx_mc_info({ addr });
   io << S_EV_SENDING;
   if(!queue_code(addr, code, S_EV_SUBJECT, S_EV_BODY)) { io << S_EV_SEND_FAILED; LOG(1, "E-mail validation: can't send to %s", addr.c_str()); return; }
   io << S_EV_SENT;
   LOG(1, "E-mail validation code sent to %s", addr.c_str());
   for(int tries = 0; tries < 3; tries++)
   {
      std::string in = trimS(pbx_mc_ask(S_EV_ASK_CODE, 10, ""));
      if(in.empty()) break;
      if(in == code)
      {
         set_verified(user, true);
         LOG(1, "E-mail validated");
         validated(level);
         save_address();
         io << S_EV_OK;
         pbx_social_first();
         return;
      }
   }
   LOG(1, "E-mail validation failed");
   io << S_EV_FAILED;
}

/* ------------------------------------------------- wrong passwords (12-24) */

static bool
sysop_account()
{
   return !stricmp(user.name, cfg.sysopname) || (user.alias[0] && !stricmp(user.alias, cfg.sysopname));
}

/* ------------------------------------------- Internet email, for whom */
bool
pbx_internet_mail_ok()
{
   PbxSettings st;
   st.load(syspath);
   std::string v = st.get("Email", "VerifiedOnly", "Yes");
   return (!v.empty() && !strchr("YyTt1", v[0])) || sysop_account() || pbx_email_validated();
}

bool
pbx_internet_mail_ask()
{
   if(pbx_internet_mail_ok()) return true;
   LOG(1, "Internet email refused: the address isn't verified");
   io << S_MB_NOT_VERIFIED << S_MB_VERIFY_ASK;
   if(!io.ask(1)) return false;
   pbx_validate_email(nullptr);
   return pbx_internet_mail_ok();
}

bool
pbx_internet_address(const std::string& to)
{
   size_t at = to.rfind('@');
   if(at == std::string::npos) return false;
   PbxSettings st;
   st.load(syspath);
   return stricmp(trimS(to.substr(at + 1)).c_str(), trimS(st.get("Email", "Domain")).c_str()) != 0;
}

static int
lock_after()
{
   PbxSettings st;
   st.load(syspath);
   int n = atoi(st.get("Login", "LockAfter", "5").c_str());
   return n < 0 ? 0 : n > 250 ? 250 : n;
}

/* a change to the caller's record before the password was right: nothing else
   of this call (theme, terminal) may be saved with it */
static void
save_only(int failed, bool lock, const char *newpw)
{
   User u;
   if(user_recnr < 0 || !u.read(user_recnr)) return;
   u.setFailedLogins(failed);
   if(lock) u.setPbxFlag(PBXU_LOCKED, true);
   if(newpw) { u.setPassword(newpw); user.setPassword(newpw); }
   u.write(FALSE);
   user.setFailedLogins(failed);
   if(lock) user.setPbxFlag(PBXU_LOCKED, true);
}

bool
pbx_account_locked()
{
   if(!(user.pbxFlags & PBXU_LOCKED) || sysop_account()) return false;
   LOG("Account is locked: %s", user.name);
   pbx_say(S_LOGIN_LOCKED, {});
   io.flush();
   sleep(2);
   return true;
}

/* a code to the verified address, then a new password; true = it is set */
static bool
password_reset()
{
   std::random_device rd;
   char code[8];
   snprintf(code, sizeof code, "%06u", unsigned(rd() % 1000000u));
   std::string a = user.email, shown = a;
   size_t at = shown.find('@');
   for(size_t i = 1; i < shown.size() && i < at; i++) shown[i] = '*';
   if(!queue_code(a, code, S_RESET_SUBJECT, S_RESET_BODY)) { LOG(1, "Password reset: can't send the code"); pbx_say(S_RESET_FAILED, {}); return false; }
   LOG("Password reset code sent for %s", user.name);
   pbx_say(S_RESET_SENT, { shown });
   bool ok = false;
   for(int t = 0; t < 3 && !ok; t++)
   {
      std::string in = trimS(pbx_mc_ask(S_RESET_ASK_CODE, 10, ""));
      if(in.empty()) break;
      ok = in == code;
   }
   for(int t = 0; ok && t < 5; t++)
   {
      char p1[16] = "", p2[16] = "";
      pbx_say(S_RESET_ASK_NEW, { std::to_string(int(cfg.min_passlength)) });
      io.read(p1, 15, READMODE_PWD);
      if(!p1[0]) break;
      pbx_say(S_RESET_ASK_AGAIN, {});
      io.read(p2, 15, READMODE_PWD);
      if(strlen(p1) < cfg.min_passlength || strcmpl(p1, p2)) { pbx_say(S_RESET_DIFFERENT, {}); continue; }
      save_only(0, false, p1);
      pbx_typed_password = p1;
      LOG("New password set with the code from the email: %s", user.name);
      pbx_say(S_RESET_OK, {});
      return true;
   }
   LOG("Password reset not finished: %s", user.name);
   pbx_say(S_RESET_FAILED, {});
   return false;
}

/* one more wrong password for this account: how many now.  At LockAfter it is
   locked and the sysop gets a message (never the sysop's own); 0 = not counted */
int
pbx_count_wrong_password()
{
   int max = lock_after();
   if(max == 0 || (user.uFlags & UFLAG_GUEST) || sysop_account()) return 0;
   int n = user.failedLogins + 1;
   save_only(n, n >= max, nullptr);
   if(n >= max)
   {
      LOG("Account locked after %d wrong passwords: %s", n, user.name);
      write_msgtmp((char *)pbx_fill(S_LOCK_TO_SYSOP, { user.name, std::to_string(n) }).c_str());
      post_message((char *)S_SEC_FROM, cfg.sysopname, (char *)S_SEC_SUBJECT, cfg.securityboard, TRUE);
   }
   return n;
}

/* 0 = ask again, 1 = locked: the call ends, 2 = a new password was set: logged in */
int
pbx_wrong_password()
{
   int max = lock_after();
   if(max == 0 || (user.uFlags & UFLAG_GUEST) || sysop_account()) return 0;
   int n = pbx_count_wrong_password();
   if(n >= max)
   {
      pbx_say(S_LOGIN_LOCKED, {});
      io.flush();
      sleep(2);
      return 1;
   }
   if(n < 2) return 0;
   pbx_say(S_LOGIN_TRIES, { std::to_string(max - n), max - n == 1 ? S_LOGIN_TRY : S_LOGIN_TRYS });
   if(!user.email[0]) pbx_email_from_userx();
   if(pbx_email_validated())
   {
      pbx_say(S_LOGIN_RESET_ASK, {});
      if(io.ask(0) && password_reset()) return 2;
   }
   return 0;
}

void
pbx_right_password()
{
   if(user.failedLogins) save_only(0, false, nullptr);
   pbx_email_from_userx();
}
