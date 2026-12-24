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
 *
 * Part of PB-X (GPLv3).
 */
#include "pbx_dbglog.hpp"
#include "pb_lib.hpp"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <random>

static void setDir(const char *d)
{
   /* ProBoard directories carry a trailing backslash (FileName just joins) */
   static char dir[300];
   snprintf(dir, sizeof dir, "%s", d);
   size_t n = strlen(dir);
   if(n && dir[n - 1] != '\\' && dir[n - 1] != '/' && n + 1 < sizeof dir) { dir[n] = '\\'; dir[n + 1] = '\0'; }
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

   /* ProBoard directories carry a trailing backslash (FileName just joins) */
   static char dir[300];
   snprintf(dir, sizeof dir, "%s", argv[1]);
   size_t n = strlen(dir);
   if(n && dir[n - 1] != '\\' && dir[n - 1] != '/' && n + 1 < sizeof dir) { dir[n] = '\\'; dir[n + 1] = '\0'; }
   _User::setDir(dir);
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
