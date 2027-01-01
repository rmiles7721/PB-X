/* pbx_jampack.hpp - PB-X: upkeep of a JAM message base (pbx_jampack.cpp), for
   pbxmaint.  All of these work on a host path without extension.  The program
   itself must not have the area open (msgbase.close()). */
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct JamMsgInfo
{
   long     num = 0;
   uint32_t written = 0, received = 0, processed = 0;      /* seconds, local time */
   uint32_t attribute = 0;
};

/* the messages that are there; false + why */
bool jam_scan(const std::string& base, std::vector<JamMsgInfo>& v, std::string& why);

/* the messages that were deleted and not packed away yet: who wrote them (as in the
   message), when, and whether that was here */
struct JamGone { long num = 0; std::string from, msgid; uint32_t written = 0, processed = 0; bool local = false; };
bool jam_deleted(const std::string& base, std::vector<JamGone>& v, std::string& why);

/* marks these numbers deleted; how many */
long jam_delete(const std::string& base, const std::vector<long>& nums, std::string& why);

struct JamPacked { long live = 0, dropped = 0; long long before = 0, after = 0; };
/* takes the deleted messages out of the files.  Message numbers stay as they
   are.  1 done, 0 nothing to do, -1 not now (why): somebody has it open, it
   changed meanwhile, or it is damaged - then nothing is changed */
int  jam_pack(const std::string& base, const std::string& flag, JamPacked& p, std::string& why, bool dry = false);

/* sets the reply links: by MSGID and REPLY, else the link that is there, else
   the last message with the same subject for a "Re:".  how many headers changed, -1 + why */
long jam_link(const std::string& base, std::string& why, bool dry = false);

/* a pack that was cut off (power failure): finishes it.  flag = the file jam_pack
   writes while it copies.  true: there was one; msg says how it went */
bool jam_recover(const std::string& flag, std::string& msg);

