/* pbx_badges.hpp - PB-X: badges callers earn (docs/BADGES.md) */
#pragma once
#include <string>
#include <vector>

struct PbxBadge
{
   std::string what, name, text;                 /* what: calls, posts, uploads, downloads, hours, years */
   long        need = 0;
   std::string id() const { return what + std::to_string(need); }
};
bool pbx_badges_on();                             /* PBX.INI [Badges] Enabled */
std::vector<PbxBadge> pbx_badge_rules();
std::string pbx_badge_date(long record, const PbxBadge& b);      /* "20261231", "" = not earned */

std::string pbx_badge_number(long record);        /* how many this user has, as text; "" = none, or badges are off */

void pbx_badge_check();                           /* at the menu: new ones for this caller */
void pbx_badges(char *data);                      /* menu function 102 */
struct PbxBadgeNews { std::string date, realName, badge; };
std::vector<PbxBadgeNews> pbx_badge_news(size_t max);    /* the newest first */
void pbx_badge_lists(const std::string& data);    /* 102 with data: newest, leaders, counts (pbx_badgelists.cpp) */
