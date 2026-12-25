/* pbx_qwkpacket.hpp - PB-X: a caller's QWK packets (pbx_qwkmail.cpp), for menu
   function 98 and pbxftp.  They work on `user`; msgbase must be open. */
#pragma once
#include <functional>
#include <map>
#include <string>
struct PbxQwkMade { long total = 0, mine = 0; std::map<int, long> upto; };
std::string pbx_qwk_id();
int  pbx_qwk_make(const std::string& zip, PbxQwkMade& made, const std::function<void(const std::string&, long)>& each);
void pbx_qwk_mark(const PbxQwkMade& made);
int  pbx_qwk_take(const std::string& file, long& posted, long& refused);
