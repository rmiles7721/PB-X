/*
 * ftnxfer.hpp - Mystic-style mail sessions without binkp (Directory, FTP)
 * and the per-link crash limiter.  See ftnxfer.cpp.
 */
#pragma once
#include <string>
#include "ftncfg.hpp"

/* the link's flow files: files bigger than CrashLimitKB move to its hold
   flow file (sent when the link calls us); how many moved */
int  ftn_crash_limit(const FtnConfig& c, const FtnLink& l, std::string& log);
/* Session = Directory / FTP: send our mail for the link, fetch theirs into
   the inbound; false on a problem (log says what) */
bool ftn_dir_exchange(const FtnConfig& c, const FtnLink& l, std::string& log);
bool ftn_ftp_exchange(const FtnConfig& c, const FtnLink& l, std::string& log);
