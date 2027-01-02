/*
 * smoke_news - helper for the pbxnews test (tests/news/run_news_test.sh)
 *
 *   smoke_news setup DIR              a ProBoard system in DIR: CONFIG.PRO,
 *                                     MESSAGES.PB (1 = JAM local area,
 *                                     2 = JAM echomail area "TEST.ECHO"),
 *                                     AKA.PRO (2:250/1)
 *   smoke_news post DIR AREA FROM SUBJ TEXT    post a local message
 *   smoke_news reply DIR AREA NUM FROM TEXT    post a local reply to NUM
 *   smoke_news dump DIR AREA          print every message (number, attr,
 *                                     from, to, subject, reply link, text)
 */
#define Use_MsgBase
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <sys/stat.h>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"

long post_message(char *from, char *to, char *subj, int area, int pvt);

class Quiet : public PbxConsole
{
public:
   void out(const std::string&) override {}
   void log(int, const char *) override {}
};

static void
area(FILE *f, int num, uint8_t kind, const char *path, const char *name, const char *tag)
{
   _MsgArea a;
   memset(&a, 0, sizeof a);
   a.areaNum = num;
   a.hudsonBase = num;
   strcpy(a.name, name);
   a.msgType = MSG_LOCAL;
   a.msgKind = kind;
   a.msgBaseType = MSGBASE_JAM;
   strcpy(a.path, path);
   strcpy(a.tag, tag);
   strcpy(a.origin, "PB-X test origin");
   a.aka = 0;
   fwrite(&a, sizeof a, 1, f);
}

static void
start(const std::string& dir)
{
   if(chdir(dir.c_str())) { perror(dir.c_str()); exit(2); }
   pbx_map_dir("C:\\PB", dir.c_str());
   static Quiet q;
   pbx_session_console = &q;
   strcpy(syspath, "C:\\PB\\");
   readconfig();
   pbx_session_start("C:\\PB\\");
   strcpy(user.name, "Joe Sysop");
   user_recnr = 0;
}

int
main(int argc, char **argv)
{
   if(argc < 3) return 2;
   std::string cmd = argv[1], dir = argv[2];
   if(cmd == "setup")
   {
      pbx_mkdir(dir.c_str());
      pbx_mkdir((dir + "/JAM").c_str());
      if(chdir(dir.c_str())) return 2;
      _Config c;
      memset((void *)&c, 0, sizeof c);
      strcpy(c.msgpath, "C:\\PB\\");
      strcpy(c.sysopname, "Joe Sysop");
      strcpy(c.bbsname, "Test BBS");
      strcpy(c.originline, "The test BBS");
      FILE *f = fopen("CONFIG.PRO", "wb"); fwrite(&c, sizeof c, 1, f); fclose(f);
      f = fopen("MESSAGES.PB", "wb");
      area(f, 1, MSG_LOCAL, "C:\\PB\\JAM\\LOCAL", "Local news area", "");
      area(f, 2, MSG_ECHO,  "C:\\PB\\JAM\\ECHO",  "Echo news area", "TEST.ECHO");
      fclose(f);
      aka a = { 2, 250, 1, 0 };
      f = fopen("AKA.PRO", "wb"); fwrite(&a, sizeof a, 1, f); fclose(f);
      return 0;
   }
   start(dir);
   if(cmd == "post" && argc > 6)
   {
      FILE *f = fopen("MSGTMP", "wb"); fprintf(f, "%s\r\n", argv[6]); fclose(f);
      long n = post_message(argv[4], (char *)"All", argv[5], atoi(argv[3]), FALSE);
      printf("posted #%ld\n", n);
      return n > 0 ? 0 : 1;
   }
   if(cmd == "adduser" && argc > 5)      /* adduser DIR NAME PASSWORD LEVEL [HANDLE [ansi | ansi+hot | ansi+cls, also guest hidden notops]] */
   {
      User u;
      u.newUser();
      snprintf(u.name, sizeof u.name, "%s", argv[3]);
      u.passWord[0] = 0;
      u.passWordCRC = RaCrc(argv[4]);
      u.level = (uint16_t)atoi(argv[5]);
      if(argc > 6) snprintf(u.alias, sizeof u.alias, "%s", argv[6]);
      if(argc > 7) u.uFlags |= UFLAG_ANSI;
      if(argc > 7 && strstr(argv[7], "hot")) u.uFlags |= UFLAG_HOTKEYS;
      if(argc > 7 && strstr(argv[7], "cls")) u.uFlags |= UFLAG_CLEAR;
      if(argc > 7 && strstr(argv[7], "guest")) u.uFlags |= UFLAG_GUEST;
      if(argc > 7 && strstr(argv[7], "hidden")) u.uFlags |= UFLAG_HIDDEN;
      if(argc > 7 && strstr(argv[7], "notops")) u.uFlags |= UFLAG_NOTOPS;
      bool ok = u.write(TRUE);
      printf("user %s %s\n", u.name, ok ? "added" : "NOT added");
      return ok ? 0 : 1;
   }
   if(cmd == "birth" && argc > 6)        /* birth DIR NAME DAY MONTH YEAR, as they are, also a date that can't be */
   {
      User u;
      if(!u.search(argv[3])) return 1;
      const unsigned char d[3] = { (unsigned char)atoi(argv[4]), (unsigned char)atoi(argv[5]), (unsigned char)(atoi(argv[6]) - 1900) };
      static_assert(sizeof u.birthDate == 3, "a date is three bytes");
      memcpy((void *)&u.birthDate, d, 3);
      return u.write(FALSE) ? 0 : 1;
   }
   if(cmd == "reserve" && argc > 3)      /* reserve DIR RECORD: a number that nobody gets again */
   {
      return pbx_user_reserve(atol(argv[3])) ? 0 : 1;
   }
   if(cmd == "verify" && argc > 3)       /* verify DIR NAME [ADDRESS]: the email address is confirmed; ADDRESS - = not any more */
   {
      User u;
      if(!u.search(argv[3])) return 1;
      const bool on = argc < 5 || strcmp(argv[4], "-");
      if(on) u.setEmail(argc > 4 ? argv[4] : "own@home.example");
      u.setPbxFlag(PBXU_VERIFIED, on);
      return u.write(FALSE) ? 0 : 1;
   }
   if(cmd == "bbsmail" && argc > 7)      /* bbsmail DIR AREA FROM TO SUBJ TEXT */
   {
      FILE *f = fopen("MSGTMP", "wb"); fprintf(f, "%s\r\n", argv[7]); fclose(f);
      Message m;
      if(!m.setArea(atoi(argv[3]))) return 1;
      snprintf(m.from, sizeof m.from, "%s", argv[4]);
      snprintf(m.to, sizeof m.to, "%s", argv[5]);
      snprintf(m.subj, sizeof m.subj, "%s", argv[6]);
      m.postDate.today(); m.postTime.now();
      m.attr = MSGATTR_PRIVATE | MSGATTR_LOCAL;
      return m.add() > 0 ? 0 : 1;
   }
   if(cmd == "echo" && argc > 7)         /* echo DIR AREA FROM TO SUBJ MSGID [DAYS-OLD]: as the tosser writes one that came in */
   {
      FILE *f = fopen("MSGTMP", "wb"); fprintf(f, "\x01MSGID: %s\rText\r", argv[7]); fclose(f);
      Message m;
      if(!m.setArea(atoi(argv[3]))) return 1;
      snprintf(m.from, sizeof m.from, "%s", argv[4]);
      snprintf(m.to, sizeof m.to, "%s", argv[5]);
      snprintf(m.subj, sizeof m.subj, "%s", argv[6]);
      m.postDate.today(); m.postTime.now();
      if(argc > 8) m.postDate -= atoi(argv[8]);
      m.attr = MSGATTR_ECHOMAIL;
      long r = m.msgBase()->appendMsg(m);
      remove("MSGTMP");
      return r > 0 ? 0 : 1;
   }
   if(cmd == "readflag" && argc > 4)     /* readflag DIR AREA NUM: read by the one it is to */
   {
      Message m;
      if(!m.read(atol(argv[4]), atoi(argv[3]))) return 1;
      m.setFlag(MSGATTR_RECEIVED);
      return 0;
   }
   if(cmd == "netmail" && argc > 7)      /* netmail DIR AREA TO Z:N/F[.P] SUBJ TEXT */
   {
      FILE *f = fopen("MSGTMP", "wb"); fprintf(f, "%s\r\n", argv[7]); fclose(f);
      Message m;
      m.setArea(atoi(argv[3]));
      strcpy(m.from, "Joe Sysop"); strcpy(m.to, argv[4]); strcpy(m.subj, argv[6]);
      int z = 0, n = 0, no = 0, p = 0;
      sscanf(argv[5], "%d:%d/%d.%d", &z, &n, &no, &p);
      m.destZone = z; m.destNet = n; m.destNode = no; m.destPoint = p;
      m.origZone = 2; m.origNet = 250; m.origNode = 1; m.origPoint = 0;
      m.postDate.today(); m.postTime.now();
      m.attr = MSGATTR_PRIVATE | MSGATTR_LOCAL | MSGATTR_NETMAIL;
      long r = m.msgBase()->appendMsg(m);
      remove("MSGTMP");
      printf("posted #%ld\n", r);
      return r > 0 ? 0 : 1;
   }
   if(cmd == "reply" && argc > 6)
   {
      int ar = atoi(argv[3]);
      Message org;
      if(!org.read(atol(argv[4]), ar)) { printf("no message %s\n", argv[4]); return 1; }
      FILE *f = fopen("MSGTMP", "wb"); fprintf(f, "%s\r\n", argv[6]); fclose(f);
      Message m;
      m.setArea(ar);
      strcpy(m.from, argv[5]); strcpy(m.to, org.from);
      snprintf(m.subj, sizeof m.subj, "Re: %s", org.subj);
      m.postDate.today(); m.postTime.now();
      long n = m.add();
      if(n > 0) { Message mine; if(mine.read(n, ar)) mine.addReply(org); }
      printf("posted #%ld\n", n);
      return n > 0 ? 0 : 1;
   }
   if(cmd == "delete" && argc > 4)       /* delete DIR AREA NUM */
   {
      Message m;
      if(!m.read(atol(argv[4]), atoi(argv[3]))) return 1;
      m.remove();
      return 0;
   }
   if(cmd == "dump" && argc > 3)
   {
      int ar = atoi(argv[3]);
      MsgArea ma;
      if(!ma.read(ar)) return 1;
      for(long n = ma.lowMsg(); n <= ma.highMsg(); n++)
      {
         Message m;
         if(!m.read(n, ar)) continue;
         printf("#%ld attr=%08lx from=[%s] to=[%s] subj=[%s] prev=%ld date=%02d-%02d-%04d\n", m.num, (unsigned long)m.attr,
                m.from, m.to, m.subj, m.prev, m.postDate.month(), m.postDate.day(), m.postDate.year());
         char buf[8192];
         word got = m.readText(buf, 0, sizeof buf - 1);
         buf[got] = 0;
         for(char *p = buf; *p; p++) if(*p == '\r') *p = '\n';
         printf("%s\n----\n", buf);
      }
      return 0;
   }
   return 2;
}
