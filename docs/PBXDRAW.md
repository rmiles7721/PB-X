# pbxdraw - the PB-X ANSI editor (sysop only)

pbxdraw is a separate program, not the message editor. It is based on
**New Draw** by Pekka Enberg (GPL 2 or later, a TheDraw-like ANSI editor,
https://github.com/andre-st/newdraw), so PB-X can ship it under GPLv3.
The outline-font table is from RetroFont by Mike Krüger (MIT). The
licences are in `src/pbxdraw/COPYING.*`.

## Where it runs

| From | How |
|---|---|
| pbxcfg | Shift-F4 (PB-X Settings) -> **Run the ANSI editor**. It draws in pbxcfg's own window; when pbxcfg runs over the BBS, in the caller's terminal. Nothing else is started and no ansi.sys is needed. The settings are on the same menu under **ANSI editor settings**. |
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

The screen, the keys and the character sets are those of the ANSI editor in
Mystic BBS; the keys below the line are PB-X's own.

| Key | Does |
|---|---|
| ESC, Ctrl-Z | **draw menu**: up/down choose foreground or background, left/right the colour, a-m the characters of F1-F10, `#` the number keys draw too (Glyphs) or not (Normal), O open, S save, Q quit; also T TheDraw font, W wipe, ? help |
| F1-F10 | draw the characters at the top right |
| Ctrl-B | block: arrows, Enter, then C copy, M move, F fill (character, attribute, both), N center |
| Ctrl-K, Ctrl-U | cut the line (several in a row are kept together), paste them |
| Ctrl-Y | delete the line |
| Ctrl-V, Ins | insert / overwrite |
| Ctrl-X | exit, asks to save changes |
| Tab | four to the right |
| Arrows, Home, End, PgUp, PgDn; Ctrl-E S D F G R C | move |
| | |
| Alt-F | TheDraw font: pick one, then type with it (Enter = next line, Esc = stop) |
| Alt-O | outline style 1-19 (outline fonts) |
| Alt-arrows, Alt-C | colours; colours by number |
| Alt-U | take the colour under the cursor |
| Alt-N, Alt-1 .. Alt-0 | next character set, choose one |
| Alt-L, Alt-S, Alt-E, Alt-X | open, save, wipe, exit |

## TheDraw fonts

Outline, block and colour fonts all work, including `.TDF` files that
hold several fonts (each font gets its own line in the font list). For
example, `Q:\files\thedraw-fonts` can be copied to a folder and set as
`FontDir`.

## Files

It loads `.ANS`, `.ASC`, `.TXT` and `.BIN` (raw 80-column screens), with ANSI
and `|00`-`|31` colours. The **Save File** box has: File Name, Clear Screen (at
the start of the file), File Type (ANSI, Pipe Code, ASCII), CRLF at EOF, and
Line Length (0 = no limit; else no line of the file is longer). A file that
only has pipe colours is saved that way again unless you choose another type.
Other codes (`@NAME@`, `|UN`) stay in the picture as text. The old file is kept
as `name~`.
