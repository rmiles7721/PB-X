# PB-X add-ons

Packages for PB-X, ready to install.  Each zip has the programs (32-bit in
`WIN32`, 64-bit in `WIN64`), its settings and screens, the source in `SRC`, and a
`.DOC` file with every setting.

**Install one:** in pbxcfg press **Shift-F6** (Add-ons), choose
**Get add-ons from GitHub**, `rmiles7721/PB-X`, then the package.  pbxcfg shows
what it will install and asks.  Then "Load it" for a DLL, and restart pbxd (R in
its window).  This needs a PB-X of 24 December 2026 or later; with an older one,
download the zip here and follow the INSTALL part of its `.DOC` file.

Your own settings and screens are never overwritten.  Menu items are yours to
make; the last screen of the install says which.

| Name | Package | Kind | What it does | Needs |
|---|---|---|---|---|
| ANTIBOT | [SSBOT11.ZIP](SSBOT11.ZIP) | PEX | Bot check before login | `BotCheck = ANTIBOT` under `[Login]` in PBX.INI |
| BBSGUIDE | [SSTBBG10.ZIP](SSTBBG10.ZIP) | DLL | Telnet BBS Guide browser | a list, `DATA\TBG.BBI` (Mystic format; not included) |
| DOORLIST | [SSDLST10.ZIP](SSDLST10.ZIP) | PEX | Lightbar door list |  |
| DOORSTAT | [SSDCNT10.ZIP](SSDCNT10.ZIP) | DLL | Door play counter |  |
| FONTVIEW | [SSFONT10.ZIP](SSFONT10.ZIP) | DLL | TheDraw font gallery |  |
| FSCAN | [SSFSCN10.ZIP](SSFSCN10.ZIP) | PEX | New file scan settings |  |
| ILC | [SSILC10.ZIP](SSILC10.ZIP) | JavaScript | InterBBS last callers | an InterBBS last callers echo |
| MAGIC8 | [SS8BAL10.ZIP](SS8BAL10.ZIP) | DLL | Magic 8 Ball |  |
| NEWS | [SSNWPB12.ZIP](SSNWPB12.ZIP) | PEX | News board |  |
| NEWUSERS | [SSNEWU10.ZIP](SSNEWU10.ZIP) | DLL | New users list |  |
| NODELIST | [SSNDLS10.ZIP](SSNDLS10.ZIP) | DLL | Node list browser | node lists in the NODELIST folder |
| ONELINER | [SSLINE11.ZIP](SSLINE11.ZIP) | PEX | One-liner wall |  |
| PBXZ | [SSZMPB10.ZIP](SSZMPB10.ZIP) | door | Z-machine games, with Zork I | `PBXZ.EXE`, which comes with PB-X |
| RNDPRMPT | [SSRPPB10.ZIP](SSRPPB10.ZIP) | DLL | Random menu prompts |  |
| SATTRACK | [SSSATT10.ZIP](SSSATT10.ZIP) | DLL + Python | Satellite tracker | Python with `ephem` and `pillow` |
| TDIH | [SSTDIH10.ZIP](SSTDIH10.ZIP) | DLL | This day in history |  |
| TGRELAY | [SSTGPB10.ZIP](SSTGPB10.ZIP) | DLL | Telegram relay and logon posts | a Telegram bot |
| TIMEZONE | [SSTZON10.ZIP](SSTZON10.ZIP) | DLL | World times |  |
| TOPCALL | [SSTOPC11.ZIP](SSTOPC11.ZIP) | DLL | Top users screen |  |
| WEATHER | [SSWEPB10.ZIP](SSWEPB10.ZIP) | DLL | Weather bar and forecast |  |

The DLLs are for Windows.  PEX and JavaScript packages work on Linux too.

How the installer works, and how to make your own package:
[docs/ADDONS.md](../docs/ADDONS.md).
