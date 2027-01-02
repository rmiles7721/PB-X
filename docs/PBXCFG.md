# pbxcfg - what PB-X added to ProBoard's configuration program

## Search for a setting (Shift-F8, or the last item of the main menu)

Type one or more words (`port`, `ssh port`, `nokill`). With more than one
result pick one from the list; pbxcfg goes to that menu, with the cursor on the
setting. The list is made from the menus themselves, so new settings are in it.

## Menus and languages: text files

Menus and languages have text copies (`NAME.MNU`, `NAME.TXT`; [THEMES.md](THEMES.md)).
pbxcfg reads them when the menu or language editor opens a theme, only that theme's, and
writes the text file when you save. Starting and ending pbxcfg touches none of them;
`pbxtext sync C:\PB` brings every theme in step. Mistakes in a text file are in
`PBXTEXT.ERR`. Deleting a menu deletes its `.MNU` too.

## See a prompt as a caller does (V in the language editor)

**V** in the list of prompts shows the selected one on a black screen of 80 x 25: its colors, its
display files (`|DFname|`, `@aNAME@`), the box of `|IW##` and the cursor where the caller types.
Any key goes back. While you edit a prompt it is **Alt-V**, and you see what is typed at
that moment, saved or not. Looking never changes anything.

* The screens are those of this theme, then of the themes it falls back to, then the
  board's own. One that isn't there is named in grey below the prompt.
* Codes about a caller show an example (`|UN` is John Doe). `|BN`, `|BL`, `|SN` and `|NT` are your
  board's own.
* `%a`, `%b` and `|&1`, `|&2` ... stay as they are, as wide as their value will be.
* An animation (`|ANname|`) shows its first frame. Programs, sounds, Sixel pictures and pop-up
  boxes (`|#`) aren't run or drawn; they are named below the prompt.
* 256 and 24 bit colors show as the nearest of the 16.
* A screen longer than 25 lines shows its end, as the caller is left with. Up, Page Up
  and Home go back.

## Lists of message and file areas

| Key | Does |
|---|---|
| Alt-F | show only the areas with this text in the name, data name, group or kind (empty = all) |
| Alt-O | order: own order, number, name, group and name, data name, kind and name |
| Alt-G | groups: add the marked areas (no marks: every area in the list) to a group, remove them from one, or turn "All groups" on or off |
| Alt-W | file areas: [New files](#new-files-yes-or-no) Yes or No for the marked areas (no marks: every area in the list) |
| Alt-N | unsubscribe from the echo (message areas) |
| Space on a Group field of an area | the list of groups, to pick one from |
| Space on a group field of "New areas" (FidoNet) | the list of groups: Space marks up to four, Enter is done. Or type names or numbers with commas: `3,10`. Space lists them only as the first key in the field, after that it is a space |

Alt-G says how many areas change and asks first. Adding takes the first free of an area's
four group fields; an area with none free stays as it is. "All groups" = Yes shows the
area in every group, whatever its own groups are.

### New files: Yes or No

Every file area has **New files**, and it is Yes until you change it. No is for big
collections, CD-ROMs, backups and anything that not every caller wants to see:

* new file scans (menu function 37) leave the area out, unless the menu or the caller
  asks for it by its number;
* in FSCAN (add-on, from 1.1) it is off until the caller switches it on;
* `pbxsky`, `pbxface` and the new files announcer (NEWFANN, from 2.1) don't post its files.

The area stays in every list, and its files can be found and downloaded as before.

For many areas: Alt-F shows those with a word in the name, folder or group, then Alt-W
sets them all. Alt-F with `New files: No` shows the ones that are left out. Or with a
list, `SYSTOOLS\NEWFILES.PY` (`tools/scripts/newfiles.py`, Python 3), with nobody in pbxcfg:

    python C:\PB\SYSTOOLS\NEWFILES.PY                         the areas that say No
    python C:\PB\SYSTOOLS\NEWFILES.PY no "*cdrom*" 40-95      what would change
    python C:\PB\SYSTOOLS\NEWFILES.PY no -w "group:Simtel*"   changes it
    python C:\PB\SYSTOOLS\NEWFILES.PY no -w @areas.txt        areas from a file, one a line

Numbers, names with `*` and `?`, and `group:` with the name of a group can be mixed. A line
of the file can be a number, a tab and a name: then the area must have that name. If
something fits no area, nothing is written. The old file is kept as `FILECFG.BAK`.

Saving a file area makes the folder of its files and the folder of its listing file when
they aren't there yet (parent folders too), or says that it can't.

**An area keeps its number for good.** What callers chose, tagged files, menus,
AREAS.BBS and the settings go by it, so nothing changes it and no new area gets
the number of a deleted one (only when all 10000 are used, or when you type it at
Alt-A).

The list shows the areas in **your own order**, which is kept apart from the numbers
(`MSGORDER.PBX`, `FILORDER.PBX` in DATA; without them: by number). Ins makes a new area
at that place in the list, Alt-M moves the marked areas to where the bar is and Alt-S
sorts them by name: only the order changes. Marks stay on their areas when the
list changes; Alt-F and Alt-O take them off, so nothing out of sight is ever changed. New areas from echoes and Alt-A come
last. Scans, file lists and "next area" (`/M=+`, `/F=+`) follow this order; the lists
callers pick from stay sorted by name, and callers see them numbered 1, 2, 3 ... down
the list (groups too), not with the numbers used here. A new area without a name isn't made.

## User editor

Numbers that are only kept so nobody gets them again (comment "(number not used again)",
made by the import from Mystic) are left out of Page Up/Down, the search and the list
(Alt-L). They stay in the file, and the record number in the title is the real one, so
it can go from 1 to 3. Deleted users are still shown.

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
