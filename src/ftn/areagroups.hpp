/* areagroups.hpp - the group settings of new areas (FTN.INI [New Areas]), for pbxtoss and pbxcfg */
#pragma once
#include <string>
#include <vector>

/* The groups in MsgGroup / FileGroup: names or numbers with commas between them,
   "3,10" (or "3 10") or "Fidonet, All Message Bases".  (network) = the group named
   after the link's network, as when there is nothing.  all: the names of the
   groups there are, all[n] = group n.  A name comes before a number, and may
   have a comma when there is such a group.  num 0: not there yet.
   wrong: numbers without a group, and what is more than an area can have */
#define FTN_GROUP_NETWORK "(network)"
const size_t FTN_GROUPS_MAX = 4;
struct FtnGroup { int num; std::string name; };
std::vector<FtnGroup> ftn_groups(const std::string& text, const std::vector<std::string>& all, std::vector<std::string>& wrong);
/* and back: names, for they stay right when groups move; the number where a name can't be read back or it gets too long */
std::string ftn_groups_text(const std::vector<FtnGroup>& groups, const std::vector<std::string>& all);
