/*
 * pbxmsp.hpp - PB-X: instant messages between BBSes (as Synchronet's):
 * Message Send Protocol 2 (RFC 1312, TCP and UDP port 18) and Active Users
 * (RFC 866, TCP and UDP port 11).  PBX.INI [MSP].
 */
#pragma once
#include <string>
#include <vector>
#include <ctime>
/* name: the handle */
struct MspUser { int node = 0; std::string name, action; time_t since = 0; };
void msp_start(const std::string& sysDir, const std::string& dataDir);
void msp_users(const std::vector<MspUser>& v);     /* who is on, from pbxd's main loop */
void msp_stop();
std::vector<std::string> msp_take_log();
