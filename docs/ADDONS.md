# PB-X add-ons (loadable DLL / .so)

An add-on is a shared library in the `ADDONS` folder of the ProBoard
system directory: `ADDONS\NAME.DLL` on Windows, `ADDONS/name.so` on Linux.
PB-X loads the ones PBX.INI names:

```
[Addons]
Load = TGRELAY            ; one name per line, or several on a line
```

The interface is one C header, [`src/addon/pbx_addon.h`](../src/addon/pbx_addon.h).
The add-on exports one function, `pbx_addon_entry()`, which returns a
`PbxAddon` table.  Every entry may be NULL:

| Entry | Called by | When |
|-------|-----------|------|
| `load(host)` | pbxd and every node | after loading; `host` has the paths, the log, PBX.INI values and (on a node) the caller |
| `start()` / `stop()` | pbxd | a background service on the add-on's own threads (stop must end them) |
| `event(name, arg)` | node | `"logon"` and `"logoff"`, arg = the user's real name; for anything others see, use `user_text("alias")` |
| `run(args)` | node | menu function 60 (Run SDK file) with data `NAME args` when there is no `NAME.PEX` |
| `unload()` | both | last; finish any threads |

The host gives the add-on (`PbxHost`): `sys_dir`, `data_dir`, `addon_dir`,
`node` (0 in pbxd), `log()`, `setting(section, key)` from PBX.INI, and on
a node `write()` (ProBoard and Mystic `|xx` colour codes), `get_key(ms)`,
`get_line()`, `user_name()`, `user_level()`.

Rules: C interface only (build the add-on with any compiler); new host
functions are only ever added at the end of `PbxHost` (check `host->size`);
an exception never crosses into an add-on (when the caller hangs up during
`run()`, the caller functions return -2 and PB-X ends the call after
`run()` returns); don't hold up `event()`/`run()` - do network work on a
thread and finish it in `unload()`.

Windows add-ons should link their runtime statically (MinGW:
`-static -static-libgcc -static-libstdc++`) so the DLL needs nothing else.

## Loaded when used

Only add-ons that listen (event(), start(), such as TGRELAY and WEATHER) need
to be in PBX.INI `[Addons] Load`.  One that a menu item runs is loaded when it
is run and unloaded right after, as a PEX is.  `[Addons] LoadOnUse = No` turns
that off.  pbxcfg's add-on list shows which is which.

Since 24 Dec 2026 PbxHost also has user_record, user_theme, user_screen,
run_function (run a menu function), send_file and set_status (the text in who's online); check `host->size` before
using them, so the add-on still works in an older PB-X.

## TGRELAY - Telegram (src/addons/tgrelay)

The Shadowscope Telegram relay and logon/logoff posts, built in.  It does
what `tgrelay.py` and `bbspost.py` do on the Mystic board, with the same
files, so the "Chat on Telegram" door (`tgchat.py`) works unchanged:

* **Relay** (pbxd): long-polls the bot and appends each group message to
  the chat log, one JSON object per line
  (`{"t": ..., "src": "tg", "name": ..., "text": ...}`).  History older than
  `Days` is dropped at start and daily.  The offset is kept in
  `DATA\TGRELAY.OFF`.  Telegram lets only ONE program read a bot: never run
  this and `tgrelay.py` with the same bot at the same time (409).
* **Posts** (nodes): "X logged on/off", X being the caller's handle ("A caller"
  without one, never the real name), with bbspost.cfg's settings
  (`telegram_enabled`, `post_logon`, `post_logoff`, `logon_text`,
  `logoff_text` with `{user}` `{bbs}` `{time}`, `skip_users` (handles or
  real names), `tags`,
  `max_per_day`; counter `DATA\TGPOST.CNT`).  Posts run on a thread and give
  up after 15 seconds, so the node never waits for the network.
* **Menu**: function 60, data `TGRELAY TEXT <message>` posts a message.
  `TGRELAY SAY <message>` (1.2) is the caller talking: `[BBS] <handle>: <message>`,
  also into the chat log, without `tags` and `max_per_day`; it waits for Telegram's
  answer. C under a node message uses it ([NODEMSG.md](NODEMSG.md#what-c-does)).

```
[Telegram]
Config  = c:\mystic\python\bbspost.cfg     ; default DATA\TELEGRAM.CFG
ChatLog = c:\mystic\data\tgchat\chat.log   ; default DATA\TGCHAT\CHAT.LOG
Relay   = Yes                              ; default No
Posts   = Yes                              ; default Yes
Days    = 30
ApiBase = https://api.telegram.org         ; only for testing
```

Its own log: `DATA\TGRELAY.LOG` (errors also go to PROBOARD.LOG / the
monitor).  The bot token is never written to a log.

HTTPS: WinHTTP on Windows (part of Windows), the `curl` program on Linux.
Windows 7 needs update KB3140245 for TLS 1.2, which Telegram requires.

Test: `tests/addon/run_tgrelay_test.sh` (ctest `smoke_tgrelay`) runs it
against `tests/addon/mock_telegram.py`, a pretend Bot API.

## Installing add-ons from GitHub

pbxcfg, Add-ons (Shift-F6), "Get add-ons from GitHub" lists the zips in a
repository: first the ones in its folder `addons`, then those of its releases.
Choose one, look at what is in it, and install it. PB-X's own are in
[`addons`](../addons/README.md). More repositories:
`[Addons] Repository = owner/name`, one a line, or "(another repository)".

What a zip may hold, at any depth:

| In the zip | Goes to |
|---|---|
| `NAME.DLL` (`NAME.so` on Linux), `NAME.SET` | `ADDONS` |
| files in a folder `NAME` (the add-on's name) | `ADDONS\NAME` |
| `*.PEX` | `PEX` |
| files named in its `PBXADDON.INI` | where that says |

`PBXADDON.INI`:

```
[Files]
MAGIC8.INI = DATA            ; a file (its path in the zip) = a folder
TODAY/*    = DATA/TDIH       ; all of a folder
TDIH.INI   = PBX.INI         ; sections to add to PBX.INI, if it hasn't got them
[Install]
; shown afterwards, up to 6 lines
Note = Menu item: function 60, data MAGIC8
```

Folders allowed: `ADDONS`, `PEX`, `DATA`, `TXTFILES`, `JS/MODS`, `ZGAMES`, and
folders in them. Other files are not installed.

A file of yours that is there already stays, and the new one is put next to it as
`.NEW`; one that is the same is left alone. Replaced programs (DLL, PEX, `.js`,
`.py`) are kept as `.OLD`, and so is PBX.INI. With `WIN32` and `WIN64` programs in
one zip, the right one is taken. Refused: a zip without a program for this kind of
PB-X, a file name that leaves the folder, and a download that doesn't match
GitHub's checksum. `FILE_ID.DIZ` is shown before installing. An add-on is a program
with full access: install only what you trust.

To describe the zips in a folder `addons`, put an `INDEX.TXT` there: on each line a
zip's name and its text. `tools/addonzips.py` makes PB-X's folder.

Test: `tests/addon/run_addonget_test.py` (ctest `addonget`).

## WEATHER - the weather bar and screen (src/addons/weather)

pbxd fetches the weather from [Open-Meteo](https://open-meteo.com) (no account,
no key) and writes display files: a one-line bar for a menu, a full screen for 80
columns, and one for 40. When the weather can't be fetched, the old files stay.

1. Copy `WEATHER.DLL`, `WEATHER.SET` and the folder `WEATHER` to `ADDONS`.
2. pbxcfg, Add-ons: load `WEATHER`, open its settings, and set the town and its
   latitude and longitude.
3. In `ADDONS\WEATHER\WEATHER.INI`, make one `[Screen N]` for each display file:
   `File` (from the system folder, or a whole path), `Template`, `Language`,
   `Palette`; for a bar also `Row`, `Col` and `Width`.
4. Save; pbxd starts the add-on again with it. Show the files from a menu as any other (function 5).

Everything callers see can be edited: layout in the `.TPL` files, words in the
`.LNG` files (English, Spanish, German), colours in the `[Palette ...]` sections.
Menu function 60 with data `WEATHER` fetches at once.

Test: `tests/addon/run_weather_test.py` (ctest `weather`), against a pretend
Open-Meteo.

## DIALUP - modems and serial cables (src/addons/dialup)

Runs in pbxd: a thread for each line sets the modem up, answers it, and joins the
call to a telnet port (PB-X's own unless `Host`/`Port` say otherwise). Settings:
`ADDONS\DIALUP\DIALUP.INI`, `[Dialup]` for line 1 and what all lines share,
`[Line 2]` and so on for what is different. Manual: `src/addons/pkg/DIALUP/DIALUP.DOC`.

It offers the telnet options TERMINAL SPEED (32) and SEND LOCATION (23: caller ID),
as Synchronet's SEXPOTS does. A node takes these from this computer (127.0.0.1,
::1) only: the speed becomes the caller's speed, the caller ID goes to its log. So
SEXPOTS can be used with PB-X too. pbxd's flood ban leaves this computer out.

Test: `tests/addon/run_dialup_test.py` (ctest `dialup`), with a pretend modem.

## BBSLINK, DOORPARTY, QWKMENU - menu functions 86, 87 and 98

Parts of pbx until 26 December 2026. The menu functions run the add-on, so menus
don't change. Settings: PBX.INI `[BBSLink]` and `[DoorParty]`, as before
([DOORNETS.md](DOORNETS.md), [QWK.md](QWK.md)).

## VOTE - voting booth, TIMEBANK - time bank

Menu function 60, data `VOTE` (also `NEW`, `RESULTS`, `ADD`, `DELETE`, `CHECK`, or a
question's number) and `TIMEBANK` (also `DEPOSIT`, `WITHDRAW`). Settings and words
are in `ADDONS\VOTE` and `ADDONS\TIMEBANK`; the manuals are in `src/addons/pkg`.
Their words are in `<THEME>.LNG`, with `ENGLISH.LNG` for what a theme hasn't got
(`src/addons/common/addontext.hpp`, for your own add-ons too).

Test: `tests/addon/run_booth_test.py` (ctest `booth`).

## WEBSITES - saved web sites

Menu function 60, data `WEBSITES`, or `WEBSITES mysite` for the site in the folder
`mysite`. Callers read copies of web sites that HTTrack or wget left on the disk, as
pages of text with a light bar on the links; nothing is fetched. Settings, in pbxcfg
or `ADDONS\WEBSITES\WEBSITES.INI`: the folder with the sites (a folder for each,
`SITES.TXT` there gives them names) and whether links have numbers. Words and
colours: `<THEME>.LNG`. Nothing outside a site's folder can be read: every name is
worked out from that folder, and links and junctions in it are passed over. A junction
in the sites' folder itself is a site, for one on another drive. How to
save a site: `src/addons/pkg/WEBSITES/WEBSITES.DOC`.

Test: `tests/addon/run_websites_test.py` (ctest `websites`).

## HAVIEW - Home Assistant for callers

Menu function 60, data `HAVIEW <name>`. Shows callers a screen that Home Assistant made:
3D printers, thermostat, media players, anything it knows. An automation there sends the
screen over MQTT as a few lines of JSON, `pbxd` keeps it in `DATA\HA\<name>.JSN`
([MQTT.md](MQTT.md#subscriptions-mqtt-sub-1--mqtt-sub-8)), and the add-on draws it, in one
or two columns for 40, 80 and 132 columns, in the theme's language. A new screen needs no
change in PB-X: another page in the automation and another menu item.

A screen can name pictures (a print preview, a camera): the add-on fetches them from Home
Assistant when a caller asks and shows them as Sixel, `HAVIEW <name> /PIC` at once. It
fetches only from the address in its settings, and the message itself has the short-lived
key for the picture, so no Home Assistant password or token is stored on the board.
Settings, in pbxcfg or `ADDONS\HAVIEW\HAVIEW.INI`: Home Assistant's address, the folder,
after how many minutes a screen is called old, the pictures' width and colours. What a
message looks like, with an automation to start from: `src/addons/pkg/HAVIEW/HAVIEW.DOC`.
Who may see it is up to the menu item (level, flags).

Tests: `tests/addon/run_haview_test.py`, `tests/node/run_mqtt_files_test.py` (ctest
`haview`, `mqtt_files`).

## New host functions (26 December 2026)

`prompt`, `ask`, `config`, `user_text`, `user_get`, `user_set`, `link_write`,
`link_read`, `area_count`, `area_get`, `set_last_read`, `msg_read`, `msg_post`: see
`pbx_addon.h`. Check with `PBX_HOST_HAS(host, name)` before using one.
