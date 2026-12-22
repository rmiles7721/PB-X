/*
 * tic.hpp - file echoes (FTS-5006.001 TIC files, FSC-0087 forwarding)
 */
#pragma once
#include <functional>
#include <string>
#include "ftncfg.hpp"

struct TicStats { int received = 0, forwarded = 0, bad = 0, waiting = 0; };

/* inbound *.tic (secure inbound only): into the file areas, on to the other links */
TicStats ftn_tic_toss(FtnConfig& c, const std::string& inbound, bool secure, const std::function<void(const std::string&)>& log);
/* send a file of ours into a file echo; false + log on failure */
bool ftn_tic_hatch(FtnConfig& c, const std::string& tag, const std::string& file, const std::string& desc,
                   const std::string& replaces, const std::function<void(const std::string&)>& log);
