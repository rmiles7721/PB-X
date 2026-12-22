# mystic2pbx - Mystic BBS 1.12 themes -> PB-X menus and screens

    python3 mystic2pbx.py <mystic themes dir> <theme> <out dir> [--default-theme shadowscope] [--pbdir C:\PB\] [--pbx]

`--pbx` targets PB-X instead of ProBoard 2.30: a `|DFfile|` stays a link to
the converted display file (PB-X shows it, with its own `|DI` speed and
ANS/ASC choice) instead of the file being copied in.  `|DI##` in display
files is kept too (without --pbx it is dropped, as ProBoard 2.30 would show it as text).

Converts one Mystic theme (menus `*.mnu`, display files, prompt 022) into
ProBoard 2.x menus (`MENUS\*.PBM`) and screens (`TXTFILES\*.ANS/.ASC`) for
PB-X, with `CONVERSION-REPORT.txt` listing every change. The theme's
`theme.ini` fallback chain is followed, so the output is complete on its own
(ProBoard languages have no fallback).

* `name.c80.ans` is preferred (what Mystic shows an 80-column caller); other
  sizes are listed in the report for PB-X's per-size screens later.
* Commands with a `!x80` access (40-column versions) are left out.
* Doors: `D3` -> `*J` (DOOR32), `DD`/`DG` -> socket doors (`*K`), `DS` -> stdio,
  NetFoss/BBSFoss wrappers -> `PBXNF.BAT`, `DX` (DOSXTRN) -> `PBXDX.BAT` (both
  RGFOSSIL). Mystic codes: `%0`/`%H`->`*K`, `%3`/`%N`->`*#`, `%P`->`*U`,
  `%U`->`*$`, `%4`/`%5`->`*&`, `%T`->`*T`, `%#`->`*R`.
* `IT`/`IR` -> PB-X functions 77/78 (telnet/rlogin out), `GE 14 /theme` ->
  function 69 `/LANG [/ASK]` (switch language directly).
* Menu screens and cursor-positioned ANSIs start with ^E (no More prompts).
* Mystic MPL/Python scripts (`GX`/`GY`) have no equivalent yet: those keys
  show `NOTPORT.ANS`; the doorlist MPL is skipped so `D` opens the classic
  door menus.

Files: `mnu.py` (Mystic .mnu reader), `mci.py` (pipe/MCI codes),
`render_ans.py`, `add_doing.py` (DOES.PEX/NODES.PEX items), `pbl.py`
(ProBoard language files). Based on the earlier ProBoard 2.30 converter.
