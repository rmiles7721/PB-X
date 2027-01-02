# PB-X documentation

Everything there is to read, by what you want to do.  New here?  Start with the
[front page](../README.md).

## Look it up

The complete lists, for when you are setting up menus and screens.

| | |
|---|---|
| **[Display codes](DISPLAY-CODES.md)** | every code for screens, prompts and menus: colours, names, numbers, boxes, sound |
| **[Menu commands](MENU-COMMANDS.md)** | every menu function, 0 to 101, with its options; door command line codes; the menu text file |
| **[Display files](DISPLAY-FILES.md)** | every screen PB-X looks for, and when it shows it |
| **[Templates](TEMPLATES.md)** | every file that sets how a list or page looks: last callers, user list, weather, web pages |
| **[Questionnaires](QUESTIONNAIRES.md)** | every questionnaire command |
| **Prompts [0 to 494](PROMPTS-0-494.md)** and **[495 and up](PROMPTS.md)** | every line of text PB-X shows |

## Setting up the board

| | |
|---|---|
| [pbxcfg](PBXCFG.md) | the configuration program: what is new in it |
| [Changing settings](SETTINGS.md) | what counts at once while the board runs, and what needs a restart |
| [Building PB-X](../BUILDING.md) | make the programs yourself |
| [Docker](DOCKER.md) | run PB-X in a container |
| [Import from Mystic](IMPORT.md) | bring users, messages and files over |
| [Maintenance](MAINT.md) | the regular clean-up, pbxmaint |
| [Logs](LOGGING.md) and [debug log](DEBUG.md) | what happened, and why |
| [Starting a node by hand](NODE.md) | without pbxd |
| [Where user files are](USERFILES.md) | |
| [Dates](DATES.md) | how PB-X keeps dates |

## Looks

| | |
|---|---|
| [Themes](THEMES.md) | the themes folder, fall-back themes, the theme picker |
| [User list](USERLIST.md) | `USERLIST.INI` |
| [ANSI editor](PBXDRAW.md) | pbxdraw |
| [TAP+](TAPPLUS.md) | pictures, sound and video in the terminal |
| [Commodore callers](PETSCII.md) | PETSCII screens |

## Menus and callers

| | |
|---|---|
| [Menu keys](MENUKEYS.md) | long keys, a light bar, timers, prompts for each width |
| [HD menus](HD-MENUS.md) | real pictures over the menus, for terminals that can draw |
| [Callers' settings](CALLERSET.md) | what callers can change themselves |
| [Badges](BADGES.md) | what callers earn by calling, writing, sending files |
| [Access lists](ACCESS.md) | who may connect: addresses and countries |
| [Two-factor login](2FA.md) | |
| [Email check](EMAILVAL.md) | verify a caller's email address |
| [Matrix login](MATRIX.md) | a menu before the login |
| [Invisible logon](INVISIBLE.md) | |

## Messages and mail

| | |
|---|---|
| [Message centre](MSGCENTER.md) | lists, reader, editor |
| [Mailbox](MAILBOX.md) | the callers' mail |
| [Internet email](EMAIL.md) | pbxmail |
| [FidoNet and other networks](FTN.md) | mailer, tosser, areas |
| [QWK networks](QWK.md) | |
| [Newsgroups](NEWS.md) | Usenet, pbxnews |
| [Post texts by itself](POST.md) | pbxpost; the board's entry for the Synchronet BBS List |

## Files

| | |
|---|---|
| [Uploads and file search](UPLOADS.md) | approval, descriptions, virus scan |
| [FTP server](FTP.md) | |
| [Gallery, BBS list, text files](BROWSE.md) | menu functions 88, 89, 90 |
| [Library of sounds](SOUNDS.md) | callers hear sounds in their terminal and download them |

## Doors, add-ons and scripts

| | |
|---|---|
| [Doors](DOORS.md) | how each kind of door runs |
| [Door list](DOORLIST.md) | the light bar list of doors |
| [Door networks](DOORNETS.md) | BBSLink and DoorParty |
| [rlogin to a door](RLOGIN-DOORS.md) | callers straight from another board |
| [Z-machine games](ZMACHINE.md) | Zork and the like |
| [Add-ons](../addons/README.md) | packages ready to install |
| [Making add-ons](ADDONS.md) | DLLs, packages |
| [PEX files](PEX-HOST.md) | run old and new ones |
| [JavaScript](JAVASCRIPT.md) | Synchronet's functions |
| [Python](PYTHON.md) | |

## Chat and news

| | |
|---|---|
| [Multi Relay Chat](MRC.md) | |
| [Node messages](NODEMSG.md) | between callers on the board |
| [Messages to other boards](MSP.md) | |
| [AI chat](AI.md) | |
| [News feeds](RSS.md) | RSS |
| [Bluesky](BLUESKY.md) | the board's own account: announcements, and posts the sysop approves |
| [Facebook](FACEBOOK.md) | the board's own Page: announcements, posts the sysop approves, comments and messages; what to do at Facebook |
| [Fediverse](FEDIVERSE.md) | following message areas of bbs-rs boards and Lemmy communities, posting in them, and a bridge to echomail |

## Servers and network

| | |
|---|---|
| [Web server](WEB.md) | pages, web terminal, pictures |
| [SSH, TLS, WebSockets](SECURE.md) | and the certificate |
| [IPv4 and IPv6](NETWORK.md) | |
| [Posts to Discord, Slack ...](WEBHOOKS.md) | when something happens on the board |
| [MQTT and Home Assistant](MQTT.md) | |
| [pclink](PCLINK.md) | Claude works on another computer in your network |

## About

| | |
|---|---|
| [What is new](../CHANGELOG.md) | by version |
| [Version numbers and releases](RELEASES.md) | how the numbers go up, how a release is made |
| [Credits and licences](CREDITS.md) | |
| [Roadmap](ROADMAP.md) | |
| [ProBoard 2.20 manual](original/pb220.doc) | the original one; what isn't in the pages here works as it says |
