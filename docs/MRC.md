# Multi Relay Chat (MRC)

Live chat with callers of other boards.  pbxd keeps one connection to the
hub for the whole board; callers join with **menu function 92** (data = a room
to start in, empty = the caller's own room, else `[MRC] Room`).

## Settings: pbxcfg, PB-X Settings, Networks, MRC (PBX.INI `[MRC]`)
| | |
|---|---|
| Enabled | Yes / No (default No).  A change counts at once: pbxd calls the hub again, callers stay in the chat |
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
and MRC_INPUT; all other texts are prompts 640-664 and 823-829.  See PROMPTS.md.

The names of who is in the room: a Mystic theme shows them in its own place
(`NICKTL`, `NICKBL`).  Without a theme they have a column at the right, on
screens of 100 columns or more; `/set names off` gives that room to the chat.

## What callers can type
`/?` shows it.  Unknown commands go to the hub (`/motd`, `/identify`,
`/register`, `/roompass` ...).  Settings made with `/set` are kept for each
caller, apart from `pin`.

* `/mentions` lists where the caller's name was said since the last look.
* `/dlchatlog` sends what was said in this visit as a text file, MRCCHAT.TXT.
  It is made for the download and deleted after it; the board keeps no chat log.
  The board's download hours count here too.

A room name keeps its capitals: `MyRoom` and `myroom` are two rooms.

## Registered names and "Invalid trust"
A handle can be registered on the hub with `/register password`.  The hub then
wants `/identify password` before that handle may join a room.  It remembers it,
as far as known for 30 days, for **handle + board name + the board's Internet
address**; so it asks again after `BBSName` or the address has changed.  Until
then it says "Invalid trust for this connection", and the topic stays empty.
After a successful `/identify` PB-X joins the room again by itself, and the hub
sends the topic.

Text from other boards is shown with its colours only; no other code in it runs.
The chat does not send a caller's name before the caller joins it.

A caller goes by his handle, never his real name; without a handle he is
`Caller_<node>`.  Names have 30 characters at most.  MRC is ASCII: accented
letters go out without the accent.  What is typed after `/identify`,
`/register`, `/roompass`, `/update password` and `/roomconfig password`, also
behind `/quote`, shows as stars.  The debug log has only the first word of what
a caller sends to the hub as a command, and the chat log has none of it.

## When the hub refuses or is gone
pbxd waits 5 seconds, then twice as long each time, 15 minutes at most.  Only a
connection that lasted 10 minutes brings the wait back to 5 seconds, because
the hub may be refusing us and other programs can share our Internet address.

If the hub answers that the version is **too old**, pbxd logs `MRC: STOPPED` and
does not call again until it is restarted or `[MRC]` changes; callers read that the chat isn't
running.  PB-X needs an update then.

## Protocol
pbxd reports the protocol version it follows, **1.3.7**, not PB-X's own (it is
`MRC_PROTOCOL` in `src/node/pbxmrc.cpp`).  The hub takes only the current
version and the one before.  Compared with Mystic's client 1.3.7 and
Synchronet's 1.3.5: handshake, INFO*, IMALIVE, CAPABILITIES (SSL only with TLS),
STATS, SHUTDOWN; for each caller IAMHERE (every minute: ACTIVE, or AWAY after 10
minutes without a key), TERMSIZE, BBSMETA (his
level and `InfoSysop`), USERIP (only with SendIP), USERLIST (every 20 seconds),
BANNERS, NEWROOM, NEWTOPIC, LOGOFF; from the hub HELLO, PING, USERROOM, USERNICK,
ROOMTOPIC, TERMINATE, GOODBYE, OLDVERSION, NEWUPDATE; CTCP VERSION, TIME, PING, CLIENTINFO.
pbxd says who the board is only after the hub's HELLO (or 10 seconds without
one), and callers can talk from then on.

The names, the mentions list, the chat log and the order of the first lines
follow ANetBBS's MRC client (github.com/anetonline/anetbbs, MIT licence).

`tests/node/run_mrc_test.py` runs all this against a pretend hub.
