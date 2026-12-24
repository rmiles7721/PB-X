# QWK networking (pbxqwk)

Exchanges message areas with other boards in QWK packets, as DOVE-Net,
Synchronet and Mystic networks do.  A board can be a node (it calls a hub), a
hub (others call it), or both.

    pbxqwk                 every hub and node
    pbxqwk poll <ID>       one of them
    pbxqwk list            what is set up
    pbxqwk <ID> -all       send every message again      -none = mark all as sent

Run it from pbxcfg's Schedule, e.g. `30 pbxqwk` = every 30 minutes.
The first run for an area sends nothing old.

## Settings: pbxcfg, PB-X Settings, Networks (PBX.INI)
    [QWK]
    BBSID   = MYBBS                  our packet name, up to 8 letters
    Tagline = My BBS - mybbs.com

    [QWK Hub 1]                      a hub we call
    ID        = VERT
    Host      = dove.synchro.net     FTP address[:port]; or Directory = a folder
    User      =                      empty = our BBSID
    Password  =
    RemoteDir =                      folder on the FTP server, normally empty
    Area      = 20 2001              our area 20 = the hub's conference 2001

    [QWK Node 1]                     a board that calls us
    ID        = FRIEND
    Directory = C:\PB\QWKNET\FRIEND  we leave MYBBS.QWK here and take MYBBS.REP
    Area      = 20 2001

`g` after the numbers also passes on messages that came from another kind of
network (FidoNet, Usenet).  Without it only messages written here and messages
from other QWK links go out.

PB-X has no FTP server of its own: for boards that call us, any FTP server
whose login for that board opens in `Directory` will do.

## DOVE-Net
Ask for an account as its instructions say, enter VERT as a hub and give each
area its DOVE-Net conference number (2001 = General ...).  Check the numbers in
the CONTROL.DAT of the first packet: `DATA\QWKNET\LAST_H1.QWK`.

## What it does
* Long To/From/Subject: QWKE lines out; QWKE lines or Synchronet's HEADERS.DAT in.
* Message ids and the path (`@MSGID:`, `@REPLY:`, `@VIA:`) keep doubles and loops
  out and link answers.
* What was sent counts as sent only when the hub has taken it, or when the
  packet in the folder has been fetched.  Until then the next packet has it again.
* Private messages and netmail areas aren't exchanged.
* Votes and polls (VOTING.DAT) are ignored.

Files are in `DATA\QWKNET`: PBXQWK.LOG, PBXQWK.PTR (how far each link is),
A<area>.IDS, the last packet of each link, and BAD_* = a packet that couldn't be read.
