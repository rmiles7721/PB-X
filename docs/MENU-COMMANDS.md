# Menu commands: the complete list

Every function a menu item can run, 0 to 102, with everything you can type in
its Data field.  [All pages](README.md) · [Display codes](DISPLAY-CODES.md) ·
[Display files](DISPLAY-FILES.md) · [Templates](TEMPLATES.md)

You set these in pbxcfg (Menus), or in the menu's text file (`MENUS\NAME.MNU`,
[below](#the-menu-text-file)).  In the lists here:

* `<menu>` is something you fill in; `[/N]` can be left out; `a|b` is one of these.
* `<areas>` is a list of areas, [see below](#lists-of-areas).
* An empty Data column means the function takes no data.
* Display codes `@<NAME>@` work in the data of every function.

## By number

| No. | Does | Data |
|---|---|---|
| 0 | only shows the item's text | |
| 1 | goes to a menu | `<menu> [options]`, [see below](#going-to-a-menu-1-2-3-4) |
| 2 | goes to a menu, and remembers this one for function 3 | `<menu> [options]` |
| 3 | goes back to the menu before | |
| 4 | goes to a menu and forgets the ones before | `<menu> [options]` |
| 5 | shows a display file | `<name>` without extension |
| 6 | changes the caller's state | |
| 7 | runs a program or a door | the command line, with [`*` codes](#codes-in-a-door-command-line) |
| 8 | shows what PB-X is, its version and credits | |
| 9 | logs off (shows `GOODBYE`) | `/` = doesn't clear the screen first |
| 10 | graph: calls per hour (PEX `_GRAPH`) | |
| 11 | pages the sysop | the text to show while it rings |
| 12 | runs a [questionnaire](QUESTIONNAIRES.md) | `<name>` |
| 13 | user list ([USERLIST.md](USERLIST.md)) | `/H` handles, `/S` asks for a search text first |
| 14 | shows times: now, online, left | |
| 15 | shows a display file and waits for Enter | `<name>` |
| 16 | changes the caller's city | |
| 17 | changes the password | |
| 18 | changes the number of screen lines | |
| 19 | screen clearing on/off | [on/off words](#turning-something-on-or-off) |
| 20 | "More" pauses on/off | [on/off words](#turning-something-on-or-off) |
| 21 | ANSI on/off | [on/off words](#turning-something-on-or-off) |
| 22 | looks for new mail and files | `/M` mail only, `/F` files only |
| 23 | reads messages | `<area>`, [see below](#messages-23-24-25-27-28-44-49-75) |
| 24 | lists messages | `<area>` |
| 25 | lists messages, one line each | `<area>` |
| 26 | graph: calls per day (PEX `_GRAPH`) | |
| 27 | writes a message | `<area> [options]` |
| 28 | the caller marks the areas for combined reading | `/M` = the areas for the mail check instead |
| 29 | graph: calls per week (PEX `_GRAPH`) | |
| 30 | shows a folder as it is on disk | `[path]`; empty = asks |
| 31 | lists the files of an area | `<area>`; `X` = the current one |
| 32 | downloads | [see below](#files-30-to-39-54-68-76-101) |
| 33 | uploads | [see below](#files-30-to-39-54-68-76-101) |
| 34 | shows what is in an archive the caller picks | `[area]` where the bar starts |
| 35 | searches descriptions for a word | `<areas>` `[/FG]` `[/FG=n]` |
| 36 | searches file names | `<areas>` `[/FG]` `[/FG=n]` |
| 37 | lists new files. Areas with "New files" = No in pbxcfg only when they are named by number or `X` | `<areas>` `[/FG]` `[/FG=n]` `[/LIST=<file>]` |
| 38 | shows a text file whose name the caller types | `<path>` it is in |
| 39 | shows one text file | `<path and name>` |
| 40 | shows a display file as the menu's picture; menu keys work while it is shown.  With `<name>.INI`: a [light bar](MENUKEYS.md#a-light-bar) | `<name>` |
| 41 | full-screen editor on/off | [on/off words](#turning-something-on-or-off) |
| 42 | hotkeys on/off | [on/off words](#turning-something-on-or-off) |
| 43 | clears the marked messages | |
| 44 | marks all areas for combined reading, or none | `/M` = the areas for the mail check instead |
| 45 | shows one text file and waits for Enter | `<path and name>` |
| 46 | changes the caller's level and flags | `[level] [A+] [B-]`, for example `50 A+ 1-` |
| 47 | writes a line in the node's log | the text |
| 48 | top list of callers | `<letter> [how many]`, [see below](#top-lists-48) |
| 49 | picks a message area | [see below](#messages-23-24-25-27-28-44-49-75) |
| 50 | who is online | `/H` = handles |
| 51 | last callers (PEX or add-on `_LC`) | [LASTCALL's own](TEMPLATES.md#last-callers-lastcallini): `[number] [/N=node] [/H]` |
| 52 | user editor for the sysop | |
| 53 | chat between nodes | `/H` = handles |
| 54 | picks a file area | [see below](#files-30-to-39-54-68-76-101) |
| 55 | nothing (not used) | |
| 56 | IBM characters on/off | [on/off words](#turning-something-on-or-off) |
| 57 | changes the voice phone number | |
| 58 | changes the data phone number | |
| 59 | changes the handle | |
| 60 | runs a PEX or an add-on | `[/I] <name> [arguments]`; `/I` = no error when it isn't there |
| 61 | bulletin menu | `<prefix> [prompt]`, [see below](#bulletins-61) |
| 62 | Avatar on/off | [on/off words](#turning-something-on-or-off) |
| 63 | Avatar/0+ on/off | [on/off words](#turning-something-on-or-off) |
| 64 | graph the caller picks (PEX `_GRAPH`) | |
| 65 | as 40, and shows a `.RIP` file too | `<name>` |
| 66 | RIP font: `ON` small, `OFF` large | [on/off words](#turning-something-on-or-off) |
| 67 | RIP graphics on/off | [on/off words](#turning-something-on-or-off) |
| 68 | edits the list of tagged files | |
| 69 | picks a language (theme) | empty = a list, in the order of PBX.INI `[Themes]` as before the login; `/<name>` = that one at once; `/<name> /ASK` = asks first |
| 70 | date format | |
| 71 | mailing address | |
| 72 | fax number | |
| 73 | country | |
| 74 | the protocol for up- and downloads: `-` is no default, Q or Esc leaves it as it is | |
| 75 | picks a message group | |
| 76 | picks a file group | |
| 77 | telnet to another system | `<host>[:port]`, or `/addr=<host> [/port=n] [/mud]`; `/mud` = line by line, for MUDs |
| 78 | rlogin to another system | `/addr=<host> [/port=n] [/user=x] [/pass=x] [/term=x]`; `@user@` `@handle@` `@node@` are filled in |
| 79 | asks a Yes/No question for [`ok=` items](#who-sees-an-item) | `[/Y] [/N] <question>`; `/Y` or `/N` = where the bar starts |
| 80 | ANSI editor, sysop only ([PBXDRAW.md](PBXDRAW.md)) | `[file]` |
| 81 | runs a JavaScript module ([JAVASCRIPT.md](JAVASCRIPT.md)) | `<module> [arguments]` |
| 82 | message centre ([MSGCENTER.md](MSGCENTER.md)) | [see below](#message-centre-82) |
| 83 | sends a message to another node ([NODEMSG.md](NODEMSG.md)) | empty = asks; `<node>;<text>`, node 0 = all |
| 84 | verifies the caller's email address with a code ([EMAILVAL.md](EMAILVAL.md)) | `[level]` the caller gets; empty = PBX.INI `[Email] VerifiedLevel` |
| 85 | two-factor login: set up or off ([2FA.md](2FA.md)) | |
| 86 | BBSLink door; add-on ([DOORNETS.md](DOORNETS.md)) | `<door code>` |
| 87 | DoorParty; add-on ([DOORNETS.md](DOORNETS.md)) | `[door code]`; empty = DoorParty's menu |
| 88 | art gallery ([BROWSE.md](BROWSE.md)) | `<folder>[;title]` |
| 89 | list of BBSes ([BROWSE.md](BROWSE.md)) | `short\|long\|search\|add\|download [list]`; empty = `short` |
| 90 | library of text files ([BROWSE.md](BROWSE.md)) | `<folder>[;title]` |
| 91 | runs the items on a key of another menu | `<menu> <key>` |
| 92 | Multi Relay Chat ([MRC.md](MRC.md)) | `[room]` |
| 93 | message to somebody on another BBS ([MSP.md](MSP.md)) | `[host[:port]]`; empty = a list |
| 94 | one of the caller's own settings ([CALLERSET.md](CALLERSET.md)) | [see below](#a-callers-setting-94) |
| 95 | matrix menu: apply for an account ([MATRIX.md](MATRIX.md)) | |
| 96 | matrix menu: look up an account | |
| 97 | matrix menu: log in | `/FULL` = without the matrix password |
| 98 | QWK mail packets; add-on ([ADDONS.md](ADDONS.md)) | empty = a menu, `download`, `upload` |
| 99 | news feeds ([RSS.md](RSS.md)) | `[number]` or `[name]` of one feed |
| 100 | AI chat ([AI.md](AI.md)) | empty = the first one the caller may use; `<name> [text]` |
| 101 | the sysop looks at held uploads ([UPLOADS.md](UPLOADS.md)) | `check` = only says when there are any |
| 102 | badges ([BADGES.md](BADGES.md#what-callers-see)) | nothing = the caller's own; `newest` or `newest 8` the last badges anybody earned; `leaders` the leaderboard; `counts` writes a file for other programs |
| 103 | posts for the board's Bluesky account ([BLUESKY.md](BLUESKY.md)) | empty = the sysop looks at what waits, others write; `write`; `read` = the newest posts on the account; `check` = only says how many wait |
| 104 | library of sounds ([SOUNDS.md](SOUNDS.md)) | `<folder>[;title[;seconds played]]` |
| 105 | posts for the board's Facebook Page ([FACEBOOK.md](FACEBOOK.md)) | empty = the sysop looks at what waits, others write; `write`; `read` = the newest posts on the Page; `answers` = the sysop reads and answers comments and messages; `check` = only tells the sysop what waits |

A number above 105 does nothing.

## By what you want

| To | Functions |
|---|---|
| move between menus | 1 2 3 4 91 |
| show a screen or text | 0 5 15 38 39 40 45 61 65 88 90 |
| messages | 22 23 24 25 27 28 43 44 49 75 82 98 |
| files | 30 31 32 33 34 35 36 37 54 68 74 76 101 104 |
| run doors and programs | 7 60 77 78 81 86 87 |
| talk to others | 11 50 53 83 92 93 100 103 105 |
| let callers change their details | 6 16 17 57 58 59 71 72 73 84 85 |
| let callers change settings | 18 19 20 21 41 42 56 62 63 66 67 69 70 94 |
| lists and statistics | 8 10 13 14 26 29 48 50 51 64 89 99 102 |
| for the sysop | 46 47 52 80 101 103 105 |
| ask something | 12 79 |
| before the login (matrix menu) | 95 96 97 |
| log off | 9 |

## Turning something on or off

For 19, 20, 21, 41, 42, 56, 62, 63, 66 and 67:

| Data | |
|---|---|
| empty or `TOGGLE` | changes to the other one |
| `ON` / `OFF` | turns it on / off |
| `ASK` | asks the caller |
| `SAVE` | remembers how it was; `OFF SAVE` or `SAVE OFF`.  Alone it also changes to the other one |
| `RESTORE` | puts back what `SAVE` remembered |
| `/Q` | says nothing about it: `OFF /Q` |

In capitals.  For example `OFF SAVE /Q` on the key of a door, and `RESTORE /Q` after
the door.

## Going to a menu: 1, 2, 3, 4

`<menu>` and any of these:

| Option | |
|---|---|
| `/M=n` | makes message area n the current one |
| `/M=+` `/M=-` | the next / previous message area the caller can use |
| `/F=n` `/F=+` `/F=-` | the same for file areas |
| `/P=<password>` | asks for this password first |

Without a menu's name the caller stays in this menu: `/M=+` alone is "next area".

A caller starts at the menu `TOP`, so there must be one.  The keys of a menu
called `GLOBAL` work in every menu.

## Messages: 23, 24, 25, 27, 28, 44, 49, 75

For 23, 24 and 25 the area is:

| Data | |
|---|---|
| `<n>` | area n |
| `*` | the current area |
| `0` | all areas the caller marked with function 28 |
| `/N` (behind it) | only what is new since the last time: `0 /N` |

For 27 (write a message), `<area>` is a number, or `*` for the current area.
Then:

| Option | |
|---|---|
| `/T=<name>` | to.  With a blank in it: `"/T=John Doe"` |
| `/S=<subject>` | subject.  With a blank in it: `"/S=New file"` |
| `/L` | logs the caller off afterwards |
| `/N=<node>` | netmail: the address to send it to |

For 49 (pick a message area), `<areas>` limits the list, and:

| Option | |
|---|---|
| `/L` | only shows the list; the area doesn't change |
| `/N` | doesn't mark the areas that have new messages |
| `/C=<n>` | n columns |
| `/MG` | only the current message group; `/MG=n` = group n |

## Files: 30 to 39, 54, 68, 76, 101

For 37 (new files), an area with **New files** = No ([PBXCFG.md](PBXCFG.md#new-files-yes-or-no)) is left
out of `*`, ranges such as `1-40`, `C` and groups. It is scanned when its own number is there (`* 35`) or
with `X`, the area the caller is in. `/LIST=<file>` is for add-ons such as FSCAN: a file with one bit for each
area, the first bit is area 1, in place of `<areas>`. If it can't be read, `<areas>` counts.

Each area that has new files gets a screen of its own: the scan waits after an area and clears the screen before the
next one. At the prompt, P, Up, Left or PgUp shows the area's screen before this one, with the same letters for tagging;
Enter or Down goes on. Continue (C) shows all the rest without a pause. Callers who have More prompts off get no pauses.

For 32 (download), `<areas>` limits where files may come from, and:

| Option | |
|---|---|
| `/F=<file>` | this file, without asking: a name from the file areas, or a full path |
| `/F=@<list>` | the files named in this text file |
| `/A` | the caller may also type a full path.  For the sysop only |
| `/P` | the personal files that wait for this caller |
| `/K=<key>` | the protocol with this key |
| `/T` | free time: no check of the minutes left, and the clock stands still |
| `/I` | free: not counted in the caller's files and KB |
| `/N` | not in the logs |
| `/Q` | shows less, and skips the download hours and delay |
| `/D` | files the caller sends in the same transfer need no description |
| `/L=<file>` | adds a line for each file to this log |

For 33 (upload):

| Option | |
|---|---|
| `[path]` | the folder the files go to; empty = the upload folder in pbxcfg |
| `/F=<name>` | the file gets this name (12 characters at most) |
| `/P` | to the private upload folder, for one caller |
| `/K=<key>` | the protocol with this key |
| `/N` | not in the logs |
| `/Q` | shows less, and asks for no description |
| `/D` | asks for no description |
| `/L=<file>` | adds a line for each file to this log |

For 54 (pick a file area), `<areas>` limits the list; `/C=n` shows n columns, `/FG`
only the current file group and `/FG=n` group n.  In 35, 36 and 37 `/FG` and
`/FG=n` do the same for the search.

## Lists of areas

Where the tables say `<areas>`, write one or more of these with a blank between:

| | |
|---|---|
| `12` | area 12 |
| `10-20` | areas 10 to 20 |
| `*` | all |
| `X` | the current area |
| `C` | file areas on a CD-ROM |
| `E` `N` `L` | echomail, netmail, local message areas |
| `-` in front | takes these out again: `* -30-35 -C` |
| `+` in front | puts these in (as without it) |

The numbers are those in pbxcfg, not the ones callers see in their lists.
Areas a caller has no access to are never shown.

## Top lists: 48

`<letter> [how many]`; how many is 1-20, and 10 when you leave it out.

| Letter | Most |
|---|---|
| `C` | calls |
| `K` | KB downloaded |
| `T` | files downloaded |
| `U` | KB uploaded |
| `F` | files uploaded |
| `M` | messages written |
| `O` | time online |

## Bulletins: 61

`<prefix> [prompt]`.  PB-X shows the display file `<prefix>`, asks with the
prompt, and shows the display file `<prefix>` plus what the caller typed.  With
`BULLET` and the answer `3` that is `BULLET3`; prefix and answer are 8 characters
at most together.  Enter goes back.

## Message centre: 82

| Data | |
|---|---|
| empty or `read` | asks how to read the current area, then reads |
| `list` | the list of messages |
| `scan` | new messages in the current group, in the areas the caller marked |
| `scanall` | the same in every group |
| `scanarea` | new messages in the current area |
| `scanme` | new messages to the caller, in every area |
| `searchc` `searchg` `searcha` | searches the current area / the group / every area |
| `post` | writes a message |
| `personal` | counts new messages to the caller and offers to read them; for the login |
| `mailbox` | the caller's mail; `mailbox send`, `mailbox sent`, `mailbox monitor` ([MAILBOX.md](MAILBOX.md)) |
| `groups` | picks a message group |
| `areas` | picks an area; `areas list` a plain list, `areas index` the message index |
| `tagmode` | how the caller's taglines are picked |
| `mandatory` | shows new messages in areas that must be read |
| `setread` | asks a date and marks everything before it as read, in every area |
| `drafts` | saved drafts; `drafts /scan` only says when there are any |
| `edittext [n]` | for add-ons (NEWS): opens the editor for a new text |
| `editfile <file>` | edits a text file on the board; for the sysop |

`/A=<number or echo tag>` behind it uses that area instead of the current one.

## A caller's setting: 94

`<setting> [on|off]`; without `on` or `off` it changes to the other one.
Settings: `quote` `reader` `msgindex` `mailindex` `filelist` `nodechat`
`available` `autosig` `qwke` `bluesky` `hd` `social`, and `autosig edit`, `autosig view`.  What each does
is in [CALLERSET.md](CALLERSET.md).

## Codes in a door command line

For function 7, and for editors, protocols and chat programs in pbxcfg.  For
example `*SBATS\LORD.BAT *#`.

**Filled in**

| Code | |
|---|---|
| `*#` | node number |
| `*T` | minutes left |
| `*F` / `*L` | first name / last name |
| `*$` | handle, with `_` for blanks |
| `*R` | user record, counted from 0 |
| `*G` | 1 with ANSI, 0 without |
| `*&` | the caller's IP address |
| `*B` / `*P` | baud rate / port |
| `*K` | socket handle |
| `*+` | `-raw` or `-telnet`: how the caller is connected (for SEXYZ) |
| `*I` | the inactivity time in pbxcfg |
| `*S` | PB-X's folder |
| `*M` | the folder PB-X was started from |
| `*U` | the folder with this node's drop files |
| `*O` | the folder of the current file area |
| `*C` | the command shell |
| `**` | a `*` |

**How it runs** (they put nothing in the command line)

| Code | |
|---|---|
| `*J` | a DOOR32 door: gets the caller's connection |
| `*D` | writes ProBoard's own form of DOOR.SYS too |
| `*E` | writes the old EXITINFO.BBS |
| `*A` | the handle instead of the name in DORINFO1.DEF |
| `*V` | no Avatar in DORINFO1.DEF |
| `*0` | the drop file is `DORINFO1.DEF` on every node |
| `*_` | in DORINFO1.DEF a blank in a name stays a blank |
| `*N` | not in the log |
| `*Q` | no "loading" message |
| `*!` | the caller's time stands still |
| `*=` | nothing of it is shown to the caller |
| `*\` | the "sysop is in the shell" message |

Read and ignored (they did something in DOS only): `*W` `*H` `*X` `*Y` `*Z` `*1`
`*2`.

**Drop files.** PB-X writes these into the node's folder for every door:
`DOOR32.SYS` `DOOR.SYS` `DORINFO1.DEF` `CHAIN.TXT` `CALLINFO.BBS` `PCBOARD.SYS`
`USERS.SYS` `SFDOORS.DAT` `DOORFILE.SR` `TRIBBS.SYS` `DOORDROP.INI` `XTRN.DAT`
`GTUSER.BBS`.  More about doors: [DOORS.md](DOORS.md).

## The menu text file

Every menu has a text file, `NAME.MNU`, beside its `NAME.PBM`.  Change either:
PB-X makes the other one from the newer.

    [Menu]
    Prompt    = "|15Command: "
    Color     = 14
    Highlight = 7

    [Items]
    #1    40   7 "MAIN"  ";"
    F      2   6 "FILES" "^F^iles"
    /WHO  50   7 "/H"    "" level=20-255

### [Menu]

| Key | |
|---|---|
| `Prompt` | the prompt, up to 199 characters.  [Codes](DISPLAY-CODES.md#codes-in-menu-lines) work |
| `Prompt.C40` `Prompt.C132` | the prompt for screens narrower than 80 / 132 or wider |
| `Color` `Highlight` | PC colour (0-255) of the text, and of what is between `^` signs |
| `Keys` | `Hotkeys`, `Typed` or `Fixed 1`-`Fixed 8`, see [MENUKEYS.md](MENUKEYS.md) |
| `RIP` | the RIP screen for this menu |
| `Attr` | RIP: add 1 to show the menu on the caller's screen as well, 2 to hide it on the sysop's, 4 for no reset |
| `Extra` | kept for tools; leave it out |

### [Items]

One line for each item: **key, function, colour, "data", "text", settings**.  Data
and text are up to 159 characters.

| Key | |
|---|---|
| `F` | one key |
| `/WHO` | up to 8 characters |
| `#1` | runs by itself each time the menu is shown |
| `#n` | the key with this number, for example `#13` for Enter |
| `TIMER` | runs when the caller has typed nothing for `timer=` seconds |

Items with the same key run one after another, top to bottom.  A caller can type
several commands at once with `;` between them.

### Who sees an item

Settings at the end of the line.  Leave out what you don't need.

| Setting | The item is there only for |
|---|---|
| `level=20-255` | these levels |
| `flags=ABC` | callers with all these flags |
| `notflags=XYZ` | callers with none of these flags |
| `age=18-255` | these ages |
| `sex=1` | men; `2` = women.  Not for callers who gave none |
| `timeleft=n` | callers with at least n minutes left |
| `timeonline=n` | callers who are online n minutes or longer |
| `speed=min-max` | these connection speeds |
| `timeframe=<hex>` | certain times of the week; set it in pbxcfg |
| `nodes=<hex>` | certain nodes; set it in pbxcfg |
| `ok=yes` `ok=no` | callers who said Yes / No to the last function 79 |
| `password="x"` | callers who type this password |
| `cols=40` `cols=80` | Commodore callers: works on 40 columns / needs 80 |

| Other setting | |
|---|---|
| `timer=n` `timertype=interval\|once\|redraw` | for a `TIMER` item |
| `attr=n` | RIP: as `Attr` above, for this item |
| `terminals=255` `accessextra=<hex>` `extra=<hex>` | kept for tools; pbxcfg writes them |
