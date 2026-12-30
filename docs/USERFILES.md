# Where the user files are

`USERS.BBS`, `USERSIDX.BBS`, `USERSPB.BBS` and `USERSXI.BBS` are in `DATA`.
ProBoard and RemoteAccess kept them in the message folder, which now holds message
data only (`LASTREAD.BBS`, the last-read pointers, stays there).

* **Moving them.** pbxd moves them when it starts, before any caller can come in,
  and logs "the user files are now in DATA". `USERS.BBS` goes last; when one can't
  be moved, all go back and the board runs on the old ones. Nothing is moved when
  `DATA` has some of the files already.
* **PB-X's own programs, PEX files and JavaScript** find them by themselves: the old
  path means the new file (`src/compat/pbx_platform.c`, `user_redirect`).
* **Add-on DLLs** open files themselves: `PbxHost.data_dir` is the folder.
* **Programs that aren't PB-X's** (old DOS user editors and packers) must be given
  the `DATA` folder. DOOR.SYS names it already.
* **`pbxadduser`** takes `DATA`; given the message folder it looks in `DATA` itself.
* **`pbximport`** makes them from a Mystic board's users ([IMPORT.md](IMPORT.md)).
* **Back to a PB-X from before 24 December 2026:** stop pbxd and move the four files
  back to the message folder first.

Test: ctest `smoke_userfiles`.
