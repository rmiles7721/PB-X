/*
 * tosser.hpp - pbxtoss: toss inbound mail into PB-X message areas,
 * forward echomail to the other links, route netmail (FTS-0004 / FTS-4009)
 */
#pragma once
#include <functional>
#include <string>
#include "ftncfg.hpp"
#include "ftnout.hpp"

struct TossStats
{
   int packets = 0, badPackets = 0, bundles = 0, echomail = 0, netmail = 0,
       forwarded = 0, routed = 0, dupes = 0, bad = 0, areafix = 0, tics = 0, badTics = 0;
};

/* the dupe database: FTN\DUPES.DAT (8-byte hash + 4-byte time per record) */
class FtnDupes
{
public:
   bool load(const std::string& path, int days);
   bool seen(uint64_t h) const;
   void add(uint64_t h);
   bool save();                            // appends the new ones
private:
   std::string path;
   std::vector<std::pair<uint64_t, uint32_t>> fresh;
   std::vector<uint64_t> all;              // sorted
};

uint64_t ftn_dupe_hash(const std::string& tag, const FtnMsg& m);

/* write a message into a PB-X message area; returns the new message number (< 1: failed) */
long pbx_write_area(int area, const FtnMsg& m, uint32_t attr, const std::string& note = "");

/* run the tosser: inbound + unsecure inbound */
TossStats ftn_toss(FtnConfig& c, FtnOutbound& out, const std::function<void(const std::string&)>& log);
