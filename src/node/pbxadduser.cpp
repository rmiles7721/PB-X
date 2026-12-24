/*
 * pbxadduser - add a user account to a ProBoard user base (USERS.BBS and
 * friends) the way new-user signup does: new-user level, log level and
 * flags from CONFIG.PRO (or the level given), ANSI + hotkeys, today's
 * dates.  The password is random and isn't shown anywhere: the account is
 * meant for logging in from an rlogin TrustedHosts address (a test or
 * service account).  Change it later in pbxcfg's user editor if needed.
 *
 *   pbxadduser <dir with USERS.BBS> <CONFIG.PRO> "<Name>" [level]
 *   pbxadduser --level <dir with USERS.BBS> "<Name>" <level>   (an existing user)
 *   pbxadduser --mystic-mail <dir with USERS.BBS> <Mystic's users.dat> [flag]
 *       email addresses, and whether they were checked, from Mystic 1.12 A49's
 *       user file (only read) for users of the same handle or real name who have
 *       none here yet; flag = [Login] VerifiedFlag (V)
 *
 * Part of PB-X (GPLv3).
 */
#include "pbx_dbglog.hpp"
#include "pb_lib.hpp"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <random>
#include <string>

static void setDir(const char *d)
{
   /* ProBoard directories carry a trailing backslash (FileName just joins) */
   static char dir[300];
   snprintf(dir, sizeof dir, "%s", d);
   size_t n = strlen(dir);
   if(n && dir[n - 1] != '\\' && dir[n - 1] != '/' && n + 1 < sizeof dir) { dir[n] = '\\'; dir[n + 1] = '\0'; }
   /* the user files moved from the message folder to DATA: given the old folder, use the new one */
   auto there = [](const std::string &p) { FILE *f = fopen(p.c_str(), "rb"); if(f) fclose(f); return f != NULL; };
   std::string here = dir;
   for(char &c : here) if(c == '\\') c = '/';                  /* Windows takes both */
   std::string up = here + "../DATA/";
   if(!there(here + "USERS.BBS") && there(up + "USERS.BBS")) snprintf(dir, sizeof dir, "%s", up.c_str());
   _User::setDir(dir);
}

int main(int argc, char **argv)
{
   pbx_log_args(argc, argv);                          /* PB-X: --log=<level> */
   pbx_encrypt_passwords = true;
   if(argc == 5 && !strcmp(argv[1], "--level"))
   {
      setDir(argv[2]);
      _User u;
      char name[36];
      snprintf(name, sizeof name, "%s", argv[3]);
      if(!u.search(name)) { fprintf(stderr, "%s isn't a user\n", name); return 1; }
      unsigned old = u.level;
      u.level = uint16_t(atoi(argv[4]));
      if(!u.write(false)) { fprintf(stderr, "couldn't write the user files\n"); return 1; }
      printf("%s: level %u -> %u (record %ld)\n", u.name, old, unsigned(u.level), (long)u.record);
      return 0;
   }
   if(argc >= 4 && !strcmp(argv[1], "--mystic-mail"))
   {
      /* A49: handle 109, real name 140, email 275 (length byte first), date the address was checked 1408 */
      setDir(argv[2]);
      int flag = argc > 4 ? (argv[4][0] | 32) - 'a' + 1 : 'v' - 'a' + 1, done = 0;
      FILE *f = fopen(argv[3], "rb");
      if(!f) { fprintf(stderr, "can't read %s\n", argv[3]); return 1; }
      unsigned char r[1536];
      while(fread(r, 1, sizeof r, f) == sizeof r)
      {
         auto str = [&](int o, int max) { int n = r[o]; return n > max ? std::string() : std::string((char *)r + o + 1, size_t(n)); };
         std::string handle = str(109, 30), real = str(140, 30), mail = str(275, 60);
         size_t at = mail.find('@');
         if(at == std::string::npos || at == 0 || mail.find('.', at) == std::string::npos) continue;
         _User u;
         char name[36];
         snprintf(name, sizeof name, "%s", handle.c_str());
         bool have = u.search(name);
         if(!have) { snprintf(name, sizeof name, "%s", real.c_str()); have = *name && u.search(name); }
         if(!have) continue;
         if(u.email[0]) { printf("%-30s has an address already\n", u.name); continue; }
         bool ok = r[1408] | r[1409] | r[1410] | r[1411];
         u.setEmail(mail.c_str());
         u.setPbxFlag(PBXU_VERIFIED, ok);
         if(ok && flag >= 1 && flag <= 26) u.aFlags.setflag(flag);
         if(!u.write(false)) { fprintf(stderr, "couldn't write the user files\n"); return 1; }
         printf("%-30s address copied%s\n", u.name, ok ? ", verified" : "");
         done++;
      }
      fclose(f);
      printf("%d user(s) changed\n", done);
      return 0;
   }
   if(argc < 4)
   {
      fprintf(stderr, "usage: pbxadduser <dir with USERS.BBS> <CONFIG.PRO> \"<Name>\" [level]\n");
      return 2;
   }
   _Config cfg;
   memset(&cfg, 0, sizeof cfg);
   FILE *f = fopen(argv[2], "rb");
   if(!f || fread(&cfg, 1, sizeof cfg, f) != sizeof cfg) { fprintf(stderr, "can't read %s\n", argv[2]); return 1; }
   fclose(f);

   setDir(argv[1]);
   _User u;
   char name[36];
   snprintf(name, sizeof name, "%s", argv[3]);
   if(u.search(name)) { fprintf(stderr, "%s is already a user (record %ld)\n", name, (long)u.record); return 1; }

   u.newUser();
   strcpy(u.name, name);
   strcpy(u.city, "PB-X test");
   std::random_device rd;
   const char *set = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
   for(int i = 0; i < 12; i++) u.passWord[i] = set[rd() % 32];
   u.passWord[12] = '\0';
   u.passWordCRC = RaCrc(u.passWord);
   u.level    = argc > 4 ? uint16_t(atoi(argv[4])) : cfg.newuserlevel;
   u.logLevel = cfg.newuserloglevel;
   u.aFlags   = cfg.newuserflags;
   u.uFlags  |= UFLAG_ANSI | UFLAG_HOTKEYS;
   u.lastDate.today();
   u.lastTime.now();
   u.firstDate.today();
   u.lastNewFilesCheck.today();
   if(!u.write(true)) { fprintf(stderr, "couldn't write the user files in %s\n", argv[1]); return 1; }
   printf("added %s: record %ld, level %u\n", u.name, (long)u.record, unsigned(u.level));
   return 0;
}
