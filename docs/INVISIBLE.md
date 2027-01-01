# Invisible logon

PBX.INI `[Login] InvisibleLevel = <level>` (pbxcfg: PB-X Settings, Login).
0 = off (default).  Callers of that level and up are asked "Log on
invisibly?" after their password (prompt 534).  rlogin callers aren't asked.

An invisible caller doesn't show in who's online, last callers, node
messages, the JavaScript node list, callers today, the "doing" lines
(DOES.PEX is skipped) or the Telegram and Bluesky logon / logoff posts, and doors and
PEX files that read ONLINE.PRO or BINLOG.PB don't see them either: those
files don't get the caller at all.  The real records are in
`DATA\ONLINEX.PRO` and `DATA\INVISLOG.PB`.

Always visible: to the sysop (level 255 or the sysop's name) in who's online
("Invisible") and after the last callers list (today's), on the pbxd
console, and in PROBOARD.LOG.  A script that tells others about a caller can
check `bbs.pbx_invisible`.

In a user list and in JavaScript (`user.stats.laston_date`) others see the
call before the first invisible one.  The menu items and scripts that tell
others about a caller are skipped for invisible callers: PBX.INI `[Login]
InvisibleSkip`, a list of words from the menu data (default `DOES MB-LOGIN`).

MQTT messages include invisible callers (they are for the sysop).

Still public: whatever the caller posts.
