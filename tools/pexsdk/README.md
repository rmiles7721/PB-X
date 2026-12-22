# pexsdk - build ProBoard PEX files with Open Watcom

ProBoard's SDK (PB_SDK.H + PB_SDK.LIB) is for Turbo C.  This builds the
same C sources with Open Watcom, so PEX files can be made on any machine:

    WATCOM=/opt/ow tools/pexsdk/makepex.sh C:/PB/SDK/_LOGIN.C

* `genpexsdk.py` writes `pexsdk.asm`: the PEX header, the entry point, the
  229-slot function table (slot order from `src/pex/pex_functions.inc`,
  ProBoard 2.22's LOADPEX.CPP) and one stub per SDK function
  (`call far cs:functable[n]` + `retf`, the stack layout ProBoard expects),
  the data table, and a small stack segment so the linker counts the BSS.
* `pexrt.c` fills the SDK's variables (CurUser, SysPath, Config, ...) from
  the data table and calls the PEX's `main()` (compiled as `pex_main`).
* Compiler flags matter: `-ml` large model, `-ecc` cdecl like Turbo C,
  `-zp1` byte-packed structs (Turbo C's default; with OW's default `-zp2`
  CONFIG/USER_REC fields land at the wrong offsets), `-zu` SS != DS,
  `-zl -s` no C library and no stack checks (the C library comes from
  ProBoard through the function table).

Tested: _LOGIN.PEX built this way runs like the Turbo C build under PB-X.
