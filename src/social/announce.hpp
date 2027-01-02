/*
 * announce.hpp - PB-X: what the programs for the board's social media share
 * (pbxsky, pbxface): settings, log, and the announcements they make of new
 * files, badges, games, news and texts at set times.  Each network has its own
 * section of PBX.INI, its own folder and its own lists of what is known.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#pragma once
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>
#include "pbx_settings.hpp"
#include "pbx_social.hpp"

namespace social {

typedef std::string S;
extern FILE *g_log;
extern S g_dir;                                     /* DATA\SOCIAL\ or DATA\FACEBOOK\ */
extern PbxSettings g_st;
extern S g_board;
extern bool g_dry;                                  /* preview: show, keep nothing */
static const int CALL_OLD = 1800;                   /* seconds: who came longer ago isn't news */
static const int KEEP_DAYS = 3;                     /* what couldn't be sent for so long isn't news any more */
static const size_t FEED_POSTS = 20;

void say(const char *fmt, ...);                     /* screen and log; '!' in front: an error */
S strip(S s);
S low(S s);
S get(const char *k, const char *d = "");           /* from the network's section */
bool yes(const char *k);
bool readAll(const S& path, S& t);
bool writeAll(const S& path, const S& t);           /* whole or not at all */
std::vector<S> lines(const S& t);
time_t made(const S& id);                           /* when the post with this name was made */
S key(const S& name);
S plain(const S& utf8);                             /* for the callers' screens */
bool announce();
void dropHeld();

/* The command line, the board's folder and PBX.INI.  -1: go on, else the exit code.  words: what may stand there; the one
   that does comes back in what */
int setUp(int argc, char **argv, const char *tool, const std::vector<S>& words, const char *usage, S& what);
void openLog(const char *name);                     /* makes the folders too */

}
