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

* **The themes folder** is `PBX.INI [Themes] Folder` (pbxcfg Shift-F7, PB-X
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
