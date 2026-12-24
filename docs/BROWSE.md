# Art gallery, BBS list, text files (menu functions 88, 89, 90)

## 88 - Art gallery (Mystic `GA`)
Data: `<folder>[;name shown for it]`, for example `Q:\Art;ANSI Art`.
Callers move through the folders below it (never above), and Enter opens a
file: ANSI and text in the viewer, archives as the archive viewer.  Type to
search, Ctrl-A next match, Ctrl-Y clear, Ctrl-D download, Ctrl-Z help, Esc back.
In the viewer Enter shows the file full screen as it was drawn (animations too).

The theme's own Mystic files are used: `GALLERY.INI`, `GALLERY.ANS`,
`ANSIVIEW.INI`, `ANSIVIEW.ANS` in TXTFILES (the .INI files must be there too).
Without them PB-X draws a plain list (prompts 516-526).

## 89 - BBS list (Mystic `BA`, `BS`, `BL`)
| Data | Mystic | |
|---|---|---|
| `add [name]` | BA | add a BBS |
| `short [name]` | BS | one line each |
| `long [name]` | BL | in full; delete (sysop, or who added it), verify |
| `search [name]` | BL name;search | |
| `download [name]` | GX bbslist | as a text file |

File: `DATA\<NAME>.BBI` (default `BBSLIST`), the same layout as Mystic's
`data\bbslist.bbi`, so that file can be copied over.  Prompts 495-515, 529, 530.

## 90 - Text files library (Mystic `GX gfiles`)
Data: `<folder>[;title]`, for example `Q:\textfiles;Text Files`.
Theme files (TXTFILES): GFMAIN, GFHI, GFLO, GFHELP, GFHELPS, TEXTVIEW, and
GFMAIN40, GFHI40, GFLO40, GFHELP40, TEXTVIEW40 under 80 columns.
New and removed files show by themselves.  D downloads, S / T sort by title /
author, sysop: U title and author, E edit, C new file, K delete.  Titles and
authors are kept in `DATA\GFILES.DAT`; nothing extra is written in the folders.
Prompts 516-528, 531, 532.

Codes inside the files (`|PX` and so on) are shown, never run.
