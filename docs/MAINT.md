# pbxmaint - the regular clean-up

| Command | What it does |
|---|---|
| `pbxmaint users` | removes the users marked deleted |
| `pbxmaint messages` | message areas: old messages go, bases are packed, replies linked |
| `pbxmaint files` | takes files that aren't there out of the file lists |
| `pbxmaint weekly` | `messages` and `files`, as the settings below say |

With `-n` behind it, each only says what it would do. Everything goes to the
screen and to PB-X's log.

pbxd runs `users` every night and `weekly` once a week when they are on:
pbxcfg, Events, **Nightly** and **Weekly** (PBX.INI `[Maintenance]`; restart
pbxd after a change of the day or time).

## Users

| Key | Meaning | Default |
|---|---|---|
| `Nightly` | pbxd runs it once a day | No |
| `Time` | when | 02:05 |
| `RemoveDeleted` | users marked deleted go | Yes |
| `UnusedDays` | users who didn't call for so many days go too; 0 = off | 0 |
| `UnusedLevel` | ... but only up to this level | 25 |

Always stay: users with **NoKill**, the sysop, guest accounts (for
`UnusedDays`) and who is online at that moment.

The user files are copied to `DATA\USERBAK` first. A removed user's name,
password, settings, signature, drafts and last-read marks are wiped. The record
is free: the next new user gets it, and free records at the end of the files
are cut off, so the files don't grow. The other users **keep their record
number**. Moving them up would mix up the players of every door that knows them
by number.

## Every week

| Key | Meaning | Default |
|---|---|---|
| `Weekly` | pbxd runs it once a week | No |
| `WeeklyDay` | Monday ... Sunday | Monday |
| `WeeklyTime` | when | 04:00 |
| `PurgeMessages` | messages over an area's limits go | Yes |
| `PackMessages` | JAM bases are packed | Yes |
| `LinkMessages` | reply links are set | Yes |
| `MissingFiles` | missing files go out of the lists | Yes |

### Messages

**Old messages.** The limits are in each message area (pbxcfg, message areas):
*Kill after* so many days, *Kill rcvd after* so many days (read by the one it is
to), *Max* messages. 0 = no limit, so an area with three zeros keeps everything.
The age counts from the day a message came to this BBS; messages from before
PB-X noted that day count from the day they were written. Always stay: locked
messages, and messages written here that pbxtoss hasn't sent yet.

**Packing** (JAM) takes what deleted messages leave behind out of the files.
Messages **keep their number**, so last-read marks, reply links and pbxtoss's
place in an area stay right. An area that somebody has open is left for the next
time. The new files are written complete before the old ones are touched; when
the power fails during the last step, the next run finishes it
(`DATA\PACKING.FLG`). Hudson, Squish and \*.MSG areas aren't packed; only their
limits work.

**Reply links** come from the MSGID and REPLY lines. Without these the link that
was there stays, and a "Re:" goes to the last message with the same subject.

pbxtoss and pbxmaint don't work on the messages at the same time: pbxmaint waits
up to ten minutes for pbxtoss, and a pbxtoss started meanwhile ends at once and
does its work the next time.

### File lists

A file that isn't in its area's folder (or in a folder of `FA_<n>.CTL`), or that
is empty, goes out of the list together with its description, and out of
`FILESIDX`. Comments and other lines stay. The files themselves are never
touched. The list from before is in `DATA\LISTBAK\<area>.BBS`.

A list stays as it is when the area is a CD-ROM, when the folder can't be read
(a drive that is off), and when none of its files are there, because then the
folder is probably wrong. A file name with letters outside ASCII (`é`) also
stays, because the folder may write it another way.

## Folders on another machine

pbxd's `-M` option (`-MC:\BBS\FILES=Q:\files`) also counts for the programs pbxd
starts. When you start pbxmaint yourself, give it the same option.
