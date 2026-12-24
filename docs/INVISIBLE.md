# Invisible logon

PBX.INI `[Login] InvisibleLevel = <level>` (pbxcfg: PB-X Settings, Login).
0 = off (default).  Callers of that level and up are asked "Log on
invisibly?" after their password (prompt 534).  rlogin callers aren't asked.

An invisible caller doesn't show in who's online, last callers, node
messages, the JavaScript node list, callers today, the "doing" lines
(DOES.PEX is skipped) or the Telegram logon / logoff posts, and doors and
PEX files that read ONLINE.PRO or BINLOG.PB don't see them either: those
files don't get the caller at all.  The real records are in
`DATA\ONLINEX.PRO` and `DATA\INVISLOG.PB`.

Always visible: to the sysop (level 255 or the sysop's name) in who's online
("Invisible") and after the last callers list (today's), on the pbxd
console, and in PROBOARD.LOG.  A script that tells others about a caller can
check `bbs.pbx_invisible`.

Still public: the user's own record (last call date in a user list) and
whatever the caller posts.
