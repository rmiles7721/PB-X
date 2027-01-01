# Themes folder

Every theme (a ProBoard "language") can live in its own folder under one
themes folder, as Mystic keeps its themes:

```
<Themes>\NAME\NAME.PBL     the language file (prompts, settings)
<Themes>\NAME\NAME.TXT     its text copy (PB-X keeps the two in step)
<Themes>\NAME\MENUS\       menus
<Themes>\NAME\TXTFILES\    screens
<Themes>\NAME\QUEST\       questionnaires (if any)
```

* **The themes folder** is `PBX.INI [Themes] Folder` (pbxcfg Shift-F4, PB-X
  Settings, "Themes folder").  Empty = `LANG` in the system folder; a name
  without a drive is under the system folder.  It is the only place a path
  is set.
* **A theme's menu / text / questionnaire path** (pbxcfg language editor):
  * empty: `MENUS`, `TXTFILES`, `QUEST` in the theme's folder (only if the
    folder exists),
  * a folder name (e.g. `TEXT`): that folder inside the theme's folder,
  * a full path (`C:\...`): used as it is (as before).
* **NAME.PBL** is looked for in the theme's folder first, then in the system
  folder (the old place), so existing setups keep working.  pbxcfg saves it
  back where it was read from.
* The language lists (the login picker, function 69, pbxcfg) show the
  languages of both places.
* The lists callers see have the order of `PBX.INI [Themes]` (a `Theme =` line for
  each), and only those themes. Without such lines: all of them, in the order of the
  folders on the disk (by name on Windows).
* Fallback (a theme's "Falls back to") works the same with either layout;
  the system's own MENUS / TXTFILES (CONFIG.PRO) stay the last fallback.

## Prompts a language doesn't have

A language's `NAME.TXT` doesn't need every prompt. A prompt number that isn't in
the file (a gap, or past the end) is taken from, in order:

1. the language it falls back to (`FallsBackTo` in `[Language]`, "Falls back
   to" in pbxcfg), then that one's fall-back, and so on;
2. PB-X's built-in default for its own prompts (400 and up);
3. ProBoard's default language, `DEFLANG.PB`.

A prompt that *is* in the file with empty text stays empty (ProBoard uses that
to hide a prompt). In pbxcfg a missing prompt shows the default; it stays
"missing" when saved unless you edit it.

## Menus with a light bar

A picture of a menu (`NAME.ANS`) with a `NAME.INI` beside it in TXTFILES has a light bar:
Up, Down and Enter, besides the hotkeys.  Each theme decides for itself, menu by menu, and
for each size (`NAME.C40.INI`, `NAME.C40S.INI`, `NAME.C132.INI`).  The file: [MENUKEYS.md](MENUKEYS.md#a-light-bar).

## Short screens for 40 x 25

A `.C40` screen can be made for a tall window, such as 40 x 50 on a phone.  For windows that are narrow *and* low a theme
can have a second one with an S (short) in its name:

| The caller's window | PB-X looks for |
|---|---|
| under 80 columns, 11 to 34 rows | `NAME.C40S.ANS`, then `NAME.C40.ANS`, then `NAME.ANS` |
| under 80 columns, 35 rows or more, or rows not known | `NAME.C40.ANS`, then `NAME.ANS` |

* The same goes for `.ASC` and the other kinds, and for `.INI` files: `NAME.C40S.INI` belongs to `NAME.C40S.ANS`.
  A screen with an `.INI` needs both, because the places in a `.C40.INI` are right only for the `.C40` screen.
* A menu with a [light bar](MENUKEYS.md#a-light-bar) changes between the two when the caller's window changes.
* The menu's own prompt: `Prompt.C40` is used for both.  When the short screen needs the prompt in another row, put the
  prompt in a display file of its own and let the menu show it: `Prompt.C40 = "|DFMAINPR|"` with `MAINPR.C40S.ANS` and
  `MAINPR.C40.ANS` (no new line at the end of the file).
* A theme's own `.C40` goes before a `.C40S` of the theme it falls back to.  A theme without `.C40S` files of its own
  shows its `.C40` ones as before.
* The screens PB-X draws in (editor, message list ...) can have a `.C40S` too; without one that fits PB-X draws its own.

## The theme picker before login

`PBX.INI [Themes] Picker = Built-in` (pbxcfg: PB-X Settings > Theme picker before login), with `Ask = Yes`, shows PB-X's own picker after the bot check. Then comes INTRO of the picked theme, unless that theme's name prompt (000) shows a screen of its own (`|DFname|`), and the name prompt. With `Picker = PEX` (the default) `_LOGIN.PEX` shows its list as before; with `Built-in`, `_LOGIN.PEX` isn't run and PB-X asks for the name itself.

- The frame: display file `THEMEHDR` (or `Header`) from the system's default theme.
- The list: the `Theme` lines in order (every theme when there are none), hotkeys 1-9 then A-Z, at `ListRow` / `ListColumn`, `ListWidth` wide, colours `BarColor` / `BarHighColor` (PC attributes). Up/Down move the bar, a hotkey or Enter picks, Esc keeps the default. `Prompt`, when set, is shown under the list.
- The preview: each theme's own `THEMEPRV` (or `Preview`) from its TXTFILES, shown again when the bar moves; use cursor codes so it only paints the right half. `THEMEPRV.C132.ANS` for callers 132+ columns wide; callers narrower than 80 columns, and plain-text callers, get the list only (hotkeys, no bar).
- The choice is used for the rest of the call and saved as the user's theme at login (new users aren't asked again). The bar starts on the system default theme: the caller isn't known yet.
- Not shown to rlogin callers.

## A screen for each message group
When a caller changes message group (menu function 75 or in the message
centre), PB-X shows `MGROUP<n>` from the theme's TXTFILES, or else the file
named after the group (letters and digits: group "fsxNet" = `FSXNET.ANS`).
If there is neither, nothing is shown.
The message centre clears the screen first. The heading over its list of groups is
the screen `MG_HEAD` (`MG_HEAD.C40.ANS` for 40 columns).

## A heading for an AI chat
`AI_<NAME>` (`AI_CLAUDE`), see [AI.md](AI.md): end it with a new line, the chat starts there.
