# Templates: every file that sets how something looks

A template is a screen or settings file that PB-X, or an add-on, fills in with
names, numbers and text.  This page has all of them.
[All pages](README.md) · [Display codes](DISPLAY-CODES.md) ·
[Display files](DISPLAY-FILES.md) · [Menu commands](MENU-COMMANDS.md)

| Look of | Files | |
|---|---|---|
| A menu's light bar | `NAME.INI` of its picture | [MENUKEYS.md](MENUKEYS.md#a-light-bar) |
| Last callers | `LASTCALL.INI` | [below](#last-callers-lastcallini) |
| User list | `USERLIST.INI` | [below](#user-list-userlistini) |
| Newest badges, leaderboard, badges behind a name | `BADGES.INI` | [below](#badges-badgesini) |
| Messages: list and reader | `ANSIMLST` `ANSIMRD` | [below](#message-list-and-reader) |
| Message areas | `MSG_INDEX.INI` | [below](#message-areas-msg_indexini) |
| Message editor | `MSG_EDITOR.INI` | [below](#message-editor-msg_editorini) |
| Taglines | `TAGLINES.INI` | [below](#taglines-taglinesini) |
| Mailbox | `MAILBOX` | [below](#mailbox) |
| File list | `FILELIST` | [below](#file-list) |
| News feeds | `RSSFEEDS` `RSSITEMS` `RSSREAD` | [below](#news-feeds) |
| Art gallery | `GALLERY.INI` `ANSIVIEW.INI` | [below](#art-gallery-galleryini-and-ansiviewini) |
| Text files library | `GFMAIN` `GFHI` `GFLO` `TEXTVIEW` | [below](#text-files-library) |
| Chat room (MRC) | `mrctheme-*.ini` | [below](#chat-room-mrctheme-ini) |
| Boxes and pop-ups | prompts 627, 628, 629 | [PROMPTS.md](PROMPTS.md) |
| Weather | `BAR.TPL` `REPORT80.TPL` `REPORT40.TPL` | [below](#weather-tpl) |
| Door list | `DOORLIST.INI` | [below](#door-list-doorlistini) |
| Other add-ons | their `.INI` files | [below](#other-add-ons) |
| Web pages | `WEB\PAGES\*.html` | [below](#web-pages) |
| Pictures on the web pages | `WEB\PBXPNG.INI` | [below](#pictures-for-the-web-pbxpngini) |
| New users' settings | validation templates | [below](#validation-templates) |
| A whole theme | `NAME.TXT` | [below](#a-themes-language-file) |

## What they have in common

* Theme files go in the theme's `TXTFILES` folder.  A theme without the file gets
  the one of the theme it falls back to.
* `NAME.C40.INI` is used below 80 columns and `NAME.C132.INI` from 132 columns.
  Below 35 rows `NAME.C40S.INI` goes before `NAME.C40.INI`: [short screens](THEMES.md#short-screens-for-40-x-25).
* A `NAME.C40.ANS` PB-X draws in (editor, quote window, message list, reader, mailbox) is used only when the caller's
  terminal has as many rows as the screen writes on. One made for 40 x 50 is left out on 40 x 25, and PB-X draws its own.
* A line that starts with `;` is a remark.  `"..."` around a text keeps the blanks
  at its ends.
* Changes show the next time the screen is used.  No restart is needed.

**Screens with `|!` and `|&` codes.** In the screen itself `|!1` marks a place
(usually where a list starts; its colour counts too), `|!2` another, and
`|&1` is the first value.  `|$R20|&1` makes the value 20 wide.

**INI files with `[Coords]`, `[Percent]` and `[Prompts]`** have Mystic's format:

| | |
|---|---|
| `Coord1 = x,y,colour` | a place; colour is a PC colour, 0-255, or `A` to keep the screen's |
| `str1 = "..."` | a line or question; display codes and `\|&` values work |
| yes/no settings | `true` / `false`; `yes`, `1` and `on` work too |

`[Percent]` draws the bar that shows how far down the list you are:

| Key | |
|---|---|
| `active` | `true` to show it |
| `bar_format` | 0 across and filled, 1 down and filled, 2 across with one block, 3 down with one block (`TAGLINES.INI`: 0 and 1 only) |
| `bar_length` `location_x` `location_y` | how long and where |
| `low_char` `low_attr` | character number and colour of the empty part |
| `high_char` `high_attr` | the same for the filled part |

## Last callers: LASTCALL.INI

For the add-on LASTCALL (menu function 51), version 1.5.  No blanks around the
`=`.

| Key | |
|---|---|
| `Header` / `Footer` | screens over / under the list, for example `Header=CALLERS` |
| `Foot1`-`Foot4` | lines under the list |
| `Row` / `Row40` | one caller, on 80 columns / below |
| `Pause` / `Pause40` | the "press Enter" text |
| `PauseScreen` | a screen in place of it |
| `Handles` | `Yes` = handles instead of names |

| Field | | Field | |
|---|---|---|---|
| `{name}` | name or handle | `{in}` `{out}` | time of login, logout |
| `{city}` | city | `{min}` | minutes online |
| `{call}` | number of the call | `{dd}` `{mm}` `{yy}` | day, month, year |
| `{node}` | node | `{mon}` | name of the month |
| `{speed}` | speed | `{name,24}` | any field, 24 wide |

    Header=CALLERS
    Row=|14 {name,31} |13{dd} {mon} |12{in}-{out} |10{min,3}' |12{node,3}
    Pause=|15 Press |14[Enter]|15 to continue.

`Screen`, `Y`, `Count`, `Line` and `PauseFile` (also with `40` and `132` behind the
key) put the list at a place of its own on a screen; see LASTCALL.DOC.  The number
of badges behind a name: [BADGES.INI](#badges-badgesini).

Data of the menu item: how many callers, `/N=node` for one node, `/H` for handles.

## User list: USERLIST.INI

Built in (menu function 13).  Section `[List]` for 80 columns, `[List40]` below.
All about it: [USERLIST.md](USERLIST.md).

| Key | |
|---|---|
| `Header` / `Footer` | screens over / under the list |
| `Head1`-`Head9` / `Foot1`-`Foot9` | lines over / under the list |
| `Row` | one user; `Row2`-`Row9` more lines for each user |
| `Pause` / `PauseScreen` | text / screen for "press Enter" |

Fields: `{name}` `{city}` `{state}` `{country}` `{date}` `{time}` `{dd}` `{mm}` `{yy}`
`{mon}` `{first}` `{calls}` `{posts}` `{uploads}` `{downloads}` `{badges}` `{level}` `{id}`
`{count}`; `{name,30}` is 30 wide.

## Badges: BADGES.INI

Built in (menu function 102).  Sections `[Newest]` (the last badges earned),
`[Leaders]` (the leaderboard) and the same with `40` and `132` behind the name,
`[Titles]` (names of the lists) and `[Names]` (`Mark=|14*`: the sign before the number
of badges behind a name, for the add-ons LASTCALL 1.5 and NODES 1.2).  Keys and
fields: [BADGES.md](BADGES.md#the-look-badgesini).

## Message list and reader

Screens for the [message centre](MSGCENTER.md) (function 82).  The lines in the
list are prompts 410 and 411.

| Screen | Places | Values |
|---|---|---|
| `ANSIMLST` | `\|!1` first line of the list, `\|!2` last line, `\|!3` where the cursor goes at the end | |
| `ANSIMRD` | `\|!1` first line of the text, `\|!2` last line | `\|&1` from, `\|&2` to, `\|&3` subject, `\|&4` date, `\|&0` time, `\|&5` number, `\|&6` highest number, `\|&7` reply to, `\|&8` next reply, `\|&9` status (prompt 428) |
| `AMSGHLP1` `AMSGHLP2` | | help of the list / the reader |

## Message areas: MSG_INDEX.INI

The list of areas with a light bar (`areas index`).

**[Info]** `display_file` the screen (`msg_index`), `help_file` its help
(`msg_index_help`).

**[Options]**

| Key | Standard | |
|---|---|---|
| `all_groups` | true | areas of every group; false = the current group |
| `view_mode` | 1 | 0 all areas, 1 those the caller follows, 2 those they don't |
| `show_divs` | true | a line with the name above each group |
| `show_gaps` | false | an empty line above each group |
| `exclude_groups` | | numbers of groups to leave out: `1,7` |
| `sort` | true | by name; false = in your own order |
| `new_at_top` | true | areas with new messages first |
| `snap_new` | true | the bar starts at the first area with new messages |
| `date_format` | `DD NNN YYYY` | `DD` `MM` `NNN` (month name) `YY` `YYYY` |
| `scan_on` `scan_off` | `ON` `OFF` | what `\|&7` shows |
| `action_mode` | 0 | Enter: 0 reads, 1 makes it the current area and goes back, 2 and 3 follow it or not |
| `enter_action` | | older form: `list` = 0, `menu` = 1 |
| `no_index` | false | reading starts at a message instead of the list |

**[Coords]** `Coord1` left and top of the list (3,5), `Coord2` right and bottom
(78,18), `Coord3` what is typed to search.  **[Percent]** see above.

**[Prompts]** Values: `|&1` name, `|&2` echo tag, `|&3` messages, `|&4` new, `|&5`
date of the last, `|&6` how many are marked, `|&7` followed or not, `|&8` new ones
to the caller.

| Key | |
|---|---|
| `str1` / `str2` | an area: nothing new / marked |
| `str3` / `str4` | with new messages / marked |
| `str5` / `str6` | with new messages to the caller / marked |
| `str7`-`str12` | the same six under the bar |
| `str13` / `str14` | nothing typed / searching |
| `str15` | the line above a group; `\|&1` its name |
| `str16` | while the areas are read |
| `str17` | after each redraw; `\|&6` how many are marked |
| `str18` `str19` `str20` | view: all / followed / not followed |
| `str21` | menu to pick the view |
| `str22` / `str23` | question: follow / stop following; `\|&1` how many |
| `str24` | question: mark all as read; `\|&1` how many |
| `str25` | an empty line in the list |
| `str26` / `str27` | shown when all groups / one group are listed |
| `str29` | what to search for in the messages |

## Message editor: MSG_EDITOR.INI

Screens: `MSG_EDITOR`, `MSG_EDITOR_QUOTE` (with the quote window),
`MSG_EDITOR_HELP`.

| [Coords] | |
|---|---|
| `Coord1` / `Coord2` | left, top / right, bottom of the text |
| `Coord3` | y = the last text line while the quote window is open |
| `Coord4` / `Coord5` | y = first line of the quotes, and their colour / last line, and the bar's colour |
| `Coord6` | where the status goes, and its colour |

| [Options] | Standard | |
|---|---|---|
| `text_attr` `quote_attr` `spell_attr` | 7, 9, 12 | colour of text, quotes and misspelt words |
| `auto_suggest` | true | shows corrections by itself |
| `suggest_delay` | true | waits for a pause in the typing first |

| [Prompts] | | | |
|---|---|---|---|
| `str1` | who it is to | `str11` | asks a new subject |
| `str2` | the subject | `str13` | asks a file to upload |
| `str3` / `str4` | insert on / off | `str14` / `str15` | spelling on / off |
| `str6` | nothing to quote | `str16` / `str17` | shows / clears corrections |
| `str7` | the Esc menu | `str18` | save as a draft? |
| `str8` | shows the help | `str19` | menu: how taglines are picked |
| `str10` | abort? | | |

## Taglines: TAGLINES.INI

Screen `TAGLINES`, or `display_file` in `[Options]`; `search_size` (26) is the width of
the search field.  The list starts at a random tagline.  Narrower screens need `TAGLINES.C40.ANS` and
`TAGLINES.C40.INI`; without them prompts 844-847 are used.  `Coord1` left and top (2,4), `Coord2` right and bottom (78,12),
`Coord3` the search field (52,17,15).  `[Percent]` see above.

| [Prompts] | |
|---|---|
| `str1` / `str2` | a tagline / under the bar: `\|&1` text, `\|&2` number |
| `str3` / `str4` | nothing typed / searching |
| `str5` / `str6` | the board's list / the caller's own; `\|&1` how many |
| `str7` | menu: which list |
| `str8` / `str9` | question: copy to own list / delete |
| `str11` | no access |
| `str12` / `str13` | before / after typing a new one |

## Mailbox

Screens `MAILBOX`, `MAILBOXH` (help), `MAILMON` (your own notice): [MAILBOX.md](MAILBOX.md).  In
`MAILBOX`: `|!1` first line of the list, `|!2` last line, `|!3` cursor at the end;
`|&1` folder, `|&2` messages, `|&3` new, `|&4` the caller's email address, `|&5`
forwarding address.  The lines are prompts 443 and 444.

## File list

Screen `FILELIST`: `|!1` first line, `|!2` last line, `|!3` where the cursor waits;
`|&1` area, `|&2` number of files.  See [CALLERSET.md](CALLERSET.md).

## News feeds

`|!1` first line, `|!2` last line, `|!3` where the cursor waits: [RSS.md](RSS.md).

| Screen | Values |
|---|---|
| `RSSFEEDS` | `\|&1` how many feeds |
| `RSSITEMS` | `\|&1` feed, `\|&2` how many items, `\|&3` when they were fetched |
| `RSSREAD` | `\|&1` title, `\|&2` feed, `\|&3` date, `\|&4` number, `\|&5` of how many |

## Art gallery: GALLERY.INI and ANSIVIEW.INI

`GALLERY.INI` is the list of files (screen `GALLERY`), `ANSIVIEW.INI` the viewer
(screen `ANSIVIEW`).  Without the INI file PB-X draws a plain list.

| [Options] in GALLERY.INI | Standard | |
|---|---|---|
| `display_file` `help_file` | `gallery` | |
| `size_info` | `gb mb kb b` | words behind the size |
| `search_size` `path_size` | 20, 70 | width of the search field, of the path |
| `escape_exit` | false | Esc leaves at once, also from a folder deeper down |

| [Options] in ANSIVIEW.INI | Standard | |
|---|---|---|
| `display_file` `help_file` | `ansiview` | |
| `baud` | 0 | speed; 0 = full |
| `columns` | 80 | width of files that don't say it themselves |

Both: `Coord1` left and top, `Coord2` right and bottom, `[Percent]`.  The gallery also
has `Coord3` (search field), the viewer `[Percent2]` (a second bar, across).

| [Prompts] in GALLERY.INI | |
|---|---|
| `str1` / `str2` | a file / under the bar |
| `str3` / `str4` | a file with SAUCE information / under the bar |
| `str5` / `str6` | a folder / under the bar |
| `str7` | top line: `\|&1` path, `\|&2` files, `\|&3` folders |
| `str8` / `str9` | nothing typed / searching |

In `str1`-`str6`: `|&1` name, `|&2` title, `|&3` author, `|&4` group, `|&5` font, `|&6`
columns, `|&7` lines, `|&8` size, `|&9` size in words, `|&A` date.

| [Prompts] in ANSIVIEW.INI | |
|---|---|
| `str1` | the word for "Unknown" |
| `str2` | file information: `\|&1` name, `\|&2` title, `\|&3` author, `\|&4` group, `\|&5` lines, `\|&6` columns, `\|&7` speed |
| `str3` | `\|&1` percent |

## Text files library

For function 90.  Below 80 columns the names end in `40`: `GFMAIN40` `GFHI40`
`GFLO40` `GFHELP40` `TEXTVIEW40`.  From 132 columns `GFMAIN.C132` is used when there is
one, with `GFHI.C132` and `GFLO.C132`.  `GFMAIN.C132.INI` with `[Screen]` `Rows = 37` says how many
rows it needs: a lower window gets the ones for 80 columns.

| File | |
|---|---|
| `GFMAIN` | the screen: `\|!1` left and top of the list, `\|!2` right and bottom, `\|!3` to `\|!4` where the title is centred |
| `GFLO` / `GFHI` | one file / under the bar: `\|&1` title, `\|&2` age, `\|&3` date, `\|&4` time, `\|&5` size or `<DIR>`, `\|&6` file name, `\|&7` author |
| `TEXTVIEW` | the viewer, with the places of `GFMAIN` |
| `GFHELP` / `GFHELPS` | help for callers / for the sysop |

## Chat room: mrctheme-*.ini

Mystic's MRC themes work unchanged ([MRC.md](MRC.md)).  A theme is
`mrctheme-<name>.<size>.ini` with its screens `mrc-*.ans`.  PB-X takes the first
size that fits: `160x59` `160x44` `132x59` `132x51` `132x36` `80x50` `80x43` `80x24`, on
narrow screens `40x45`, and else `mrctheme-<name>.default.ini`.  No sections in it.

| Key | |
|---|---|
| `ansifile` | the screen with the art |
| `topansi` `botansi` | which part of it goes where: `from line,lines,x,y` |
| `chattl` `chatbl` | top and bottom of the chat text (needed) |
| `input` | the line the caller types in (needed) |
| `nicktl` `nickbl` | top and bottom of the list of names |
| `room` `topic` `chatters` `bbses` `rooms` `activity` `latency` `heartbeat` `mentions` `buffer` `scroll` `clock` | values |

Each place is `x,y,length,text colour,background`: colours 0-15, backgrounds 16-23.

## Weather: .TPL

For the add-on WEATHER.  `WEATHER\BAR.TPL` is the line under a menu,
`REPORT80.TPL` and `REPORT40.TPL` the report.  One line in the template is one line
on the screen.

| Line | |
|---|---|
| `; ...` | remark |
| `@bar` | a bar: one part on each line; the last parts are left out when it gets too wide |
| `@width n` | how wide |
| `@clear` | clears the screen |
| `@pause n` | n blanks and "press Enter" (prompt 006) |
| `@hours ...` | what follows on the line, for 6 times in the next 12 hours, beside each other |
| `@everyhour ...` | what follows on the line, once for each of 6 hours, 2 hours apart |
| `@days ...` / `@days+ ...` | what follows on the line, once for each of 7 days / one more line for the same day |

| In a line | |
|---|---|
| `{c:hi}` | a colour from `[Palette]` in `WEATHER.INI` |
| `{temp}` / `{temp:6}` | a value / 6 wide |
| `{left:44}...{right}` | two columns, the left one 44 wide |
| `{fill}` | blanks up to the edge |
| `{rule}` | a line of dashes over the full width |

**Values now:** `name` `dot` `temp` `tempc` `cond` `feelst` `hum` `dewt` `hin` `lon` `hic`
`loc` `windt` `windg` `windgs` `prest` `rainpp` `rainamt` `cloud` `vist` `uvn` `uvmax`
`uvw` `sunrise` `sunset` `daylen` `date` `time`.
**In `@hours`:** `h.time` `h.temp` `h.tempc` `h.cond` `h.short` `h.rainpp` `h.rainw`.
**In `@days`:** `d.name` `d.sname` `d.hic` `d.loc` `d.cond` `d.rainpp` `d.wind` `d.windn`.
Any other name is a word from the language file (`EN.LNG`, `ES.LNG`, `DE.LNG`).

`WEATHER.INI`: `[Weather]` `Name` `Lat` `Lon` `Units` `Clock` `Minutes` `ApiBase`; for
each screen `[Screen n]` `File` `Template` `Language` `Palette` `Row` `Col` `Width`;
`[Palette name]` `name` `label` `value` `temp` `sep` `bg` `banner` `line` `head` `rlabel`
`rvalue` `hi` `cold` `warm` `rain`.

## Door list: DOORLIST.INI

For the add-on DOORLIST (the doors themselves are in `DOORLIST.DAT`):
[DOORLIST.md](DOORLIST.md).

| Keys | |
|---|---|
| `DOORMENU` `NARROWMENU` `MINWIDTH` | the menu the doors are started from; the menu for narrow screens, and below which width |
| `BGCATS` `BGGAMES` `TRANSPARENT` | the screens behind the two lists |
| `LISTX` `LISTY` `LISTW` `LISTH` | place and size of the list |
| `INFOX` `INFOY` `INFOW` `INFOH` `INFOBG` | the box with information |
| `TITLEX` `TITLEY` `TITLEW` `COUNTX` `COUNTY` | title and counter |
| `COLLO` `COLHI` `COLNAME` `COLRULE` `COLLABEL` `COLTYPE` `COLAUTHOR` `COLNONE` `COLDESC` `COLNOTE` `COLTITLE` `COLSEARCH` `COLCOUNT` | colours |
| `TXTSEARCH` `TXTFOUND` `TXTNONE` `TXTOPEN` `TXTEMPTY` `TXTOF` `LBLTYPE` `LBLAUTHOR` `LBLGAMES` `TOPTITLE` `CATTITLE` | words |

## Other add-ons

These are settings files in the theme, unless the table says something else.  The
`.DOC` file in each [package](../addons/README.md) explains every key.

| Add-on | File | Keys and codes |
|---|---|---|
| NEWS | `NEWS.INI` | `Screen` `WinX` `WinY` `WinW` `WinH` `Attr` `HelpAttr` `MoreAttr` `MoreX` `MoreY` `HelpY` `Date` `Bar` `Text` `Help` `Sysop` `Head40a` `Head40b` `Help40` `Sysop40` |
| ONELINER | `ONELINER.INI` | `screen` `yes` `x` `y` `count` `author_width` `max_length` `prompt_x` `prompt_y` `author_color` `text_color` `ask` `say` `bye` `title40` |
| NEWUSERS | `NEWUSERS.INI` | `background` `pause` `since_x` `since` `head` `line` `dot` `name` `city` `sex` `none` `count` and `top40` `line40` `none40` `count40` `name40` `dot40` `city40` `sex40`; `{n}` = how many |
| ANTIBOT | `ANTIBOT.INI` | `Header` `PauseScreen` `Timeout` `EscPresses` `MaxWrong` `Column` `Text`; `@SECS@` and `@ESCS@` in the text |
| GATEKEEP | `GATEKEEP.INI` | `Screen` `Letters` `Seconds` `Strikes` `Ask` `TooLate` `Refused` |
| TDIH | `TDIH.INI` | `background` `bar` `block` `title` `title40` `title132` `by40` `by132` `today` `head1`-`head5` `head4_40` `yearly` `in` `comma` `ask` `ask40` `date` `pause` `pause_end` `pause40` `pause40_end`; `TDIHPAUS.ANM` is its pause |
| RNDPRMPT | `RNDPRMPT.INI` | a section for each list: `File` `Show` `Text` `NoRepeat` |
| TOPCALL | `TOPCALL.INI` | `Screen` `Screen132` `ExcludeLevel` `ExcludeNames` `Colors` `Pause` |
| ILC | `ILC\ilc.ini` | screens `ILC\*.ans` |
| NEWFANN | `newfann\header.txt` `area_header.txt` `entry.txt` `area_footer.txt` `footer.txt` | `{bbsName}` `{fromDate}` `{toDate}` `{areaName}` `{areaFiles}` `{areaBytes}` `{areaMore}` `{fileName}` `{fileSize}` `{fileDesc}` `{uploaderLine}` `{totalFiles}` `{totalAreas}` `{totalBytes}`; `{fileName:<62}` = 62 wide |
| TGRELAY | `TELEGRAM.CFG` | `logon_text` `logoff_text` with `{user}` `{bbs}` `{time}` |
| HAVIEW, TIMEBANK, VOTE, WEBSITES | `<THEME>.LNG` | all their texts; HAVIEW: also words of what Home Assistant sends; WEBSITES: also its colours |

## Web pages

The pages are in `WEB\PAGES`, the rest (style sheet, pictures) in `WEB\WWW`.  Change
them as you like; the server reads them again for every visitor.  Setting up the
server: [WEB.md](WEB.md).

| In a page | |
|---|---|
| `{{name}}` | a value |
| `{{{content}}}` | a value that is HTML itself |
| `{{#callers}}...{{/callers}}` | once for each caller; or once, when the value isn't empty |
| `{{^callers}}...{{/callers}}` | only when there are none, or it is empty |
| `{{>news}}` | puts the page `news.html` here |
| `{{! ... }}` | remark |

**In every page:** `{{bbs}}` `{{sysop}}` `{{host}}` `{{year}}` `{{page}}`.  Not empty
when true: `{{user}}` (the visitor's name, when logged in), `{{lists}}` (the visitor
may see who called), `{{has_messages}}` `{{has_files}}` `{{has_wiki}}` `{{has_watch}}` `{{can_sign_up}}`, and
`{{at_home}}` `{{at_files}}` `{{at_messages}}` `{{at_mail}}` `{{at_links}}` `{{at_wiki}}`
`{{at_account}}` for the page the visitor is on.  `{{csrf}}` must stay in every form.

**Values in each page**

| Page | For | Values |
|---|---|---|
| `layout.html` | the frame around every page | `{{{content}}}` |
| `home.html` | front page | lists `games` (`name` `url` `text` `picture` `outside`), `banners` (the same), `pictures` (`picture` `title`), `online` (`node` `name` `city` `doing`), `callers` (`name` `city` `date` `time` `node`), `doors` (`rank` `door` `plays` `last`), `badges` (`name` `badge` `date`; `has_badges` when there are any), and `calls_today` |
| `callers.html` | who called | lists `online`, `callers`, `top_callers` and `top_posters` (`rank` `name` `number` `city`), `badges`, `has_badges` |
| `watch.html` | who is on now, `/watch` | `telnet`, and those of the next one |
| `watchnow.html` | the part of it that changes | `clock` `count` `one` `more` `calls_today`; `names` when everybody may see who called, then the lists `online` (`node` `name` `doing`), `callers` (`name` `city` `date` `time`), `badges`, and `has_badges` |
| `areas.html` | message areas | list `groups` (`group`), in it `areas` (`area` `name` `count` `new`) |
| `list.html` | messages in an area | `name`, `can_post`, `area`, list `messages` (`num` `area` `subject` `from` `to` `date` `new` `mine` `private`), `newer`, `older` |
| `read.html` | one message | `area` `num` `name` `subject` `from` `to` `date` `body` `private` `previous` `next` `can_reply` |
| `post.html` | write a message | `area` `name` `to` `to_all` `subject` `text` `address` `private` `reply` `error` `ask_address` `ask_private` `ask_alias` |
| `mail.html` | the caller's mail | `sent`, `email_area`, list `messages` with `name` as well |
| `fileareas.html` | file areas | `can_upload`, list `groups` (`group`), in it `areas` (`area` `name`) |
| `files.html` | files in an area | `name` `count` `page_number` `pages` `previous` `next` `area`, list `files` |
| `filetable.html` | the list of files, in two pages | list `files` (`file` `link` `size` `date` `description` `here` `area` `area_name`, and `more` = the longer text) |
| `search.html` | search the files | `q` `searched` `count` `cut`, list `files` |
| `upload.html` | upload a file | `area_name` `description` `tags` `most` `most_bytes` `too_big` `no_answer` `done_file` `held_file` `error` |
| `login.html` | log in | `name` `back` `error` |
| `code.html` | two-factor code | `back` `error` |
| `signup.html` | become a caller | `key` `name` `alias` `email` `city` `state` `country` `phone` `birthdate` `password_min` `two_words` `need_birthdate` `sex_2` `sum_a` `sum_b` `error`; what the board asks: `ask_alias` `ask_email` `ask_state` `ask_country` `ask_phone` `ask_birthdate` `ask_sex`; `email_why` (the board has Internet email: say what verifying the address gives); `mail_domain` (the domain callers should whitelist); `has_themes`, list `themes` (`theme` `theme_name` `chosen`) |
| `account.html` | the caller's account | `name` `alias` `city` `email` `verified` `unverified` `level` `expires` `calls` `first_call` `last_call` `time_online` `posts` `uploads` `upload_size` `downloads` `download_size` `download_limit` `password_min` `signature` `signature_lines` `two_factor` `done` `error`, and `set_reader` `set_quote` `set_msgindex` `set_mailindex` `set_filelist` `set_nodechat` `set_available` `set_autosig` `set_qwke` `set_bluesky` `set_social`; `echo_notices` (the board sends email about echomail and the address is verified: show the field `echo_notice` with `off`, `now`, `daily`), one of `echo_off` `echo_now` `echo_daily`; `mail_domain` (the domain the board's mail comes from); `social` (the board asks about social media and the address is verified: show that box); `bluesky_calls` (ask about Bluesky); `has_badges`, list `badges` (`badge` `text` `date`) |
| `links.html` | links | list `sections` (`section`), in it `links` (`name` `url` `text` `outside`); list `feeds` (`feed`), in it `items` (`title` `url` `date`) |
| `wikibar.html` | the wiki's links and search box, in every page of the wiki | `q` `can_edit` `wiki_sysop` |
| `wiki.html` | a page of the wiki | `slug` `title` `{{{body}}}` `rev` `when` `by` `locked` `deleted`; `old` = the number, when it is an older version; `missing` = nobody has written it, with `is_home` and `new_title` |
| `wikiedit.html` | write or change a wiki page | `new` = only ask for the title; `slug` `title` `body` `note` `base` `is_new` `error` `title_most` `body_most` `note_most`, `preview` and `{{{preview_html}}}`, list `lines` (`text` `kind`) when somebody else changed the page meanwhile |
| `wikihistory.html` | the versions of a wiki page | `slug` `title` `several`, list `revs` (`rev` `when` `by` `size` `note` `current` `pick_a` `open` `hidden` `first` `before`) |
| `wikidiff.html` | what changed between two versions | `slug` `title` `a` `a_when` `a_by` `a_title` `b` `b_when` `b_by` `b_title` `b_note`, list `lines` (`text`, `kind` = `add`, `del`, `where` or `same`) |
| `wikilist.html` | lists of wiki pages | which list it is: `list_recent` `list_all` `list_wanted` `list_orphans` `list_deleted` `list_search`; `count`, `newer`, `older`, `searched`, `cut`; list `changes` (`slug` `title` `rev` `when` `by` `size` `note` `first` `hidden` `before`), list `pages` (the same and `locked`; in a search `slug` `title` `left` `hit` `right`), list `wanted` (`slug` `more`, in it the list `from` with `slug` and `title`) |
| `term.html` | "call the board" | `telnet` |
| `terminal.html` | the web terminal | `cols` = the columns asked for |
| `news.html` | your own text; it is on the front page | |
| `message.html` | one line for the visitor | `text` |

In the wiki's pages `{{can_edit}}` (the visitor may write), `{{log_in}}` (not logged in)
and `{{wiki_sysop}}` are there too.  `slug` is the page's address after `/wiki/`.

What the pages say when something goes wrong is in `texts.ini`: `Name = text`.
`home.ini` has the games and banners on the front page (`[Games]` and `[Banners]`,
each `Name = address | text | picture`), `links.ini` the page with links
(`[Heading]`, then `Name = address | remark`).

## Pictures for the web: PBXPNG.INI

`pbxpng` makes a picture from an ANSI screen, with a list in it if you want.  One
section for each picture; its name is the file name.

| Key | |
|---|---|
| `Type` | `File` (just the screen), `LastCallers`, `Online`, `TopDoors`, `TopCallers`, `TopPosters`, `TopUploaders`, `TopDownloaders` |
| `Screen` | the ANSI screen, from `WEB\SCREENS`.  `\|!1` and `\|!2` in it mark the first and last line of the list |
| `Line` | one line of the list, with colours and `\|$R25` |
| `Lines` | how many (10) |
| `Empty` | what is shown when there is nothing |
| `FirstRow` `Column` | where the list goes when the screen has no `\|!1` |
| `Columns` `Rows` | size of the screen |
| `Size` | 1-4 times as large |
| `Ice` `Crop` | bright backgrounds; cut off empty lines |
| `Out` | the file; else `WEB\WWW\PICTURES\<name>.png` |

| Type | Values in `Line` |
|---|---|
| `LastCallers` | `\|&1` handle, `\|&2` city, `\|&3` time, `\|&4` date, `\|&5` node |
| `Online` | `\|&1` node, `\|&2` handle, `\|&3` city, `\|&4` what they do |
| `TopDoors` | `\|&1` place, `\|&2` door, `\|&3` times played, `\|&4` last played |
| the other `Top` lists | `\|&1` place, `\|&2` handle, `\|&3` number, `\|&4` city |

## Validation templates

Sets of level, flags, expiry and credit you give a user with one key.  Make them in
pbxcfg, "Validate templates"; use them in the user editor.  The template with
"Email confirmed" set to Yes is what callers get when they verify their email
address ([EMAILVAL.md](EMAILVAL.md)).

## A theme's language file

`NAME.TXT` in the theme's folder ([THEMES.md](THEMES.md)): the theme's settings and
all its prompts.

| [Language] | |
|---|---|
| `Name` | what callers see |
| `Available` | `Yes` / `No` |
| `Level` `Flags` | who may use it |
| `MenuPath` `TextPath` `QuestPath` | its folders; empty = `MENUS` `TXTFILES` `QUEST` |
| `FallsBackTo` | the theme that has what this one hasn't |
| `Copyright` `Attrib` `Extra` | |

Below `[Prompts]` each line is
`number name colour highlight prompt-colour flags "hotkeys" "text"`.  Flags: 1 = the
caller types behind it (in the prompt colour), 2 = no colours of its own; add them
for both.  All prompts: [0 to 494](PROMPTS-0-494.md), [495 and up](PROMPTS.md).  Codes:
[DISPLAY-CODES.md](DISPLAY-CODES.md#codes-in-language-prompts).

The menus' text files are in
[MENU-COMMANDS.md](MENU-COMMANDS.md#the-menu-text-file).
