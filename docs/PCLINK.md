# pclink: Claude works on another computer in your network

The Claude desktop app needs 64-bit Windows.  `pclink.exe` is a small 32-bit
program for the computer that can't run it, for example an old BBS computer.
Claude on your other computer can then run commands there and read, write, search
and copy files at full speed, instead of through a shared folder.

    computer with the Claude app              the BBS computer
    Claude app --> pclink mcp  ---- LAN ----> pclink   (a window that stays open)

## Set it up

On the BBS computer:

1. Put `pclink.exe` in a folder of its own, for example `C:\PCLINK`, and start it.
   It makes `PCLINK.INI` with a new key.  Close it again.
2. In `PCLINK.INI`: `Host` is the address of this computer, `Allow` the address of
   the computer with Claude, `Folders` the folders where files may be changed.
3. Start it again.  When Windows' firewall asks, allow private networks only.
   Put a shortcut in the Startup folder if it should always run.

On the computer with Claude:

4. Copy `pclink.exe` and `PCLINK.INI` there, for example to `C:\PCLINK`.
5. `pclink test` must say "Connected to ...".
6. Quit the Claude app completely (right-click its tray icon, Quit), then run
   `ADDTOCLAUDE.BAT` (needs Python).  It adds pclink to the Claude app's
   `claude_desktop_config.json` and keeps the old file as `.bak-pclink`.
7. Start the Claude app again.

By hand: `pclink config` shows what to add to `claude_desktop_config.json`.  The
file is in `%APPDATA%\Claude`, or in a folder under `%LOCALAPPDATA%\Claude-Data`.

## What it can do

run_command (with job_output and stop_job for long ones), list_folder,
search_files, file_info, read_file, write_file, make_folder, send_file,
fetch_file.  Text in code page 437 is converted both ways.  A file that gets
replaced is kept as `.bak`.  There is no tool that deletes files.

## Is it safe?

- The connection is encrypted with the key in PCLINK.INI (TLS, ECDHE-PSK).  Without
  the key nobody gets in, and only addresses in `Allow` are answered at all.
- **Who has the key can do everything your Windows user can do**, because a command
  isn't held to `Folders`.  Set `Commands = No` for files only, `Change = No` for
  reading only.  Don't put PCLINK.INI on a shared folder and don't open port 6023 in
  the router.
- Files in `Never`, and PCLINK.INI itself, aren't shown or changed by the file tools.
- Every command and changed file is in the window and in `PCLINK.LOG`.
- Closing the window ends it at once.  Commands already running go on.

## Doesn't work?

| | |
|---|---|
| "doesn't answer" | pclink isn't running there, the wrong `Host`, or the firewall |
| "refused the connection" | `Allow` there has another address (its window shows who was refused), or the keys differ |
| Claude doesn't show the tools | the Claude app wasn't restarted, or a comma is missing in the config file |
