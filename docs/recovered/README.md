# Recovered ProBoard 2.x library headers

The ProBoard 2.22 source needs three headers that were not in the
repository: `tslib.hpp` (general library), `pb_lib.hpp` (ProBoard data
structures) and `tswin.hpp` (DOS text-window library).

Their full text survives inside the Borland preprocessor output files in
`procfg/` (`PROCFG.I` and `procfg/old/*.I`), where every line is tagged
with the header it came from. 

* Comments and blank lines were removed by the preprocessor, so the
  headers have no comments.
* `#define` macros were already expanded and `#include`/`#if` lines are
  gone; the code is otherwise complete.
* Each header was rebuilt from all 27 `.I` files together: a line kept
  out by `#if` in one file is present in another, and no two files
  disagree on any line. (A header included twice comes out blank the
  second time; those blank copies are ignored.)

They are kept here as the reference for the 2.x formats. The portable
versions PB-X actually compiles are in `src/pb2/`.
