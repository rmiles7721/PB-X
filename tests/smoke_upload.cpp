/* smoke_upload: names, descriptions from archives, ClamAV, search words (src/bbs/pbx_upload.cpp) */
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_upload.hpp"
#include "miniz.h"
#include "pbx_desc.hpp"
#include "pbx_hold.hpp"
static int bad;
#define CHECK(x) do { if(!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); bad++; } } while(0)
class Quiet : public PbxConsole { public: void out(const std::string&) override {} void log(int, const char *t) override { printf("  [log] %s\n", t); } };
static int listenOn(int& port)
{
   int l = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
   socklen_t n = sizeof a; bind(l, (sockaddr *)&a, n); listen(l, 4); getsockname(l, (sockaddr *)&a, &n); port = ntohs(a.sin_port); return l;
}
static void clamd(int l, int calls)               /* "FOUND" when the data has EICAR in it */
{
   while(calls--)
   {
      int s = accept(l, 0, 0); std::string d; char b[4096]; int n;
      while((d.size() < 14 || d.compare(d.size() - 4, 4, std::string(4, '\0'))) && (n = recv(s, b, sizeof b, 0)) > 0) d.append(b, n);
      std::string r = d.compare(0, 10, std::string("zINSTREAM\0", 10)) ? "stream: BAD" : d.find("EICAR") != std::string::npos ? "stream: Eicar-Test FOUND" : "stream: OK";
      send(s, r.c_str(), r.size() + 1, 0); close(s);
   }
}
static void ini(const char *s) { FILE *f = fopen("PBX.INI", "w"); fputs(s, f); fclose(f); }
int main(int argc, char **argv)
{
   if(argc < 2 || chdir(argv[1])) return 2;
   char cwd[1000]; getcwd(cwd, sizeof cwd);
   pbx_map_dir("C:\\PB", cwd);
   static Quiet q; pbx_session_console = &q;
   strcpy(syspath, "C:\\PB\\");
   CHECK(pbx_safe_name("A&B;C`D$(X).ZIP") == "A_B_C_D__X_.ZIP");
   CHECK(pbx_safe_name("-RF.ZIP") == "_RF.ZIP");
   CHECK(pbx_safe_name("GOOD-1.ZIP") == "GOOD-1.ZIP");
   remove("A_B.TXT"); remove("LOW__ID_.TXT"); remove("A_B_1.TXT");
   { FILE *f = fopen("A&B.TXT", "w"); fputs("x", f); fclose(f); }
   CHECK(pbx_safe_upload("C:\\PB\\", "A&B.TXT") == "A_B.TXT"); CHECK(access("A_B.TXT", 0) == 0);
   { FILE *f = fopen("low$(id).txt", "w"); fputs("x", f); fclose(f); }      /* lower case on the disk, upper case in PB-X */
   CHECK(pbx_safe_upload("C:\\PB\\", "LOW$(ID).TXT") == "LOW__ID_.TXT"); CHECK(access("low$(id).txt", 0) != 0);
   remove("T.ZIP"); remove("R.ZIP"); remove("l.zip");
   const char *diz = "\x1b[1;31mCool Game 1.0\r\n\r\n\r\nLine two\tand \x01more\r\n\x1aSAUCE", *rd = "Mighty Tool 1.0\n";
   mz_zip_add_mem_to_archive_file_in_place("T.ZIP", "readme.txt", rd, strlen(rd), 0, 0, 6);
   mz_zip_add_mem_to_archive_file_in_place("T.ZIP", "File_Id.Diz", diz, strlen(diz), 0, 0, 6);
   mz_zip_add_mem_to_archive_file_in_place("R.ZIP", "docs/README.TXT", rd, strlen(rd), 0, 0, 6);
   ini("");
   auto v = pbx_file_description("C:\\PB\\T.ZIP");
   for(auto& l : v) printf("[%s]\n", l.c_str());
   CHECK(v.size() == 3 && v[0] == "|12Cool Game 1.0" && v[1].empty() && v[2] == "|12Line two and more");
   v = pbx_file_description("C:\\PB\\R.ZIP"); CHECK(v.size() == 1 && v[0] == "Mighty Tool 1.0");
   mz_zip_add_mem_to_archive_file_in_place("l.zip", "file_id.diz", rd, strlen(rd), 0, 0, 6);
   CHECK(pbx_file_description("C:\\PB\\L.ZIP").size() == 1);
   CHECK(pbx_file_description("C:\\PB\\A_B.TXT").empty());
   /* the other kinds go through the program pbxdiz, here from the board's folder */
   remove("pbxdiz"); remove("G.TGZ");
   system("printf 'Tool 1.0\\r\\nline 2\\r\\n' > file_id.diz; tar czf G.TGZ file_id.diz; rm file_id.diz");
   CHECK(pbx_file_description("C:\\PB\\G.TGZ").empty());                      /* it isn't there: logged */
   if(argc > 2 && symlink(argv[2], "pbxdiz") == 0) { v = pbx_file_description("C:\\PB\\G.TGZ"); CHECK(v.size() == 2 && v[0] == "Tool 1.0" && v[1] == "line 2"); }
   else CHECK(argc < 3);
   int port, l = listenOn(port); std::thread t(clamd, l, 2);
   ini(("[Uploads]\nClamAV = 127.0.0.1:" + std::to_string(port) + "\n").c_str());
   std::string vn;
   CHECK(pbx_virus_scan("C:\\PB\\T.ZIP", vn) == 0);
   { FILE *f = fopen("E.COM", "w"); fputs("..EICAR..", f); fclose(f); }
   CHECK(pbx_virus_scan("C:\\PB\\E.COM", vn) == 1 && vn == "Eicar-Test"); t.join(); close(l);
   CHECK(pbx_virus_scan("C:\\PB\\E.COM", vn) == 0);           /* nobody there: kept */
   ini(("[Uploads]\nClamAV = 127.0.0.1:" + std::to_string(port) + "\nWithoutScanner = Reject\n").c_str());
   CHECK(pbx_virus_scan("C:\\PB\\E.COM", vn) == -1);
   /* the file area's "Virus Scan" */
   {
      _FileArea a[3]; memset(a, 0, sizeof a);
      strcpy(a[0].name, "Games"); strcpy(a[0].filepath, "C:\\PB\\GAMES\\");
      strcpy(a[2].name, "Cracks"); strcpy(a[2].filepath, "c:\\pb\\Cracks"); a[2].noScan = 1;
      FILE *f = fopen("FILECFG.PRO", "wb"); fwrite(a, sizeof a, 1, f); fclose(f);
      CHECK(pbx_no_scan("C:\\PB\\CRACKS\\")); CHECK(pbx_no_scan("C:\\PB\\CRACKS")); CHECK(!pbx_no_scan("C:\\PB\\CRACKS2\\")); CHECK(!pbx_no_scan("C:\\PB\\GAMES\\")); CHECK(!pbx_no_scan(""));
      FileArea::close(); remove("FILECFG.PRO");
   }
   CHECK(pbx_tags("#utils ANSI, door") == "#utils #ansi #door");
   PbxQuery k; k.parse("\"BIG GAME\" -DEMO #ansi");
   CHECK(k.match("a big game #ansi")); CHECK(!k.match("big game #ansi demo")); CHECK(!k.match("big game #ansis")); CHECK(!k.match("big x game #ansi"));
   { FILE *f = fopen("gone.txt", "w"); fclose(f); }
   CHECK(unlink("C:\\PB\\GONE.TXT") == 0); CHECK(access("gone.txt", 0) != 0);
   /* what a file list may have before the description */
   {
      int n = 0;
      auto text = [&](const char *t) { std::string d = t; return d.substr(pbx_desc_front(d, &n)); };
      CHECK(text("01-01-2027  29767196 [7] Gems v1.1.1") == "Gems v1.1.1" && n == 7);
      CHECK(text("12-31-2020  [0] Old") == "Old" && n == 0); CHECK(text("2048 [12] Size") == "Size" && n == 12); CHECK(text("[3] One") == "One" && n == 3);
      CHECK(text("01-01-2027 5 [3]") == "" && n == 3); CHECK(text("") == "" && n == -1);
      for(const char *t : { "10 games", "12-24-1994 Christmas disk", "[2b] tagged", "[] x", "[12", "01-", "01-01-", "01-01-2027", "5", "1-1-2027 5 [0] x" }) CHECK(text(t) == t && n == -1);
   }
   /* pictures without line ends: the width of the SAUCE record; @X codes; empty columns on the left */
   {
      std::string sa = "SAUCE00" + std::string(121, '\0'); sa[94] = 1; sa[96] = 40;
      auto d = pbx_desc_lines(std::string(40, 'a') + std::string(40, 'b') + "cc\x1a" + sa, 99, 60);
      CHECK(d.size() == 3 && d[0] == std::string(40, 'a') && d[1] == std::string(40, 'b') && d[2] == "cc");
      d = pbx_desc_lines("@X0CRed @X1Fblue", 99, 60); CHECK(d.size() == 1 && d[0] == "|12Red |17|15blue");
      d = pbx_desc_lines(std::string(15, ' ') + std::string(50, 'x') + "\r\n" + std::string(17, ' ') + "y", 99, 60);
      CHECK(d.size() == 2 && d[0] == std::string(50, 'x') && pbx_desc_plain(d[1]) == "  y");
   }
   /* uploads that wait */
   {
      system("rm -rf UPLOADS AREA; mkdir AREA");
      ini("[Uploads]\nApproval = Yes\nApproveLevel = 90\n");
      PbxHoldCfg c = pbx_hold_cfg(); CHECK(c.on && c.level == 90 && c.failedLevel == 255);
      for(const char *bad : { "", "abc", "0", "9x", "-1", "99999" })      /* a slip doesn't let everybody approve */
      {
         ini((std::string("[Uploads]\nApproval = Yes\nApproveLevel = ") + bad + "\nFailedLevel = " + bad + "\n").c_str());
         c = pbx_hold_cfg(); CHECK(c.level == 100 && c.failedLevel == 255);
      }
      ini("[Uploads]\nApproval = Yes\nApproveLevel = 90\n"); c = pbx_hold_cfg();
      auto put = [](const char *n, const char *why) {
         FILE *f = fopen("up.tmp", "w"); fputs("data", f); fclose(f);
         PbxHeld h; h.name = n; h.dir = "C:\\PB\\AREA\\"; h.list = h.dir + "FILES.BBS"; h.user = "Joe"; h.failed = why; h.desc = { "|12One", "Two" };
         return pbx_hold_add(h, "up.tmp") ? h.id : 0; };
      CHECK(put("NEW.ZIP", "") == 1); CHECK(put("BAD.ZIP", "Eicar") == 2); CHECK(put("NEW.ZIP", "") == 3); CHECK(access("up.tmp", 0) != 0);
      CHECK(pbx_hold_all(false).size() == 2); auto w = pbx_hold_all(true); CHECK(w.size() == 3 && w[1].failed == "Eicar" && w[0].size == 4 && w[0].desc.size() == 2 && w[0].desc[0] == "|12One");
      std::string why;
      CHECK(access("AREA/NEW.ZIP", 0) != 0 && access("AREA/FILES.BBS", 0) != 0);
      CHECK(pbx_hold_approve(w[0], why)); CHECK(access("AREA/NEW.ZIP", 0) == 0);
      CHECK(!pbx_hold_approve(w[2], why) && why == "there");
      CHECK(pbx_hold_remove(w[1])); CHECK(pbx_hold_all(true).size() == 1);
      char b[200] = ""; FILE *f = fopen("AREA/FILES.BBS", "r"); if(f) { b[fread(b, 1, sizeof b - 1, f)] = 0; fclose(f); }
      std::string l; for(char *p = b; *p; p++) if(*p != '\r') l += *p;
      CHECK(l == "NEW.ZIP      |12One\n+Two\n");
   }
   /* a file that failed a scan: only the action Delete deletes it */
   {
      system("rm -rf UPLOADS");
      auto fail = [](int action, bool approval) {
         FILE *f = fopen("up.tmp", "w"); fputs("data", f); fclose(f);
         cfg.virScanFailedAction = byte(action); cfg.virScanFailedArea = 0;
         PbxHeld h; h.name = "OLD.ZIP"; h.dir = "C:\\PB\\AREA\\"; h.list = h.dir + "FILES.BBS"; h.user = "Joe"; h.failed = "Eicar";
         return pbx_scan_failed(h, "up.tmp", approval); };
      CHECK(fail(VIRSCAN_ACTION_NONE, false)); CHECK(fail(VIRSCAN_ACTION_NONE, true)); CHECK(fail(VIRSCAN_ACTION_MOVE, false)); CHECK(fail(VIRSCAN_ACTION_MOVE, true));
      CHECK(pbx_hold_all(true).size() == 4); CHECK(pbx_hold_all(false).empty()); CHECK(access("up.tmp", 0) != 0);
      CHECK(fail(VIRSCAN_ACTION_DELETE, true)); CHECK(pbx_hold_all(true).size() == 4); CHECK(access("up.tmp", 0) != 0);
   }
   printf(bad ? "smoke_upload: %d FAILED\n" : "smoke_upload: PASSED\n", bad);
   return bad != 0;
}
