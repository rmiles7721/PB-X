/*
 * scanner.hpp - pbxtoss scan: new local echomail and netmail out to the links
 */
#pragma once
#include <functional>
#include <string>
#include "ftncfg.hpp"
#include "ftnout.hpp"

class Message;
void ftn_load_msg(Message& msg, FtnMsg& m, bool route);
/* the MSGID that a message of that echo goes out with (ours aren't in the base) */
std::string ftn_own_msgid(Message& msg, const std::string& tag, const FtnAddr& aka);

struct ScanStats { int echomail = 0, netmail = 0, attaches = 0, noRoute = 0; };

/* all: scan every echo area (else only the tags in ECHOTOSS.LOG, when it exists) */
ScanStats ftn_scan(FtnConfig& c, FtnOutbound& out, bool all, const std::function<void(const std::string&)>& log);
