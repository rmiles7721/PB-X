# PB-X

A modern ProBoard 2.22 BBS for Windows and Linux.

PB-X is ProBoard, the bulletin board program of the 1990s, brought up to date.
Your ProBoard 2.x data, menus and PEX files still work, and callers can come in
by telnet, SSH or a web browser.

**[Releases](https://github.com/rmiles7721/PB-X/releases)** |
**[What is new](CHANGELOG.md)** |
**[Build it](BUILDING.md)** |
**[Documentation](docs)** |
**[Add-ons](addons/README.md)** |
**[Credits](docs/CREDITS.md)**

![The web site with the BBS running in the browser](docs/images/web.png)

*The board's own web site, with the BBS running in the browser.*

## Screenshots

These show the stock theme on a test board. Every screen, menu and text can be
changed, for each theme.

| | |
|---|---|
| ![Message list](docs/images/messages.png)<br>Message list | ![Message reader](docs/images/reader.png)<br>Message reader |
| ![Full-screen editor](docs/images/editor.png)<br>Full-screen editor | ![File list](docs/images/files.png)<br>File list |
| ![Door list](docs/images/doors.png)<br>Door list (add-on, sample games) | ![Multi Relay Chat](docs/images/mrc.png)<br>Chat with callers of other boards |
| ![Node monitor](docs/images/monitor.png)<br>pbxd: every node and the log | ![pbxcfg](docs/images/pbxcfg.png)<br>pbxcfg: the settings |

## What it can do

A short list. The [documentation](docs) has the rest.

**Ways to call**
* Telnet, telnet over TLS, SSH, rlogin and WebSockets, over IPv4 and IPv6 ([more](docs/SECURE.md))
* A [web site](docs/WEB.md) with a web terminal, messages, files and sign-up
* [Commodore 64 and 128](docs/PETSCII.md) callers, in PETSCII at 40 or 80 columns
* CP437 or UTF-8 terminals, with screens for 40, 80 and 132 columns

**Messages and mail**
* A lightbar [message list, reader and editor](docs/MSGCENTER.md), with quoting and spell check
* JAM, Squish, Hudson and \*.MSG message bases
* [FidoNet-style networks](docs/FTN.md): mailer, tosser, AreaFix, file echoes and file requests
* [QWK networks](docs/QWK.md), and QWK packets for callers
* [Usenet newsgroups](docs/NEWS.md) and [RSS news feeds](docs/RSS.md)
* [The board's own Bluesky account](docs/BLUESKY.md): announcements, and posts the sysop approves
* [The board's own Facebook Page](docs/FACEBOOK.md): the same, and the sysop answers comments on the board
* [Areas of other boards on the fediverse](docs/FEDIVERSE.md): bbs-rs boards and Lemmy communities
* [Internet email](docs/EMAIL.md) for callers, with SMTP, POP3 and IMAP

**Doors and games**
* [DOS doors](docs/DOORS.md) in PB-X's own emulator, with DOSBox-X for the ones it can't run (Windows)
* Windows (DOOR32), [JavaScript](docs/JAVASCRIPT.md) (Synchronet's API) and [Python](docs/PYTHON.md) doors
* [Infocom and other Z-machine games](docs/ZMACHINE.md)
* [BBSLink and DoorParty](docs/DOORNETS.md) door networks, as add-ons

**Chat**
* [Multi Relay Chat](docs/MRC.md) with callers of other boards
* [Messages between nodes](docs/NODEMSG.md) and [between boards](docs/MSP.md)
* [AI chats](docs/AI.md), off until you turn them on

**Files**
* Uploads with a [virus scan](docs/UPLOADS.md) (ClamAV), approval by the sysop, and descriptions from FILE_ID.DIZ
* A [library of sounds](docs/SOUNDS.md): callers hear them in their terminal and download one or a batch
* X, Y and ZModem, an [FTP server](docs/FTP.md) and downloads from the web site

**For the sysop**
* `pbxcfg` for [all settings](docs/PBXCFG.md), with a search
* `pbxd`, one program that answers the calls, runs the nodes and shows who is on
* [Themes](docs/THEMES.md) with a picker for callers, and [Mystic and Renegade pipe codes](docs/DISPLAY-CODES.md) in screens
* [Two-factor login](docs/2FA.md), encrypted passwords, and [allow and deny lists](docs/ACCESS.md) by address or country
* An [ANSI editor](docs/PBXDRAW.md), timed events, [regular clean-up](docs/MAINT.md), and [Home Assistant](docs/MQTT.md) through MQTT
* [Import](docs/IMPORT.md) of users and messages from Mystic BBS

**Add-ons**
* ProBoard's 16-bit [PEX files](docs/PEX-HOST.md) run on Windows and Linux, without DOS
* New add-ons are [DLLs or scripts](docs/ADDONS.md); pbxcfg installs the [ready-made ones](addons/README.md) straight from this page

## Look it up

* [All display codes](docs/DISPLAY-CODES.md)
* [All menu commands](docs/MENU-COMMANDS.md)
* [Display files](docs/DISPLAY-FILES.md), [templates](docs/TEMPLATES.md) and [questionnaires](docs/QUESTIONNAIRES.md)
* [All other documents](docs)

## Getting started

1. Build PB-X with [BUILDING.md](BUILDING.md), or run it in [Docker](docs/DOCKER.md) (Linux).
2. PB-X runs on a ProBoard 2.x folder. Work on a copy of yours.
3. The [stock theme](themes/README.md) has menus and screens to begin with.
4. Run `pbxcfg` to set the ports and your board's name, then start `pbxd`.

Some things need Windows: DOS and Windows doors, and the add-ons that are DLLs.

## Licence

GNU General Public License, version 3 ([LICENSE](LICENSE)). ProBoard 2.22 is by
Philippe Leybaert, Alain Schellinck, John Riley and the ProBoard Development
Ninja Team. [Credits](docs/CREDITS.md) lists everyone whose work is in PB-X.
