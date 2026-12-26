/*
 * pbx_access.hpp - PB-X: who may connect (IP and country allow/deny lists)
 *
 * The same files Mystic uses, so a Mystic DATA folder's copies work as
 * they are.  All live in the DATA directory (or the system directory):
 *
 *   ALLOWLIST.TXT   addresses that are never blocked (one per line;
 *                   wildcards "192.168.1.*", "2001:db8:*", or CIDR
 *                   "10.0.0.0/8"; ';' starts a comment)
 *   DENYLIST.TXT    addresses that are always blocked (same forms)
 *   IPLOCATION.BIN  IP2Location LITE DB1 "IPV6 BIN" country database
 *   IPLOCATION.TXT  one line per country: "A  US  United States"
 *                   (A = allow, B = block)
 *
 * PBX.INI [Access]:
 *   CountryBlock   = Yes / No       (default Yes when IPLOCATION.BIN exists)
 *   AllowCountries = US CA GB       (if set: only these countries may call;
 *                                    the allow list still wins)
 *   BlockedMessage = text sent before hanging up (empty = nothing)
 *
 * Order: allow list (let in) -> deny list (block) -> countries.  An
 * address the database doesn't know is let in.
 */
#pragma once
#include <string>
#include <vector>
#include <stdint.h>
#include <stdio.h>

struct PbxSettings;

class PbxAccess
{
public:
   /* dir: where the files are (ends in a path separator) */
   void load(const std::string& dir, const PbxSettings& s);

   /* true = may connect.  why gets a short reason for the log; country
      gets the 2-letter code when the database knows the address */
   bool check(const std::string& ip, std::string& why, std::string& country) const;

   std::string country(const std::string& ip) const;     /* "" = unknown */

   /* is ip in a list (space or comma between) of addresses, wildcards and
      CIDR ranges?  However an IPv6 address is written */
   static bool inList(const std::string& list, const std::string& ip);

   std::string blockedMessage;
   bool        countryBlock = false;

   ~PbxAccess();

private:
   struct Rule
   {
      bool    v6 = false;
      uint8_t addr[16] = {0};
      int     bits = 0;              /* prefix length that must match */
   };
   std::vector<Rule>        allow, deny;
   std::vector<std::string> allowPat, denyPat;      /* wildcard lines */
   std::vector<std::string> blockedCountries, onlyCountries;
   std::string              dbPath;
   mutable FILE            *db = nullptr;
   uint32_t v4count = 0, v4base = 0, v6count = 0, v6base = 0, columns = 0;

   static bool parseRule(const std::string& text, Rule& r);
   static bool parseIp(const std::string& ip, uint8_t out[16], bool& v6);
   static bool matches(const std::vector<Rule>& rules, const uint8_t a[16], bool v6);
};
