# Doors on PB-X

## Where things are (C:\PB, and the same under C:\PBX64)

| Folder | What |
|--------|------|
| `BATS\` | PB-X copies of every door batch file the BBS's door list uses (`tools/doors/pbxbats.py`); the doors' own files are never changed |
| `BATS\DOS\` | DOS batch files of NetFoss / DOSXTRN doors (8.3 names), run inside the emulator |
| `BATS\DOORMAP.TXT` | Mystic door command -> PB-X command |
| `DOSC\` | the "C:" doors see: `BBS` (link to Q:\), `MYSTIC\DOORS` (link to Q:\doors), `MYSTIC\TEMPn` (node n's drop files), `APPS` (BNU) |
| `SCRIPTS\` | `pbxmpy.py` + `mystic_bbs.py` for Mystic Python doors |
| `PPESERVER\` | PCBoard PPE games (IcyBoard engine), started by pbxd ([Services] in PBX.INI) |

Drop files: pbx `-U<PB>\DOSC\MYSTIC\TEMP#` (PBXD.BAT) writes DOOR32.SYS, DOOR.SYS,
DORINFO1.DEF, CHAIN.TXT, CALLINFO.BBS, PCBOARD.SYS, SFDOORS.DAT, DOORFILE.SR,
TRIBBS.SYS, DOORDROP.INI there, i.e. where the doors look for Mystic's
C:\MYSTIC\TEMPn.

`BATS\SETUP-DOSC.BAT` has to be run once, as Administrator, to make the two links.

## How each kind of door runs

| Mystic | PB-X |
|--------|------|
| DD door.bat (DOSBox, socket = COM1) | `BATS\<DOOR>.BAT *# *K` - DOSBox-X with `BATS\DOORBOX.CONF` |
| DD nf.bat (NetFoss, NTVDM) | `BATS\PBXNF.BAT *# *K <DOS bat>` - **pbxdos** (PB-X's own DOS emulator, FOSSIL to the caller), DOSBox-X + BNU if pbxdos can't run it |
| DOSXTRN / RGFOSSIL /V (own UART code) | `BATS\PBXDX.BAT` - DOSBox-X, socket = COM1 |
| D3 (DOOR32, Windows) | `*J <exe>` as is |
| DS / GY Python | `python ...` / `python SCRIPTS\pbxmpy.py *U <script>` (stdio) |
| IR (rlogin out) | function 78 (PPEs through PPESERVER: `/term=ppe=<name>`) |
| IT (telnet out) | function 77; `/mud` = line mode for MUDs |

## pbxdos

`pbxdos [-H<socket>] [-M<X>=<dir>] [-M<X>:\<folder>=<dir>] [-D<X>:\<dir>] [-S] [-V] PROGRAM [args]`

An 8086/80286 CPU with DOS 5 services, EXEC, a batch-file interpreter, the
BIOS timer, keyboard and text screen, and a FOSSIL driver (INT 14h) wired to
the caller.  `-S` sends screen output (DOS / BIOS teletype) to the caller as
well (stdio doors).

386 instructions: when a door uses one (32-bit registers, the 66h/67h
prefixes, FS/GS, 0Fh opcodes) the door carries on from that instruction in
libx86emu (src/ext/libx86emu, permissive licence), with the same memory and
the same DOS/BIOS code, and stays there for the rest of the run.  Doors that
never use one run on the 8086/286 core exactly as before.

Serial ports: COM1 (3F8h, IRQ 4) and COM2 (2F8h, IRQ 3) are 16550 UARTs
wired to the caller, with the interrupt controller's mask and EOI, so doors
that drive the serial port themselves (DOSXTRN / RGFOSSIL /V doors on Mystic,
PBXDX.BAT) run in pbxdos too, polled or interrupt-driven.  Carrier is on
while the caller is connected; dropping DTR doesn't hang up.  A door polling
the line status for a key lets the PC rest (a few % of one core).

It stops with errorlevel 255 when a door needs what it still doesn't have
(x87 floating point, a DOS extender / protected mode); PBXNF.BAT then uses
DOSBox-X.  Batch files: `>file` and `>>file` redirection, %DATE% and %TIME%.
Tested: Acey Deucey (Sunrise Doors), Gotham Runner through FIX200, 386 test
programs (32-bit arithmetic, MOVZX, IMUL, SHLD, BSF, SETcc, FS, PUSHAD, a
hooked INT 1Ch timer, divide error).

## File transfers (SEXYZ)

Downloads and uploads use `sexyz.exe` (32- and 64-bit Windows, Linux), set up in pbxcfg's protocol editor (`DATA\PROTOCOL.PRO`; a ready one is in `tools/protocol`):

    Download: *Ssexyz.exe *K *+ sz @*MDSZCTL.TXT
    Upload:   *Ssexyz.exe *K *+ rz #

`*S` = the system folder, `*K` = the caller's socket, `*M` = the node's folder (where the file list is), `*+` = `-telnet`, or `-raw` for rlogin and SSH callers. Without `*+` a binary file sent to an rlogin caller would be damaged.

After any program that had the caller's socket, PB-X sets the socket back to blocking (SEXYZ leaves it non-blocking, which PB-X took for a hang-up).

## Turbo Pascal delays in the 386 emulator

pbxdos starts a door on its fast 8086 core and moves it to the 386 emulator at the first 386 instruction. Turbo Pascal's `Delay` is a counting loop set up on the fast core, so after the move every delay took about 15 times too long (LORD: 36 s at "LOADING THE REALM..."). pbxdos now recognises that loop in the 386 emulator and lets each call take one millisecond by the clock.

## xtrn_area

JavaScript's `xtrn_area` (which reads every menu) is only built when a script uses it.

## Synchronet's door kit: XTRN.DAT (2026-12-24)

Doors made with Synchronet's XSDK (Synchronet Blackjack, Domain Poker, The
Beast's Domain, Supernet Centepede, Phraze Maze) read `XTRN.DAT`. PB-X writes
it in the node's folder with the other drop files, and:

* sets `SBBSNODE` to that folder: this is how the door finds it;
* keeps `NODE.DAB` and `USER\NAME.DAT` in `DATA\SBBS`: the doors see who else
  is playing there;
* gives every caller door credits, 10,000,000 bytes to begin with (PBX.INI [JS]
  `DoorCredits`, pbxcfg), and keeps what the door says was won or lost
  (`MODUSER.DAT`). They are used for nothing else.

A Windows door gets the caller's socket, so its item has `*J`. It must start in
its own folder:

    *J cmd /c "cd /d C:\BBS\doors\sbbs\xtrn\sbj && sbj.exe"

The DOS ones write to the screen: `pbxdos -S` with a batch file that sets
`SBBSNODE=C:\PB\NODE<n>\` first, because a DOS program doesn't get Windows'
environment from pbxdos.
