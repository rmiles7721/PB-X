# Door networks: BBSLink and DoorParty

## BBSLink - menu function 86

Data: the door code BBSLink gives each game (`lord`, `lord2`, `tw`, ...). PBX.INI `[BBSLink]` (pbxcfg: PB-X Settings > BBSLink): `SysCode`, `AuthCode`, `SchemeCode` (from bbslink.net), `Host` (games.bbslink.net), `Port` (23).

PB-X asks bbslink.net for a token, signs it in (`/auth.php` with the md5-signed codes, the caller's user number, screen rows and the door), and when the answer is `complete` connects the caller by telnet (as menu function 77). Problems are in the node log.

## DoorParty - menu function 87

Data: optional door code (sent as the rlogin terminal type; empty = DoorParty's own menu). PBX.INI `[DoorParty]` (pbxcfg: PB-X Settings > DoorParty): `Username`, `Password`, `BbsTag` (from DoorParty), `Host` (dp.throwbackbbs.com), `SshPort` (2022), `RloginPort` (513).

PB-X logs in to DoorParty's SSH server and opens an rlogin connection through the SSH tunnel, as DoorParty's connector program does (`<0>name<0>[BbsTag]name<0>term<0>`), so no separate connector needs to run. The caller's name has spaces as `_`.
