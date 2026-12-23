/* PB-X: a small DNS client (RFC 1035) for direct mail delivery: MX, A/AAAA,
 * TXT and TLSA (RFC 6698) lookups over UDP (TCP when the answer is cut short),
 * with EDNS0 and the DO bit so a validating resolver sets AD (RFC 4035 3.2.3)
 * on answers it checked with DNSSEC.  PB-X does not validate signatures
 * itself: "secure" means the resolver said so.
 */
#ifndef PBX_DNS_HPP
#define PBX_DNS_HPP

#include <string>
#include <vector>
#include <cstdint>

enum { DNS_A = 1, DNS_CNAME = 5, DNS_MX = 15, DNS_TXT = 16, DNS_AAAA = 28, DNS_TLSA = 52 };

struct DnsRR
{
   int         type = 0;
   std::string name;             // owner name
   std::string text;             // MX / CNAME: target name; TXT: the strings joined; A/AAAA: the address
   int         pref = 0;         // MX preference
   std::vector<uint8_t> rdata;   // raw (TLSA: usage, selector, matching type, data)
};

struct DnsAnswer
{
   int  rcode = 0;               // 0 = found, 3 = no such name
   bool secure = false;          // AD bit: the resolver checked it with DNSSEC
   std::vector<DnsRR> rr;        // answers of the type asked for
};

/* the DNS servers to ask: `servers` ("1.1.1.1, 9.9.9.9"), or the system's
   own (Windows network settings / /etc/resolv.conf) when it's empty */
void dns_set_servers(const std::string& servers);
std::vector<std::string> dns_servers();

/* false + err when no server answered */
bool dns_query(const std::string& name, int type, DnsAnswer& out, std::string& err, int timeoutSec = 5);

#endif
