# Running PEX files in PB-X

PEX files are ProBoard's 16-bit DOS add-ons. PB-X will run them on
Win32, Win64 and Linux with a built-in x86 emulator, so NTVDM (missing
on 64-bit Windows) and DOSBox aren't needed.

## Why this is easier than emulating DOS

A PEX never calls DOS, the BIOS or the hardware itself. Everything it
needs goes through a **function table** that ProBoard fills in when it
loads the PEX (`LOADPEX.CPP`, 229 entries): the C runtime (`fopen`,
`printf`, `malloc` ...) and ProBoard's own API (`ReadUser`,
`PostMessage`, `ShowHotkeyFile` ...). So the emulator only has to:

1. run 16-bit x86 code in a 1 MB address space (CPU only: no video,
   BIOS or disk emulation), and
2. stop whenever the PEX calls a function-table entry, and run PB-X's
   own C++ version of that function.

## How a PEX is laid out (from LOADPEX.CPP)

* A normal DOS `MZ` EXE: header, image, relocation table. The loader
  applies relocations for the chosen load segment.
* 16 bytes before the entry point (`CS:IP`) is a `PexHdr`:

  | Field       | Meaning                                         |
  |-------------|-------------------------------------------------|
  | `0x4250`    | signature "PB"                                  |
  | `host_DS`   | filled in by ProBoard                           |
  | `entry`     | far pointer to `main(int argc, char *argv[])`   |
  | `functable` | far pointer to the 229-entry function table     |
  | `datatable` | far pointer to the data table (CurUser, Config ...) |
  | `Version`   | SDK version (must be 200 or newer)              |

* SDK 1.29 and later: far pointers to static constructors/destructors
  sit 4 and 8 bytes before the header.
* The **data table** holds far pointers to ProBoard globals the PEX can
  read or write directly: `CurUser` (a `USER_REC`), `LoginDate`,
  `Config` (a `CONFIG`), `Limits` ... These must be real memory inside
  the emulated 1 MB, in the exact 2.x layout - see `src/pb2/pb2_sdk.h`.

## Status (21 Dec 2026, later)

| Step | Piece | Status |
|------|-------|--------|
| 1 | 2.x records (`src/pb2/pb2_sdk.h`) | **done** - sizes checked against Open Watcom 16-bit and real 2.30 files |
| 2 | 2.x TSLIB names and 3-byte Date/Time (`src/pb2/tslib.hpp`) | **done** |
| 3 | x86 CPU core (`src/pex/cpu86.*`) | **done** - our own, 8086 + 80186/286 real-mode instructions, IN/OUT handed to the host; no x87. Tested with `tests/cpu86` (Watcom-built DOS programs give output identical to the native build) |
| 4 | PEX loader (`src/pex/pex_loader.*`, `pexinfo`) | **done** - all 22 Shadowscope PEX files load (SDK 2.01-2.15) |
| 5 | Trap mechanism | **done**: slot *n* of the function table is the far pointer `F000:n`; the CPU hands far calls into segment F000 to the host |
| 6 | Function table (`src/pex/pex_host.*`, `pex_io.cpp`, `pex_msg.cpp`, `pex_dos.cpp`) | **all but 24 rarely used ones** - C library, users, areas, logging, `.INI` files, `int86`/`intdos`. Screen, keyboard, timer and the message functions run ProBoard 2.22's own code (`src/bbs`), exactly as LOADPEX.CPP's hooks did: `printf` goes through ProBoard's I/O (colour codes, ANSI/Avatar, "More?"), `ShowMessage`/`ReadMarkedMessages`/`ListMarkedMessages` are ProBoard's message reader, `MsgEd` is ProBoard's editor choice (line editor, internal FSED, external editor). A PEX can run another PEX (`run_sdkfile`, e.g. `MsgEd` -> `_FSED.PEX`). Not yet: tagged files, `PlayMusic`, `FuzzySearch`, `freopen`, `dup`, `chdir`, `getdisk`/`getcurdir`, `_dos_get/setftime`, `fileno`, `chsize`, handlers' `Read/RestoreHandler`; `bsearch`, `qsort`, `putenv`, `PostInfo` are empty slots in 2.22 too |
| 7 | Data table | **done** - CurUser, LoginDate/Time, Limits, Config (normalised as ProBoard's `readconfig()` does), NodeNumber, paths ... |
| 8 | BIOS / DOS | the services PEX files use: video BIOS (local screen only - output dropped, cursor tracked), keyboard BIOS (sysop's local keyboard), clock, DESQview/Windows time slicing, INT 21h files, directories, find first/next, date/time, memory, IOCTL, exit; colour VGA ports for adapter detection. Anything else stops the PEX with a message naming the service |
| 9 | Tests | `pexrun` runs a PEX on the console against a ProBoard directory; `tests/pex/PBXTEST.PEX` (built with Open Watcom) exercises the message screens |

### Results with the Shadowscope PEX files (`pexrun`, against a copy of E:\PB)

All 22 run.  Those that wait for more input than the test gave (QWK,
TEXTSRCH, _FSED, _LOGIN) are ended when the input runs out.

* TOPS and USERLIST show the real users; TEXTSRCH searches the Hudson
  base and finds and marks the matching message; _FSED (TheEdit 2.10)
  draws its editor screen and takes typing; QWK shows its menu.
* CURSORYX stops with its own "No CSI-file defined" - it needs a CSI
  script on its command line.

## Calling convention (as found in the PEX stubs)

The SDK library has one stub per function: `mov al,slot` then a common
tail that loads `DS` from the PEX header, and does `call far [cs:table +
slot*4]`.  So when the host is entered:

    SS:SP+0   return into the stub (4 bytes)
    SS:SP+4   return into the PEX caller (4 bytes) - ProBoard's hooks
              receive this as their first, unused "long" parameter
    SS:SP+8   the real arguments, Borland large model cdecl
              (int 2 bytes, long and far pointers 4 bytes)

Results go back in AX, or DX:AX for longs and far pointers.

## Original plan

| Step | Piece | Notes |
|------|-------|-------|
| 1 | 2.x records (`src/pb2/pb2_sdk.h`) | **done** - USER_REC, CONFIG, MSGAREA, FILEAREA, MESSAGE, LIMIT, BINLOG, TAGGED_FILE, sizes checked |
| 2 | 2.x TSLIB names and 3-byte Date/Time (`src/pb2/tslib.hpp`) | **done** |
| 3 | x86 CPU core | 8086/80186/80286 real mode, plus 386 instructions in real mode for PEX files compiled with `-3`. Either write our own (~3,000 lines) or adapt an open-source core with a licence compatible with GPL-3 |
| 4 | PEX loader | MZ parse, relocations, `PexHdr`, constructors/destructors, resident PEX files |
| 5 | Trap mechanism | Each function-table slot points at a tiny stub in emulated memory; the stub executes a reserved opcode that hands control to the host with the slot number |
| 6 | Function table | 229 host functions. Arguments come off the emulated stack (Borland large model, cdecl: far pointers are 4 bytes, int is 2). Strings and records are copied between emulated memory and the host |
| 7 | Data table | `CurUser`, `Config`, `Limits` ... kept in emulated memory and synced with PB-X before and after each call |
| 8 | Tests | Real PEX files from the archive (e.g. `W:\files\proboard\PEX-Sources-master.zip` has sources to compare behaviour) and the user's own Cursory-X |
