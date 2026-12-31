/*
 * pbx_badgelist.hpp - PB-X: the badges a board has when its sysop made no list
 * of their own: "Badge = <what> <how many>;<name>;<text>" lines in PBX.INI
 * [Badges].  pbxcfg starts its editor with them.  docs/BADGES.md
 */
#pragma once
static const char *const pbx_badge_defaults[] = {
   "calls 1;First Call;You called this board.",
   "calls 10;Regular;Ten calls.",
   "calls 50;Familiar Face;Fifty calls.",
   "calls 100;Century Caller;A hundred calls.",
   "calls 500;Part of the Furniture;Five hundred calls.",
   "posts 1;First Post;Your first message.",
   "posts 10;Talker;Ten messages.",
   "posts 100;Storyteller;A hundred messages.",
   "posts 500;Keyboard Worn Out;Five hundred messages.",
   "uploads 1;First Upload;You sent a file.",
   "uploads 10;Contributor;Ten files sent.",
   "uploads 100;Librarian;A hundred files sent.",
   "downloads 10;Collector;Ten files taken home.",
   "downloads 100;Disk Filler;A hundred files taken home.",
   "hours 10;Carrier Held;Ten hours online.",
   "hours 100;Never Hangs Up;A hundred hours online.",
   "years 1;One Year Here;A year since your first call.",
   "years 5;Old Hand;Five years since your first call.",
   "years 10;Old Timer;Ten years since your first call.",
};
