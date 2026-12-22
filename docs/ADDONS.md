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
| `event(name, arg)` | node | `"logon"` and `"logoff"`, arg = user name |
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
* **Posts** (nodes): "X logged on/off" with bbspost.cfg's settings
  (`telegram_enabled`, `post_logon`, `post_logoff`, `logon_text`,
  `logoff_text` with `{user}` `{bbs}` `{time}`, `skip_users`, `tags`,
  `max_per_day`; counter `DATA\TGPOST.CNT`).  Posts run on a thread and give
  up after 15 seconds, so the node never waits for the network.
* **Menu**: function 60, data `TGRELAY TEXT <message>` posts a message.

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
