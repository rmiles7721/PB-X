/*
 * areareq.hpp - echoes a link asked for that aren't here: AreaFix asks our uplinks
 *
 * The uplinks of the link's own network, in the order of FTN.INI, get a netmail to
 * their area manager, one at a time.  An uplink that says no, or that doesn't answer
 * for [FTN] RequestDays, is followed by the next one.  Meanwhile the echo is a
 * pass-through one in AREAS.BBS.  When nobody has it, it goes away again and the
 * links that wanted it are told.  What is open is in <WorkDir>\AREAREQ.DAT.
 */
#pragma once
#include <functional>
#include <string>
#include "ftncfg.hpp"
#include "ftnmsg.hpp"
#include "ftnout.hpp"

typedef std::function<void(const std::string&)> FtnLog;

/* ask for tag on behalf of from; "" = nobody to ask, else the uplink that was asked.
   file: a file echo, asked of FileFix.  Adds the echo to c.echoes (c.fileEchoes): pointers into it don't survive this */
std::string ftn_request_new(FtnConfig& c, FtnOutbound& out, const FtnAddr& from, const std::string& tag, bool file, const FtnLog& log);
bool ftn_request_open(const FtnConfig& c, const std::string& tag, bool file);
/* mail came in: it is there */
void ftn_request_mail(const FtnConfig& c, const std::string& tag, const FtnAddr& from, bool file);
/* a netmail for us: is it an area manager's answer? */
void ftn_request_answer(FtnConfig& c, FtnOutbound& out, const FtnMsg& m, const FtnLog& log);
/* who didn't answer in time */
void ftn_request_check(FtnConfig& c, FtnOutbound& out, const FtnLog& log);
