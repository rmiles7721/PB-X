# pbxcfg - what PB-X added to ProBoard's configuration program

## Search for a setting (Shift-F8, or the last item of the main menu)

Type one or more words (`port`, `ssh port`, `nokill`). With more than one
result pick one from the list; pbxcfg goes to that menu, with the cursor on the
setting. The list is made from the menus themselves, so new settings are in it.

## Lists of message and file areas

| Key | Does |
|---|---|
| Alt-F | show only the areas with this text in the name, data name, group or kind (empty = all) |
| Alt-O | order: number, name, group and name, data name, kind and name |
| Alt-N | unsubscribe from the echo (message areas) |

Marking, inserting, moving and sorting the areas themselves work in the whole
list by number. A deleted area leaves an empty record when others follow it, so
the numbers of the other areas stay the same. Alt-A (Add) offers the first free
number, and areas made for new echoes take it too; Enter on `<end>` and Ins don't. When
numbers do change (insert, move, sort), AREAS.BBS, FILEECHO.BBS, the netmail,
bad and dupes areas of FTN.INI and the email area of PBX.INI are changed too.
Menus with an area number in their data are not.

## Unsubscribe

Alt-N, or the question when an echo area is deleted. The form is filled in from
the link's settings: uplink, area manager's name (AreaFix; per link
`AreaManager`), password, `-ECHO` as the command. Everything can be changed and
three more commands added (`?` lists the common ones). It becomes a netmail to
that system; choose whether PB-X calls now or sends it with the next call.
**Unlink here** takes the uplink off the area in AREAS.BBS.

## Netmail (Internet & FidoNet, FidoNet, Netmail)

Lists the netmail area, newest first: Enter reads, Ins writes, Alt-R replies,
Del deletes, Alt-S sends what is waiting (`pbxtoss scan`, `pbxbink poll`).

## Copy and paste

Ctrl-C, Ctrl-X and Ctrl-V in every field; the right mouse button pastes in
pbxcfg's window. In lists Alt-C copies an entry and Ctrl-P pastes it, Alt-U and
Alt-D move it.
