/*
 * pbxhooks.hpp - PB-X: pbxd sends what happens on the board to Discord, Slack
 * and other web hooks (PBX.INI [Webhook 1] ... [Webhook 5]; docs/WEBHOOKS.md)
 */
#pragma once
#include <string>
#include <vector>
void hooks_start(const std::string& sysDir);
std::vector<std::string> hooks_take_log();
