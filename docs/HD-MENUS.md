# HD pictures over the menus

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
minute or more, is shown as it is at its end. One that goes round and round plays on; keep it within the prompt.

The last row of the window is black where the picture is a Sixel one, or the terminal would move the screen up.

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
