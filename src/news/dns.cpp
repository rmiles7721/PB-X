/* PB-X: small DNS client - see dns.hpp */
#include "dns.hpp"
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <mutex>

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <iphlpapi.h>
#  define CLOSESOCK closesocket
typedef int socklen_t_;
#else
#  include <sys/socket.h>
#  include <sys/time.h>
#  include <netinet/in.h>
#  include <arpa/inet.h>
#  include <unistd.h>
#  include <poll.h>
#  define CLOSESOCK ::close
#endif

static std::mutex g_dnsLock;
static std::vector<std::string> g_servers;
static bool g_set = false;

static std::vector<std::string>
split_list(const std::string& s)
{
   std::vector<std::string> v;
   std::string cur;
   for(char c : s)
   {
      if(c == ',' || c == ' ' || c == ';' || c == '\t') { if(!cur.empty()) v.push_back(cur); cur.clear(); }
      else cur += c;
   }
   if(!cur.empty()) v.push_back(cur);
   return v;
}

void
dns_set_servers(const std::string& servers)
{
   std::lock_guard<std::mutex> g(g_dnsLock);
   g_servers = split_list(servers);
   g_set = !g_servers.empty();
}

static std::vector<std::string>
system_servers()
{
   std::vector<std::string> v;
#ifdef _WIN32
   ULONG len = 0;
   GetNetworkParams(NULL, &len);
   std::vector<char> b(len ? len : 1);
   if(GetNetworkParams((FIXED_INFO *)b.data(), &len) == NO_ERROR)
   {
      for(IP_ADDR_STRING *a = &((FIXED_INFO *)b.data())->DnsServerList; a; a = a->Next)
         if(a->IpAddress.String[0]) v.push_back(a->IpAddress.String);
   }
#else
   if(FILE *f = fopen("/etc/resolv.conf", "rt"))
   {
      char l[512];
      while(fgets(l, sizeof l, f))
      {
         char ip[256];
         if(sscanf(l, " nameserver %255s", ip) == 1) v.push_back(ip);
      }
      fclose(f);
   }
#endif
   if(v.empty()) v.push_back("1.1.1.1");
   return v;
}

std::vector<std::string>
dns_servers()
{
   std::lock_guard<std::mutex> g(g_dnsLock);
   return g_set ? g_servers : system_servers();
}

/* ------------------------------------------------------------ packets */
static void put16(std::string& o, unsigned v) { o += char((v >> 8) & 0xFF); o += char(v & 0xFF); }

static bool
build_query(const std::string& name, int type, unsigned id, std::string& o)
{
   o.clear();
   put16(o, id);
   put16(o, 0x0100);          // RD
   put16(o, 1); put16(o, 0); put16(o, 0); put16(o, 1);   // 1 question, 1 additional (OPT)
   size_t a = 0;
   std::string n = name;
   if(!n.empty() && n.back() == '.') n.pop_back();
   while(a < n.size())
   {
      size_t e = n.find('.', a);
      if(e == std::string::npos) e = n.size();
      size_t len = e - a;
      if(len == 0 || len > 63) return false;
      o += char(len);
      o += n.substr(a, len);
      a = e + 1;
   }
   o += char(0);
   put16(o, unsigned(type));
   put16(o, 1);               // IN
   /* EDNS0 OPT: payload 1232, DO bit (RFC 3225) */
   o += char(0);
   put16(o, 41);
   put16(o, 1232);
   o += char(0); o += char(0);   // extended rcode, version
   put16(o, 0x8000);          // DO
   put16(o, 0);
   return true;
}

static unsigned get16(const uint8_t *p) { return unsigned(p[0] << 8 | p[1]); }

/* a (possibly compressed) name at pos; pos moves past it */
static bool
read_name(const std::vector<uint8_t>& d, size_t& pos, std::string& out)
{
   out.clear();
   size_t p = pos;
   bool jumped = false;
   int hops = 0;
   for(;;)
   {
      if(p >= d.size()) return false;
      uint8_t l = d[p];
      if((l & 0xC0) == 0xC0)
      {
         if(p + 1 >= d.size() || ++hops > 32) return false;
         size_t t = size_t((l & 0x3F) << 8 | d[p + 1]);
         if(!jumped) pos = p + 2;
         jumped = true;
         p = t;
         continue;
      }
      if(l == 0) { if(!jumped) pos = p + 1; break; }
      if(p + 1 + l > d.size()) return false;
      if(!out.empty()) out += '.';
      out.append((const char *)&d[p + 1], l);
      p += 1 + l;
   }
   return true;
}

static bool
parse_reply(const std::vector<uint8_t>& d, unsigned id, int type, DnsAnswer& out, bool& truncated, std::string& err)
{
   if(d.size() < 12 || get16(&d[0]) != id) { err = "bad DNS reply"; return false; }
   unsigned fl = get16(&d[2]);
   truncated = (fl & 0x0200) != 0;
   out.rcode = int(fl & 0x0F);
   out.secure = (fl & 0x0020) != 0;   // AD
   unsigned qd = get16(&d[4]), an = get16(&d[6]);
   size_t pos = 12;
   std::string nm;
   for(unsigned i = 0; i < qd; i++)
   {
      if(!read_name(d, pos, nm) || pos + 4 > d.size()) { err = "bad DNS reply"; return false; }
      pos += 4;
   }
   for(unsigned i = 0; i < an; i++)
   {
      DnsRR r;
      if(!read_name(d, pos, r.name) || pos + 10 > d.size()) { err = "bad DNS reply"; return false; }
      r.type = int(get16(&d[pos]));
      unsigned rdlen = get16(&d[pos + 8]);
      pos += 10;
      if(pos + rdlen > d.size()) { err = "bad DNS reply"; return false; }
      size_t rs = pos;
      r.rdata.assign(d.begin() + long(rs), d.begin() + long(rs + rdlen));
      if(r.type == DNS_MX && rdlen >= 3)
      {
         r.pref = int(get16(&d[rs]));
         size_t p2 = rs + 2;
         read_name(d, p2, r.text);
      }
      else if(r.type == DNS_CNAME)
      {
         size_t p2 = rs;
         read_name(d, p2, r.text);
      }
      else if(r.type == DNS_TXT)
      {
         size_t p2 = rs;
         while(p2 < rs + rdlen) { uint8_t l = d[p2]; if(p2 + 1 + l > rs + rdlen) break; r.text.append((const char *)&d[p2 + 1], l); p2 += 1 + l; }
      }
      else if(r.type == DNS_A && rdlen == 4)
      {
         char b[32];
         snprintf(b, sizeof b, "%u.%u.%u.%u", d[rs], d[rs + 1], d[rs + 2], d[rs + 3]);
         r.text = b;
      }
      else if(r.type == DNS_AAAA && rdlen == 16)
      {
         char b[64];
         inet_ntop(AF_INET6, (void *)&d[rs], b, sizeof b);
         r.text = b;
      }
      pos += rdlen;
      if(r.type == type) out.rr.push_back(r);
   }
   return true;
}

/* --------------------------------------------------------- transport */
static bool
make_addr(const std::string& server, sockaddr_storage& sa, socklen_t& len)
{
   memset(&sa, 0, sizeof sa);
   sockaddr_in  *a4 = (sockaddr_in *)&sa;
   sockaddr_in6 *a6 = (sockaddr_in6 *)&sa;
   /* "1.2.3.4", "1.2.3.4:5353", "::1", "[::1]:5353" */
   std::string host = server;
   int port = 53;
   if(!host.empty() && host[0] == '[')
   {
      size_t e = host.find(']');
      if(e == std::string::npos) return false;
      if(e + 1 < host.size() && host[e + 1] == ':') port = atoi(host.c_str() + e + 2);
      host = host.substr(1, e - 1);
   }
   else if(host.find(':') != std::string::npos && host.find(':') == host.rfind(':'))
   {
      port = atoi(host.c_str() + host.find(':') + 1);
      host = host.substr(0, host.find(':'));
   }
   if(port <= 0 || port > 65535) return false;
   if(inet_pton(AF_INET, host.c_str(), &a4->sin_addr) == 1)
   {
      a4->sin_family = AF_INET; a4->sin_port = htons(uint16_t(port)); len = sizeof *a4; return true;
   }
   if(inet_pton(AF_INET6, host.c_str(), &a6->sin6_addr) == 1)
   {
      a6->sin6_family = AF_INET6; a6->sin6_port = htons(uint16_t(port)); len = sizeof *a6; return true;
   }
   return false;
}

static bool
wait_readable(long long s, int ms)
{
#ifdef _WIN32
   fd_set r; FD_ZERO(&r); FD_SET((SOCKET)s, &r);
   timeval tv { ms / 1000, (ms % 1000) * 1000 };
   return select(0, &r, NULL, NULL, &tv) > 0;
#else
   pollfd p { int(s), POLLIN, 0 };
   return poll(&p, 1, ms) > 0;
#endif
}

static bool
ask_udp(const std::string& server, const std::string& q, std::vector<uint8_t>& reply, int timeoutSec)
{
   sockaddr_storage sa; socklen_t sl;
   if(!make_addr(server, sa, sl)) return false;
   long long s = (long long)socket(sa.ss_family, SOCK_DGRAM, 0);
   if(s < 0) return false;
   bool ok = false;
   if(sendto((int)s, q.data(), int(q.size()), 0, (sockaddr *)&sa, sl) == (int)q.size() && wait_readable(s, timeoutSec * 1000))
   {
      reply.resize(4096);
      int n = int(recv((int)s, (char *)reply.data(), int(reply.size()), 0));
      if(n > 0) { reply.resize(size_t(n)); ok = true; }
   }
   CLOSESOCK((int)s);
   return ok;
}

static bool
ask_tcp(const std::string& server, const std::string& q, std::vector<uint8_t>& reply, int timeoutSec)
{
   sockaddr_storage sa; socklen_t sl;
   if(!make_addr(server, sa, sl)) return false;
   long long s = (long long)socket(sa.ss_family, SOCK_STREAM, 0);
   if(s < 0) return false;
   bool ok = false;
   if(connect((int)s, (sockaddr *)&sa, sl) == 0)
   {
      std::string m;
      put16(m, unsigned(q.size()));
      m += q;
      if(send((int)s, m.data(), int(m.size()), 0) == (int)m.size())
      {
         std::vector<uint8_t> buf;
         size_t want = 0;
         while(wait_readable(s, timeoutSec * 1000))
         {
            char b[4096];
            int n = int(recv((int)s, b, sizeof b, 0));
            if(n <= 0) break;
            buf.insert(buf.end(), b, b + n);
            if(buf.size() >= 2) want = get16(buf.data()) + 2;
            if(want && buf.size() >= want) { reply.assign(buf.begin() + 2, buf.begin() + long(want)); ok = true; break; }
         }
      }
   }
   CLOSESOCK((int)s);
   return ok;
}

bool
dns_query(const std::string& name, int type, DnsAnswer& out, std::string& err, int timeoutSec)
{
   out = DnsAnswer();
   static unsigned seq = unsigned(time(NULL)) * 2654435761u;
   unsigned id = (++seq ^ unsigned(clock())) & 0xFFFF;
   std::string q;
   if(!build_query(name, type, id, q)) { err = "bad name " + name; return false; }
   std::vector<std::string> sv = dns_servers();
   err = "no DNS server answered";
   for(const std::string& s : sv)
   {
      std::vector<uint8_t> r;
      bool tc = false;
      if(!ask_udp(s, q, r, timeoutSec)) continue;
      DnsAnswer a;
      if(!parse_reply(r, id, type, a, tc, err)) continue;
      if(tc)
      {
         std::vector<uint8_t> r2;
         if(!ask_tcp(s, q, r2, timeoutSec)) continue;
         a = DnsAnswer();
         if(!parse_reply(r2, id, type, a, tc, err)) continue;
      }
      if(a.rcode == 2) { err = "DNS server " + s + " failed (SERVFAIL)"; continue; }
      out = a;
      return true;
   }
   return false;
}
