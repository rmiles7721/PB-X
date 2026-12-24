# PB-X roadmap

The sysop's wishlist (21 Dec 2026), sorted into phases.  Each phase
builds on the ones before it.  Numbers in brackets are the wishlist
items.  Status: **done**, **started**, or blank (not started).

## Where PB-X is now

* Builds for Linux, Win32 and Win64 (CMake, GCC/MinGW) - libraries,
  tools and tests; no runnable BBS yet.
* ProBoard 2.x data files read and written exactly (users, config,
  areas, menus, languages), Hudson/JAM/Squish/*.MSG message bases.
* 16-bit PEX files run on PB-X's own x86 emulator, with ProBoard's own
  I/O, language and message code underneath (all 22 Shadowscope PEX
  files run) [5 - **started**, most done].
* About 40 of the 82 ProBoard 2.22 source files ported (`src/bbs`).

## Reference systems [1]

| System | Language / licence | Most useful for |
|--------|--------------------|-----------------|
| ENiGMA½ (github.com/NuSkooler/enigma-bbs) | Node.js, BSD 2-clause | Art/theme system, DOS doors in an embedded x86 emulator (v86), BinkP mailer, file bases with full-text search and #tags, PBKDF2 + 2FA, Z-Machine, NNTP/Gopher, IMAP/SMTP |
| ANetBBS (github.com/anetonline/ANetBBS, docs at denialbbs.duckdns.org) | Python (Flask, asyncio), SQLite | MRC bridge + web/terminal MRC, ten door back-ends incl. a Synchronet JS API shim and a bundled Mystic runtime, RSS, Telegram/IRC bridges, BinkP/QWK/TIC pollers, NodeSpy, service on/off from the web |
| Synchronet (synchro.net) | C/C++ + JavaScript | Door I/O (FOSSIL, virtual UART, DOS console), JS module API that many modern doors target, QWK networking (DOVE-Net), mail/NNTP/FTP servers, MSP/SYSTAT, PETSCII |

Code can only be copied where the licences fit PB-X's own (see
"Decisions needed"); otherwise they are design references.

## Phase 0 - a ProBoard that runs (Win32, Win64, Linux)

| | Item | Notes |
|-|------|-------|
| [2] | Win32 and Win64 builds that run | finish porting the other ~40 2.22 files: login, menus, users, file areas, chat, timers |
| [7] | Classic text menus | ProBoard already has them (.PBM menus, ANSI/ASCII/RIP screens) - keep, port MENU.CPP |
| [9] [12] | Telnet server, servers switchable on/off | first server: telnet; each server can be turned off so an external one can be used instead |
| [33] | Node manager / monitor | **done** (pbxd 0.2): one program runs the telnet server and the nodes and shows the monitor (node status, log, local logon, kick, pbxcfg); rlogin/SSH slots ready |
| | Mystic themes and menus converted | **done** (tools/mystic2pbx, all 7 themes); MPL/Python items still NOTPORT |
| | Language (theme) fallback | like Mystic's theme.ini [Fallback]: a language names a parent; a menu, screen or prompt missing from it comes from the parent, then the default language - so themes no longer need full copies |
| | Configurable login theme picker | the theme list at login comes from configuration (which languages, order, names), not hard-coded in _LOGIN.PEX |
| [3] | All date bugs | **done** - see [DATES.md](DATES.md) (JAM dates, YYYY format, import/2.30 damage, tools/pbxdatefix.py) |
| [13] [16] | Upgrade from ProBoard 2.22 / 2.30 | 2.22/2.30 data is read natively.  2.16 import dropped (sysop's decision: anyone still on ProBoard runs 2.30) |
| | Data subdirectory | **done** - CONFIG.PRO, *.PB, *.PRO, user files etc. in `<PB>\DATA\` like Mystic's DATA, not all in the ProBoard folder; old layout still read |
| | Mystic file bases imported | **done** - tools/mystic2pbx/fbases2pbx.py (1,291 areas, 443,868 files); PB-X file lists take long file names ("quoted") |
| [15] | All drop files | DOOR32.SYS, DOORDROP.INI, DOOR.SYS, DORINFOx.DEF, CHAIN.TXT, CALLINFO.BBS, PCBOARD.SYS (+USERS.SYS), SFDOORS.DAT, TRIBBS.SYS, GTUSER.BBS |

## Phase 1 - display

| | Item | Notes |
|-|------|-------|
| [4] | Every prompt and screen sysop-editable, ANSI or RIP, per terminal size | ProBoard already looks for `NAME.ANS/.AVT/.RIP/.ASC`.  **Size variants done**: `NAME.C40.ANS` for callers under 80 columns, `NAME.C132.ANS` for 132+ (same names as Mystic), falling back to `NAME.ANS`; they follow the language fallback too.  **Screens for prompts done**: a prompt (or any text) can hold `|DFname|` to show a display file, as in Mystic |
| [11] | Mystic, Renegade pipe/RG, RemoteAccess codes | **display files done** - pipe colours and the common Mystic codes, see [DISPLAY-CODES.md](DISPLAY-CODES.md); RA ^F/^K were already there.  Prompts, menu prompts and other text take the colour and information codes too |
| | Display speed code | **done** - `|DI##` works as in Mystic (00 = full speed, 01-09 = 300 baud ... 90-99 = 115200); the Mystic converter keeps it.  A in an ANS/ASC file (like Mystic's `|DI##`) that sends the rest of the file at a set baud rate, so animations and "typing" screens don't flash by |
| [17] [38] | UTF-8, PETSCII, ASCII, ANSI, Avatar, RIP, any terminal size on the fly | **UTF-8 done** for telnet: PBX.INI [Telnet] Charset = Auto/UTF-8/CP437 (pbxcfg Shift-F7); Auto tests each caller with a cursor position report; output CP437 -> UTF-8, typing UTF-8 -> CP437.  Terminal size from NAWS picks .C40/.C132 screens.  PETSCII still to do |
| [35] [36] [37] | ANSI music, Sixel, TAPS+, RIP, DDO/FX | |
| | Space bar stops a long display | **done** - the space bar (as well as ProBoard's S) stops any display file, slow `|DI##` ones too, never in the middle of an escape sequence, and resets the colours.  The telnet send buffer is kept small (16 KB) so a long screen at full speed can still be stopped on a slow link |
| [39] [47] | Text/ANSI viewer, full ANSI message editor with TheDraw fonts | could be add-ons [40] |
| [52] | CP437 + ANSI in message bodies on the web | |

## Phase 2 - doors

| | Item | Notes |
|-|------|-------|
| [6] | 16-bit DOS doors in a built-in emulator | grow the PEX CPU core into a DOS machine: 386 instructions, BIOS, timer, FOSSIL (INT 14h) and a virtual UART, EMS/XMS, text-screen capture for non-FOSSIL doors.  ENiGMA½ does this with v86 |
| [10] | Telnet out, plus a MUD-friendly telnet out | telnet and rlogin out **done** (menu functions 77/78); MUD-friendly version still to do (the MUD door written for Mystic is the model).  MUDDOOR itself runs as a DOOR32 door (`*J`); a UTF-8 caller sees a DOOR32 door's raw CP437 |
| | Lightbar door browser | native version of the Mystic doorlist MPL (reads doors.dat: categories, games, descriptions, search) |
| [25] | DoorParty, BBSLink (outbound) | rlogin/telnet out |
| [45] | Menu, program and door usage tracking | **done** - every menu choice (not the automatic items) goes in `DATA\USAGE.LOG`; `tools/pbxusage.py USAGE.LOG [--days N]` reports doors, menus, users and hours |

## Phase 3 - servers

| | Item | Notes |
|-|------|-------|
| [9] | SSH, rlogin, telnet over TLS, WebSockets | **rlogin server done** (PBX.INI [RLogin] / pbxcfg Shift-F7; same allow/deny checks; the caller still logs in as usual - automatic login from the rlogin user name is still to do).  SSH, TLS, WebSockets to do |
| [14] [20] | Web server: pages, web terminal login (like ssweb), fTelnet proxy, HTTPS temporary download URLs, file browsing | |
| [46] | Encrypted (PBKDF2) passwords, 2FA (one-time passwords / email), structured logging | 2FA **done** (2FA.md) and e-mail validation (EMAILVAL.md).  **Encrypted passwords not started** (sysop asked again 24 Dec): passwords are still stored as ProBoard 2.x does, and the online user editor shows them.  Needs a migration path for 2.x users, PEX files and tools that read the 2.x password field; the user editor must stop showing passwords.  Structured logging not started |
| | IP and country allow/deny lists | **done** for the telnet server - Mystic's ALLOWLIST/DENYLIST/IPLOCATION files, CIDR ranges, block or allow-only countries; see [ACCESS.md](ACCESS.md).  Flood banning done (FloodCalls/FloodSeconds); banning after failed logins still to do |
| [48] | Docker | |

## Phase 4 - add-ons and scripting

| | Item | Notes |
|-|------|-------|
| [22] | DLL or PEX for new add-ons | see "Add-on formats" below; DLL/.so loader done 22 Dec (src/addon/pbx_addon.h, docs/ADDONS.md) |
| [8] | JavaScript and Python 3 built in | embedded engines with a BBS API |
| [18] | Run Mystic MPL/MPY, Synchronet JS, Renegade, WWIV, PCBoard PPE, MajorBBS modules, node.js/Python doors | each is its own compatibility layer; ANetBBS's Synchronet shim and bundled Mystic runtime show one way.  Do the most-used first (Synchronet JS, Mystic MPY/MPL) |
| [41] | Install add-ons from GitHub (and custom repositories) from pbxcfg | |
| [43] | Z-Machine (Infocom) | |
| [40] | Many items here can be add-ons rather than core | |

## Phase 5 - networks and mail

The detailed FidoNet plan (standards, reference software, order of work,
testing) is in [FTN.md](FTN.md).

| | Item | Notes |
|-|------|-------|
| [23] [59] | FidoNet mailer (BinkP) and tosser, file requests, fileboxes, TIC in and out | |
| [49] [50] | QWK node and hub (HTTP endpoints, per-node conferences), DOVE-Net | |
| [21] | NNTP/Usenet gateway and import | done 22 Dec: pbxnews (docs/NEWS.md), Synchronet NewsLink rules incl. gating to echomail |
| [24] | Email: SMTP, IMAP | |
| [51] | Inter-BBS instant messages (MSP, TCP/18), SYSTAT (UDP/11), sbbsimsg.lst | |
| user 22 Dec | IPv4 and IPv6 everywhere: pbxd and every server/mailer/poller (BinkP, QWK, NNTP, SMTP/IMAP, MSP) listen on and call out over both; nodelist IPv6 flags (INO4/INO6, IPv6 addresses) | pbxd's telnet and rlogin already answer on both (22 Dec; doors get an IPv4 bridge). When we get here: help the user set up IPv6 outside the BBS (router, ISP, firewall, DNS AAAA records) |

## Phase 6 - community

| | Item | Notes |
|-|------|-------|
| [27] [28] [29] | MRC: one BBS-wide hub connection, web chat at /mrc/, terminal chat with status bar, slash commands, tab completion, colours, mentions, word wrap | |
| [30] | Live "X logged in/out" alerts on every node, terminal and web | |
| [19] | Telegram relay | done 22 Dec as the TGRELAY add-on (docs/ADDONS.md): relay into tgchat's chat log + logon/logoff posts |
| [26] | MQTT in and out | |
| [54]-[57] | RSS reader: web /rss/, terminal, shared poller, per-user unread, X-News seeded | |
| [31] | Watch It Live public page (off by default) | |
| [32] | Social posting queue for Bluesky/Mastodon (drafts only, sysop approves) | |
| [53] | Browser game centre | |

## Phase 7 - file bases

| | Item | Notes |
|-|------|-------|
| [42] [44] | Indexed file bases, full-text search, #tags, X/Y/Z modem | |
| [58] | Per-area upload permission: users / sysop / none | ProBoard has most of this |
| [60] | Descriptions from FILE_ID.DIZ, README, DESCRIPT.ION, NFO inside zip/tar/7z/rar/lha | |
| [61] | Optional ClamAV scan on upload | |

## Add-on formats [22]

* **Keep 16-bit PEX working** (done, in the emulator) so every old PEX
  still runs.  But a PEX can't be the format for new work: it is a
  16-bit DOS program with 640 KB, no sockets and no threads.
* **New native add-ons: shared libraries** (`.dll` on Windows, `.so` on
  Linux) with a small, stable C interface.  C gives a fixed binary
  interface that C, C++, Pascal, Rust and others can all use, and that
  doesn't break when PB-X is rebuilt.  The interface would start with
  the PEX functions (so porting a PEX is mostly a recompile) and add
  the modern pieces: sockets, threads, events (user logged in, message
  posted), web routes.
* **Scripts (JavaScript, Python)** on the same interface, for add-ons
  that should run anywhere without compiling, and as the base for the
  Synchronet/Mystic compatibility layers [8] [18].
* If ProBoard v4's DLL add-on interface is documented, PB-X could load
  those DLLs too.

## Decisions (settled 21 Dec 2026)

1. **Storage.** ProBoard's 2.x files stay the master copy of everything
   they hold (users, config, areas, menus, languages, message bases), so
   PROCFG, PEX files and 2.x tools keep working on the same data.
   SQLite holds only data 2.x has no place for (2FA secrets, PBKDF2
   hashes, MRC/RSS state, web sessions).  All access goes through
   classes, so a full move to SQLite stays possible later.
2. **Licence.** PB-X is GPLv3, as the ProBoard source release is.  Code
   may be taken from ENiGMA½ (BSD-2), ANetBBS (MIT; its bundled
   third-party parts under their own terms) and Synchronet
   (GPLv2-or-later; LGPL libraries), keeping their notices and checking
   each file's header.  GPLv2-only code can't be used; Mystic is closed
   (behaviour only).  MSGAPI 2.00's "not to be sold" terms aren't
   GPL-compatible, so it is to be replaced with the GPL'd Maximus
   MsgAPI.
3. **Order.** Phase 0 first.


## Done 22 Dec 2026 (night)
- Languages and menus as text: `LANG\NAME\NAME.TXT` (one line per prompt) and `MENUS\NAME.MNU` (one line per item); PB-X and pbxcfg keep the .PBL/.PBM in step (newer wins); `pbxtext`.
- Doors: `C:\PB\BATS`, the DOSC virtual C:, DOSBox-X for DOSBox doors, menus pointed at the BATS (see DOORS.md).
- pbxdos: native 16-bit DOS door emulation (FOSSIL), DOSBox-X fallback.
- rlogin: automatic login from the rlogin user names; rlogin out tested against PB-X's own server.
- Telnet out `/mud`.
- pbxd [Services]; PPEs through PPESERVER (IcyBoard); Mystic Python doors through ANetBBS's mystic_bbs layer.
- Still to do: MPL (.mpx) doors (only Mystic's own engine runs them; ANetBBS runs `mystic -y`), Synchronet JS doors (ANetBBS's shim needs Node.js), UART emulation in pbxdos for DOSXTRN doors, 386 support in pbxdos.
