/*
 * ftnaddr.hpp - FidoNet addresses (FTS-0001 / FRL-1002 "zone:net/node.point@domain")
 *
 * PB-X FTN code (pbxtoss, pbxbink).  GPLv3, part of PB-X.
 */
#pragma once
#include <string>
#include <cstdint>

struct FtnAddr
{
   int zone = 0, net = 0, node = 0, point = 0;
   std::string domain;                     // lower case, max 8 chars (5D); empty = unknown

   bool valid() const { return zone > 0 && net >= 0 && node >= 0; }
   bool operator==(const FtnAddr& o) const    // 4D compare (domain ignored when one is empty)
   {
      return zone == o.zone && net == o.net && node == o.node && point == o.point &&
             (domain.empty() || o.domain.empty() || domain == o.domain);
   }
   bool operator!=(const FtnAddr& o) const { return !(*this == o); }
   bool sameNode(const FtnAddr& o) const { return zone == o.zone && net == o.net && node == o.node; }

   /* "1:3634/24", "1:3634/24.0@fidonet", "3634/24" (with defZone),
      "/24" / "24" / ".1" relative to def (FTS-0004 SEEN-BY style) */
   bool parse(const std::string& s, const FtnAddr *def = nullptr);
   std::string str(bool withPoint0 = false, bool withDomain = false) const;   // 2D..5D text
   std::string str4() const { return str(false, false); }
};

/* Address patterns (routes, AreaFix): "*", "1:*", "21:1/*", "1:3634/12", "1:3634/12.*" */
bool ftn_match(const std::string& pattern, const FtnAddr& a);

/* lower-case copy */
std::string ftn_lower(std::string s);
