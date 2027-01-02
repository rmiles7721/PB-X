# The user list's look: USERLIST.INI

`USERLIST.INI` in a theme's TXTFILES is the whole look of the user list (menu
function 13): the lines over it, each user's line, the lines under it, the
colours, the columns and the pause.  It is read every time the list is shown,
so a change is seen the next time, without a restart.

    [List]
    Head1=|14User Name                      Location            Last call
    Head2=|15|$D30- |$D18-  |$D16-
    Row=|14{name,30} |11{city,18}  |10{date}, {time}
    Foot1=
    Foot2="|11{count} users "

| Key | |
|---|---|
| `Header` | a screen of the theme in place of the Head lines: `Header=USERS` shows `USERS.ANS` (`.ASC`, `USERS.C40.ANS` ...) |
| `Head1` - `Head9` | lines over the list. A number left out is an empty line |
| `Row` | one user. `Row2` - `Row9`: more lines for each user |
| `Foot1` - `Foot9` | lines under the list; the pause goes on in the last one |
| `Footer` | a screen in place of the Foot lines |
| `Pause` | the text of the pause; empty or left out = prompt 006 |
| `PauseScreen` | a screen in place of it |

## Fields

`{name}`, or `{name,30}` for a column 30 wide: a longer value is cut, words
start at the left, numbers end at the right (as in LASTCALL.INI).

| Field | |
|---|---|
| `{name}` | the name, or the handle when the menu item has `/H` |
| `{city}` `{state}` `{country}` | |
| `{date}` `{time}` | last call: `31 Dec 26` `14:05` |
| `{dd}` `{mm}` `{yy}` `{mon}` | the last call's day, month, year and month name |
| `{first}` | first call, as `{date}` |
| `{calls}` `{posts}` `{uploads}` `{downloads}` | |
| `{badges}` | how many badges the caller has; empty for none ([BADGES.md](BADGES.md)) |
| `{level}` `{id}` | the access level's number and name |
| `{count}` | the number in the list; in Foot and Pause how many are in it |

Up to 14 fields in one line; more lines with `Row2`.  All the display codes of
[DISPLAY-CODES.md](DISPLAY-CODES.md) work too: `|00`-`|15` colours, `|16`-`|23`
backgrounds, `|$D30-` a character 30 times, `|CR` a new line, `|BN` the board's
name.  `"..."` around a line keeps the spaces at its start and end.  A line that
starts with `;` is a remark.

A field PB-X doesn't know is shown as it is written, and the log has a line
about it.  So has a screen that isn't there.

## Phones (fewer than 80 columns)

`[List40]` has the same keys, for callers with fewer than 80 columns.  Without a
`Row` in it PB-X makes `[List]` fit: name and city stay, the other columns go.
`[List132]` is for 132 columns and more.  `USERLIST.C40.INI` and `USERLIST.C132.INI` work as for any theme file.

## Without the file

A theme without `USERLIST.INI` gets the one of the theme it falls back to.  If
there is none, or it has no `Row`, the list uses the language prompts 198
(heading), 538 (a user) and 180 (end), as before.  With the file those three
aren't used.  The question of `/S` stays prompt 179.
