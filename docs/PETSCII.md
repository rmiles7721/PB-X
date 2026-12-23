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
* No ANSI or Avatar, whatever the user record says (the record itself is
  not changed): `.ASC` screens, and `NAME.C40.ASC` on the 40 column port.
* A `NAME.SEQ` screen (Commodore PETSCII art) is sent as it is, before any
  `.ASC`.
* Text is turned into PETSCII: letters swapped for the lower-case set,
  CR alone for a new line, clear screen = 0x93, backspace = cursor left;
  ANSI sequences dropped; CP437 line and box drawing becomes spaces and
  accented letters their plain letter (as ANetBBS does).
* Keys come back as ASCII (DEL = backspace, the cursor keys as ANSI
  cursor keys).
