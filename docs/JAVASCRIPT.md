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
| Display files and prompts | `\|JS<script args>\|` |

The script name can be a full path. Otherwise PB-X looks for it in
ModsDir, ExecDir, ExecDir\load and the running script's folder, with or
without `.js` added. `load()` and `require()` search the same places.

## Settings (PBX.INI `[JS]`, pbxcfg Shift-F4 -> JavaScript)

| Key | Default | What goes there |
|---|---|---|
| `QwkId` | `PBX` | `system.qwk_id`: some doors keep their players under it. Change it only before the first caller plays |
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
  - Output: `print` (Ctrl-A colour codes; `print(text, mode)` as in Synchronet, the mode does nothing), `write`, `writeln`, `crlf`, `clear`, `home`, `cleartoeol`, `clearline`, `gotoxy`, `getxy`, `up`, `down`, `left`, `right`, `center`, `strlen`, `beep`, `flush`.
  - Input: `inkey(mode, ms)`, `getkey`, `getstr`, `getnum`, `getkeys`, `yesno`, `noyes`, `pause`, `ungetstr`.
  - Files: `printfile`, `putmsg` (`P_WORDWRAP`), `ansi`.
  - Properties: `attributes` (a number or letters such as `"NYH"`), `line_counter`, `screen_rows`, `screen_columns`, `terminal`, `aborted`, `mouse_mode`, `charset`, `autoterm`. `autoterm` and `term_supports()` tell what the caller's terminal has: `USER_ANSI` and `USER_COLOR`, `USER_RIP`, `USER_NO_EXASCII`. `user.settings` has the same flags and no others.
  - Keys come back as Synchronet's `KEY_*` characters: arrows, Home, End, PgUp/PgDn, Ins, Del.
- **bbs**: `node_num`, `online`, `time_left`, `sys_status`, `logon_time`, `exec`, `log_str`, `atcode`, `mods`, `nodesync`, `hangup`.
- **user**: `number`, `alias`, `name`, `handle`, `location`, `comment`, `phone`, `gender`, `birthdate`, `ip_address`, `is_sysop`, `security.level`, `stats.*`, `compare_ars`.
- **system**: `name`, `operator`, `location`, `qwk_id`, `version*`, `platform`, `nodes`, the `*_dir` folders, `datestr`, `timestr`, `secondstr`, `matchuser`, `username`, `timer`.
- **js**: `global`, `exec_dir` (the script's folder), `startup_dir`, `exec_file`, `terminated`, `on_exit`, `gc`, `flatten_string` (does nothing).
- **File** class: `open`, `close`, `read`, `readln`, `readAll`, `write`, `writeln`, `writeAll`, `readBin`, `writeBin`, `truncate`, `remove`, `flush`, `position`, `length`, `eof`, `exists`, `date`, and the .ini functions `iniGetValue`, `iniSetValue`, `iniGetSections`, `iniGetKeys`, `iniGetObject`, `iniGetAllObjects`, `iniSetObject`, `iniRemoveKey`, `iniRemoveSection`.
- **Socket** class (TCP client): `connect`, `send`, `sendline`, `recv`, `recvline`, `poll` (`poll(t, true)`: can it send), `close`, `is_connected`, `data_waiting`, `nread`, `error`.
- **Global functions**:
  - Loading and control: `load([scope,] file, args...)` (with a scope object the file gets its own global, and its definitions end up on the scope), `require`, `exit`, `log`, `alert`.
  - Text: `format`, `printf`, `print`, `write`, `writeln`, `strftime`, `truncsp`, `truncstr`, `ascii`, `strip_ctrl`, `strip_exascii`, `word_wrap`, `base64_encode`, `base64_decode`.
  - Time and waiting: `time`, `random`, `mswait`, `sleep`.
  - Files and folders: `file_exists`, `file_isdir`, `file_remove`, `file_rename`, `file_copy`, `file_date`, `file_size`, `file_touch`, `file_getname`, `file_getext`, `file_cfgname`, `backslash`, `fullpath`, `directory`, `mkdir`, `rmdir`.

## Added 2026-12-23 (BBS side complete)

- **msg_area** (groups from MGROUPS.PB, subs by tag code) and the **MsgBase** class: open/close, get_msg_header/body/tail/index, get_all_msg_headers, save_msg (local, echo and netmail; `rcpt_list`), remove_msg, put_msg_header, first/last/total_msgs. JAM, Squish and Hudson (Squish numbers are UMSGIDs).
- **file_area** (libs from FGROUPS.PB, dirs by name) and the **FileBase** class: get, get_list, get_names, add, remove, update, dump, format_name.
- **User** class for any user (`new User(n)`), live properties with setters, `compare_ars`.
- **bbs**: the menu-type functions mapped to ProBoard menu functions (logoff, page_sysop, list_users, read/scan mail, post, file list/download/upload, menu ...), finduser, check_name, good_password, expand_atcodes, `exec_xtrn`, `xtrn_sec`.
- **@-codes** in putmsg/printfile (Synchronet codes with -L/-R/-C/-Z/-T, |n and >n), `P_NOATCODES` turns them off.
- **console**: ansi_* functions, pushxy/popxy, uselect, marquee, progress, getbyte/putbyte, ungetkeys, mnemonics, play_sound (TAP+/PB-X sound code), putmsg_boxed and more.
- **system**: node_list (ONLINE.PRO), get_node, stats (TIMELOG.PRO, BINLOG.PB), freediskspace, findstr, trashcan, filter_ip (DENYLIST.TXT), hacklog/spamlog, del_user/undel_user, check_pid/terminate_pid, popen.
- **xtrn_area**: ProBoard has no door list, so each menu file with "run a program" items (function 7) is a section and each item a program (code `<menu>_<hotkey>`; hidden ";" items are named after their program).
- **client**/**server** objects (caller's address, protocol, user; PB-X version).
- **Global functions**: md5_calc, sha1_calc, sha256_calc (hex or base64), crc16/crc32/chksum, strip_ansi, strip_ctrl_a, utf8_encode/decode (CP437), html_encode/decode, lfexpand, rot13, wildmatch, quote_msg, file_* helpers, mkpath, rmfiles, resolve_ip/host, and the **Queue** class (named queues inside the node).
- **Socket**: bind/listen/accept, connectTLS (Mbed TLS), sendBin/recvBin, peek, readline, sendfile, local/remote address properties.
- **File**: rewind, clear_error, raw_read/raw_write, iniReadAll, iniRemoveSections, iniSetAllObjects.

## Background scripts: pbxjs (2026-12-24)

Some Synchronet doors have a `service.js` that runs all the time: it lets the
computer players move and keeps the high scores (Dicewarz II, Maze Race,
Synchronetris, Gooble Gooble). `pbxjs` runs such a script without a caller:

    pbxjs [-D<system folder>] [-r] script.js [arguments]

`-r` starts it again when it ends, for example because its database isn't up
yet. pbxd starts them, PBX.INI:

    [Services]
    Run = python C:\BBS\doors\sbbs\jsondb\SSJSONDB.PY
    Run = C:\PB\pbxjs.exe -r C:\BBS\doors\sbbs\xtrn\dicewarz2\service.js C:\BBS\doors\sbbs\xtrn\dicewarz2\

The argument is the door's folder with a `\` at the end. `load(true, file, ...)`
in any script starts another pbxjs for that file, where Synchronet uses a
thread. The queue it returns, and `parent_queue`, are always empty: talk
through files or the JSON database.

## Not there (by choice, 2026-12-23 scope)

- uifc, conio, CryptContext/crypto objects, SQLite, COM ports, Archive and MQTT objects.
- Node messages/telegrams (ProBoard has none), socket events (`on`/`once` accept but never fire).
