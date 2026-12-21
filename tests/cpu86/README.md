# CPU core test

`cputest.c` exercises 16/32-bit arithmetic, division, shifts, string
handling, CRC-32, sorting and switch tables.  `expected.txt` is its output
when compiled natively.

The three DOS programs are the same source built with Open Watcom for
16-bit DOS, large model, using `start.asm` as the start-up code:

| file         | options          | CPU          |
|--------------|------------------|--------------|
| CPUTEST0.EXE | `wcc -ml -0 -od` | 8086, no optimisation |
| CPUTEST1.EXE | `wcc -ml -0 -ox` | 8086, full optimisation |
| CPUTEST2.EXE | `wcc -ml -2 -ox` | 80286 (uses ENTER/LEAVE, IMUL imm) |

    wasm -q -0 -ml start.asm -fo=start.o
    wcc -q -ml -0 -s -zl -od -fo=cputest.obj cputest.c
    wlink option quiet format dos name CPUTEST0.EXE file start.o,cputest.obj library %WATCOM%/lib286/dos/clibl.lib

The test runs each one on `run86` (PB-X's CPU core with a minimal DOS)
and requires output identical to `expected.txt`.
