/*
 * ftnarc.hpp - mail bundles (ZIP, ARCmail names) and the BinkleyTerm-style
 * outbound (FTS-5005.003)
 */
#pragma once
#include <string>
#include <vector>
#include "ftnaddr.hpp"

/* ARCmail bundle name: <net diff><node diff>.<day><n> (lower case hex), e.g.
   "0000fff6.mo0".  'n' is the first of 0-9a-z not in use in dir (or the
   newest one if it is still smaller than maxKB: returns that one to add to). */
std::string ftn_bundle_name(const std::string& dir, const FtnAddr& ours, const FtnAddr& theirs, long maxKB);
bool ftn_is_bundle(const std::string& name);           // *.mo0 .. *.suz (any case)
bool ftn_is_pkt(const std::string& name);              // *.pkt
bool ftn_is_zip(const std::string& path);              // starts with "PK\3\4"

/* add a file to a ZIP (made if missing); false + err on failure */
bool ftn_zip_add(const std::string& zip, const std::string& file, const std::string& nameInZip, std::string& err);
/* unpack every plain file of a ZIP into dir (no paths, no "..", existing files not overwritten:
   a new name is used); names of what was written in out */
bool ftn_unzip(const std::string& zip, const std::string& dir, std::vector<std::string>& out, std::string& err);

/* ---- BSO (FTS-5005) ---- */
enum FtnFlavour { FL_NORMAL, FL_CRASH, FL_HOLD, FL_DIRECT, FL_IMMEDIATE };
int  ftn_flavour(const std::string& name);              // "Crash" -> FL_CRASH
char ftn_flavour_char(int fl);                          // f c h d i  (flow "?lo"); 'o' for normal packets
/* "<outbound>/<domain>[.zzz]/<nnnnffff>" (+".pnt/0000pppp" for points) without extension;
   defZone: the zone the domain's base directory holds */
std::string ftn_bso_base(const std::string& outbound, const FtnAddr& a, int defZone);
/* the netmail packet name: <base>.out / .cut / .hut / .dut / .iut */
std::string ftn_bso_pkt(const std::string& base, int fl);
/* add "^<file>" (delete after sending) or "#<file>" (truncate) or "<file>" to <base>.?lo */
bool ftn_bso_attach(const std::string& base, int fl, const std::string& file, char how = '^');
/* busy flag: <base>.bsy; false if another process has it */
bool ftn_bso_lock(const std::string& base);
void ftn_bso_unlock(const std::string& base);

/* locked for as long as it exists, however the function ends */
struct FtnLock
{
   const std::string base;
   const bool ok;
   explicit FtnLock(const std::string& b) : base(b), ok(ftn_bso_lock(b)) {}
   ~FtnLock() { if(ok) ftn_bso_unlock(base); }
   FtnLock(const FtnLock&) = delete;
   FtnLock& operator=(const FtnLock&) = delete;
};

/* make a directory and its parents (host path) */
bool ftn_mkdirs(const std::string& dir);
std::vector<std::string> ftn_list_dir(const std::string& dir);    // plain file names
bool ftn_exists(const std::string& path);
long ftn_file_size(const std::string& path);
