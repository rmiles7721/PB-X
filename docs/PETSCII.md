# PETSCII (Commodore 64/128) callers

PB-X finds PETSCII callers the way ANetBBS (docs/25-petscii.md) and
Synchronet do: by the port they call.  There are two ports, one for each
screen width, both off until the sysop turns them on:

| Width | PBX.INI [PETSCII] | Default port |
|-------|-------------------|--------------|
| 40 columns | `Enabled40 = Yes`, `Port40` | 6400 |
| 80 columns | `Enabled80 = Yes`, `Port80` | 6401 |

pbxcfg: Shift-F7, "PETSCII (Commodore) ports".  pbxd has to be restarted.
Every caller on such a port is PETSCII at that width - there is no
terminal test, as real C64 clients don't answer one.

What the caller gets:

* The lower-case character set is switched on (0x0E) and the screen
  cleared before anything else, so a password typed at the login keeps
  its case (ANetBBS's real-hardware lesson).
* Everything PB-X, its add-ons and doors write (CP437 with ANSI codes) is
  turned into PETSCII on the way out (`src/node/petscii.cpp`):
  * colours: the nearest Commodore colour, for the C64 at 40 columns and the
    C128's screen at 80. A background becomes reverse video in its colour.
  * cursor positions: HOME and the cursor keys. Lightbars, the message
    reader, lists and pop-ups work.
  * lines, corners, blocks and shades have PETSCII characters; accented
    letters become their plain letter.
  * a line exactly as wide as the screen doesn't get an empty line after it.
  * TAP+, sound, Sixel, fonts and `|AN|` animations are left out.

## Screens

For `NAME` PB-X takes the first of these, each from the caller's theme, then
the theme it falls back to, then the system's TXTFILES:

1. `NAME.C40.SEQ` on the 40 column port, `NAME.C80.SEQ` on the other
2. `NAME.SEQ`: Commodore PETSCII art, sent byte for byte. It clears the
   screen itself (0x93) and should end with 0x0E, the lower-case set
3. `NAME.C40.ASC` (40 columns), `NAME.ASC`
4. on 80 columns only: `NAME.ANS`, its codes turned into PETSCII

The screens PB-X draws in (ANSIMLST, ANSIMRD, RSSITEMS, FILELIST, MAILBOX ...)
are the `.ANS` ones on 80 columns. On 40 columns there are only 25 rows and
the `.C40.ANS` ones are made for 45, so PB-X draws its own. Settings files of
such screens: `MSG_INDEX.PET.INI` for a 40 column Commodore, never the `.C40.INI`.

## Doors

* 80 columns: all doors. What they send is translated, and "where is the
  cursor?" (ESC[6n) is answered for the Commodore. File transfers are not
  touched.
* 40 columns: only the menu items that say `cols=40` (MENUKEYS.md). For others
  the caller sees prompt 778. Without `cols=` this counts for functions 7, 77,
  78, 81, 86 and 87; `cols=80` closes any other item (a PEX game, function 60).
  A command with `*=` (nothing on the caller's screen) always runs.

## Keys

DEL is backspace, the cursor keys and HOME are the ANSI ones, the left-arrow
key is Esc (a C64 has no Esc key), shift-@ is `_`.
