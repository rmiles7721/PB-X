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
   const char *diz = "\x1b[1;31mCool Game 1.0\r\n\r\n\r\nLine two\tand \x01more\r\n\x1aSAUCE", *rd = "Read me first\n";
   mz_zip_add_mem_to_archive_file_in_place("T.ZIP", "readme.txt", rd, strlen(rd), 0, 0, 6);
   mz_zip_add_mem_to_archive_file_in_place("T.ZIP", "File_Id.Diz", diz, strlen(diz), 0, 0, 6);
   mz_zip_add_mem_to_archive_file_in_place("R.ZIP", "docs/README.TXT", rd, strlen(rd), 0, 0, 6);
   ini("");
   auto v = pbx_file_description("C:\\PB\\T.ZIP");
   for(auto& l : v) printf("[%s]\n", l.c_str());
   CHECK(v.size() == 3 && v[0] == "|12Cool Game 1.0" && v[1].empty() && v[2] == "|12Line two and more");
   v = pbx_file_description("C:\\PB\\R.ZIP"); CHECK(v.size() == 1 && v[0] == "Read me first");
   mz_zip_add_mem_to_archive_file_in_place("l.zip", "file_id.diz", rd, strlen(rd), 0, 0, 6);
   CHECK(pbx_file_description("C:\\PB\\L.ZIP").size() == 1);
   CHECK(pbx_file_description("C:\\PB\\A_B.TXT").empty());
   int port, l = listenOn(port); std::thread t(clamd, l, 2);
   ini(("[Uploads]\nClamAV = 127.0.0.1:" + std::to_string(port) + "\n").c_str());
   std::string vn;
   CHECK(pbx_virus_scan("C:\\PB\\T.ZIP", vn) == 0);
   { FILE *f = fopen("E.COM", "w"); fputs("..EICAR..", f); fclose(f); }
   CHECK(pbx_virus_scan("C:\\PB\\E.COM", vn) == 1 && vn == "Eicar-Test"); t.join(); close(l);
   CHECK(pbx_virus_scan("C:\\PB\\E.COM", vn) == 0);           /* nobody there: kept */
   ini(("[Uploads]\nClamAV = 127.0.0.1:" + std::to_string(port) + "\nWithoutScanner = Reject\n").c_str());
   CHECK(pbx_virus_scan("C:\\PB\\E.COM", vn) == -1);
   CHECK(pbx_tags("#utils ANSI, door") == "#utils #ansi #door");
   PbxQuery k; k.parse("\"BIG GAME\" -DEMO #ansi");
   CHECK(k.match("a big game #ansi")); CHECK(!k.match("big game #ansi demo")); CHECK(!k.match("big game #ansis")); CHECK(!k.match("big x game #ansi"));
   { FILE *f = fopen("gone.txt", "w"); fclose(f); }
   CHECK(unlink("C:\\PB\\GONE.TXT") == 0); CHECK(access("gone.txt", 0) != 0);
   printf(bad ? "smoke_upload: %d FAILED\n" : "smoke_upload: PASSED\n", bad);
   return bad != 0;
}
