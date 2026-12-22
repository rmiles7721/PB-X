/*
 * ftnmsg.hpp - FidoNet messages and packets
 *
 *   FTS-0001.016   packet, packed message, DateTime, attributes
 *   FSC-0039/0048  type 2+ packet header (read: 2, 2+, 2.2 FSC-0045; write: 2+)
 *   FTS-0004.001   echomail: AREA, tear, Origin, SEEN-BY, ^APATH
 *   FTS-4000.001   control paragraphs (kludges); FTS-4001 INTL/FMPT/TOPT
 *   FTS-0009.001   MSGID/REPLY   FTS-4008 TZUTC   FTS-4009 Via
 */
#pragma once
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>
#include "ftnaddr.hpp"

/* FTS-0001 message attributes */
enum : uint16_t
{
   FA_PRIVATE = 0x0001, FA_CRASH = 0x0002, FA_RECD = 0x0004, FA_SENT = 0x0008,
   FA_FILE = 0x0010, FA_TRANSIT = 0x0020, FA_ORPHAN = 0x0040, FA_KILLSENT = 0x0080,
   FA_LOCAL = 0x0100, FA_HOLD = 0x0200, FA_FREQ = 0x0800, FA_RRQ = 0x1000,
   FA_IRR = 0x2000, FA_ARQ = 0x4000, FA_URQ = 0x8000,
   /* the bits that may travel in a packet (FTS-0001: the rest are masked) */
   FA_PKTMASK = FA_PRIVATE | FA_CRASH | FA_FILE | FA_FREQ | FA_RRQ | FA_IRR | FA_ARQ | FA_URQ
};

struct FtnMsg
{
   FtnAddr  orig, dest;                    // netmail: from INTL/FMPT/TOPT; echomail: packet header
   uint16_t attr = 0;
   uint16_t cost = 0;
   std::string date;                       // DateTime as received (19 chars)
   time_t   when = 0;                      // parsed DateTime (local time of the writer)
   std::string to, from, subj;             // CP437/raw bytes, max 35/35/71
   std::string area;                       // echo tag (empty = netmail)
   std::vector<std::string> kludges;       // "MSGID: 1:2/3 abcd1234" (no ^A), in order; not INTL/FMPT/TOPT/PATH/Via
   std::vector<std::string> body;          // text lines (tear and Origin lines included)
   std::vector<FtnAddr> seenby, path;      // 2D (zone not used)
   std::vector<std::string> via;           // "Via ..." lines (netmail, FTS-4009)

   std::string kludge(const std::string& name) const;   // value of the first "NAME: ..." kludge
   void setKludge(const std::string& name, const std::string& value);   // replace or add
   void dropKludge(const std::string& name);
   std::string originLine() const;         // " * Origin: ..." text or ""
   FtnAddr originAddr() const;             // address in the Origin line ((...)), invalid if none

   /* message text as it travels: AREA, kludges (INTL/FMPT/TOPT for netmail), body,
      SEEN-BY, PATH, Via.  CR line ends. */
   std::string text(bool forPacket = true) const;
   /* split a packed message's text */
   void parseText(const std::string& t);
};

/* DateTime (FTS-0001): "01 Jan 86  02:34:56" (always this form when writing) */
std::string ftn_date(time_t t);
/* read DateTime (also the SEAdog form "Mon  1 Jan 86 02:34"); 2-digit year: 80-99 = 19xx, else 20xx */
time_t ftn_parse_date(const std::string& s);
/* "TZUTC: -0500" value for local time */
std::string ftn_tzutc(time_t t);

/* SEEN-BY / PATH lines (FTS-0004): "SEEN-BY: 1/2 3 4 2/1", max 79 characters; seen-by sorted */
std::vector<std::string> ftn_seenby_lines(std::vector<FtnAddr> list, const char *prefix = "SEEN-BY: ", bool sort = true);
/* parse "1/2 3 4 2/1" (zone from def) */
void ftn_parse_2d(const std::string& s, std::vector<FtnAddr>& out, int zone);

/* ----------------------------------------------------------------- packets */

struct FtnPktHeader
{
   FtnAddr  orig, dest;
   std::string password;                   // up to 8
   time_t   when = 0;
   uint8_t  prodLo = 0xFE, prodHi = 0, revMaj = 0, revMin = 1;   // 0xFE: no FTSC product code
   int      type = 2;                      // read: 20 = type 2, 21 = 2+, 22 = 2.2
};

class FtnPktWriter
{
public:
   bool open(const std::string& path, const FtnPktHeader& h);   // false: can't create
   bool add(const FtnMsg& m);              // packed message (orig/dest net/node from m.orig/m.dest)
   bool close();                           // terminator; false on write error
   long size() const;
   ~FtnPktWriter();
private:
   FILE *f = nullptr;
   FtnPktHeader h;
};

class FtnPktReader
{
public:
   bool open(const std::string& path);     // false: missing or no valid header (error())
   const FtnPktHeader& header() const { return h; }
   /* 1 = message read, 0 = end of packet, -1 = damaged (error()) */
   int next(FtnMsg& m);
   const std::string& error() const { return err; }
   ~FtnPktReader();
private:
   FILE *f = nullptr;
   FtnPktHeader h;
   std::string err;
   bool readz(std::string& s, size_t max);
};

/* ------------------------------------------------------------------ misc */

/* a unique 8-hex-digit serial for MSGIDs and file names (FTS-0009: unique for 3 years);
   state kept in <dir>/MSGID.DAT, locked while it is updated */
uint32_t ftn_serial(const std::string& dir);
