# Multi Relay Chat (MRC)

Live chat with callers of other boards.  pbxd keeps one connection to the
hub for the whole board; callers join with **menu function 92** (data = a room
to start in, empty = the caller's own room, else `[MRC] Room`).

## Settings: pbxcfg, PB-X Settings, Networks, MRC (PBX.INI `[MRC]`)
| | |
|---|---|
| Enabled | Yes / No (default No).  Restart pbxd after a change |
| BBSName | this board's name on MRC; needed |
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
