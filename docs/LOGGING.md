# Logs of the PB-X programs

Every program (pbx, pbxd, pbxcfg, pbxmail, pbxtoss, pbxbink, pbxfreq, pbxnews, pbxdos, pbxtext, pbxipcheck) writes its own log in `LOGS\`, next to the logs it always had (PROBOARD.LOG, PBXD.LOG ...): `PBX1.json` for node 1, `PBXD.json`, `PBXMAIL.json` and so on.

| PBX.INI [Logging] | |
|-|-|
| `Level` | `Off`, `Error`, `Warning`, `Normal` (default), `Verbose` or `Debug` |
| `PBX`, `PBXD`, `PBXCFG`, `PBXMAIL`, `PBXTOSS`, `PBXBINK`, `PBXFREQ`, `PBXNEWS` | a level for that program only; empty = `Level` |
| `Format` | `JSON` (default) or `Text` |
| `Folder` | default `LOGS` in the system folder |
| `MaxSizeKB`, `Keep` | a file that gets this big (5120) becomes `.1`, the one before `.2` ...; 5 are kept |

pbxcfg: PB-X Settings > Logging, passwords, programs > Logging. For one run: `<program> --log=debug`. pbxdos follows the node that starts it.

JSON is one object a line: `{"time":"2026-12-24T04:40:07-05:00","level":"normal","program":"pbx1","pid":3407,"node":"1","address":"127.0.0.1","user":"Tel Net","msg":"Wrong password"}`.

`Verbose` adds ProBoard's own detail lines (log levels 2 and 3); `Debug` adds everything in [DEBUG.md](DEBUG.md). `pass=...` is always cut out. What a caller typed as a wrong password is logged only at `Debug` (it is often close to the real one).

`[Debug] Log =` (DEBUG.md) still works and writes everything as plain text.

# Passwords

PBX.INI `[Login] EncryptPasswords` (default `Yes`; pbxcfg: PB-X Settings > Logging, passwords, programs > Passwords). pbxcfg says `encryption is ON` or `OFF` in the menu and in the title of the screen. Passwords are kept as PBKDF2-HMAC-SHA256 with a random salt and 200,000 rounds, in the free space at the end of the user's USERSPB.BBS record. pbxd encrypts readable ones when it starts, and a login does it too. Upper and lower case are still the same, as in ProBoard.

- Nobody can read a password any more. The sysop sets a new one in pbxcfg's user editor.
- ProBoard 2.x, and PEX files or tools that read the password field, can't use those user files.
- `@<PASSWORD>@` is what the caller typed in this call (not after an rlogin from a trusted host).
