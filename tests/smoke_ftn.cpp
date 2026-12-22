/* smoke_ftn - FTN library checks: addresses, patterns, FTN.INI/AREAS.BBS/AKA.PRO */
#include <cstdio>
#include <cstring>
#include <string>
#include "ftnaddr.hpp"
#include "ftncfg.hpp"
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

int
main(int argc, char **argv)
{
   addrs();
   if(argc > 1) config(argv[1]);
   printf(fails ? "%d FAILED\n" : "all passed\n", fails);
   return fails ? 1 : 0;
}
