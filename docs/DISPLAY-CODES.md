# PB-X display codes

PB-X reads every ProBoard / RemoteAccess control code (^F, ^K, Avatar, ANSI,
RIP) as before.  It also reads the Mystic / Renegade pipe codes below in
display files (ANS, ASC, AVT).  A `|` that isn't followed by one of these
codes is shown as it is.

## Colours

| Code | Meaning |
|------|---------|
| `|00`-`|15` | text colour (0 black ... 7 grey, 8 dark grey ... 15 white) |
| `|16`-`|23` | background colour |

## Cursor

| Code | |
|------|-|
| `|[A##` `|[B##` `|[C##` `|[D##` | cursor up / down / right / left ## |
| `|[X##` `|[Y##` | cursor to column / row ## |
| `|[K` | clear to the end of the line |
| `|[0` `|[1` | hide / show the cursor |
| `|$D##C` | the character C, ## times |
| `|$X##C` | the character C up to column ## |

These send nothing to a caller without ANSI.

## Speed

`|DI##` sends the rest of the file at a set baud rate (as in Mystic):
00 = full speed, 01-09 = 300, 10-19 = 1200, 20-29 = 2400, 30-39 = 4800,
40-49 = 9600, 50-59 = 19200, 60-69 = 28800, 70-79 = 38400, 80-89 = 57600,
90-99 = 115200.  Each file starts at full speed.

## Information and actions

| Code | | Code | |
|------|-|------|-|
| `|UN` user name | | `|UH` alias (name if none) |
| `|FN` first name | | `|UL` city |
| `|BN` BBS name | | `|SN` sysop name |
| `|DA` date (user's format) | | `|TI` time |
| `|TL` minutes left | | `|TO` minutes online |
| `|CS` calls | | `|SL` security level |
| `|LO` last call date | | `|FO` first call date |
| `|ND` node number | | `|LC` last caller |
| `|DL` / `|DK` downloads / KB | | `|FU` / `|FK` uploads / KB |
| `|PS` messages posted | | `|MB` / `|FB` message / file area |
| `|CL` clear screen | | `|CR` new line |
| `|PA` "press Enter" pause | | `|PN` wait for Enter, no prompt |
| `|DE` half-second delay | | `|BE` beep |
| `|PI` a `|` character | | `|XX` nothing |
| `|DFname|` show display file `name` (ANS/ASC/AVT/RIP as the caller's terminal takes, language fallback and size variants included) | | |

`|AA`, `|AO` and `|PO` are accepted and ignored: use ProBoard's ^B / ^C
(abort off/on) and ^E (more off).

## Screen sizes

For a screen `NAME`, a caller narrower than 80 columns gets `NAME.C40.ANS`
and a caller 132 columns or wider gets `NAME.C132.ANS` when that file
exists (Mystic names them the same way); otherwise `NAME.ANS`.  Size
variants follow the language fallback chain too.

## In prompts and other text

Colour codes, `|DFname|` and the information codes also work in language prompts,
menu prompts and any other text PB-X shows (message text included, as in
Mystic).  The action codes (`|CL`, `|PA`, `|PN`, `|DE`, `|BE`) and `|DI`
only work in display files.

So a prompt can be replaced by a screen: set the prompt's text in the
language editor to `|DFP123|` and make `P123.ANS` (and `.ASC`).

## Login header (LOGINHDR)

The first thing a caller sees (it replaced "ProBoard v2.22b ... Freeware")
is the display file `LOGINHDR` in the text files folder: `.RIP`, `.AVP`,
`.AVT`, `.ANS` or `.ASC` as for any screen, with the size variants
(`LOGINHDR.C40.ANS`, `LOGINHDR.C132.ANS`) and every display code.  It is
shown right after PB-X has found out whether the caller has ANSI/RIP, then
`INTRO<node>` / `INTRO` / `LOGO` follow as before.  Without a LOGINHDR file
the caller sees `PB-X v0.2`.

Messages written on PB-X get the tear line `--- PB-X v0.2` and the PID
`PB-X 0.2 J` (H Hudson, S Squish, J JAM).  Every PB-X program shows the
same version (src/pb2/pbx_version.h).  ProBoard's own version number
(2.22b), which PEX files and the `VERSION` codes report, is unchanged.
