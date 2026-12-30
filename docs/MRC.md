# Multi Relay Chat (MRC)

Live chat with callers of other boards.  pbxd keeps one connection to the
hub for the whole board; callers join with **menu function 92** (data = a room
to start in, empty = the caller's own room, else `[MRC] Room`).

## Settings: pbxcfg, PB-X Settings, Networks, MRC (PBX.INI `[MRC]`)
| | |
|---|---|
| Enabled | Yes / No (default No).  Restart pbxd after a change |
| BBSName | this board's name on MRC, 5 to 40 characters; needed.  Two programs must not use the same name at once: give PB-X its own while another board program is on MRC too |
| Host, Port, TLS | mrc.bottomlessabyss.net, 5001, Yes.  5000 without TLS |
| CAFile | certificate list (PEM) to check the hub's certificate with; empty = encrypted but not checked |
| Room, Theme | where a caller starts; `none` = no Mystic theme |
| SendIP | Yes = tell the hub each caller's IP address, as Mystic's client does.  Default No |
| InfoWeb, InfoTelnet, InfoSSH, InfoSysop, InfoText | what other boards see about yours |
| LocalPort | 5005: pbxd listens here for its own nodes, on this computer only |

## How it looks
Mystic's MRC themes work unchanged: put `mrctheme-<name>.<size>.ini` and
`mrc-<name>.<width>.ans` in the theme's `TXTFILES`.  Callers choose with
`/theme`.  Without them the screen is made from the prompts MRC_TOP, MRC_BOTTOM
and MRC_INPUT; all other texts are prompts 640-664.  See PROMPTS.md.

## What callers can type
`/?` shows it.  Unknown commands go to the hub (`/motd`, `/identify`,
`/register`, `/roompass` ...).  Settings made with `/set` are kept for each
caller, apart from `pin`.

Text from other boards is shown with its colours only; no other code in it runs.
The chat does not send a caller's name before the caller joins it.

A caller goes by his handle, never his real name; without a handle he is
`Caller_<node>`.  Names have 30 characters at most.  MRC is ASCII: accented
letters go out without the accent.  What is typed after `/identify`,
`/register`, `/roompass`, `/update password` and `/roomconfig password` shows
as stars and stays out of the debug log.

## When the hub refuses or is gone
pbxd waits 5 seconds, then twice as long each time, 15 minutes at most.  Only a
connection that lasted 10 minutes brings the wait back to 5 seconds, because
the hub may be refusing us and other programs can share our Internet address.

If the hub answers that the version is **too old**, pbxd logs `MRC: STOPPED` and
does not call again until it is restarted; callers read that the chat isn't
running.  PB-X needs an update then.

## Protocol
pbxd reports the protocol version it follows, **1.3.7**, not PB-X's own (it is
`MRC_PROTOCOL` in `src/node/pbxmrc.cpp`).  The hub takes only the current
version and the one before.  Compared with Mystic's client 1.3.7 and
Synchronet's 1.3.5: handshake, INFO*, IMALIVE, CAPABILITIES (SSL only with TLS),
STATS, SHUTDOWN; for each caller IAMHERE (every minute), TERMSIZE, BBSMETA (his
level and `InfoSysop`), USERIP (only with SendIP), USERLIST (every 20 seconds),
BANNERS, NEWROOM, NEWTOPIC, LOGOFF; from the hub HELLO, PING, USERROOM, USERNICK,
ROOMTOPIC, TERMINATE, OLDVERSION, NEWUPDATE; CTCP VERSION, TIME, PING, CLIENTINFO.
Not there: Mystic's own screens for the mentions list, the chat log download and
the list of names beside the chat.  The hub doesn't see any of those.

`tests/node/run_mrc_test.py` runs all this against a pretend hub.
