# JavaScript in PB-X (Synchronet-style API)

PB-X runs JavaScript with **QuickJS-ng** (MIT, `src/ext/quickjs`). Scripts
see the objects a Synchronet script sees, so Synchronet JavaScript doors
and modules can run on PB-X unchanged.

Tested with an unmodified Synchronet door, **Good Time Trivia**
(`xtrn/gttrivia`): playing, clues, quitting, high scores (`scores.json`).
Its network score server works through the `Socket` class when one is
reachable.

## Running a script

| Where | How |
|---|---|
| Menu | Function **81 - Run JavaScript module**. Data: the script and its arguments, e.g. `gttrivia/gttrivia.js` or `C:\PB\JS\mods\game.js one two` |
| Display files and prompts | `|JS<script args>|` |

The script name can be a full path. Otherwise PB-X looks for it in
ModsDir, ExecDir, ExecDir\load and the running script's folder, with or
without `.js` added. `load()` and `require()` search the same places.

## Settings (PBX.INI `[JS]`, pbxcfg Shift-F7 -> JavaScript)

| Key | Default | What goes there |
|---|---|---|
| `ExecDir` | `<system>\JS\exec\` | Synchronet's `exec` folder: its `load\` subfolder holds the libraries scripts load (`sbbsdefs.js`, `key_defs.js`, `dd_lightbar_menu.js`, `json-client.js` ...) |
| `ModsDir` | `<system>\JS\mods\` | Doors and modules, each in its own folder if you like |
| `DataDir` | `<system>\JS\data\` | `system.data_dir` (scripts keep their files here) |

**Synchronet's library files are not part of PB-X.** Copy Synchronet's
`exec\load\*.js` (from a Synchronet install, or from
https://gitlab.synchro.net/main/sbbs/-/tree/master/exec/load) into
`ExecDir\load\`. A door needs the ones it `load()`s or `require()`s.
gttrivia, for example, needs `sbbsdefs.js` and the files that one requires
(`nodedefs.js`, `smbdefs.js`, `userdefs.js`, `cga_defs.js`,
`key_defs.js`), plus `cp437_defs.js`, `json-client.js`, `json-sock.js`,
`dd_lightbar_menu.js`, `mouse_getkey.js`, `utf8_cp437.js`,
`unicode_cp437.js`, `ansiterm_lib.js` and `syncdata.js`.

## What's there

- **console**:
  - Output: `print` (Ctrl-A colour codes), `write`, `writeln`, `crlf`, `clear`, `home`, `cleartoeol`, `clearline`, `gotoxy`, `getxy`, `up`, `down`, `left`, `right`, `center`, `strlen`, `beep`, `flush`.
  - Input: `inkey(mode, ms)`, `getkey`, `getstr`, `getnum`, `getkeys`, `yesno`, `noyes`, `pause`, `ungetstr`.
  - Files: `printfile`, `putmsg` (`P_WORDWRAP`), `ansi`.
  - Properties: `attributes` (a number or letters such as `"NYH"`), `line_counter`, `screen_rows`, `screen_columns`, `terminal`, `aborted`, `mouse_mode`, `charset`.
  - Keys come back as Synchronet's `KEY_*` characters: arrows, Home, End, PgUp/PgDn, Ins, Del.
- **bbs**: `node_num`, `online`, `time_left`, `sys_status`, `logon_time`, `exec`, `log_str`, `atcode`, `mods`, `nodesync`, `hangup`.
- **user**: `number`, `alias`, `name`, `handle`, `location`, `comment`, `phone`, `gender`, `birthdate`, `ip_address`, `is_sysop`, `security.level`, `stats.*`, `compare_ars`.
- **system**: `name`, `operator`, `location`, `qwk_id`, `version*`, `platform`, `nodes`, the `*_dir` folders, `datestr`, `timestr`, `secondstr`, `matchuser`, `username`, `timer`.
- **js**: `global`, `exec_dir` (the script's folder), `startup_dir`, `exec_file`, `terminated`, `on_exit`, `gc`.
- **File** class: `open`, `close`, `read`, `readln`, `readAll`, `write`, `writeln`, `writeAll`, `readBin`, `writeBin`, `truncate`, `remove`, `flush`, `position`, `length`, `eof`, `exists`, `date`, and the .ini functions `iniGetValue`, `iniSetValue`, `iniGetSections`, `iniGetKeys`, `iniGetObject`, `iniGetAllObjects`, `iniSetObject`, `iniRemoveKey`, `iniRemoveSection`.
- **Socket** class (TCP client): `connect`, `send`, `sendline`, `recv`, `recvline`, `poll`, `close`, `is_connected`, `data_waiting`, `nread`, `error`.
- **Global functions**:
  - Loading and control: `load([scope,] file, args...)` (with a scope object the file gets its own global, and its definitions end up on the scope), `require`, `exit`, `log`, `alert`.
  - Text: `format`, `printf`, `print`, `write`, `writeln`, `strftime`, `truncsp`, `truncstr`, `ascii`, `strip_ctrl`, `strip_exascii`, `word_wrap`, `base64_encode`, `base64_decode`.
  - Time and waiting: `time`, `random`, `mswait`, `sleep`.
  - Files and folders: `file_exists`, `file_isdir`, `file_remove`, `file_rename`, `file_copy`, `file_date`, `file_size`, `file_touch`, `file_getname`, `file_getext`, `file_cfgname`, `backslash`, `fullpath`, `directory`, `mkdir`, `rmdir`.

## Not there yet

- Message and file bases: `msg_area`, `file_area` and `xtrn_area` exist but are empty, and there's no `MsgBase` or `FileBase`. Scripts that post scores to sub-boards skip that part (gttrivia logs "invalid sub-board code").
- `server`/`client` objects (Synchronet service scripts), `Queue`, `User` class for other users, `bbs` menu/message functions, node messages, `console.term_supports` details.
- `@-codes` in `putmsg`/`printfile` (only Ctrl-A codes are done).
