# Porting ProBoard 2.22 to PB-X - status

Run `tools/triage_222.sh` to repeat this check. It compiles every 2.22
source file with GCC against the PB-X compatibility layer (`src/pb2`)
without changing the originals: it works on copies in `build/triage/`
after applying the mechanical fixes in `tools/modernize_222.py`.

## Where things stand (2026-12-21)

| | Files |
|---|---|
| Compile with no errors | **62 of 82** |
| Still have errors | 20 (163 errors) |

This is a compile check only: it doesn't link and doesn't run. Calls into
the assembler modules and DOS show up at link time (see below).

## Mechanical fixes (done automatically on the copies)

These come from Borland C++ 3.1 accepting pre-standard C++. They are safe,
repetitive changes and will be applied for real when the sources move
into `src/`.

| Fix | Count |
|---|---|
| `const NAME = 2;` (no type) -> `const int NAME = 2;` | 10 |
| Variable from `for(int i...)` used after the loop -> declared before it | 35 |
| Names that are now C++ keywords: `export` (MSGBASE.HPP), `xor` (NODELIST.CPP) | 4 |

## Compatibility layer additions made for this

* `src/pb2/tswin.hpp`: TSWIN interface (recovered) plus its window flags
  (`SHADOW`, `EXPLODE`, `NOBORDER`, `NOSAVE`, `CENTERED_X/Y`, `BRACKETS`),
  whose values were recovered from the preprocessed PROCFG sources.
* `src/pb2/tslib.hpp`: `LinkedList`, `min`/`max`, `DATE_DAY/MONTH/YEAR`,
  `NormalizeYear`, `clockticks`/`clockdiff`, `sound`/`nosound` (no-ops),
  `dos_getdiskfreespace`, `normalize_ptr`.
* `src/pb2/pb_lib.hpp`: `MSG_LOCAL/NET/ECHO/PVTECHO`, `MSG_BOTH/PVT/PUB/TOALL`.
* TSLIB: `File::rewind()` (2.x had it).

## Remaining compile errors (20 files)

| Kind | Files | Notes |
|---|---|---|
| Binding a temporary to a non-const reference (Borland allowed it) | CDROM, DL, MARK, USERED | Small code changes |
| `bool++` (not allowed since C++17) | MSG, POSTMSG, TIMER | Replace with `= true` |
| `jump to case label` (variables declared inside `switch`) | QUESTION | Add braces |
| Missing small pieces | COMBINED, SETAREA (`count`), INPDATE (`MAX_DATE_FIELD_SIZE`), MSGED, UL (`_dos_setdrive`), FUZZY (`App_init`), CHAT (ambiguous `<<`) | Mostly one-line fixes |
| `main` returns `void` | proboard.cpp | |
| Squish message base code written for a newer MSGAPI | SQUISH (90 errors) | Needs the MSGAPI version it was written for, or an adapter |
| Real DOS code | LOADPEX, REGIS (`bios.h`), SHELL (`MK_FP`) | Being replaced (see below) |

## DOS and hardware code (shows up at link time)

| Piece | What it did | PB-X plan |
|---|---|---|
| `FOSSIL.ASM` (15 `fos_*` functions) + IO, MODEM, TERMINAL | Serial port / modem through the FOSSIL driver | Telnet (socket) I/O layer with the same functions |
| `EXEC.ASM` (`swapshell`) + SHELL | Swap ProBoard out of memory to run doors and shells | Normal process launch, DOOR32.SYS and the classic drop files |
| `PEXCALL.ASM` + LOADPEX | Load and call PEX files | Built-in x86 emulator, see `docs/PEX-HOST.md` |
| `EGA.ASM` | 25/43/50-line video modes | Console/terminal layer |
| `DESQVIEW.ASM` | DESQview multitasker time slicing | Not needed |
| TSWIN (library missing) | Local sysop screen, windows, forms | New implementation (console on Windows, terminal on Linux) |
| Direct memory reads (`0x46C` timer, `0x484` screen rows) | BIOS data area | Replaced (`clockticks()` done) |
