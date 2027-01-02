# Menu keys longer than one character, the light bar and the TIMER item

PB-X menu items can have keys of up to 8 characters (Mystic's long keys), a
light bar over the menu's picture, and Mystic's TIMER item.  Every menu function and item setting:
[MENU-COMMANDS.md](MENU-COMMANDS.md).

## Keys

In the menu's text file (`NAME.MNU`) the key is the first word of the item line:

```
[Items]
M       1   7 "MESSAGE" "..."         ; one key
/SYSOP  2   7 "SYSOP"   ""            ; typed: / S Y S O P
/W     50   7 ""        ""
```

pbxcfg menu editor: the Hotkey field takes up to 8 characters (`#1` = the
"runs automatically" item, `#n` = a key by its code, as before).  GLOBAL
items with long keys work in every menu.  Several items with the same key
still run one after another.

How the keys are typed is set for each menu (`[Menu] Keys`, pbxcfg Alt-P
"Keys"):

| Keys | What the caller does |
|------|----------------------|
| `Hotkeys` (default) | One key acts at once, as before.  A key that starts a longer key (`/`) waits for the rest; the command runs as soon as what is typed is a key and no longer key starts with it, or on Enter.  Backspace corrects, Esc cancels. (Mystic's mixed mode.) |
| `Typed` | Every command is typed and ended with Enter (Mystic's long keys), e.g. `M` Enter, `/SYSOP` Enter. |
| `Fixed n` | Every command is n characters (1-8): it runs after n keys, or Enter for a shorter one. |

## A light bar

(A menu's picture can also have an HD one over it, and the light bar can be a picture then: [HD-MENUS.md](HD-MENUS.md).)

A menu with a picture (function 40, `NAME`) gets a light bar when the theme has
`NAME.INI` in its TXTFILES with a `[Lightbar]` part.  Without that file a menu works
exactly as before.  The hotkeys work with a bar too.

```
[Lightbar]
Color = 79            ; the bar's colour, 0-255: background * 16 + foreground
Rows  = 24            ; the rows the picture needs
Item1 = B,4,8,24      ; key, column, row, width; the first place is 1,1
Item2 = /L,4,9,24     ; a long key
Item3 = #27,4,10,24   ; a key by its code, as in the menu
```

Up to `Item60`.  The bar colours what the picture shows in that place, and puts it
back when it moves; the file has no texts.  The colours under a bar must be the 16
of classic ANSI.

| Key | |
|---|---|
| Up, Down | the item before / after, in the order of the file, around the end |
| Left, Right | the nearest column on that side, the closest row in it |
| Home, End | the first / the last item |
| Enter | the item, as if its key was typed.  An item with the key `#13` doesn't run while there is a bar, unless the bar is on it |

* Items that this caller has no access to are left out.
* The bar starts on the item used last in this menu during this call, else on the first.
* An arrow key is never taken for Escape.  For that, Escape alone waits 0.4 seconds.
* An `|ANname|` in the prompt moves until the first key, as in other menus.
* When the caller's window gets another size, the menu is shown again in the version for it.

**For each width a file of its own.**  `NAME.C40.INI` goes with `NAME.C40.ANS`,
`NAME.C132.INI` with `NAME.C132.ANS`, and `NAME.C40S.INI` with `NAME.C40S.ANS`
([short screens](THEMES.md#short-screens-for-40-x-25) for 40 x 25).  The places are right for one picture only, so
there is no bar when the picture has a size, or a theme, of its own and the `.INI`
has not.

**When there is no room.**  No bar, only the hotkeys: fewer rows than `Rows`, fewer
columns than an item reaches, no ANSI, Commodore callers.  One exception: a window of
132 columns with fewer rows than `Rows` in `NAME.C132.INI` (132x25) gets the whole menu
as for 80 columns: picture, `.INI`, prompt, and what its `#1` items show.

**The picture** must not end on the last row: the prompt starts with a new line, and so
does each item without `;` as its text.  That would move the picture up, away from the
bars.  End it with a move to the top (`ESC[1;1H`) and give the prompt a place
(`|[X02|[Y23`).

## A prompt for each width

```
[Menu]
Prompt      = "|[X10|[Y22Command: "
Prompt.C40  = "|[X02|[Y23Command: "
Prompt.C132 = "|[X30|[Y22Command: "
```

`Prompt.C40` is for callers narrower than 80 columns, `Prompt.C132` for 132 or
wider, as the `.C40` and `.C132` display files.  Without it, or empty, they get
`Prompt`; `";"` shows no prompt.  Up to 199 characters each.  pbxcfg: menu
editor, Alt-P.

## Doors on 40 columns

`cols=40` at the end of an item line: this door works on 40 columns. `cols=80`:
it needs 80. Without it, doors and calls to other systems (functions 7, 77, 78,
81, 86, 87) need 80. PB-X asks this only for Commodore (PETSCII) callers with
40 columns; others can switch their terminal to 80. pbxcfg: item editor,
"Screen columns". Storage: item extra byte 12.

## User list (function 13)

Shows all users right away. Options in the item's data, alone or together:

| Data | |
|------|---|
| `/H` | handles instead of real names (the name of who has no handle) |
| `/S` | first asks for a text to search for, as ProBoard does; Enter = everyone |

Its look is in the theme's `USERLIST.INI`: [USERLIST.md](USERLIST.md).

## TIMER

```
TIMER  60   7 "RCSAFK" "" timer=300 timertype=interval
```

An item with the key `TIMER` runs when the caller has typed nothing at this
menu's prompt for `timer` seconds; then the menu is shown again.  It is never
shown in the menu and isn't a key.  `timertype`: `interval` (default: every
time the caller is idle that long), `once` (once per visit to the menu),
`redraw` (once each time the menu is shown; as PB-X shows the menu again after
a timer, the same as interval).  pbxcfg: Timer secs / Timer type in the item
editor.  A TIMER in GLOBAL works in every menu.

Storage (for tools): item extra bytes 1-8 = the key, 9-10 = seconds, 11 =
type; menu extra byte 0 = Keys (0 Hotkeys, 1 Typed, 2 Fixed), 1 = length.  The
prompts per width: 404 bytes after the last item, `PBXP`, 200 for C40, 200 for
C132.

## pbxcfg from a menu

Function 7 with `*SPBXCFG.EXE` shows pbxcfg in the caller's terminal (80x25, code
page 437).  Started by hand it opens its own window.  Two letters after the name
open one screen, and leaving it goes back to the BBS:

| | | | |
|---|---|---|---|
| OP Options | PR Protocols | MA Message areas | MG Message area groups |
| FA File areas | FG File area groups | LI Time/download limits | UE User editor |
| ME, TH Theme options | SM Sysop macros | EV Events | PF Personal files |
| VTE Validate templates | PB PB-X Settings | IN Internet & FidoNet | AD Add-ons |

Example: `M  7  7 "*SPBXCFG.EXE MA"`.  Give such an item level 255: who gets in can
change everything.  Without a Shift key that reaches the BBS, use the arrow keys.
