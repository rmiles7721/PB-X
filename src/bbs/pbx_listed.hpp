/*
 * pbx_listed.hpp - PB-X: the day each file came into the list of its area.
 *
 * FILES.BBS has one date, the file's own.  The day it was first listed is in
 * DATA\LISTED, one small text file for each list.  docs/UPLOADS.md
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#pragma once
#include "proboard.hpp"
#include <string>
#include <unordered_map>

typedef std::unordered_map<std::string, int> PbxListedDays;      /* NAME (A-Z in capitals) -> yyyymmdd, 0 = long ago */

std::string pbx_listed_key(const char *name);
int  pbx_day(const Date& d);                                     /* yyyymmdd, 0 when it is no date */

/* The days of an area's files.  Names that are in the list but weren't known get today; the first time it
 * looks at a list they get the date in the list, without one the file's.  false: why says what couldn't be
 * read or kept; days has what is known all the same.  fresh: how many got today. */
bool pbx_listed(FileArea& fa, PbxListedDays& days, std::string& why, int *fresh = nullptr);

/* A new version of a file that is listed already came in: it counts as new again. */
bool pbx_listed_again(FileArea& fa, const char *name, std::string& why);
