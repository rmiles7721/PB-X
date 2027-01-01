# Display codes: the complete list

Every code PB-X understands in a screen, a menu, a prompt or a door command
line.  [All pages](README.md) · [Menu commands](MENU-COMMANDS.md) ·
[Display files](DISPLAY-FILES.md) · [Templates](TEMPLATES.md)

A display code is a short code you type into your own text.  PB-X replaces it
with a value (`|UN` becomes the caller's name) or does something (`|CL` clears
the screen).

**Which kind should I use?** The pipe codes (`|XX`).  They work everywhere.
The other kinds are here so screens made for ProBoard, RemoteAccess, Renegade,
Mystic and Synchronet work without changes.

| Kind | Looks like | Works in |
|---|---|---|
| [Pipe codes](#pipe-codes) | `\|UN` `\|14` | screens, prompts, menus, theme files, scripts' output |
| [ProBoard and RemoteAccess codes](#proboard-and-remoteaccess-control-codes-f-and-k) | Ctrl-F or Ctrl-K and a letter | display files only |
| [Renegade codes](#renegade-codes-xx) | `%UN` | the same places as pipe codes |
| [Macros](#macros-name) | `@<NAME>@` | menus, menu item data, door command lines |
| [Prompt codes](#codes-in-language-prompts) | `^` `\0C` `@pNAME@` | language prompts |
| [Menu line codes](#codes-in-menu-lines) | `^` `~` `;` | menu prompts and menu item text |
| [Door codes](MENU-COMMANDS.md#codes-in-a-door-command-line) | `*#` `*N` | command lines |
| [Synchronet codes](#synchronet-codes-in-javascript) | `@ALIAS@` | JavaScript modules |
| [Questionnaire commands](QUESTIONNAIRES.md) | `ASK 30 1` | `.Q-A` files |

A `|` or `%` that isn't followed by a code on this page is shown as it is.

## Pipe codes

`##` is always two digits (`05`, not `5`).  Capitals matter: `|UN` works,
`|un` is shown as text.

### Colours

| Code | Text colour | Code | Text colour |
|---|---|---|---|
| `\|00` | black | `\|08` | dark grey |
| `\|01` | blue | `\|09` | light blue |
| `\|02` | green | `\|10` | light green |
| `\|03` | cyan | `\|11` | light cyan |
| `\|04` | red | `\|12` | light red |
| `\|05` | magenta | `\|13` | light magenta |
| `\|06` | brown | `\|14` | yellow |
| `\|07` | grey | `\|15` | white |

| Code | Background | Code | Bright background |
|---|---|---|---|
| `\|16` | black | `\|24` | dark grey |
| `\|17` | blue | `\|25` | light blue |
| `\|18` | green | `\|26` | light green |
| `\|19` | cyan | `\|27` | light cyan |
| `\|20` | red | `\|28` | light red |
| `\|21` | magenta | `\|29` | light magenta |
| `\|22` | brown | `\|30` | yellow |
| `\|23` | grey | `\|31` | white |

`|24`-`|31` need a terminal with iCE colours (send `|CY` first).  Other
terminals show the normal background and blinking text.

| Code | |
|---|---|
| `\|T1`-`\|T9` `\|T0` | theme colours 1 to 10.  Set in PBX.INI `[Codes] ThemeColors`: ten hex colours, by default `0F 03 0D 0B 09 0E 1F 0C 8C 0A` |
| `\|SA` / `\|RA` | remember the colour / go back to it |
| `\|CY` / `\|CN` | iCE colours (bright backgrounds) on / off |
| `\|CD` `\|LC` | iCE colours off, the same as `\|CN` |

### Cursor

| Code | |
|---|---|
| `\|[A##` `\|[B##` `\|[C##` `\|[D##` | cursor up / down / right / left ## places |
| `\|[X##` `\|[Y##` | cursor to column ## / row ## |
| `\|[K` | clear to the end of the line |
| `\|[0` / `\|[1` | hide / show the cursor |
| `\|SS` / `\|RS` | remember the cursor's place / go back to it |

Callers without ANSI get nothing for these.

### Values

A value PB-X has no use for shows what is in the last column.

**The caller**

| Code | Shows | |
|---|---|---|
| `\|UN` | name | |
| `\|FN` | first name | |
| `\|UH` | handle (the name when there is none) | |
| `\|UC` | city | |
| `\|UA` | address, line 1 | |
| `\|UZ` | address, line 3 (the post code on many boards) | |
| `\|UO` | country | |
| `\|UP` | voice phone | |
| `\|UD` | data phone | |
| `\|UK` | email address | |
| `\|UI` | the comment in the user record | |
| `\|UG` | gender | |
| `\|BI` | birth date | |
| `\|AG` | age | |
| `\|U#` | user number | |
| `\|U1` `\|U2` `\|U3` | Mystic's optional fields | empty |
| `\|UX` `\|UY` | the address (IP) the caller comes from | |
| `\|SI` | how the caller connected | |
| `\|BD` | `TELNET` or `LOCAL` | |
| `\|PW` | days until the password must be changed | 0 |

**Security and flags**

| Code | Shows |
|---|---|
| `\|SL` | security level |
| `\|SD` | name of the security level |
| `\|XD` | days until the level expires |
| `\|XS` | the level after it expires |
| `\|FLxy` | flag: `On` or `Off`.  x is 1-4, y is A-Z or 1-6, for example `\|FL1A`.  PB-X has one set of 32 flags, so x changes nothing |
| `\|FDxy` | the flag's letter |

**Calls and time**

| Code | Shows | |
|---|---|---|
| `\|CS` | the caller's calls | |
| `\|CT` | the caller's calls today | 1 |
| `\|FO` | date of the first call | |
| `\|LO` | date of the last call | |
| `\|TL` | minutes left | |
| `\|TO` | minutes online | |
| `\|ST` | minutes allowed per day | |
| `\|TB` | minutes in the time bank | |
| `\|NE` | minutes until the next event | |
| `\|DA` | today's date, in the caller's date format | |
| `\|TI` | time, 12-hour clock | |
| `\|TM` | time, 24-hour clock | |
| `\|TS` | time with seconds | |

**Messages**

| Code | Shows | |
|---|---|---|
| `\|MB` | name of the current message area | |
| `\|MG` `\|MS` | name of the current message group | |
| `\|MN` | the area's echo tag | |
| `\|MT` | messages in the current area | |
| `\|MP` `\|PS` | messages the caller has written | |
| `\|PC` | messages written per call, in percent | |
| `\|ME` | emails sent | 0 |
| `\|MF` | drafts | 0 |
| `\|MU` `\|MW` | waiting mail | 0 |
| `\|SP` | extra KB the caller may download for each message written | |

**Files**

| Code | Shows | |
|---|---|---|
| `\|FB` | name of the current file area | |
| `\|FG` `\|FS` | name of the current file group | |
| `\|FU` / `\|FK` | files / KB uploaded | |
| `\|DL` / `\|DK` | files / KB downloaded | |
| `\|KT` | KB downloaded today | |
| `\|DT` | files downloaded today | 0 |
| `\|SK` | KB allowed per day | |
| `\|SX` | the most KB the caller may download | |
| `\|RD` `\|RK` | how much the caller must upload, in percent of the downloads ("Upload needed" of the level) | |
| `\|SB` `\|SC` | Mystic's ratio limits | 0 |

**The caller's settings**

| Code | Shows | |
|---|---|---|
| `\|TE` | `Ansi` or `Ascii` | |
| `\|US` | lines on the screen | |
| `\|UL` | language (theme) | |
| `\|UF` | date format | |
| `\|UE` | message editor: `Full` or `Line` | |
| `\|UQ` | quoting: `Standard` or `Lightbar` | |
| `\|UB` | file lists: `Normal` or `Lightbar` | |
| `\|UJ` | message reader: `Normal` or `Lightbar` | |
| `\|UM` `\|ML` | message reader starts at the list: `On` / `Off` | |
| `\|EI` | mailbox starts at the list: `On` / `Off` | |
| `\|HK` | hotkeys: `On` / `Off` | |
| `\|AS` | automatic signature: `On` / `Off` | |
| `\|AV` | available for chat: `Yes` / `No` | |
| `\|CM` | full-screen node chat: `On` / `Off` | |
| `\|IL` | invisible: `On` / `Off` | |
| `\|QA` | QWK archive type | `ZIP` |
| `\|QE` | QWKE packets: `Yes` / `No` | |
| `\|QL` | QWK file list | `No` |

**The board**

| Code | Shows |
|---|---|
| `\|BN` | name of the board |
| `\|BL` | where the board is |
| `\|SN` | the sysop's name |
| `\|DN` | internet domain (PBX.INI `[Email] Domain`) |
| `\|VR` | PB-X's version |
| `\|OS` | `Windows` or `Linux` |
| `\|ND` | this node's number |
| `\|NT` | number of nodes |
| `\|NA` | callers online |
| `\|TC` | total calls to the board |
| `\|MD` | name of the current menu |
| `\|QO` | a random line from `QUOTES.TXT` in the text files folder |

### Lining a value up

Put one of these straight in front of a value code or another code on this page:
`|$R20|UN` shows the name in a column 20 wide.

| Code | |
|---|---|
| `\|$R##` | fill with blanks on the right (text to the left) |
| `\|$L##` | fill with blanks on the left (numbers to the right) |
| `\|$C##` | centre in ## places |
| `\|$T##` | cut to ## characters |
| `\|$r##C` `\|$l##C` `\|$c##C` | the same with the character C instead of a blank |
| `\|PD` | one blank on each side |
| `\|$D##C` | the character C, ## times: `\|$D40-` draws a line 40 long |
| `\|$X##C` | the character C up to column ## |

`|$D` and `|$X` never go past the edge of a screen narrower than 80 columns.

### Actions

| Code | |
|---|---|
| `\|CL` | clear the screen |
| `\|CR` | new line |
| `\|NL` | new line, but only when the cursor isn't at the start of a line |
| `\|BS` | backspace |
| `\|BE` | beep |
| `\|DE` | wait half a second |
| `\|PA` | show the "Press Enter to continue" prompt (006) and wait |
| `\|PN` | wait for any key |
| `\|PE` | wait for Enter |
| `\|PO` | no "More" prompt in the rest of this screen, as Ctrl-E (only in a screen file) |
| `\|PB` | forget keys typed ahead |
| `\|PI` | shows a `\|` |
| `\|CHx` | shows the character x as it is |
| `\|HXnn` | the character with hex number nn |
| `\|XX` | nothing (ends a code when text follows) |
| `\|-Y` / `\|-N` | the next Yes/No question starts at Yes / No |
| `\|IS##` | the next answer can be ## characters at most |
| `\|IW##` | the box for the next answer is ## places wide, [see below](#a-smaller-box-for-an-answer) |
| `\|RP##` | set the line counter for "More" to ## |
| `\|SF##` | terminal font ## |
| `\|TF` `\|LF` | the terminal's own font |
| `\|DI##` | display speed, [see below](#speed) |

Read and then ignored, so Mystic's screens don't show them: `|AA` `|AO`
`|IN##` `|IF` `|IB`.  To stop or allow "More" and Space, use
[Ctrl-B, C, D and E](#single-control-keys).

### A smaller box for an answer

The box of a question is as wide as the longest answer: 35 places for the name
at the login, 25 for the password.  Where a picture stands beside the question,
`|IW##` at the end of the prompt's text makes the box ## places wide, for
example `|IW18`.  The box starts after the blank that PB-X puts behind most
prompts.  The answer can be as long as before: the text slides in the
box.  It counts for one answer, on a screen of any width.  Less than 4 counts
as 4, and a number above the longest answer changes nothing.  Callers without
ANSI have no box.  For a shorter *answer* use `|IS##`; both can be together.

### Speed

`|DI##` sends the rest of a display file at the speed of an old modem, so
ANSI animation can be seen.  Only in display files.  Every file starts at full
speed.

| Code | Speed | Code | Speed |
|---|---|---|---|
| `\|DI00` | full | `\|DI50`-`59` | 19200 |
| `\|DI01`-`09` | 300 | `\|DI60`-`69` | 28800 |
| `\|DI10`-`19` | 1200 | `\|DI70`-`79` | 38400 |
| `\|DI20`-`29` | 2400 | `\|DI80`-`89` | 57600 |
| `\|DI30`-`39` | 4800 | `\|DI90`-`99` | 115200 |
| `\|DI40`-`49` | 9600 | | |

### Another file inside this one

| Code | |
|---|---|
| `\|DFname\|` | shows the display file `name` here.  PB-X picks the right kind (`.ANS`, `.ASC` ...) and size itself, as for [any screen](DISPLAY-FILES.md) |
| `\|ANname\|` | plays the animation `NAME.ANM` while PB-X waits for a key |

A prompt can be replaced by a screen this way: give the prompt the text
`|DFP123|` and make `P123.ANS` and `P123.ASC`.

**Animations.** `NAME.ANM` is in the theme's TXTFILES folder.
`NAME.C40.ANM`, `NAME.C132.ANM` (or any other exact width) goes first for a
screen that wide.  Use it in a menu prompt, a language prompt or a display
file: a spinner behind the prompt, a moving "press Enter".  Mystic's rcspause
`.anm` files have the same format.

    ; remarks above the first number
    120
    |10-
    |10\
    :wait 500

| Line | |
|---|---|
| a number alone | milliseconds between the frames below it (30 or more).  A second number starts another animation beside the first, up to 10 |
| text | a frame, drawn where the cursor waits.  Colours and ANSI work; `\|[X##\|[Y##` draw somewhere else.  Cursor and colour are put back after each frame |
| `:wait 500` | nothing for 500 milliseconds |
| `:stop 30` | stand still after 30 seconds |
| `:end text` | drawn once when a key is pressed, to tidy up |

It starts when everything has been sent and ends at a key, or when something
else writes on the screen.  Callers without ANSI see nothing of it.

### Boxes and pop-up menus

| Code | |
|---|---|
| `\|#B#style#y#header#text#` | a box with a text at row y, centred.  Waits for a key; the screen behind comes back |
| `\|#I#style#y#header#text#` | the same without waiting; it stays |
| `\|#X#style#header#x1#y1#x2#y2#` | draws an empty box from x1,y1 to x2,y2 |
| `\|#Y#style#y#header#text#` | a Yes/No box at row y.  The answer goes to the next Yes/No question, which then isn't asked |
| `\|#V#style#x#y#header#K-text,K-text,...#` | a list with a light bar at x,y.  The key of the line the caller picks is typed into the next input (a menu, a prompt).  `K-` without text is a hidden key, an empty entry a blank line |
| `\|#H#colour#highlight#desc#nK-text,K-text#` | a light bar on one line at the cursor.  n is the line picked first: `2A-Option A,B-Option B` starts at B |
| `\|#H#colour#highlight#desc#n#K-text,K-text#` | the same, with n in a field of its own |
| `\|#B<header>#<text>#` | the older form of `\|#B`: a box in the middle with only a header and a text |

Style 1, 2 or 3 is prompt BOX1 (627), BOX2 (628) or BOX3 (629): frame, shadow
and colours are set there, see [PROMPTS.md](PROMPTS.md).  Esc closes a pop-up
without a key (No for `|#Y`).

### Running programs and scripts

| Code | Runs |
|---|---|
| `\|PX<pex> [args]\|` | a PEX, as menu function 60 |
| `\|DX<add-on> [args]\|` | an add-on ([ADDONS.md](ADDONS.md)) |
| `\|JS<script> [args]\|` | a JavaScript module ([JAVASCRIPT.md](JAVASCRIPT.md)) |
| `\|PY<script> [args]\|` | a Python script: PBX.INI `[Codes] Python`, by default `python *SSCRIPTS\pbxmpy.py *U %s` ([PYTHON.md](PYTHON.md)) |
| `\|MX<script> [args]\|` | a Mystic MPL script: PBX.INI `[Codes] MPL`, by default `*SBATS\PBXMPL.BAT *# *K %s *$` |

`%s` is the script and what follows it; the `*` codes are those of
[door command lines](MENU-COMMANDS.md#codes-in-a-door-command-line).  Set them
in pbxcfg: Shift-F4, "Display codes and scripts".

### Sound, music and pictures

| Code | |
|---|---|
| `\|AU<file>\|` | plays a sound file from PBX.INI `[Codes] SoundDir` (by default `SOUNDS\`; `.WAV` when you give no extension).  For terminals with SyncTERM's sound commands |
| `\|AU<http(s)://...>\|` | plays a sound from the web.  For terminals with TAP+ |
| `\|AUSTOP\|` | stops the sound |
| `\|AM<music>\|` | ANSI music |
| `\|IG<file>\|` | a Sixel picture: `<file>.SIX` from the text files folder |
| `\|TP<command>\|` | any TAP+ command: pictures, sound, video ([TAPPLUS.md](TAPPLUS.md)) |

Only ANSI callers get these.  Sixel pictures, ANSI music and terminal strings
(OSC, APC, DCS, PM, SOS) already inside a display file go out as they are, and
no codes are read inside them.

### Codes for templates

These mean something only in a screen or prompt that a PB-X function fills in:
a list, a message header, a box.  What each stands for is in
[TEMPLATES.md](TEMPLATES.md), or beside the prompt in
[PROMPTS.md](PROMPTS.md).

| Code | |
|---|---|
| `\|&0`-`\|&9` `\|&A`-`\|&E` | the value with that number.  `\|$R20\|&1` lines it up |
| `\|!1`-`\|!9` | marks a place in a screen, and the colour there: where the list starts, where it ends |

### Codes a caller's text can't use

These run things or take over the keyboard, so PB-X reads them only in your
own text (display files, prompts, menus, theme files).  In a message or
another caller's text they are shown as text:

`|PX` `|DX` `|JS` `|PY` `|MX` `|TP` `|AU` `|AM` `|IG` `|AN` `|#Y` `|#V` `|#H`,
`|DF` with a folder in the name, and `@pNAME@`.

Colours and values do work in messages, as they do in Mystic.

## ProBoard and RemoteAccess control codes: ^F and ^K

In **display files only**.  `^F` is one character, Ctrl-F (06 hex), followed by
the letter; `^K` is Ctrl-K (0B hex).

**Width.** Signs between the ^F / ^K and the letter make a column: `@` text to
the left, `#` to the right, `%` centred, `.` one more place.  The column is 2 plus
the number of signs, so `^F@@@@@@@@A` is the name in 10 places.

### ^F: the caller

| Code | Shows | Code | Shows |
|---|---|---|---|
| `^FA` | name | `^F1` | handle |
| `^FB` | city | `^F2` | hotkeys on/off |
| `^FC` | nothing (was the password) | `^F3` | IBM characters on/off |
| `^FD` | data phone | `^F4` | state |
| `^FE` | voice phone | `^F5` | birth date |
| `^FF` | date of the last call | `^F6` | expiry date |
| `^FG` | time of the last call | `^F7` | days until expiry |
| `^FH` `^FI` `^FJ` `^FK` | all 32 flags (each of the four shows the same) | `^F8` | Avatar on/off |
| `^FL` | credit | `^F9` | Avatar/0+ on/off |
| `^FM` | messages written | `^F0` | full-screen editor on/off |
| `^FN` | highest message read | `^F>` | mail is forwarded to |
| `^FO` | level | `^F<` | date format |
| `^FP` | calls | `^F[` | KB left today |
| `^FQ` | files uploaded | `^F!` | minutes until downloading is allowed |
| `^FR` | KB uploaded | `^F~` | download delay in minutes |
| `^FS` | files downloaded | `^F$` | address line 1 |
| `^FT` | KB downloaded | `^F'` | address line 2 |
| `^FU` | minutes used today | `^F&` | address line 3 |
| `^FV` | lines on the screen | ``^F` `` | gender |
| `^FW` | first name | `^F:` | date of the first call |
| `^FX` | ANSI on/off | `^F"` | country |
| `^FY` | "More" pauses on/off | `^F=` | fax |
| `^FZ` | screen clearing on/off | `^F]` | comment |
| `^F*` | file group's number | `^F(` | file group's name |
| `^F+` | message group's number | `^F)` | message group's name |
| `^F_` | minutes left | `^F\` | language |
| `^F;` | nothing | `^F^` | nothing |

RemoteAccess's `^F#` and `^F%` aren't there: ProBoard uses `#` and `%` for the
width.

### ^K: the board

| Code | Shows | Code | Shows |
|---|---|---|---|
| `^KA` | total calls | `^KP` | PB-X's version |
| `^KB` | last caller | `^KQ` | minutes allowed per day |
| `^KC` | total messages | `^KR` | baud rate |
| `^KD` `^KE` | number of the first / last message in the area | `^KS` | day of the week, short |
| `^KF` | times the caller paged | `^KT` | KB allowed per day |
| `^KG` | day of the week | `^KU` | minutes until the next event |
| `^KH` | number of users | `^KV` | time of the next event |
| `^KI` | time | `^KW` | node number |
| `^KJ` | date | `^KX` | **logs the caller off** |
| `^KK` | minutes online | `^KY` | message area's name |
| `^KL` `^KN` | 0 | `^KZ` | file area's name |
| `^KM` | minutes used today | `^K0` | messages in the area |
| `^KO` | minutes left | `^K1` | message area's number, as in the caller's list |
| `^K$` | callers today | `^K2` | file area's number, as in the caller's list |
| `^K&` | files tagged | `^K(` | the language's name |
| `^K'` | 0 (KB tagged) | `^K/` | clears to the end of the line |

| Code | |
|---|---|
| `^K!NAME\|` | shows the display file NAME |
| `^K]nnn` | shows language prompt nnn (three digits) |
| `^K[cc` | colour cc in hex, background first: `^K[1E` is yellow on blue |

### Single control keys

In display files.  ANSI and Avatar codes work too.

| Key | |
|---|---|
| `^A` | wait for Enter |
| `^B` / `^C` | the caller can't / can stop the file |
| `^D` / `^E` | "More" pauses on / off |
| `^G` | beep |
| `^L` | clear the screen |
| `^V` `^Y` | Avatar codes |
| `^W` | wait one second |
| `^X<command>\|` | runs a command as menu function 7.  Only with PBX.INI `[Codes] TextShells = Yes` (it is off) |
| `^Z` | ends an `.ANS` or `.ASC` file; what follows (SAUCE) isn't shown |

While a file is shown, S or Space stops it and P pauses.

## Renegade codes: %XX

Capitals or not.  A `%` right after ^F or ^K is ProBoard's width sign.

| Code | | Code | |
|---|---|---|---|
| `%AB` | credit | `%ND` | node |
| `%AD` | address line 1 | `%O1` | `ANSI`, `AVATAR` or `ASCII` |
| `%BD` | `TELNET` or `LOCAL` | `%O2` | lines on the screen |
| `%BN` | board name | `%O3` | screen clearing |
| `%BS` | backspace | `%O4` | full-screen editor |
| `%CL` | clear the screen | `%O5` | "More" pauses |
| `%CM` | highest message read | `%O6` | hotkeys |
| `%CN` `%CT` | message group | `%O7` | `Off` |
| `%CR` | credit | `%O8` | mail is forwarded to |
| `%DA` | date | `%O9` | colour |
| `%DD` `%KD` | KB allowed per day | `%PA` | "Press Enter" and wait |
| `%DE` | wait half a second | `%PC` | posts per call in percent |
| `%DFname%` | shows a display file | `%PD` `%PN` | data phone |
| `%DK` | KB downloaded | `%PS` | messages written |
| `%DL` | files downloaded | `%PV` | voice phone |
| `%DS` `%SL` | level | `%RN` | real name |
| `%DT` | `morning`, `afternoon` or `evening` | `%SC` | total calls to the board |
| `%ED` | expiry date | `%SN` | sysop |
| `%EX` | days until expiry | `%SX` | gender |
| `%F#` | file area number | `%TA` | minutes put in the time bank |
| `%FB` | file area | `%TB` | minutes in the time bank |
| `%FD` | first call | `%TC` | the caller's calls |
| `%FN` | first name | `%TI` | time |
| `%GN` | `Mr.` or `Ms.` | `%TK` | KB downloaded today |
| `%HM` | highest message | `%TT` | minutes used in all |
| `%KR` `%NR` | uploaded KB in percent of downloaded KB | `%TU` | number of users |
| `%LC` | last call | `%UA` | age |
| `%LF` | new line | `%UB` | birth date |
| `%LN` | last name | `%UK` | KB uploaded |
| `%LO` | city | `%UL` | files uploaded |
| `%M#` | message area number, as in the caller's list | `%UN` | handle (the name when there is none) |
| `%MB` | message area | `%UU` | user number |
| `%ML` `%TL` | minutes left | `%VR` | `PB-X` and the version |
| `%MO` `%TO` | minutes online | `%ZP` | address line 3 |

Always 0: `%DB` `%ES` `%EW` `%FK` `%IL` `%MR` `%QD` `%QU` `%TD`.  Always 1:
`%UC`.  Show nothing: `%AO` `%PO` `%BP` `%PW` `%D1`-`%D3` `%S1`-`%S3`.

**Colours `^0`-`^9`** (display files only) are Renegade's default colours:

| `^0` | `^1` | `^2` | `^3` | `^4` | `^5` | `^6` | `^7` | `^8` | `^9` |
|---|---|---|---|---|---|---|---|---|---|
| white | cyan | light magenta | light cyan | light blue | yellow | white on blue | light red | light red, blinking | light green |

## Macros: `@<NAME>@`

In menu prompts, menu item text, menu item data and door command lines.
`@<NAME:20>@` makes the value 20 wide.  In a command line PB-X takes signs out
of the caller's own values that a command shell would act on.

`@<CURMSGAREA#>@` and `@<CURFILEAREA#>@` in a menu prompt or an item's text are the
numbers in the caller's list.  In an item's data and in command lines they are
PB-X's own numbers, which the menu functions need.

| Macro | | Macro | |
|---|---|---|---|
| `@<NAME>@` | caller's name | `@<CURMSGAREA>@` | message area |
| `@<FIRSTNAME>@` | first name | `@<CURMSGAREA#>@` | its number (see below) |
| `@<LASTNAME>@` | last name | `@<CURMSGGROUP>@` | message group |
| `@<HANDLE>@` | handle | `@<CURMSGGROUP#>@` | its number |
| `@<CITY>@` | city | `@<CURFILEAREA>@` | file area |
| `@<COUNTRY>@` | country | `@<CURFILEAREA#>@` | its number (see below) |
| `@<VOICEPHONE>@` | voice phone | `@<CURFILEAREADIR>@` | its folder |
| `@<DATAPHONE>@` | data phone | `@<CURFILEGROUP>@` | file group |
| `@<PASSWORD>@` | the password; don't show it | `@<CURFILEGROUP#>@` | its number |
| `@<LEVEL>@` | level | `@<NUMMSG>@` | messages in the area |
| `@<USERREC>@` | user record, counted from 0 (one less than `\|U#`) | `@<TOTALMSG>@` | messages in all areas |
| `@<LASTDATE>@` | date of the last call | `@<LOWMSG>@` `@<HIGHMSG>@` | number of the first / last message in the area |
| `@<LASTTIME>@` | time of the last call | `@<CURMENU>@` | current menu |
| `@<TMLEFT>@` | minutes left | `@<LANGUAGE>@` | language |
| `@<TMONLINE>@` | minutes online | `@<SYSDIR>@` | PB-X's folder |
| `@<NUMYELLS>@` | times the caller paged | `@<STARTDIR>@` | the folder PB-X was started from |
| `@<DATE>@` | date | `@<MNUDIR>@` | menus folder |
| `@<TIME>@` | time | `@<TXTDIR>@` | text files folder |
| `@<NODE>@` | node | `@<MSGDIR>@` | message folder |
| `@<BAUD>@` | baud rate | `@<NLDIR>@` | nodelist folder |
| `@<PORT>@` | port | `@<PEXDIR>@` | PEX folder |
| `@<ID>@` | name of the security level | `@<UPDIR>@` | upload folder |
| `@<SYSOPNAME>@` | sysop | `@<PVTDIR>@` | private upload folder |
| `@<NUMUSERS>@` | number of users | `@<VERSION>@` | PB-X's version |
| `@<TOTALCALLS>@` | total calls | `@<%NAME>@` | the environment variable NAME |

`@<#1>@`-`@<#7>@` are bright colours 1-7, `@<#B1>@`-`@<#B7>@` the same colours
blinking.  A name PB-X doesn't know shows `[UNKNOWN:name]`.

## Codes in language prompts

Prompts are in the theme's language file (`NAME.TXT`) and in pbxcfg's language
editor.  All pipe codes and Renegade codes work.  And:

| Code | |
|---|---|
| `^` | the prompt's highlight colour on, and off again |
| `\07` | PC colour in hex, background first: `\0E` is yellow, `\1F` white on blue |
| `\HB` `\HG` `\HC` `\HR` `\HP` `\HY` `\HW` | bright blue, green, cyan, red, purple, yellow, white |
| `\LB` `\LG` `\LC` `\LR` `\LP` `\LY` `\LW` | the same colours, dark |
| `\\` `\^` | a `\` or a `^` itself |
| `%a` `%b` ... | the value the prompt's place in PB-X fills in.  Keep the ones the prompt has |
| `\|&1` `\|&2` ... | the same in PB-X's newer prompts |
| `@pNAME@` | runs the PEX NAME here |
| `@aNAME@` | shows the display file NAME here |
| `\x0A` | in the `.TXT` file: the character with that hex number (0A is a new line, 22 a `"`) |

A prompt that is nothing but `@NAME` shows the display file NAME, `!NAME` runs
an MPL script and `#NAME` a Python script (Mystic's forms, without a closing
`@`).

**"Press Enter".** Prompt 006 is shown at the cursor.  To put it in the middle
of its own line, start it with `|NL|[X33`.  To make it move, put
`RCSPAUSE.ANM` in the theme's TXTFILES folder and use

    006 _S_PRESS_ENTER_TO_CONTINUE 7 15 0 2 "" "|NL|ANRCSPAUSE|"

The flag 2 means "no colours of its own".  For Yes/No questions as a light bar
see prompts 812 and 813 in [PROMPTS.md](PROMPTS.md).

## Codes in menu lines

In a menu's prompt and in the text of its items:

| Code | |
|---|---|
| `^` | the menu's highlight colour on, and off again |
| `~` | minutes left |
| `` ` `` | current message area |
| `@` | current file area |
| `\1`-`\7` | colours 1-7 |
| `\0` | the menu's own colour |
| `;` at the end | the next item goes on the same line |
| `;` alone | the item shows nothing, not even an empty line |

All pipe codes, Renegade codes and `@<NAME>@` macros work too.

## Synchronet codes in JavaScript

Modules that print with `console.putmsg()`, `console.printfile()` or
`bbs.atcode()` get Synchronet's @-codes.  They don't work in PB-X's own
screens.  Behind the name: `-L20` left, `-R20` right, `-C20` centred, `-Z5`
zeros in front, `-T20` cut; `|20` and `>20` are other ways to write it.

| | |
|---|---|
| **Actions** | `@CLS@` `@CLEAR@` `@PAUSE@` `@MORE@` `@BEEP@` `@BELL@` `@CRLF@` `@CLR2EOL@` `@CLREOL@` `@CLRLINE@` `@CLR2EOS@` `@HOME@` `@PUSHXY@` `@POPXY@` `@GOTOXY:x,y@` `@DELAY:n@` `@POS:n@` |
| **Caller** | `@ALIAS@` `@USER@` `@HANDLE@` `@NAME@` `@UN@` `@REALNAME@` `@REAL@` `@FIRST@` `@FIRSTREAL@` `@LAST@` `@USERNUM@` `@UN#@` `@USERID@` `@LOCATION@` `@FROM@` `@CITY@` `@STATE@` `@ZIP@` `@ADDR1@` `@ADDR2@` `@COMPANY@` `@PHONE@` `@HOMEPHONE@` `@DATAPHONE@` `@NOTE@` `@MEMO@` `@MEMO1@` `@SEX@` `@GENDER@` `@BIRTH@` `@BDATE@` `@AGE@` `@IP@` `@HOST@` `@HOSTNAME@` `@CID@` `@CALLID@` |
| **Security, calls** | `@SECURITY@` `@SL@` `@SEC@` `@LEVEL@` `@EXDATE@` `@EXPDATE@` `@LOGONS@` `@NUMTIMESON@` `@CALLS@` `@TCALLS@` `@FIRSTON@` `@FIRSTDATEON@` `@LASTON@` `@LASTDATEON@` `@LASTTIMEON@` |
| **Time** | `@TLEFT@` `@TIMELEFT@` `@MINLEFT@` `@LEFT@` `@TUSED@` `@TIMEUSED@` `@TIMELIMIT@` `@TLIMIT@` `@TIME@` `@SYSTIME@` `@DATE@` `@SYSDATE@` `@TIMEZONE@` `@TIME_UTC@` `@DATE_UTC@` |
| **Messages, files** | `@MSGS@` `@POSTS@` `@MSGSLEFT@` `@UPS@` `@UPFILES@` `@ULS@` `@DOWNS@` `@DLFILES@` `@DLS@` `@UPK@` `@UPBYTES@` `@DOWNK@` `@DLBYTES@` `@DTODAY@` `@KTODAY@` `@CDT@` `@CREDITS@` |
| **Areas** | `@SUB@` `@SUBL@` `@SMB_SUB@` `@SN@` `@SUB#@` `@SMB_SUB_NUM@` `@DIR@` `@DIRL@` `@FILE_AREA@` `@DN@` `@DIR#@` `@FILE_DIR_NUM@` |
| **Terminal** | `@ROWS@` `@TERMROWS@` `@COLS@` `@TERMCOLS@` `@TERM@` `@TERMTYPE@` `@ANSI@` `@BPS@` `@BAUD@` `@CONN@` `@CONNECT@` `@PROTOCOL@` (these three: always `Telnet`) |
| **Board** | `@BBS@` `@BOARDNAME@` `@SYSOP@` `@LOCATION_BBS@` `@NODE@` `@NN@` `@TNODES@` `@TNODE@` `@NODES@` `@VER@` `@VERSION@` `@FULL_VER@` `@VER_NOTICE@` `@PLATFORM@` `@OS_VER@` `@JS_VER@` `@COPYRIGHT@` `@QWKID@` (always `PBX`) |
| **Read, no effect** | `@NOPAUSE@` `@POFF@` `@PON@` `@QUIET@` `@HOT@` `@RESETPAUSE@` |

## Codes that belong to one thing

| Where | Codes | Page |
|---|---|---|
| door command lines | `*#` `*N` ... | [MENU-COMMANDS.md](MENU-COMMANDS.md#codes-in-a-door-command-line) |
| questionnaires | `ASK`, `DISPLAY` ... | [QUESTIONNAIRES.md](QUESTIONNAIRES.md) |
| LASTCALL.INI, weather, web pages | `{name}` `{{name}}` | [TEMPLATES.md](TEMPLATES.md) |
| texts posted by pbxpost | `{date}` `{bbs}` | [POST.md](POST.md) |
