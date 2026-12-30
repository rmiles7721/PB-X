/* for tests/post/run_import_test.py: what the importer wrote, read the way PB-X does
 *   vector                    a password Mystic itself scrambled (a made-up test account)
 *   dump DIR                  one line per record
 *   check DIR NAME PASSWORD   right / wrong
 *   login DIR NAME PASSWORD   the same, and a right one is kept in PB-X's own form, as login.cpp does
 *   change DIR NAME PASSWORD  a new password, encryption off
 *   new DIR NAME              the number a new user gets
 *   board DIR                 settings for a board that pbx can run on */
#include "pb_lib.hpp"
#include <cstdio>
#include <cstring>
#include <string>

static void unhex(const char *h, uint8_t *o) { unsigned v; for(; *h && sscanf(h, "%2x", &v) == 1; h += 2) *o++ = uint8_t(v); }

int main(int argc, char **argv)
{
   std::string c = argc > 1 ? argv[1] : "";
   if(c == "vector")
   {
      uint8_t s[32], h[64];
      unhex("5c9c2574c4d95d129568c140ecb5e5c5d3c420bca6bd158b3c4fb8d4740aeb7e", s);
      unhex("ac475e05deee67c7d9fbb294097a047712d0e2660c919c95892286fa1d783052"
            "3c0bfbfe32bf5eab650624810b4cc7fb79f911412e52aa22faf17d07fe79ce15", h);
      _User u;
      u.setMysticPassword(1000, s, h);
      bool ok = u.checkPassword("PBXMPL") && u.checkPassword("pbxmpl") && !u.checkPassword("PBXMPM") && !u.checkPassword("") && u.hasPassword();
      h[63] ^= 1;
      u.setMysticPassword(1000, s, h);
      ok = ok && !u.checkPassword("PBXMPL");
      puts(ok ? "ok" : "FAIL");
      return !ok;
   }
   if(argc < 3) return 2;
   if(c == "board")
   {
      static _Config cfg;
      strcpy(cfg.sysopname, "Sam Sysop"); strcpy(cfg.bbsname, "Test BBS");
      strcpy(cfg.txtpath, "C:\\PB\\TXTFILES\\"); strcpy(cfg.mnupath, "C:\\PB\\MENUS\\"); strcpy(cfg.msgpath, "C:\\PB\\");
      cfg.max_passinput = 3; cfg.min_passlength = 7; cfg.numnodes = 2; cfg.discrete = 1; cfg.allowansi = 1; cfg.allowalias = 1; cfg.pwdchar = '*';
      memset((void *)&cfg.downloadHours, 0xFF, sizeof cfg.downloadHours);      /* downloads: always */
      FILE *f = fopen((std::string(argv[2]) + "/CONFIG.PRO").c_str(), "wb");
      return !(f && fwrite(&cfg, sizeof cfg, 1, f) == 1 && !fclose(f));
   }
   static char dir[600];
   snprintf(dir, sizeof dir, "%s/", argv[2]);
   _User::setDir(dir);
   if(c == "dump")
   {
      for(long r = 0; r < _User::numUsers(); r++)
      {
         _User u;
         if(!u.read(r)) return 1;
         printf("%ld|%s|%s|%u|%s|%s|%s|%s|%s|%04d%02d%02d|%u|%u|%u|%u|%u|%u|%08x|%08x|%s|%d|%u|%u|%s|%04d%02d%02d|%02d%02d|%04d%02d%02d|%d|%u|%d\n", r + 1, u.name, u.alias, unsigned(u.level),
                u.city, u.address1, u.address3, u.country, u.voicePhone, u.birthDate.year(), u.birthDate[1], u.birthDate[0], u.timesCalled, u.msgsPosted, u.numDownloads,
                u.kbDownloaded, u.numUploads, u.kbUploaded, unsigned(u.uFlags), unsigned(uint32_t(u.aFlags)), u.email, u.pbxFlags, unsigned(u.pwRounds), unsigned(u.myRounds), u.language,
                u.firstDate.year(), u.firstDate[1], u.firstDate[0], u.lastTime[0], u.lastTime[1], u.lastDate.year(), u.lastDate[1], u.lastDate[0], int(u.dateFormat), unsigned(u.sex), int(u.passWord[0] != 0));
      }
      return 0;
   }
   if(argc < 4) return 2;
   _User u;
   char n[36];
   snprintf(n, sizeof n, "%s", argv[3]);
   if(c == "new")
   {
      u.newUser();
      strcpy(u.name, n);
      if(!u.write(true)) return 1;
      printf("%ld\n", long(u.record) + 1);
      return 0;
   }
   if(argc < 5 || (!u.search(n) && !u.search(n, true, false, true))) { puts("nobody"); return 1; }
   if(c == "change") { u.setPassword(argv[4]); return !u.write(false); }
   bool ok = u.checkPassword(argv[4]);
   puts(ok ? "right" : "wrong");
   if(ok && c == "login" && !u.pwRounds) { u.setPassword(argv[4], u.myRounds != 0); if(!u.write(false)) return 1; }
   return 0;
}
