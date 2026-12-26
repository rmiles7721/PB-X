# Door networks: BBSLink and DoorParty

Since 26 December 2026 these are add-ons: `ADDONS\BBSLINK.DLL` and
`ADDONS\DOORPARTY.DLL` (pbxcfg, Add-ons, "Get add-ons from GitHub"). The menu
functions and settings are the same. Without the add-on a caller reads that it isn't
set up, and the node's log says which add-on is missing.

## BBSLink - menu function 86

Data: the door code BBSLink gives each game (`lord`, `lord2`, `tw`, ...). PBX.INI `[BBSLink]` (pbxcfg: PB-X Settings > BBSLink): `SysCode`, `AuthCode`, `SchemeCode` (from bbslink.net), `Host` (games.bbslink.net), `Port` (23).

PB-X asks bbslink.net for a token, signs it in (`/auth.php` with the md5-signed codes, the caller's user number, screen rows and the door), and when the answer is `complete` connects the caller by telnet (as menu function 77). Problems are in the node log.

## DoorParty - menu function 87

Data: optional door code (sent as the rlogin terminal type; empty = DoorParty's own menu). PBX.INI `[DoorParty]` (pbxcfg: PB-X Settings > DoorParty): `Username`, `Password`, `BbsTag` (from DoorParty), `CallerPassword` (below), `Host` (dp.throwbackbbs.com), `SshPort` (2022), `RloginPort` (513).

PB-X logs in to DoorParty's SSH server and opens an rlogin connection through the SSH tunnel, as DoorParty's connector program does (`<0>caller password<0>[BbsTag]name<0>term<0>`), so no separate connector needs to run. The caller's name has spaces as `_`.

**CallerPassword:** DoorParty makes an account for each caller at the first visit and keeps the password that came with it. A later visit with another password is refused ("Invalid password"). So choose one password for all callers and never change it. A board that used DoorParty before must send the same one as before: in Mystic it is the `/PASS=` of the `IR` menu command, in Synchronet the `password` of `[doorparty]` in `modopts.ini`. Empty = the caller's name, as ENiGMA does. Callers never see or type it. It isn't the `Password` of the board's own SSH account.
