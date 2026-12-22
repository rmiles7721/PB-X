/*
 * areafix.hpp - AreaFix (FSC-0057.003): links manage their echo subscriptions by netmail
 */
#pragma once
#include <functional>
#include <string>
#include "ftncfg.hpp"
#include "ftnmsg.hpp"
#include "ftnout.hpp"

bool ftn_is_areafix(const FtnMsg& m);      // To: AreaFix / AreaMgr
/* handle a request; the answer goes back by netmail.  true if AREAS.BBS changed (saved) */
bool ftn_areafix(FtnConfig& c, FtnOutbound& out, const FtnMsg& m, const std::function<void(const std::string&)>& log);
