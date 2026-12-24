# TAP+ (TERMinator's OSC 800) in PB-X

TAP+ commands are `ESC ] 800 ; <command> ESC \`.  The terminal fetches
files over HTTP(S) itself (`cache`) and plays / shows them; terminals
without TAP+ ignore the strings.  Doors that send TAP+ themselves (DOOR32
doors write straight to the caller's socket) need nothing from PB-X.

## What TERMinator 1.17 actually does (from its own code)

Read from the TERMinator-Linux117 AppImage (a .NET program: TERMinator.dll,
decompiled with ilspycmd; ConnectionManager.ScanForOsc800,
AudioService.HandleAudioCommand, TerminalView.OnTapPlusCommand):

* It finds `ESC ] 800 ;` in each block it reads from the connection; the
  6-byte prefix must arrive in one block.  A command ends with `ESC \` or
  BEL and is at most 4096 characters.  So PB-X sends each command on its
  own, raw (no code reading, no CP437 / PETSCII translation), and flushes.
* `cache;<http(s) url>;<alias>`: kept under the URL's file name (128
  characters at most, no `..`); the alias points at it.
* `play;<file>;<loop 0|1>;<channel 0-3>`: if the file isn't there yet it
  waits for the download (up to 60 s), so play can follow cache at once.
* `queue;<file>;<channel>;<gap seconds>` (channel, not loop).
* `stop[;ch]`, `pause[;ch]`, `resume[;ch]`, `volume;<0-100>[;ch]`,
  `fade;<0-100>;<ms>[;ch]`, `seek;<ms>[;ch]`, `stopall`.
* Pictures: `imgshow;<alias>[;ch 0-7]`, `imgset`, `imgmove`, `imgresize`,
  `imghide`, `logoshow` / `logoset` / `logohide`, `bgshow` / `bgset` /
  `bgopacity` / `bghide`, `visualizer;on|off;...`, `video;on|off;...`,
  `videoset`, `videomove`, and the tile commands (`tileset`, `tilemap`,
  `tile`, `tiles`, `tilefill`, `tilerle`, `tilescroll`, `tilecopy`,
  `tileswap`, `tilesetswap`, `tilescale`, `tileopacity`, `tilebegin`,
  `tileend`, `tilemapclear`).
* `tapquery` is answered with `ESC ] 800 ; tapreply ESC \`.
* The user can turn TAP+ off in TERMinator (the commands are then ignored).

## In PB-X

* `|TP<command>|` in any display file or prompt sends one TAP+ command,
  e.g. `|TPplay;lobby.mod;1|`, `|TPimgshow;logo;2|`, `|TPfade;0;2000|`.
* `cache;<file>[;<alias>]`: a file that isn't a full http(s) URL gets
  PBX.INI [TAP+] `MediaUrl` in front; no alias = the file's name.
* `|AU<http(s) url>|` caches and plays it (channel 0); `|AUSTOP|` also
  sends `stopall`.
* At login (right after the LOGINHDR screen) every `Cache = ...` line in
  [TAP+] is sent as a cache command, so the files are there by the main
  menu.
* `stopall` is sent when a door or program (menu function 7) ends, when
  the menu changes and at logoff: [TAP+] `StopAllDoor`, `StopAllMenu`,
  `StopAllLogoff` (Yes / No, default Yes).
* Only ANSI callers get TAP+ (not PETSCII / ASCII).  The files themselves
  have to be on a web server the terminal can reach (MediaUrl).
* pbxcfg: Shift-F4, "TAP+ (TERMinator) settings" and "TAP+ files cached
  at login".

## Which callers get TAP+ (PBX.INI [TAP+] Detect)

At login PB-X asks the terminal `ESC[c`.  Terminals built on SyncTERM's
engine (SyncTERM, TERMinator) answer `ESC[=67;84;101;114;109;...c`; only
those are then sent `tapquery`, and only a terminal that answers `tapreply`
gets TAP+ (stopall, cache, play).  SyncTERM sound APCs (|AU with a file) go
only to SyncTERM-type terminals.  `Detect = Always` sends TAP+ to every ANSI
caller (the old way), `No` never.  pbxcfg: PB-X Settings > TAP+ settings.
The node log says what was found ("Terminal: ...").
