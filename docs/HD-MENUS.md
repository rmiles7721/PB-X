# HD pictures over the menus, the message reader and prompts

A menu's picture can have a real picture, in full colour, on top of it. Callers whose terminal can draw see it; everybody
else gets the ANSI screen as before. Without the files below nothing changes.

## The files

Beside the picture of a menu (menu function 40, `NAME.ANS` in the theme's TXTFILES) goes `NAME.PNG`:

| ANSI screen | HD picture | the same as JPEG XL | usual size |
|---|---|---|---|
| `NAME.ANS` | `NAME.PNG` | `NAME.JXL` | 80 x 25: 640 x 400 pixels |
| `NAME.C132.ANS` | `NAME.C132.PNG` | `NAME.C132.JXL` | 132 x 37: 1056 x 592 |
| `NAME.C40.ANS` | `NAME.C40.PNG` | `NAME.C40.JXL` | 40 x 35: 320 x 560 |
| `NAME.C40S.ANS` | `NAME.C40S.PNG` | `NAME.C40S.JXL` | 40 x 25: 320 x 400 |

* 8 x 16 pixels for each character. Another size, or one larger than the caller's window, isn't shown.
* The PNG is needed. The `.JXL` must be the same picture; it is for SyncTERM, which keeps it: the first time it is sent
  (20 to 200 KB), later, also in the next call, only a few hundred bytes. `cjxl NAME.PNG NAME.JXL -q 90` makes one.
  All other terminals get the PNG as a Sixel picture each time, 100 to 500 KB.
* An HD picture counts only for the ANSI screen in the same folder with the same name. A screen without one stays ANSI.

## Words stay text

The ANSI screen is always sent first. The HD picture is then drawn with holes, and in a hole the ANSI screen is seen:

* where the items of the [light bar](MENUKEYS.md#a-light-bar) are,
* where a display code wrote a value (`|UN`, `|&1`, a name or a number), over its whole width (`|$L20`),
* where the menu wrote something after its picture: item texts, other screens, the prompt,
* where `NAME.INI` (`NAME.C132.INI` ... for the other sizes) says so:

```
[HD]
Text1 = 5,9,20,13       ; column, row, width, height (height can be left out: 1)
Text2 = 6,22,30
```

Up to `Text60`. So items can be added and renamed in the ANSI screen, and the light bar works, without a new picture. The
best pictures have nothing but quiet background where the words are. A light bar's item is usually only its text: give the
keys in front of it a place in `[HD]`.

An animation in the prompt (`|AN`, [DISPLAY-CODES.md](DISPLAY-CODES.md)) that plays once, its frames ending in a `:wait` of a
minute or more, is shown as it is at its end. One that goes round and round plays on where the text is seen; one that would
move on top of the picture (blinking eyes in the ANSI screen) stands still.

The last row of the window is black where the picture is a Sixel one, or the terminal would move the screen up (not in PB-X's
web terminal).

## The light bar

`LIGHTBAR.PNG` in the theme, beside the menus' pictures, is one light bar for all of them: 16 pixels high, 48 wide or more. Its
first and its last 16 pixels are the two ends; what is between them is made as long as the item's text. It should be dark at
the corners, as it lies on black. PB-X writes the item's letters on it in the text colour of the `Color` in `[Lightbar]`. A key
in front of the item, in a box of its own colour and with no more than one blank before the item, gets the bar too, in yellow.

It is a Sixel picture of a few kilobytes that moves with the selection. While an arrow key is held down the text bar is
shown, and the picture when it is let go. Menus without an HD picture, IcyTerm, and a menu's item on the last row (but in
PB-X's web terminal) keep the text bar.

## Other screens

Every screen of the theme that is shown by itself can have a picture beside it in the same way: last callers, new users, who's
online, oneliners, goodbye, the list of text files, the background of an add-on. It is drawn when the whole ANSI screen is
there; what PB-X or the add-on writes afterwards stands on it. So where lists and answers come, the picture has to be black.
Places for text that is in the ANSI screen itself: as above, `[HD]` in `NAME.INI`.

The screen has to start at the top of the window, so it should clear it first. Screens before the login, and those that
another screen shows (`|DF`), have none. IcyTerm doesn't get these, as text can't be written over a picture there.

## The message reader

The reader's screen `ANSIMRD.ANS` can have one too, `ANSIMRD.PNG` with `.JXL` and `.INI` and the other sizes, in the same way.
It may have fewer rows than the window: a picture of the heading only is 640 x 80 pixels for 5 rows, and starts in the
upper left corner. From, To, Subject, Date and the numbers are values and stay text by themselves. It is drawn once for
each message, not when the text moves. Keep it above the rows of the text (`|!1`).

## Press Enter, and other moving prompts

A moving prompt `|ANname|` can be an HD picture instead: `NAME.PNG` and `NAME.JXL` beside `NAME.ANM` (`NAME.C40.PNG` beside
`NAME.C40.ANM`). It stands in the middle of 80 columns, its first row being the row of the cursor, and is taken away at a
key. It doesn't move. One row (16 pixels high) fits everywhere; where more rows than one don't fit above the lower edge of
the window or something is written under the prompt, the animation is shown as before. That also happens on the very last
row of the window on all terminals but SyncTERM with JPEG XL and PB-X's web terminal, and always in IcyTerm, where no text takes a picture away.

A moving prompt that belongs to one screen can have a picture with a place of its own: `NAME.ANM.PNG` (and `NAME.ANM.JXL`)
beside `NAME.ANM`, and in `NAME.INI`

```
[HD]
Prompt = 29,21          ; column and row of its upper left corner
```

The prompt is then shown as it is at its end, with the picture over it, and it stays when a key is pressed. It can be over an HD
picture, that of a menu too. Not in IcyTerm.

## Who sees it

PB-X asks the terminal the first time there is a menu with an HD picture, or the item below. SyncTERM, IcyTerm, BBSTerm,
PB-X's own [web terminal](WEB.md) and others with Sixel can show them. At log level 2 PROBOARD.LOG says what was found.

A caller switches them on and off with menu function 94, data `hd`. Only callers whose terminal can show HD pictures
have that item, so it can be in every theme's GLOBAL menu:

```
/V    94  7  "hd"  ";"
```

New callers have them on; `[Callers] HDMenus = Off` in PBX.INI (pbxcfg: PB-X Settings, Login) changes that. A caller on a
slow line may want them off: with Sixel each showing of a menu takes that long again. A key that is pressed already
when the picture would start is done first, without the picture.

There are none in the menus before the login.
