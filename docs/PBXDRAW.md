# pbxdraw - the PB-X ANSI editor (sysop only)

pbxdraw is a separate program, not the message editor. It is based on
**New Draw** by Pekka Enberg (GPL 2 or later, a TheDraw-like ANSI editor,
https://github.com/andre-st/newdraw), so PB-X can ship it under GPLv3.
The outline-font table is from RetroFont by Mike Krüger (MIT). The
licences are in `src/pbxdraw/COPYING.*`.

## Where it runs

| From | How |
|---|---|
| pbxcfg | Shift-F7 (PB-X Settings) -> **Run the ANSI editor**. The settings are on the same menu under **ANSI editor settings**. |
| Online | Menu function **80 - ANSI editor (sysop)**. Data: a file name to open (optional). Only the sysop (the user named in the system's Sysop name, by name or alias) can use it, and the caller needs ANSI. |
| A command line | `pbxdraw [-c cols] [-r rows] [-W width] [-L lines] [-u or -8] [-d artdir] [-t fontdir] [file]` |

Online, PB-X runs it with the caller's terminal on its standard input and
output (`-8` = CP437, `-r` = the user's screen length).

## Settings (PBX.INI `[Draw]`)

| Key | Meaning | Default |
|---|---|---|
| `ArtDir` | Folder where pictures are loaded and saved | the text files folder (`cfg.txtpath`) |
| `FontDir` | Folder of TheDraw fonts (`*.TDF`) | none |

## Keys

| Key | Does |
|---|---|
| Arrows, Home, End, PgUp, PgDn | move |
| Enter | start of the next line |
| Backspace / Del / Ins | erase left / delete / insert on or off |
| F1-F10 | draw the characters shown on the status line |
| Alt-F1..F10 or Alt-1..Alt-0 | choose a character set; Alt-N = next set |
| Alt-Left/Right, Alt-Up/Down | foreground / background colour |
| Alt-C | colours by number (0-F; background 8-F = blink/iCE) |
| Alt-F | TheDraw font: pick one, then type with it (Enter = next line, Esc = stop) |
| Alt-O | outline style 1-19 (outline fonts) |
| Alt-L / Alt-S / Alt-A | load / save / save as (the old file is kept as `name~`) |
| Alt-E | clear the picture |
| Alt-H | help |
| Alt-X | quit (asks to save if the picture changed) |

On terminals with no Alt key, press Esc and then the key.

## TheDraw fonts

Outline, block and colour fonts all work, including `.TDF` files that
hold several fonts (each font gets its own line in the font list). For
example, `Q:\files\thedraw-fonts` can be copied to a folder and set as
`FontDir`.

## Files

It loads `.ANS`, `.ASC`, `.TXT` and `.BIN` (raw 80-column screens). It
saves ANSI: CR LF line ends, a colour reset at the end of each line, and
trailing blanks left off.
