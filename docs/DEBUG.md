# PB-X debug log

See [LOGGING.md](LOGGING.md) for the log levels of every program; this is what the `Debug` level adds.

Turn it on in `DATA\PBX.INI`:

```
[Debug]
Log = C:\PB\PBXDEBUG
```

With a path right in the system folder, as here, the files go to `LOGS\`.

Take the `Log` line out (or put `;` in front of it) to turn it off.

## Files

| Program | File |
|---|---|
| pbx (each node) | `PBXDEBUG.<node>` (e.g. `PBXDEBUG.1`) |
| pbxd (monitor / telnet server) | `PBXDEBUG.PBXD` |
| pbxmail | `PBXDEBUG.PBXMAIL` |
| pbxtoss | `PBXDEBUG.PBXTOSS` |
| pbxbink | `PBXDEBUG.PBXBINK` (every binkd session line is copied in; binkd itself logs at level 7 in `BINKD.LOG` while debug is on) |
| pbxfreq | `PBXDEBUG.PBXFREQ` |
| pbxnews | `PBXDEBUG.PBXNEWS` |

## What each one logs

- **pbx**: the connection (telnet/rlogin, screen size; rlogin names are never logged), node start (working folder, caller, arguments) and end (errorlevel); every PROBOARD.LOG line (also the ones the log level hides); the login (name typed, record found, level, area, group, language); every menu loaded (which file) and every menu item run; every screen shown (the file actually used) or not found; every PEX (start, arguments, result) and the add-on tried when there is no PEX; every external program/door (command, mode, folder, exit code, seconds, whether the caller hung up); the message area list (why each area is listed or not) and the area picked; writing/replying (editor result, saved or aborted); every user record write (name, record, the name that was there, which code wrote it; one user written over another is marked `***` and also goes in PROBOARD.LOG); exit_proboard and fatal errors.
- **pbxd**: every monitor log line, and each node's full command line.
- **pbxmail, pbxnews, pbxbink (FTP)**: every protocol line in and out, and every log line. Message text isn't logged (only its size).
- **pbxtoss**: every log line, and each echomail message tossed (area, from, to, subject, MSGID, packet origin) with where it went.
- **pbxbink**: every log line, and the whole binkd session (connect, handshake, files sent/received, result) copied from BINKD.LOG as it happens, for polls and the server; `PWD` lines are cut.
- **pbxfreq**: every log line.

## Passwords

No password is written:
- login commands (AUTH, PASS, LOGIN, AUTHINFO) are cut to the command word;
- answers to a login challenge (SMTP/POP3 `334`, IMAP `+`) aren't logged;
- a wrong password is only logged when `[Logging]` is at `Debug` (LOGGING.md);
- `pass=` / `pass:` / `password=` values are replaced by `***`;
- binkd `PWD` lines are cut;
- the rlogin user fields (one of them can be a password) are never logged.
