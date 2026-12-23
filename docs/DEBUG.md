# PB-X debug log

Turn it on in `DATA\PBX.INI`:

```
[Debug]
Log = C:\PB\PBXDEBUG
```

Take the `Log` line out (or put `;` in front of it) to turn it off.

## Files

| Program | File |
|---|---|
| pbx (each node) | `PBXDEBUG.<node>` (e.g. `PBXDEBUG.1`) |
| pbxd (monitor / telnet server) | `PBXDEBUG.PBXD` |
| pbxmail | `PBXDEBUG.PBXMAIL` |
| pbxtoss | `PBXDEBUG.PBXTOSS` |
| pbxbink | `PBXDEBUG.PBXBINK` (binkd itself also logs at level 7 in `BINKD.LOG`) |
| pbxfreq | `PBXDEBUG.PBXFREQ` |
| pbxnews | `PBXDEBUG.PBXNEWS` |

## What each one logs

- **pbx**: node start (working folder, caller, arguments) and end (errorlevel); every PROBOARD.LOG line (also the ones the log level hides); the login (name typed, record found, level, area, group, language); every menu loaded (which file) and every menu item run; every screen shown (the file actually used) or not found; every PEX (start, arguments, result) and the add-on tried when there is no PEX; every external program/door (command, mode, folder, exit code, seconds, whether the caller hung up); the message area list (why each area is listed or not) and the area picked; writing/replying (editor result, saved or aborted); every user record write (name, record, the name that was there, which code wrote it; one user written over another is marked `***` and also goes in PROBOARD.LOG); exit_proboard and fatal errors.
- **pbxd**: every monitor log line, and each node's full command line.
- **pbxmail, pbxnews, pbxbink (FTP)**: every protocol line in and out, and every log line. Message text isn't logged (only its size).
- **pbxtoss**: every log line, and each echomail message tossed (area, from, to, subject, MSGID, packet origin) with where it went.
- **pbxbink, pbxfreq**: every log line.

## Passwords

No password is written:
- login commands (AUTH, PASS, LOGIN, AUTHINFO) are cut to the command word;
- answers to a login challenge (SMTP/POP3 `334`, IMAP `+`) aren't logged;
- PROBOARD.LOG's "Wrong password" line is copied without the password;
- `pass=` / `pass:` / `password=` values are replaced by `***`.
