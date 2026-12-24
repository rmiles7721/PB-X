/*
 * pbxmrc.hpp - PB-X: the board's one connection to a Multi Relay Chat hub.
 *
 * pbxd keeps it (PBX.INI [MRC]); the nodes in the chat (menu function 92,
 * src/bbs/pbx_mrc.cpp) talk to pbxd over 127.0.0.1:LocalPort.  Hub packets
 * go to every one of them; theirs go to the hub with this board's name.
 */
#pragma once
#include <string>
#include <vector>
void mrc_start(const std::string& sysDir);
void mrc_stop();
std::vector<std::string> mrc_take_log();
