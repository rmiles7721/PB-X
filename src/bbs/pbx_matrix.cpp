/*
 * pbx_matrix.cpp - PB-X: matrix login (as Mystic's): a menu before anyone is
 * logged in.  PBX.INI [Matrix] (pbxcfg, PB-X Settings, Login):
 *
 *   Enabled   = No
 *   Menu      = MATRIX
 *   Password  =            asked by function 97; empty = none
 *   ShowLevel = 25         who is told the password by function 96
 *   ShowFlags =            and has all of these flags
 *
 * Menu functions, for that menu only:
 *   95  apply for an account, then back to the menu
 *   96  look up an account (name and password): is it validated?  Then the
 *       matrix password is shown
 *   97  log in: asks the matrix password, then ProBoard's name and password;
 *       /FULL = without the matrix password
 * The others in it run as always (5 = screen, 9 = hang up, 11 = page the sysop).
 * rlogin callers don't see it.  docs/MATRIX.md.
 */
#include <string>
#include <cstring>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_settings.hpp"
#include "pbx_matrix.hpp"

extern int  num_menufunctions;
bool pbx_menu_exists(const char *name);              /* menu.cpp */
bool pbx_matrix_newuser(char *name);                 /* login.cpp */
bool pbx_matrix_name_ok(char *name);

bool pbx_matrix_on = false;                          /* the matrix menu is running */
bool pbx_matrix_done = false;                        /* ... and is left for the login */
static int g_wrong = 0;

static std::string
setting(const char *key, const char *def)
{
   PbxSettings st;
   st.load(syspath);
   return st.get("Matrix", key, def);
}

std::string
pbx_matrix_menu()
{
   std::string m = setting("Menu", "MATRIX");
   return m.empty() || m.size() > 8 ? "MATRIX" : m;
}

/* before the name is asked; returns when the caller chose to log in */
bool
pbx_matrix_login()                                    /* true = its menu was shown */
{
   std::string on = setting("Enabled", "No");
   if(on.empty() || !strchr("YyTt1", on[0]) || pbx_rlogin_session()) return false;
   if(!pbx_menu_exists(pbx_matrix_menu().c_str()))
   {
      LOG("Matrix login: no menu %s - the normal login is used", pbx_matrix_menu().c_str());
      return false;
   }
   pbx_matrix_on = true;
   pbx_matrix_done = false;
   user.uFlags |= UFLAG_HOTKEYS;                    /* one key is enough there */
   try { menu_processor(); } catch(...) { pbx_matrix_on = false; throw; }
   pbx_matrix_on = false;
   return true;
}

static bool
only_matrix(int f)
{
   if(!pbx_matrix_on) LOG("Function %d is only for the matrix login menu", f);
   return pbx_matrix_on;
}

static void
nobody()                                             /* as before a login */
{
   dword ansi = (user.uFlags & UFLAG_ANSI) | UFLAG_HOTKEYS;
   std::string lang = user.language;
   user.newUser();
   user.uFlags |= ansi;
   strcpy(user.language, lang.c_str());
   user.logLevel = 1;
   user_recnr = -1;
}

static void
too_many()
{
   int max = cfg.max_passinput > 0 ? cfg.max_passinput : 3;
   if(++g_wrong < max) return;
   LOG("Matrix login: too many wrong passwords");
   io << "\n\n" << S_HANGING_UP << "\n\xFF";
   sleep(2);
   exit_proboard();
}

void
pbx_matrix_apply(char *)
{
   if(!only_matrix(95)) return;
   char name[36] = "";
   io << S_MATRIX_ASK_NAME;
   io.read(name, 35, READMODE_UPFIRST);
   if(!name[0] || !pbx_matrix_name_ok(name)) return;
   User u;
   if(u.search(name) || (cfg.allowalias && u.search(name, TRUE, FALSE, TRUE))) { io << S_MATRIX_NAME_TAKEN; return; }
   if(pbx_matrix_newuser(name))
   {
      LOG("Matrix login: new account %s", user.name);
      pbx_say((char *)S_MATRIX_APPLIED, { user.name });
   }
   nobody();
}

void
pbx_matrix_check(char *)
{
   if(!only_matrix(96)) return;
   char name[36] = "", pw[26] = "";
   io << S_MATRIX_ASK_NAME;
   io.read(name, 35, READMODE_UPFIRST);
   if(!name[0]) return;
   io << S_MATRIX_ASK_USER_PASSWORD;
   io.read(pw, 25, READMODE_PWD);
   User u;
   bool found = u.search(name) || (cfg.allowalias && u.search(name, TRUE, FALSE, TRUE));
   if(!found || (u.uFlags & UFLAG_DELETED) || !u.checkPassword(pw))
   {
      LOG("Matrix login: wrong name or password asking for the matrix password (%s)", name);
      sleep(1);
      io << S_MATRIX_NOT_FOUND;
      too_many();
      return;
   }
   PbxSettings st;
   st.load(syspath);
   bool ok = int(u.level) >= st.number("Matrix", "ShowLevel", 25, 0, 65535) && u.level > 0 && !(u.pbxFlags & PBXU_LOCKED);
   for(char c : setting("ShowFlags", ""))
   {
      c = char(toupper((unsigned char)c));
      int n = c >= 'A' && c <= 'Z' ? c - 'A' + 1 : c >= '1' && c <= '6' ? c - '1' + 27 : 0;
      if(n > 0 && !u.aFlags.getflag(n)) ok = false;
   }
   if(!ok) { io << S_MATRIX_NOT_YET; return; }
   LOG("Matrix login: password shown to %s", u.name);
   pbx_say((char *)S_MATRIX_SHOW_PASSWORD, { setting("Password", "") });
}

void
pbx_matrix_enter(char *data)
{
   if(!only_matrix(97)) return;
   std::string want = setting("Password", "");
   if(!want.empty() && !(data && (strstr(data, "/FULL") || strstr(data, "/full"))))
   {
      char pw[41] = "";
      io << S_MATRIX_ASK_PASSWORD;
      io.read(pw, 40, READMODE_PWD);
      if(!pw[0]) return;
      if(stricmp(pw, want.c_str()))
      {
         LOG("Matrix login: wrong matrix password");
         sleep(1);
         io << S_MATRIX_WRONG;
         too_many();
         return;
      }
   }
   pbx_matrix_done = true;
   menuchanged = TRUE;
}
