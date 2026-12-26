/*
 * autoarea.hpp - makes a message or file area for an echo that isn't known
 * here yet, when it comes from a link that may do that.
 *
 * FTN.INI [New Areas] has the settings, a [Link ...] section can have the same
 * keys for that link only:
 *   CreateAreas = Yes        echomail; Pass-through: no area, only for the links
 *   MsgGroup    = fsxNet     name of the message group (made when missing)
 *   ReadLevel, WriteLevel, SysopLevel, MaxMsgs (0 = no limit), KillDays,
 *   MsgFolder, Origin, Names (real name or handle; Auto = by the zone)
 *   CreateFileAreas = Yes    files (TIC)
 *   FileGroup, FileLevel, FileFolder (a folder per area is made in it)
 */
#pragma once
#include <functional>
#include <string>
#include "ftncfg.hpp"

std::string ftn_echo_tag(const std::string& s);      /* upper case, or "" when it can't be a tag */

/* sure: l really sent it (a pass-through echo isn't made on a guess).
   the new echo, linked to l; nullptr: not allowed, or it can't be made (logged) */
FtnEcho *ftn_new_echo(FtnConfig& c, const FtnLink& l, const std::string& tag, const std::function<void(const std::string&)>& log, bool sure = true);
FtnEcho *ftn_new_fileecho(FtnConfig& c, const FtnLink& l, const std::string& tag, const std::string& desc, const std::function<void(const std::string&)>& log);
