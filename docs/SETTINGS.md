# Changing settings while the board runs

Save a screen in pbxcfg and the programs that are running take it over by
themselves, within a few seconds.  Callers are not cut off, and pbxd doesn't have
to be restarted.  pbxd's log says what it saw, for example
`settings: PBX.INI is new: [Telnet] [Web]`: the names of the sections, never what is
in them.  A settings file changed with a text editor counts in the same way.

## At once

| What | How |
|---|---|
| Ports: telnet, rlogin, PETSCII, SSH, TLS, WebSocket, web, binkp, FTP, mail | the new port opens and the old one takes no more callers; those who came in on it stay on |
| The number of nodes | a node that is no longer in the settings goes when its caller leaves |
| Web site, FTP, mail server, MQTT, MRC, inter-BBS messages | switched on, off or changed; web logins and FTP calls stay.  In the MRC chat, callers stay while pbxd calls the hub again |
| Certificate | the next connection gets the new one |
| Programs in `[Services]`, the Claude bridge, `[Schedule]`, nightly and weekly maintenance, events | new ones start, those taken out stop, the others run on |
| Add-ons | pbxd loads, stops, or starts them again with their new settings.  DIALUP waits until its caller has left |
| Access lists, web hooks, uploads and virus scan, names, logs | used from the next time they are needed |
| FTN.INI, network addresses | `BINKD.CFG` is written again |

## For a caller who is on

The caller's node looks for new settings each time a menu comes up or waits for the
next key.  Menus, screens, message and file areas are read when they are shown.  New
limits for time and downloads count for callers who are on too; somebody who has
used more than the new time still gets five minutes.

## From the next call

* Another language or prompt text (`.PBL`), unless the caller picks the language again
* What is asked or shown at the login
* Settings of an add-on that is loaded in the caller's node

## These need a restart of pbxd

* New PB-X programs (`pbxd.exe` and the others)
* A port or number of nodes given on pbxd's command line (`-p`, `-n`, `-f`): it
  wins over the settings
* The message folder (Paths)

## When something can't be used

* **A port that is in use** (or not allowed): the log says so, an old port stays
  open, and pbxd tries again every 30 seconds.  On Windows a port can also stay in
  use for as long as somebody who came in on it is still on.
  A new port that another program has for IPv4 or IPv6 alone is not taken either.
  One that is opened for the first time answers on the free half meanwhile, and
  the log says which half is missing.
* **A number that is no port** (1 to 65535): the log says so and the old port stays
  open.  pbxcfg doesn't accept one.
* **Half a settings file**: PB-X's programs write `PBX.INI` and `FTN.INI` beside the
  old file and then put the new one in its place, with `; (end of file)` as the last
  line.  A file without that line in which whole sections are missing, or whose last
  line isn't finished, counts only when it stays so for 30 seconds; the log says so.
  If you take a section out with a text editor and leave that last line in, it
  counts at once.
* **Settings that make no sense**, such as a mail server without a domain: the log
  says so, and the ones from before stay.
* **Switching a service off** ends it at once, also for those who use it (the web
  site, FTP, mail).  Telnet, SSH and rlogin callers stay.
