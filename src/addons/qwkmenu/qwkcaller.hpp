/* qwkcaller.hpp - a caller's QWK packets (qwkcaller.cpp), for the QWKMENU add-on
   and pbxftp */
#pragma once
#include <functional>
#include <map>
#include <string>
#include "pbx_addon.h"
struct PbxQwkMade { long total = 0, mine = 0; std::map<int, long> upto; };
/* zip = the packet's path; 1 made, 0 nothing new, -1 it can't be made */
int  qwk_make(const PbxHost *h, const std::string& zip, PbxQwkMade& made, const std::function<void(const std::string&, long)>& each);
void qwk_mark(const PbxHost *h, const PbxQwkMade& made);
/* a reply packet: 1 taken, 0 not a packet, -1 for another board */
int  qwk_take(const PbxHost *h, const std::string& file, long& posted, long& refused);
