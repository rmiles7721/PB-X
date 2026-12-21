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

## Plan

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
