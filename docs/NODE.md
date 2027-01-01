# Starting a node without pbxd

`pbx.exe` is one node.  pbxd starts it for each caller, but a batch file or
another program can do so too.

    pbx -DC:\PB -N1                        log on at this computer, node 1
    pbx -DC:\PB -N2 -H%1 -B38400           a caller somebody else answered

| | |
|---|---|
| `-D<folder>` | the PB-X system folder (else `PROBOARD=`, else the current one) |
| `-N<n>` | node number.  Use numbers pbxd doesn't: its nodes are First .. First + number of nodes - 1 |
| `-H<handle>` | the number of a connected, inheritable socket (Windows handle).  Mailers and telnet servers that answer the call themselves pass it to the BBS, often as `%1` or `*H` |
| `-B<n>` | any speed: the caller is remote.  Set by itself with `-H` |
| `-RLOGIN` | the caller speaks rlogin |
| `-RAWssh[:cols:rows]` | raw bytes, no telnet commands (the program did the encryption), and the size of the caller's window; a later size is a line `cols rows` in `NODE<n>\WINDOW.TXT` |
| `-PEER<address>` | the caller's address, when the socket isn't theirs |
| `-T<minutes>` | the next event is in so many minutes |
| `-L<level>` | lowest level that may log on |
| `--log=<level>` | see LOGGING.md |

The program ends when the call does.  Errorlevel 0 = normal end.

Sample for a mailer that calls a batch file with the socket and the node:

    @echo off
    cd /d C:\PB
    pbx.exe -DC:\PB -H%1 -N%2

What needs pbxd: scheduled events, MRC and messages between boards, MQTT, the
background part of add-ons, SSH, TLS and web callers.  `pbxtoss`, `pbxbink`,
`pbxqwk`, `pbxnews` and `pbxmail` can be run from the Windows Task Scheduler.
PB-X itself has no dial-up support; the add-on DIALUP answers modems and joins
them to the telnet port ([ADDONS.md](ADDONS.md)).
