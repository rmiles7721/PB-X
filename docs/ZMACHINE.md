# Z-Machine games (Infocom and later)

`pbxz` plays Z-code stories, versions 1-5, 7 and 8 (`.z1`-`.z8`, `.dat`,
`.zblorb`), for ANSI callers in 40 columns or more. Version 6 (pictures) isn't
played. The game machine is [Frotz](https://github.com/DavidGriffith/frotz)
(GPL 2+, `src/ext/frotz`).

Put the stories in a folder, e.g. `C:\PB\ZGAMES`, with `PBXZ.INI` for titles and
words. Menu item, function 7 (shell):

```
*Q C:\PB\PBXZ.EXE -dC:\PB\ZGAMES -u@<NAME>@                the list
*Q C:\PB\PBXZ.EXE -dC:\PB\ZGAMES -u@<NAME>@ zork1.z3       one story
```

| Option | |
|---|---|
| `-d` | the stories' folder |
| `-u` | the caller's name; spaces may be `_`. Saved games are kept by it |
| `-w` `-h` | the caller's screen, default 80 x 24 |
| `-t` | minutes without a key before the game ends, default 15 |

Every caller has nine saved games for each story, in `SAVES`. A story can't write
any other file. Zork I, II and III were released under the MIT licence in 2025
(github.com/historicalsource); most stories at ifarchive.org are free to play, but
read each one's licence before offering it.

Test: `tests/run_pbxz_test.py` (ctest `pbxz`).
