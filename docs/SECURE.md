# SSH, telnet over TLS, WebSockets and the certificate (PB-X, task 18)

pbxd answers these callers itself. It does the encryption (SSH: libssh;
TLS: Mbed TLS) or WebSocket framing in a thread for each caller, and
passes the plain terminal bytes to an ordinary node through a local
socket pair. The node gets `-PEER<caller's address>`, so logs and
allow/deny lists see the real address. SSH callers also get `-RAWssh`,
which means no telnet commands.

| PBX.INI | Keys (defaults) | |
|---|---|---|
| `[SSH]` | `Enabled` (No), `Port` (22), `HostKey` (DATA\SSHHOST.KEY, an RSA 3072 key made the first time) | Any SSH user name and password is accepted; the caller then logs on to the BBS as usual |
| `[TelnetTLS]` | `Enabled` (No), `Port` (992) | Telnet inside TLS (SyncTERM "Telnets", NetRunner) |
| `[WebSocket]` | `Enabled` (No), `Port` (8080), `TLSPort` (0 = off) | Binary frames both ways, for web terminals (fTelnet, xterm.js). `ws://` and `wss://` |
| `[Certificate]` | `CertFile`, `KeyFile` | PEM files. Blank = the mail server's (`[Email] CertFile / KeyFile`) |
| | `Domain`, `Email`, `RenewDaysLeft` (30), `HttpPort` (0), `Staging` (No), `Folder` (DATA\CERTS), `AcmeScript` (system folder\ssacme.py), `Python` (python) | Let's Encrypt, below |

All of these are in pbxcfg under Shift-F4 (PB-X Settings): SSH server,
Telnet over TLS, WebSocket, Certificate, and Get a new certificate now.
A change counts at once; callers who are on stay on.

## The certificate

TLS and WSS use the same certificate as the mail server unless
`[Certificate]` names other files.

To let PB-X get and renew it from Let's Encrypt:
1. Set `Domain`, and set `HttpPort = 80`. pbxd then answers Let's Encrypt's port-80 check from the certificate folder's `acme\`. Nothing else is served there.
2. Put `ssacme.py` in the system folder (it's from ssweb, `Q:\files\shadowscope\SSWEB11.ZIP`).

pbxd runs it when fewer than `RenewDaysLeft` days are left, and when pbxcfg's "Get a new certificate now" asks.
- The new `fullchain.pem` / `domain.key` are copied over `CertFile` / `KeyFile`. The old files are kept as `.old`.
- New TLS callers get the new certificate at once, mail and FTP too.
- A failed try waits 12 hours. The request's own messages are in `<Folder>\acme.log`.

With PB-X's web server on (docs/WEB.md), its port 80 answers the check and
`HttpPort` stays 0.

Only one program can answer on port 80. If ssweb already does (and gets its own certificate), leave `HttpPort` at 0 and point `CertFile` / `KeyFile` at ssweb's `certs\fullchain.pem` and `certs\domain.key`.
