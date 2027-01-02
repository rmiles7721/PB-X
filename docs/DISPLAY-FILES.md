# Display files: every screen PB-X looks for

A display file is a screen you draw yourself.  PB-X looks for the names on this
page at certain moments and shows them when they are there.  Without the file it
shows a prompt, its own standard screen, or nothing.
[All pages](README.md) · [Display codes](DISPLAY-CODES.md) ·
[Menu commands](MENU-COMMANDS.md) · [Templates](TEMPLATES.md)

You can also show any file of your own: menu functions 5, 15, 40, 61 and 65, or
the code `|DFname|`.

## Where they go, and which one is used

Screens go in the theme's `TXTFILES` folder.  What isn't there is taken from the
themes it falls back to, and then from the board's own text files folder
([THEMES.md](THEMES.md)).

For a screen `NAME` PB-X takes the first of these that is there and that the
caller's terminal can show:

| File | For |
|---|---|
| `NAME.RIP` | RIP graphics (from the RIP folder in pbxcfg).  Not for every screen |
| `NAME.AVP` | Avatar/0+ |
| `NAME.AVT` | Avatar |
| `NAME.ANS` | ANSI |
| `NAME.ASC` | everybody else |
| `NAME.C40.SEQ` `NAME.C80.SEQ` `NAME.SEQ` | Commodore callers (PETSCII), before `.ASC` and `.ANS`: [PETSCII.md](PETSCII.md) |

**Other widths.** Put the width in the name and PB-X uses that file for those
callers:

| File | For a screen |
|---|---|
| `NAME.C40S.ANS` | narrower than 80 columns and lower than 35 rows, such as 40 x 25: [short screens](THEMES.md#short-screens-for-40-x-25) |
| `NAME.C40.ANS` | narrower than 80 columns (phones) |
| `NAME.C132.ANS` | 132 columns or wider |
| `NAME.ANS` | all others, and when the one above isn't there |

A menu with a [light bar](MENUKEYS.md#a-light-bar) for 132 columns shows its screens for 80
when the window has too few rows.  The same goes for `.ASC` `.AVT` `.AVP` `.RIP`.  Always make an `.ASC` beside your
`.ANS`, or callers without ANSI see nothing.

All [display codes](DISPLAY-CODES.md) work in these files.  SAUCE information at
the end isn't shown.

## From connecting to the first menu

In this order.  rlogin callers skip everything before the login.

| File | Shown |
|---|---|
| `EVENTDUE` | the caller is refused because an event starts within 5 minutes |
| `LOGINHDR` | the very first screen.  Without it: "PB-X" and the version |
| `THEMEHDR` | the frame of the built-in [theme picker](THEMES.md#the-theme-picker-before-login), or the file in PBX.INI `[Themes] Header` |
| `THEMEPRV` | each theme's preview in that picker, or the file in `[Themes] Preview` |
| `INTRO1` `INTRO2` ... | before the name question, on node 1, 2 ... |
| `INTRO` | the same, on nodes without their own |
| `LOGO` | the same, when there is no `INTRO` at all |
| `BEFOREPW` / `AFTERPW` | before / after a password is asked: the board's own (if there is one) and the caller's |
| `TRASHCAN` | the caller used a name that is in `TRASHCAN.CTL` |
| `PRIVATE` | a new caller on a board that takes no new callers (new user level 0) |
| `NOACCESS` | the caller's level is too low for this node |
| `NEWUSER` | the name isn't known, before the question "Are you a new user?" |
| `NEWUSER1` | a new caller, before the questions |
| `NEWUSER2` | a new caller, after the questions |
| `EXPIRED` | the caller's level has just expired |
| `EXP_WARN` | the level expires within 30 days |
| `WELCOME` | after the login |
| `WELCOME1`-`WELCOME9` | after that, one by one |
| `SEC10`, `SEC100` ... | after that, for callers with exactly this level |
| `NEWS` | after the mail check |
| `BIRTHDAY` | on the caller's birthday |

An rlogin caller who goes straight to a door gets none of the welcome screens.

**A bot check before all this:** PBX.INI `[Login] BotCheck = ANTIBOT` runs that
PEX before `LOGINHDR`.  `BotCheckSkip` lists the kinds of connection that don't
get it, by default `rlogin ssh local`; the others are `telnet`, `telnet-tls`,
`websocket` and `websocket-tls`.

## During the call

| File | Shown |
|---|---|
| `GOODBYE` | when the caller logs off |
| `MAXPAGE` | the caller has paged the sysop too often |
| `NOTAVAIL` | paging outside the paging hours |
| `PAGED` | the sysop didn't answer the page |
| `DLDELAY` | downloading isn't allowed yet (the download delay of the level) |
| `DLHANGUP` | just before the board hangs up after a download |
| `DUPESFND` | an upload was already on the board |
| `MSGHELP` | `?` while reading messages with ProBoard's reader |
| `MGROUP1`, `MGROUP2` ... | the caller changes to this message group.  Without it: the file with the group's name, letters and digits only (`fsxNet` is `FSXNET`) |

## Menus

| File | |
|---|---|
| any name | the picture of a menu: an item `#1` with function 40 and the name as data |
| the name in `RIP =` | the menu's RIP screen |
| any name | a bulletin menu, function 61: `<prefix>`, and `<prefix>` plus what the caller types |

## Screens that PB-X fills in

You draw the frame, and PB-X writes the list or text inside it.  Codes in the
screen (`|!1`, `|&1`) say where.  What they mean in each one is in
[TEMPLATES.md](TEMPLATES.md).

| File | For | Settings file |
|---|---|---|
| `ANSIMLST` | list of messages | |
| `ANSIMRD` | message reader | |
| `AMSGHLP1` | help of the list | |
| `AMSGHLP2` | help of the reader | |
| `MSG_INDEX` | list of message areas | `MSG_INDEX.INI` |
| `MSG_INDEX_HELP` | its help | |
| `SA_HEAD` | list of message areas with numbers: the top | |
| `SA_ASK` | the same: above the question | |
| `MG_HEAD` | list of message groups (function 82 `groups`): the top. Without it only the list is shown | |
| `AI_CLAUDE` | AI chat (function 100) named Claude: the heading, which stays in view. `AI_<NAME>` for another chat. Without it prompts 779 and 780 | |
| `FACE_FEED` | the Page's posts on Facebook (function 105 `read`): the heading. Without it prompt 918 | |
| `SKY_FEED` | the account's posts on Bluesky (function 103 `read`): the heading. Without it prompt 871 | |
| `MSG_EDITOR` | message editor | `MSG_EDITOR.INI` |
| `MSG_EDITOR_QUOTE` | the editor's quote window | |
| `MSG_EDITOR_HELP` | the editor's help | |
| `TAGLINES` | taglines | `TAGLINES.INI` |
| `MAILBOX` | mailbox | |
| `MAILBOXH` | the mailbox's help | |
| `MAILMON` | your own notice before the mailbox | |
| `FILELIST` | light bar list of files | |
| `USERLIST`, or the names in the file | user list | `USERLIST.INI` |
| `RSSFEEDS` | list of news feeds | |
| `RSSITEMS` | items of a feed; `RSSITEMS2` for feed 2 only | |
| `RSSREAD` | one item; `RSSREAD2` for feed 2 only | |
| `GALLERY` | art gallery | `GALLERY.INI` |
| `ANSIVIEW` | viewer of the gallery | `ANSIVIEW.INI` |
| `GFMAIN` `GFMAIN40` | library of text files: the list | `GFHI` `GFLO` `GFHI40` `GFLO40` |
| `GFHELP` `GFHELPS` `GFHELP40` | its help | |
| `TEXTVIEW` `TEXTVIEW40` | viewer of the library | |
| `SOUNDLIB` | library of sounds ([SOUNDS.md](SOUNDS.md#a-screen-of-the-theme)) | |
| `SOUNDHLP` | its help | |
| `mrc-*.ans` | chat room | `mrctheme-*.ini` |

These work on ANSI screens of 80 columns and more; phones and Commodore callers
get PB-X's own narrow lists.  `40` versions are named where there are any.

## Other files in the same folder

| File | |
|---|---|
| `QUOTES.TXT` | one quote on each line, for `\|QO` |
| `NAME.ANM` | an [animation](DISPLAY-CODES.md#another-file-inside-this-one) for `\|ANname\|`; `RCSPAUSE.ANM` is the usual name for "Press Enter" |
| `NAME.SIX` | a Sixel picture for `\|IGname\|` |

With PB-X's data files: `TRASHCAN.CTL` (names nobody may use, one on a line),
`FREEFILE.CTL` (files that cost nothing), `FA_<n>.CTL` (more folders for file area
n).

## Screens of the add-ons

Each package's `.DOC` file tells the rest.

| File | Add-on |
|---|---|
| `CALLERS` | LASTCALL; the name is in `LASTCALL.INI` |
| `DLCATS` `DLGAMES` | DOORLIST |
| `NEWSBG`; another name in `NEWS.INI` | NEWS |
| `ONELINER`; another name in `ONELINER.INI` | ONELINER |
| the name after `Header` in PBX.INI `[NEWUSERS]` | NEWUSERS |
| the name in `TOPCALL.INI` | TOPCALL |
| `8BALL` | MAGIC8 |
| `PROMPT1` `PROMPT2` ... in `RNDPRMPT.INI` | RNDPRMPT |
| `GATEKEEP` | GATEKEEP |
| `BOTHDR` `PE_BOT`; other names in `ANTIBOT.INI` | ANTIBOT |
| `WHO` | NODES |
| `TDFGAL` `TDFGALH` | FONTVIEW |
| `ORBITSCR` | SATTRACK |
| `AFK_SCRE` `AFK_NOTI` `AFK_RETU` `AFK_HANG` `AFK_BYE` | RCSAFK |

`TETGAME` `TETHELP` `TETMENU` `TETSCORE` in the stock theme belong to a Tetris door,
`ABOUTBBS` `BBSLIST` `DOORS` `FILES` `GLOBCMD` `LOGOFF` `MAIN` `MESSAGE` `SETUP` to its
menus.

## Programs instead of screens

At these moments PB-X also runs a PEX of this name, when it is there.  It runs
before the display file, except where the table says something else.

| PEX | When |
|---|---|
| `INIT`, `INIT_1`-`INIT_9` | the node is ready, before anything is shown |
| `_LOGIN` | asks language and name.  Not with the built-in theme picker |
| `NEWUSER` `NEWUSER1` `NEWUSER2` | just before the screens of that name |
| `EXPIRED` | the level expired; gets the old level |
| `WELCOME1`-`WELCOME9`, `SEC<level>` | with the screens of that name |
| `BIRTHDAY` | on the caller's birthday |
| `GOODBYE` | when the caller logs off |
| `GOODBYE2` | after the screen `GOODBYE` |
| `MSGED` | instead of the line editor |
| `FSED` | instead of the full-screen editor |
| `_FSED` | the standard full-screen editor |
| `_LC` | menu function 51, last callers (LASTCALL is one) |
| `_GRAPH` | menu functions 10, 26, 29 and 64 |

An editor, protocol or chat program in pbxcfg that starts with `@` is a PEX too.
