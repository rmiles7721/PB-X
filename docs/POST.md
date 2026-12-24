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

## From a script

    pbxpost text 12,15 "Shadowscope" "All" "New files" C:\PB\TEMP\new.txt

`pbxpost areas` lists the file and message areas, one a line:

    file|number|name|FILES.BBS|folder
    msg|number|name|local, echo or net

The new files announcer (`NEWFANN.PY`) uses both.  Exit code 0 means everything
was posted.

## New files announcer

`tools/scripts/newfann.py` (Python 3, from the Mystic version) posts a list of the
files that came in since its last run.  Its settings are its own: `newfann.ini`
and the templates in the folder `newfann`, both as on Mystic; `[General] PBX = `
is PB-X's folder, and `MsgBase` and `Areas` are PB-X areas (`--list-bases`).  On
the first run it goes by the files' dates, after that by what is new in the lists.
`--dry-run` shows the result in `LOGS` and posts nothing.
