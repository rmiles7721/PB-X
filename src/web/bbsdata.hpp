/*
 * bbsdata.hpp - PB-X: what pbxweb (the web pages) and pbxpng (pictures) show
 * of the board: callers, who's online, tops, play counts.  Invisible callers
 * are never in these lists.  Names are handles, "A caller" for a user without
 * one: the real name isn't in any of them.  Text is code page 437.
 */
#pragma once
#include <string>
#include <vector>
#include "pbx_settings.hpp"

/* start the message/user code in this program: sysDir = -D's folder ("" =
   the current one); false + why.  dosDir gets the DOS name of the folder */
bool bbs_start(std::string sysDir, std::string dosDir, const char *program, std::string& why);
extern std::string bbs_sys, bbs_dos, bbs_data;        /* folders, ended with a separator */

std::string bbs_host(const std::string& dosPath);     /* the real path (right case on Linux) */
std::string bbs_trim(const std::string& s);
bool bbs_read_file(const std::string& hostPath, std::string& data);

typedef std::vector<std::string> BbsRow;              /* fields 1, 2, ... of a line */

/* last callers, newest first: handle, city, time on, date, node, handle, time off, call number */
std::vector<BbsRow> bbs_last_callers(int max);
/* node, handle, city, what they do, status ("" = online) */
std::vector<BbsRow> bbs_online();
/* is the user with this real name on (not an invisible one)? */
bool bbs_is_online(const char *name);
/* rank, door, times played, last played (DATA\DOORSTAT.CSV) */
std::vector<BbsRow> bbs_top_doors(int max);
/* what: callers, posters, uploaders, downloaders, online (minutes) - rank, handle, number, city */
std::vector<BbsRow> bbs_top_users(const std::string& what, int max);
/* the callers' numbers: calls today */
int bbs_calls_today();
