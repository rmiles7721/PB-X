/*
 * pbx_callerset.cpp - PB-X: what a caller can switch on and off (menu
 * function 94, Mystic's GE 17, 18, 20, 21, 27, 28, 29 and the auto-signature)
 *
 *   94 <setting>            the other way round
 *   94 <setting> on | off
 *   94 autosig edit | view
 *
 *   quote      quote window in the editor          (off: line numbers are asked)
 *   reader     lightbar message reader             (off: the text goes by, page by page)
 *   msgindex   reading starts at the message list  (off: at the first message)
 *   mailindex  the mailbox starts at its list      (off: at the first new mail)
 *   filelist   lightbar file list                  (off: ProBoard's own)
 *   nodechat   full screen chat between nodes      (off: line by line)
 *   available  others may chat and send node messages
 *   autosig    the signature goes under new messages
 *   qwke       QWKE packets (function 98)
 *   social     may use social media: the access flag of pbx_socialflag.hpp, not kept in USERX
 *   echomail   email about echomail to the caller: off, now (immediately) or daily
 *   bluesky    logon and logoff may be posted by the board's Bluesky account
 *   hd         HD pictures over the menus (pbx_hd.cpp); only for terminals that can show them
 *
 * Kept in DATA\USERX\<n>.INI; callers who never changed one get [Callers] in
 * PBX.INI (pbxcfg, PB-X Settings, Login).  Signatures: DATA\USERX\<n>.SIG.
 */
#define Use_MsgBase
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include <ctime>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_msgc.hpp"
#include "pbx_callerset.hpp"
#include "pbx_hd.hpp"

std::string pbx_userx_get(const std::string& key, const std::string& def);
std::string pbx_userx_get_of(long record, const std::string& key, const std::string& def);
void pbx_userx_set(const std::string& key, const std::string& value);

static const struct { const char *arg, *key, *def; } sets[] = {
   { "quote",     "QuoteWindow",    "On"  },
   { "reader",    "LightbarReader", "On"  },
   { "msgindex",  "MessageList",    "On"  },
   { "mailindex", "MailList",       "On"  },
   { "filelist",  "LightbarFiles",  "Off" },
   { "nodechat",  "FullScreenChat", "Off" },
   { "available", "Available",      "On"  },
   { "autosig",   "AutoSignature",  "Off" },
   { "qwke",      "QWKE",           "Off" },
   { "bluesky",   "Bluesky",        "Off" },
   { "hd",        "HDMenus",        "On"  },
};
static const int NSETS = int(sizeof sets / sizeof sets[0]);

static bool
is_on(const std::string& v) { return !stricmp(v.c_str(), "On") || !stricmp(v.c_str(), "Yes"); }

static std::string
new_default(int i)
{
   PbxSettings st;
   st.load(syspath);
   std::string d = st.get("Callers", sets[i].key, sets[i].def);
   return d.empty() ? sets[i].def : d;
}

bool
pbx_caller_set(int which)
{
   if(which < 0 || which >= NSETS) return false;
   std::string v = pbx_userx_get(sets[which].key, "");
   return is_on(v.empty() ? new_default(which) : v);
}

/* the caller called name may be disturbed (the sysop always gets through) */
bool
pbx_user_available(const char *name)
{
   if(pbx_sees_invisible()) return true;
   User u;
   if(!u.search((char *)name)) return true;
   std::string v = pbx_userx_get_of(u.record, sets[PBX_SET_AVAILABLE].key, "");
   return is_on(v.empty() ? new_default(PBX_SET_AVAILABLE) : v);
}

/* word n of a comma separated prompt */
static std::string
word_of(const char *list, int n)
{
   std::string s = list;
   size_t a = 0;
   for(int i = 0; i < n; i++) { a = s.find(',', a); if(a == std::string::npos) return ""; a++; }
   size_t b = s.find(',', a);
   return s.substr(a, b == std::string::npos ? b : b - a);
}
static std::string on_off(bool on) { return word_of(S_SETTING_ONOFF, on ? 0 : 1); }
const char *pbx_caller_set_name(int which) { return which >= 0 && which < NSETS ? sets[which].arg : nullptr; }
void pbx_caller_set_to(int which, bool on) { if(which >= 0 && which < NSETS) pbx_userx_set(sets[which].key, on ? "On" : "Off"); }
std::string pbx_caller_set_text(int which) { return pbx_caller_set(which) ? "On" : "Off"; }

/* ------------------------------------------------------- the signature */
static std::string
sig_file()
{
   const char *dd = pbx_data_dir();
   std::string d;
   if(dd) d = std::string(dd) + "USERX";
   else { char host[1024]; pbx_host_path(FileName(syspath, "USERX"), host, sizeof host); d = host; }
   pbx_mkdir(d.c_str());
#ifdef _WIN32
   d += "\\";
#else
   d += "/";
#endif
   return d + std::to_string(user_recnr + 1) + ".SIG";
}

static std::vector<std::string>
read_text(const std::string& fn, size_t max)
{
   std::vector<std::string> v;
   FILE *f = fopen(fn.c_str(), "rb");
   if(!f) return v;
   char b[512];
   while(v.size() < max && fgets(b, sizeof b, f))
   {
      std::string l = b;
      while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      v.push_back(l);
   }
   fclose(f);
   while(!v.empty() && v.back().empty()) v.pop_back();
   return v;
}

static size_t
sig_lines()
{
   PbxSettings st;
   st.load(syspath);
   int n = atoi(st.get("Callers", "SignatureLines", "5").c_str());
   return size_t(n < 1 ? 5 : n > 20 ? 20 : n);
}

std::vector<std::string> pbx_signature(size_t *most) { if(most) *most = sig_lines(); return read_text(sig_file(), sig_lines()); }
bool
pbx_set_signature(const std::vector<std::string>& v)
{
   FILE *f = fopen(sig_file().c_str(), "wb");
   if(!f) return false;
   for(size_t i = 0; i < v.size() && i < sig_lines(); i++) fprintf(f, "%.79s\r\n", v[i].c_str());
   return fclose(f) == 0;
}

/* does the area go to the fediverse: [Fediverse] Follow = <area> <name@host> post, or bridge (fedi_config reads it too).
   Also while Enabled is No: what is written now can go out once it is on */
static bool
goes_to_fediverse(int area)
{
   PbxSettings st;
   st.load(syspath);
   for(const std::string& l : st.getAll("Fediverse", "Follow"))
   {
      int n = 0;
      char word[16] = "";
      if(sscanf(l.c_str(), "%d %*s %15s", &n, word) == 2 && n == area && (!stricmp(word, "post") || !stricmp(word, "bridge"))) return true;
   }
   return false;
}

/* under a new message, above the tagline.  Signatures can have real names in them: not on the public internet */
void
pbx_add_signature(const char *msgtmp, int area)
{
   if(!pbx_caller_set(PBX_SET_AUTOSIG) || goes_to_fediverse(area)) return;
   std::vector<std::string> v = read_text(sig_file(), sig_lines());
   if(v.empty()) return;
   if(FILE *f = fopen(msgtmp, "ab"))
   {
      fprintf(f, "\r\n");
      for(auto& l : v) fprintf(f, "%s\r\n", l.c_str());
      fclose(f);
   }
}

static void
sig_view()
{
   std::vector<std::string> v = read_text(sig_file(), sig_lines());
   if(v.empty()) { io << S_SIG_NONE; return; }
   pbx_say((char *)S_SIG_VIEW, { on_off(pbx_caller_set(PBX_SET_AUTOSIG)) });
   for(auto& l : v) { pbx_mc_raw(l); io << "\r\n"; }
   io << "\r\n" << S_PRESS_ENTER_TO_CONTINUE;
}

static void
sig_edit()
{
   std::vector<std::string> v = read_text(sig_file(), sig_lines());
   unlink("MSGTMP");
   if(FILE *f = fopen("MSGTMP", "wb")) { for(auto& l : v) fprintf(f, "%s\r\n", l.c_str()); fclose(f); }
   std::string subj = (char *)S_SIG_SUBJECT;
   if(pbx_mystic_editor(user.name, subj, {}, "", "", true))
   {
      v = read_text("MSGTMP", sig_lines());
      if(FILE *f = fopen(sig_file().c_str(), "wb")) { for(auto& l : v) fprintf(f, "%.79s\r\n", l.c_str()); fclose(f); }
      LOG(2, "Signature changed");
   }
   unlink("MSGTMP");
}

/* ------------------------------------------- email about echomail to the caller */
static const char *ECHO_WORDS[] = { "Off", "Now", "Daily" };

bool
pbx_echo_notices_on(const PbxSettings& st)
{
   const std::string v = st.get("Email", "EchoNotices", "No");
   return !v.empty() && strchr("YyTt1", v[0]) && atoi(st.get("Email", "MailArea", "0").c_str()) > 0 && !st.get("Email", "Domain").empty();
}

unsigned long
pbx_arrived_now()
{
   const time_t t = time(NULL);
   struct tm l = *localtime(&t);
   l.tm_isdst = 0;
#ifdef _WIN32
   return (unsigned long)_mkgmtime(&l);
#else
   return (unsigned long)timegm(&l);
#endif
}

int
pbx_echo_notice_of(long record, unsigned long *since)
{
   if(since) *since = strtoul(pbx_userx_get_of(record, "EchoNoticeSince", "0").c_str(), nullptr, 10);
   const std::string v = pbx_userx_get_of(record, "EchoNotice", "");
   for(int i = PBX_ECHO_NOW; i <= PBX_ECHO_DAILY; i++) if(!stricmp(v.c_str(), ECHO_WORDS[i])) return i;
   return PBX_ECHO_OFF;
}

void
pbx_echo_notice_set(int how)
{
   if(user_recnr < 0 || how < PBX_ECHO_OFF || how > PBX_ECHO_DAILY) return;
   const int was = pbx_echo_notice_of(user_recnr);
   if(how == was) return;
   if(was == PBX_ECHO_OFF)                                  /* nothing that came before */
      pbx_userx_set("EchoNoticeSince", std::to_string(pbx_arrived_now()));
   pbx_userx_set("EchoNotice", ECHO_WORDS[how]);
   LOG(2, "Email about echomail: %s", ECHO_WORDS[how]);
}

/* 94 echomail [off | now | daily]: asks when it isn't said */
static void
echo_setting(const std::string& arg)
{
   PbxSettings st;
   st.load(syspath);
   if(user.uFlags & UFLAG_GUEST) return;
   if(!pbx_echo_notices_on(st)) { io << S_EN_BOARD_OFF; LOG(1, "Email about echomail is off: PBX.INI [Email] EchoNotices, Domain, MailArea"); return; }
   int how = -1;
   if(!arg.empty())
   {
      for(int i = 0; i <= PBX_ECHO_DAILY; i++) if(!stricmp(arg.c_str(), ECHO_WORDS[i])) how = i;
      if(how < 0) { LOG("Function 94: echomail \"%.40s\" is not off, now or daily", arg.c_str()); return; }
   }
   else
   {
      pbx_mc_info({ word_of(S_EN_STATES, pbx_echo_notice_of(user_recnr)), user.email });
      io << S_EN_ASK;
      how = wait_language_hotkeys(K_EN_ASK);                /* Enter: as it is */
      if(how < 0 || how > PBX_ECHO_DAILY) return;
   }
   if(how != PBX_ECHO_OFF && !pbx_email_validated())
   {
      io << S_EN_VERIFY << S_MB_VERIFY_ASK;
      if(!io.ask(1)) return;
      pbx_validate_email(nullptr);
      if(!pbx_email_validated()) return;
   }
   pbx_echo_notice_set(how);
   pbx_say((char *)S_SETTING_CHANGED, { (char *)S_EN_NAME, word_of(S_EN_STATES, how) });
}

void
pbx_caller_setting(char *data)
{
   std::string d = data ? data : "", name, arg;
   size_t a = d.find_first_not_of(' ');
   if(a != std::string::npos)
   {
      size_t b = d.find(' ', a);
      name = d.substr(a, b == std::string::npos ? b : b - a);
      size_t c = b == std::string::npos ? b : d.find_first_not_of(' ', b);
      if(c != std::string::npos) arg = d.substr(c);
      while(!arg.empty() && arg.back() == ' ') arg.pop_back();
   }
   if(user_recnr < 0) return;
   if(!stricmp(name.c_str(), "social")) { pbx_social_setting(arg); return; }
   if(!stricmp(name.c_str(), "echomail")) { echo_setting(arg); return; }
   int i = 0;
   while(i < NSETS && stricmp(name.c_str(), sets[i].arg)) i++;
   if(i == NSETS) { LOG("Function 94: \"%.40s\" is not a setting (docs/CALLERSET.md)", d.c_str()); return; }
   if(i == PBX_SET_HD) { pbx_hd_ask(); if(!pbx_hd_can()) { LOG(2, "This terminal can't show HD pictures"); return; } }
   if(i == PBX_SET_AUTOSIG && !stricmp(arg.c_str(), "edit")) { sig_edit(); return; }
   if(i == PBX_SET_AUTOSIG && !stricmp(arg.c_str(), "view")) { sig_view(); return; }
   bool on = arg.empty() ? !pbx_caller_set(i) : is_on(arg) || arg == "1";
   pbx_userx_set(sets[i].key, on ? "On" : "Off");
   std::string word = word_of(S_SETTING_NAMES, i);
   if(word.empty()) word = sets[i].key;                     /* a language file from before this setting */
   pbx_say((char *)S_SETTING_CHANGED, { word, on_off(on) });
   LOG(2, "%s: %s", sets[i].key, on ? "On" : "Off");
}
