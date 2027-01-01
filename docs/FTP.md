# FTP server (pbxftp)

pbxd starts `pbxftp` and keeps it running when `[FTP] Enabled = Yes`.  Callers
log in with their BBS name (or handle) and password; there is no anonymous
login.  In pbxcfg: Shift-F4, Networks, FTP server.

## What a caller sees

| | |
|---|---|
| `/<group>/<area>/` | the file areas the caller has access to, by level, flags and age. Only files of the area's list |
| `/Uploads/` | new files are put here |
| `/<BBSID>.QWK` | the caller's new messages (areas of the combined / new scan selection). It is made when it is asked for; when it has arrived, the messages count as read. Not there when nothing is new |
| `/<BBSID>.REP` | put the reply packet here: its messages are posted |

Areas that belong to every group are in the folder `General`.  Characters a file
name can't have become `-`.  Names are UTF-8.

Downloads count for the caller's day limit and in DOWNLOAD.LOG, uploads get the
same checks as on the BBS (doubles, virus scan, approval, docs/UPLOADS.md).  The
description comes from inside the archive (FILE_ID.DIZ, README...).  Nobody can delete, rename or change files.

**Two-factor login:** the caller types the password, a space and the 6-digit code.

**Boards of a QWK network** (`[QWK Node N]` with a `Password`) log in with their
ID and that password and see only their packet folder (docs/QWK.md).

## Settings

```
[FTP]
Enabled        = No
Port           = 21
PassivePorts   = 60000-60100     ; one connection for each list and file
PassiveAddress =                 ; behind a router: the name or address outside
RequireTLS     = No              ; Yes: nobody logs in without TLS
Level          = 0               ; callers from this level
MaxCalls       = 20              ; connections, all together
PerAddress     = 3               ; from one address
IdleMinutes    = 5
QWK            = Yes
Uploads        = Yes
UploadLevel    = 0
UploadArea     = 0               ; 0 = the upload folder of pbxcfg
MaxUploadMB    = 50
```

A change counts at once; calls that are on stay on.  The router sends `Port` and `PassivePorts` to this
computer.  Set `PassiveAddress` then (for example `bbs.example.com`): programs
that use PASV are told that address.  Callers in the local network get the
computer's own.

**TLS:** with a certificate (docs/SECURE.md) `AUTH TLS` works, "explicit FTP over
TLS" in most programs.  Without TLS the password goes over the line readable, as
with telnet.

Active mode (PORT) only connects back to the caller's own address.  The allow
and deny lists, country block and flood ban of docs/ACCESS.md count here too, and
after ten wrong logins in 15 minutes an address has to wait.  A wrong password
counts for the account lock of the BBS.

Log: `LOGS\FTP.LOG`.  Test: `tests/web/run_ftp_test.py`.
