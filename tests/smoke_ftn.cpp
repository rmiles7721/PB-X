/* smoke_ftn - FTN library checks: addresses, patterns, FTN.INI/AREAS.BBS/AKA.PRO */
#include <cstdio>
#include <cstring>
#include <string>
#include "ftnaddr.hpp"
#include "ftncfg.hpp"
#include "ftnmsg.hpp"
#include "ftnarc.hpp"
#include <cstdlib>
#include "pbx_platform.h"

static int fails = 0;
#define CHECK(x) do { if(!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); fails++; } } while(0)

static void
addrs()
{
   FtnAddr a, d;
   CHECK(a.parse("1:3634/24") && a.zone == 1 && a.net == 3634 && a.node == 24 && a.point == 0);
   CHECK(a.parse("21:1/157.3@FSXNET") && a.point == 3 && a.domain == "fsxnet");
   CHECK(a.str(false, true) == "21:1/157.3@fsxnet");
   CHECK(d.parse("1:3634/12") && a.parse("24", &d) && a.str() == "1:3634/24");      // SEEN-BY short form
   CHECK(a.parse("200/1", &d) && a.str() == "1:200/1");
   CHECK(a.parse(".5", &d) && a.str() == "1:3634/12.5");
   CHECK(!a.parse("garbage"));
   CHECK(!a.parse("1:3634"));
   CHECK(!a.parse("1:3634/99999"));
   CHECK(a.parse("1:3634/24.0") && a.str() == "1:3634/24" && a.str(true) == "1:3634/24.0");
   FtnAddr x; x.parse("21:1/100.2@fsxnet");
   CHECK(ftn_match("*", x));
   CHECK(ftn_match("21:*", x));
   CHECK(ftn_match("21:1/*", x));
   CHECK(!ftn_match("21:1/100", x));            // a point isn't its boss
   CHECK(ftn_match("21:1/100.*", x));
   CHECK(ftn_match("21:1/100.2", x));
   CHECK(!ftn_match("1:*", x));
   CHECK(!ftn_match("21:*@fidonet", x));
   CHECK(ftn_match("21:*@fsxnet", x));
}

static void
config(const char *dir)
{
   std::string d = dir;
   pbx_map_dir("C:\\PB", d.c_str());
   pbx_set_data_dir("C:\\PB\\");
   FtnConfig c;
   CHECK(c.load("C:\\PB\\"));
   for(auto& e : c.errors) printf("config: %s\n", e.c_str());
   CHECK(c.errors.empty());
   CHECK(c.akas.size() == 2 && c.akas[0].str(false, true) == "7777:1/1@sstest");
   CHECK(c.links.size() == 2);
   FtnAddr hub; hub.parse("7777:1/0");
   const FtnLink *l = c.link(hub);
   CHECK(l && l->name == "SSTest Hub" && l->sessionPw == "secret" && l->fileBox == FB_HOLD);
   CHECK(l && c.fileBoxOf(*l).find("sstest_z7777n1n0") != std::string::npos);
   FtnAddr farA; farA.parse("7777:2/5");
   CHECK(c.routeFor(farA) == l);                  // Route = 7777:*
   FtnAddr fsx; fsx.parse("21:3/4");
   CHECK(c.routeFor(fsx) && c.routeFor(fsx)->addr.zone == 21);    // same zone
   CHECK(c.akaFor(fsx).zone == 21);
   const FtnEcho *e = c.echo("sstest");
   CHECK(e && e->area == 2 && e->links.size() == 2);
   CHECK(c.echoForArea(2) == e);
   CHECK(c.saveAreas());
   FtnConfig c2;
   CHECK(c2.load("C:\\PB\\") && c2.echo("SSTEST") && c2.echo("SSTEST")->links.size() == 2);
}

static void
messages(const std::string& tmp)
{
   /* dates */
   time_t t = ftn_parse_date("01 Jan 86  02:34:56");
   struct tm tm = *localtime(&t);
   CHECK(tm.tm_year == 86 && tm.tm_mon == 0 && tm.tm_mday == 1 && tm.tm_hour == 2 && tm.tm_sec == 56);
   t = ftn_parse_date("31 Dec 26  23:59:00"); tm = *localtime(&t);
   CHECK(tm.tm_year == 126 && tm.tm_mon == 11);
   t = ftn_parse_date("Mon  1 Jan 79 02:34");   tm = *localtime(&t);   /* SEAdog form, 79 -> 2079 */
   CHECK(tm.tm_year == 179 && tm.tm_min == 34);
   CHECK(ftn_parse_date("garbage") == 0);
   std::string d = ftn_date(ftn_parse_date("05 Mar 21  07:08:09"));
   CHECK(d == "05 Mar 21  07:08:09" && d.size() == 19);
   std::string tz = ftn_tzutc(time(NULL));
   CHECK((tz.size() == 4 || (tz.size() == 5 && tz[0] == '-')) && tz.find('+') == std::string::npos);

   /* SEEN-BY: sorted, net/node then node, <= 79, each line starts with net/node */
   std::vector<FtnAddr> sb;
   ftn_parse_2d("3634/24 153/757 221/6 280/464 770/1 153/1 2", sb, 1);
   CHECK(sb.size() == 7 && sb[6].net == 153 && sb[6].node == 2);
   std::vector<std::string> l = ftn_seenby_lines(sb);
   CHECK(l.size() == 1 && l[0] == "SEEN-BY: 153/1 2 757 221/6 280/464 770/1 3634/24");
   std::vector<FtnAddr> many;
   for(int i = 1; i <= 60; i++) { FtnAddr a; a.zone = 1; a.net = 100 + i % 7; a.node = i * 3; many.push_back(a); }
   l = ftn_seenby_lines(many);
   std::vector<FtnAddr> back;
   for(const std::string& x : l) { CHECK(x.size() <= 79 && x.find('/') == 12); ftn_parse_2d(x.substr(8), back, 1); }
   CHECK(back.size() == 60);
   l = ftn_seenby_lines(sb, "\1PATH: ", false);
   CHECK(l[0] == "\1PATH: 3634/24 153/757 221/6 280/464 770/1 153/1 2");

   /* echomail + netmail with points through a packet */
   FtnPktHeader h;
   h.orig.parse("7777:1/2"); h.dest.parse("7777:1/0.5"); h.password = "PW";
   FtnMsg e;
   e.orig = h.orig; e.dest = h.dest;
   e.from = "Test Sysop"; e.to = "All"; e.subj = "Hello";
   e.when = ftn_parse_date("05 Mar 21  07:08:09");
   e.area = "SSTEST";
   e.kludges = { "MSGID: 7777:1/2 0000abcd", "TZUTC: -0500", "PID: PB-X" };
   e.body = { "Line one", "", "--- PB-X", " * Origin: Test (7777:1/2)" };
   e.seenby = sb; e.path = { h.orig };
   FtnMsg n;
   n.orig.parse("7777:1/2.3"); n.dest.parse("21:1/100.7");
   n.from = "A"; n.to = "B"; n.subj = "Netmail"; n.attr = FA_PRIVATE | FA_LOCAL | FA_KILLSENT;
   n.kludges = { "MSGID: 7777:1/2.3 0000abce" };
   n.body = { "Hi" };
   n.via = { "Via 7777:1/2 @20261222.120000.UTC PB-X 0.1" };
   std::string pkt = tmp + "/t.pkt";
   FtnPktWriter w;
   CHECK(w.open(pkt, h) && w.add(e) && w.add(n) && w.close());
   FtnPktReader r;
   CHECK(r.open(pkt));
   CHECK(r.header().type == 21 && r.header().orig.str() == "7777:1/2" && r.header().dest.str() == "7777:1/0.5" && r.header().password == "PW");
   FtnMsg m;
   CHECK(r.next(m) == 1);
   CHECK(m.area == "SSTEST" && m.from == "Test Sysop" && m.date == "05 Mar 21  07:08:09");
   CHECK(m.kludge("msgid") == "7777:1/2 0000abcd" && m.kludges.size() == 3);
   CHECK(m.body.size() == 4 && m.body[1].empty() && m.originAddr().str() == "7777:1/2");
   CHECK(m.seenby.size() == 7 && m.path.size() == 1 && m.path[0].net == 1 && m.path[0].node == 2);
   CHECK(m.dest.point == 5);                                  // from the 2+ header
   CHECK(r.next(m) == 1);
   CHECK(m.area.empty() && m.orig.str() == "7777:1/2.3" && m.dest.str() == "21:1/100.7");
   CHECK(m.attr == FA_PRIVATE);                               // local / kill-sent don't travel
   CHECK(m.via.size() == 1 && m.body.size() == 1 && m.kludges.size() == 1);
   CHECK(r.next(m) == 0 && r.error().empty());

   /* the bytes of a packed message (FTS-0001) */
   FILE *f = fopen(pkt.c_str(), "rb");
   unsigned char b[200];
   size_t got = fread(b, 1, sizeof b, f);
   fclose(f);
   CHECK(got > 120);
   CHECK(b[18] == 2 && b[44] == 1 && b[45] == 0 && b[40] == 0 && b[41] == 1);     // version 2, CW 0001, copy 0100
   CHECK(b[58] == 2 && b[59] == 0);                                                // message type 2
   CHECK(memcmp(b + 72, "05 Mar 21  07:08:09", 20) == 0);                          // 19 chars + NUL
   CHECK(memcmp(b + 92, "All\0Test Sysop\0Hello\0AREA:SSTEST\r\1MSGID: ", 40) == 0);

   /* MSGID serials */
   uint32_t s1 = ftn_serial(tmp), s2 = ftn_serial(tmp);
   CHECK(s2 == s1 + 1 || s2 > s1);

   /* bundles */
   FtnAddr us, them; us.parse("7777:1/2"); them.parse("7777:1/0");
   std::string bn = ftn_bundle_name(tmp, us, them, 2048);
   CHECK(bn.size() == 12 && bn.substr(0, 9) == "00000002." && ftn_is_bundle(bn));
   std::string err;
   CHECK(ftn_zip_add(tmp + "/" + bn, pkt, "t.pkt", err));
   CHECK(ftn_zip_add(tmp + "/" + bn, pkt, "u.pkt", err));
   CHECK(ftn_is_zip(tmp + "/" + bn));
   CHECK(ftn_bundle_name(tmp, us, them, 2048) == bn);                    // small: add to it
   CHECK(ftn_bundle_name(tmp, us, them, 0) != bn);                       // full: a new one
   std::string ud = tmp + "/unz";
   CHECK(ftn_mkdirs(ud));
   std::vector<std::string> out;
   CHECK(ftn_unzip(tmp + "/" + bn, ud, out, err) && out.size() == 2);
   CHECK(ftn_file_size(ud + "/u.pkt") == ftn_file_size(pkt));
   CHECK(!ftn_is_bundle("readme.txt") && ftn_is_bundle("0000FFF6.MO0") && ftn_is_pkt("A.PKT"));

   /* BSO names (FTS-5005) */
   FtnAddr a; a.parse("7777:1/0@sstest");
   CHECK(ftn_bso_base("/o", a, 7777) == "/o/sstest/00010000");
   a.parse("2:5020/1@fidonet");
   CHECK(ftn_bso_base("/o", a, 1) == "/o/fidonet.002/139c0001");
   a.parse("1:3634/24.4@fidonet");
   CHECK(ftn_bso_base("/o", a, 1) == "/o/fidonet/0e320018.pnt/00000004");
   CHECK(ftn_bso_pkt("/o/x", FL_CRASH) == "/o/x.cut");
   std::string base = tmp + "/out/sstest/00010000";
   CHECK(ftn_bso_attach(base, FL_HOLD, "/x/bundle.mo0") && ftn_bso_attach(base, FL_HOLD, "/x/bundle.mo0"));
   f = fopen((base + ".hlo").c_str(), "rt");
   char line[200] = { 0 }; int lines = 0;
   while(f && fgets(line, sizeof line, f)) lines++;
   if(f) fclose(f);
   CHECK(lines == 1);
   CHECK(ftn_bso_lock(base) && !ftn_bso_lock(base));
   ftn_bso_unlock(base);
   CHECK(ftn_bso_lock(base));
   ftn_bso_unlock(base);
}

int
main(int argc, char **argv)
{
   addrs();
   if(argc > 1) { std::string t = std::string(argv[1]) + "/tmp"; ftn_mkdirs(t); messages(t); }
   if(argc > 1) config(argv[1]);
   printf(fails ? "%d FAILED\n" : "all passed\n", fails);
   return fails ? 1 : 0;
}
