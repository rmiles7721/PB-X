/* smoke_netaddr - host:port texts, /64 groups and address lists, IPv4 and IPv6 */
#include "pbx_access.hpp"
#include "pbx_netaddr.hpp"
#include <cstdio>
static int bad = 0;
static void is(const std::string& a, const std::string& b) { if(a != b) { printf("FAIL: '%s', not '%s'\n", a.c_str(), b.c_str()); bad++; } }
static std::string sp(const char *t) { std::string h; int p = 23; pbx_split_host(t, h, p); return h + "|" + std::to_string(p); }
int main()
{
   is(sp("bbs.example.org"), "bbs.example.org|23");
   is(sp("bbs.example.org:2323"), "bbs.example.org|2323");
   is(sp("192.0.2.1:24"), "192.0.2.1|24");
   is(sp("2001:db8::5"), "2001:db8::5|23");
   is(sp("[2001:db8::5]"), "2001:db8::5|23");
   is(sp("[2001:db8::5]:2323"), "2001:db8::5|2323");
   is(sp("[2001:db8::5"), "[2001:db8::5|23");
   is(pbx_ip_group("192.0.2.1"), "192.0.2.1");
   is(pbx_ip_group("::1"), "::1");
   is(pbx_ip_group("fe80::1:2"), "fe80::1:2");
   is(pbx_ip_group("fd12:3456::9"), "fd12:3456::9");
   is(pbx_ip_group("2001:db8:1:2:aaaa:bbbb:cccc:dddd"), "2001:db8:1:2::/64");
   is(pbx_ip_group("2001:db8:1:2::9"), "2001:db8:1:2::/64");
   is(pbx_ip_group("2001:db8::9"), "2001:db8:0:0::/64");
   is(pbx_ip_group("2001::1:2:3:4:5:6"), "2001:0:1:2::/64");
   is(pbx_ip_group("::ffff:192.0.2.1"), "::ffff:192.0.2.1");
   auto in = [](const char *l, const char *ip) { return std::string(PbxAccess::inList(l, ip) ? "yes" : "no"); };
   const char *l = "192.168.86.*, 10.0.0.0/8 2001:db8:0:0::/64 ::1";
   is(in(l, "192.168.86.35"), "yes"); is(in(l, "192.168.87.35"), "no"); is(in(l, "10.9.8.7"), "yes");
   is(in(l, "2001:db8::77"), "yes"); is(in(l, "2001:db8:0:1::77"), "no"); is(in(l, "::1"), "yes"); is(in("", "::1"), "no");
   printf(bad ? "%d wrong\n" : "ok\n", bad);
   return bad != 0;
}
