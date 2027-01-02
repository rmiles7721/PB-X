# Posting texts by itself: pbxpost

`pbxpost` posts a text or ANSI file in one or more message areas: an advert in
the ad echoes every week, a rules message every month, the output of a script.
It does what Mystic's MUTIL does with `[PostTextFiles]`.

## Set it up

pbxcfg: PB-X Settings (Shift-F4), Networks, "Messages to post" (15 there; PBX.INI
can have 30).  In PBX.INI:

    [Post 1]
    Name    = Weekly ad
    Enabled = Yes
    File    = C:\PB\TXTFILES\SHADOWAD.ANS
    Areas   = 12, 15, 18
    From    = Shadowscope
    To      = All
    Subject = [ANSI] Shadowscope BBS
    Address =                       ; netmail areas only: zone:net/node

`{date}` and `{bbs}` in the subject are filled in.  A SAUCE
record at the end of the file is left out.

Then make an event for the day and time (pbxcfg, Shift-F1, type Command):

    C:\PB\pbxpost.exe ads

- `pbxpost ads` posts every message with Enabled = Yes, `pbxpost ads 2` or
  `pbxpost ads "Weekly ad"` only that one, also when it isn't enabled. So one
  message can go out weekly and another monthly, each from its own event.
- Echomail goes out with the next `pbxtoss scan`.
- What was posted is in `LOGS\POST.LOG`.

## The Synchronet BBS List

Synchronet boards send each other a list of boards in the echo SYNCDATA. `pbxpost bbslist`
puts this board in it, once a month. The list on synchro.net's web page shows only boards
that run Synchronet; the others are in the dialing list for SyncTERM (`syncterm.lst`)
and in the lists the Synchronet boards have themselves.

1. Get the echo SYNCDATA from your hub (FidoNet and DOVE-Net have it).
2. pbxcfg: PB-X Settings (Shift-F4), Networks, "Synchronet BBS List". In PBX.INI:

        [BBSList]
        Enabled      = Yes
        Day          = 1                  ; day of the month, 1 to 28
        Name         =                    ; blank: the board's name.  30 letters at most
        Sysop        = Captain Obvious    ; blank: the sysop's name in CONFIG.PRO
        Year         = 1991               ; on line since
        Address      = bbs.example.com    ; blank: [Web] HostName
        WebSite      = https://bbs.example.com
        Location     = Villa Rica, GA
        Email        =                    ; everybody can read it; blank: not in the entry
        Description1 = Up to five lines   ; Description1 to Description5, 50 letters each
        Doors        =                    ; number of games; blank: those in DOORLIST.DAT
        Area         =                    ; blank: the area of SYNCDATA in AREAS.BBS

3. Look at the entry: `pbxpost bbslist show` (also while it is off). It posts nothing, and says what is wrong.
4. Run it every hour, in PBX.INI:

        [Schedule]
        Every = 60 C:\PB\pbxpost.exe bbslist

Software, ports of telnet and SSH, nodes, users, messages, files, areas and the networks
with an active link are filled in each time.

- **When it goes out**: on `Day`, or the first time it runs after that day when the board was off.
  Switched on later in the month, the first entry goes out at once.
- **Never twice**: the day is written in `DATA\BBSLIST.DAT` before the entry is posted. Running it again,
  a restart, or two at the same time post nothing more that month, and there is a week at least between two entries.
  If posting itself fails, that month is left out; `LOGS\POST.LOG` says so. An entry stays in the lists for 180 days.
- **Keep the name of the board, of the sysop, and the address of your network the same**: other boards take
  changes to an entry only from who sent the first one.
- Don't put the board in by hand on another Synchronet board as well: that board then refuses the entries from the echo.

## From a script

    pbxpost text 12,15 "Shadowscope" "All" "New files" C:\PB\TEMP\new.txt

`pbxpost areas` lists the file and message areas, one a line:

    file|number|name|FILES.BBS|folder|new or quiet
    msg|number|name|local, echo or net

`pbxpost listed 20270101` looks through the lists for files that came in, and prints
the ones first listed since that day; without a day only how many it found
([UPLOADS.md](UPLOADS.md#two-dates-the-files-own-and-the-day-it-was-listed)):

    listed|area|yyyymmdd|NAME

`quiet` = the area has "New files" = No in pbxcfg.  The new files announcer (`NEWFANN.PY`) uses both.  Exit code 0 means everything
was posted.

## New files announcer

`tools/scripts/newfann.py` (Python 3, from the Mystic version) posts a list of the
files that came in since its last run.  Its settings are its own: `newfann.ini`
and the templates in the folder `newfann`, both as on Mystic; `[General] PBX = `
is PB-X's folder, and `MsgBase` and `Areas` are PB-X areas (`--list-bases`).  On
the first run it goes by the days the files were listed, after that by what is new in the lists.
Areas with "New files" = No ([PBXCFG.md](PBXCFG.md#new-files-yes-or-no)) are left out, unless
a job has their number in `Areas`.  `[General] NotBefore = 2027-01-31` leaves out
everything that was first listed before that day, whatever the date of the file. `--dry-run` shows the result in `LOGS` and posts nothing.
