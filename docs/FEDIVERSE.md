# Message areas of other boards on the fediverse

The fediverse is thousands of servers that talk to each other with one protocol,
ActivityPub: Mastodon, Lemmy, and bulletin boards such as bbs-rs. PB-X follows a
**message area of a bbs-rs board** or a **Lemmy community**: its new posts come
into a local message area here, with their threads.

Where you allow it, area by area, what your callers write there goes to the other
board too. Everywhere else nothing goes out. Only the board has an account on the
fediverse; a caller is named by the handle, never by the real name.

## Before you start

* The web server must be on (docs/WEB.md), and other servers must reach it at
  `https://<HostName>` on port 443 with a real certificate. Addresses on the
  fediverse can't have another port.
* **The host name and the account name are for ever.** Other servers remember
  them. After the first run PB-X refuses to work under another name.
* Make a **local** message area (JAM) for each area you want to follow. PB-X
  refuses an echo, the email area and an area that a QWK network or newsgroup
  uses, so nothing can get from here into a network. Only a [bridge](#a-bridge-to-echomail)
  works with an echo, and only with a new one of your own.

## Set it up

1. pbxcfg: PB-X Settings (Shift-F4), Networks, "Fediverse (follow areas)". First
   the settings, then the list. Or PBX.INI:

        [Fediverse]
        Enabled = Yes
        Name    = myboard
        Follow  = 40 general@bbs.example.com
        Follow  = 41 retrocomputing@lemmy.example

2. `pbxfedi check` shows what would be followed and tells nobody.
3. Run it every few minutes, in PBX.INI:

        [Schedule]
        Every = 5 C:\PB\pbxfedi.exe

4. A bbs-rs board only talks to servers its sysop has allowed. Ask them to run
   `bbsctl ap-allow <your host name>`. Lemmy servers usually let everybody in.

`pbxfedi status` shows whether they accepted ("following") or not yet ("asked").
No answer? PB-X asks again after about 15 minutes, 45 minutes, 2 hours, 7 hours and
20 hours, then every three days. That is normal with Lemmy: a server that didn't know
this board yet loses its first answer. When their posts come in, that counts as a yes
too. Asking again never makes a second follow and no message comes twice. A server
that can't be reached is tried ten times in about four days.

| Key | Default | |
|---|---|---|
| `Enabled` | No | |
| `HostName` | the one in `[Web]` | can't change later |
| `Name` | the BBS name, only its letters and digits | the board's account is `Name@HostName`; can't change later |
| `Title` | the BBS name | what people see |
| `FirstPosts` | 10 | posts fetched when a follow is accepted (0 to 50) |
| `Follow` | | `<area> <name@host>`, one line each. `!name@host` is fine too. With the word `post` behind it, callers can write there (below); with `bridge` the area is an echo |

Take a line out to stop following; the messages stay. Another area number: new
posts go there from then on. The other settings count at once too.

## What comes in

* The author is `name@host`, cut at 35 characters. Some servers have only a number in
  their addresses (`2@forum.example`): PB-X asks those once for the name and keeps it.
  A post without a title gets the title of the one it answers, or its first words.
* HTML becomes plain text, pictures and links become addresses, and the last line
  is the address of the post.
* A post that is taken back there is deleted here too. Edits are not followed: the
  first version stays. Votes are thrown away.
* At most 200 messages a run; the rest comes with the next one.
* What you delete here doesn't come back.

## Callers write there too

Put the word `post` behind the line:

        Follow  = 40 general@bbs.example.com post

From then on new messages and answers that callers write in area 40 go to the other
board, and from there to everybody who follows it. Nothing that was written before
goes out.

* **Tell your callers.** What they write in that area is public on the internet and
  can't be called back for certain. The area's name or the menu is a good place.
* The post comes from the board's account and begins with "Zapper wrote on My
  Board:". Callers without a handle are "A caller". PB-X leaves
  their automatic signature out in these areas (also in the copy on the board), as it
  may have a real name in it. What they type themselves goes out as they wrote it, and
  so does a signature in an offline mail packet or from another board of an echo.
* Only public messages of callers of this board go out. Feeds, ads and other
  programs that post under another name stay here, and so do private messages.
* An answer goes under the message it answers. PB-X takes the nearest one in the
  thread that is from the person it is to.
* A message waits two minutes, then goes with the next run, at most five a run for
  each area (bbs-rs throws away more than five a minute from one account). After
  seven days it doesn't go out any more.
* Delete a message here and it is taken back there. That needs a run of pbxfedi
  before the nightly `pbxmaint` packs the area. A message that `pbxmaint` removes
  because it is old stays there. Edits are not sent.
* A bbs-rs board can't take back a post that somebody there has answered (seen with
  bbs-rs 0.3.1): PB-X tries for four days, then gives up. Ask its sysop.
* What the other board does with the post is up to them. If they delete it, it stays
  here.
* An area with `post` can only have one `Follow` line.
* No message goes out twice, also when the numbers change or a file is put back from
  a backup. If `SENT.TXT` or `BOARD.KEY` is gone, only what is written from then on
  goes out.
* Take the word out to stop. What went out stays there.

## A bridge to echomail

With the word `bridge` a community and an **echo of your own** are one: boards that are
linked to the echo read the community's posts and can write in it, and so can your
callers.

        Follow  = 150 rpg@lemmy.example bridge

Your board is the top of that echo: it starts here, under your network address, and
other boards get it from you.

1. pbxcfg, Message Areas: make an **Echomail** area (JAM) with a new tag, such as
   `LEMMY_RPG`, and your address under "Use AKA". An area that you follow already can
   be changed to Echomail; what is in it isn't sent to anybody.
2. pbxcfg, FidoNet, Echoes: `Ins`, the same tag, and choose that area. **No links yet.**
3. Put `bridge` behind the `Follow` line, and run `pbxfedi check`.
4. Boards join later: switch on their link in that list, or they ask AreaFix for it.
   They get what comes from then on.

What goes where:

* A post from there gets a MSGID of your address, a tear line and an Origin line, and
  its own address in the kludge `FEDI`. `pbxtoss` sends it to the links like a message
  that was written here.
* A message of another board goes there from your board's account and begins with "Alan
  B. wrote on Dark Side BBS (1:2/3):". **People use their real names in echomail, so only
  the first name and a letter go out**; a name of one word stays as it is. What they
  write in the text goes out as it is. Tear line and Origin line stay behind.
* Answers keep their place in the thread, both ways. An answer to something that never
  went there becomes a topic of its own.
* Everything under "Callers write there too" counts here as well: seven days, five a
  run, nothing from before.
* A post that is taken back there is deleted here, but not on the other boards: echomail
  can't do that. When you delete a message here, of a caller or of another board, it is
  taken back there.
* **Tell the other boards' sysops** that what is written in this echo is public on the
  internet, under your board's account, and that the community's rules count. If their
  callers misbehave, it is your account that is blocked there.

Nothing goes twice or round in circles:

* Only a new echo can be a bridge. PB-X refuses an echo that has links or mail of other
  boards when the bridge starts, and at any time an echo that comes from an uplink. So
  no echo of FidoNet or another network can get on the internet by mistake. `BRIDGED.TXT`
  has the ones that were let in.
* What came over the bridge never goes back over it. PB-X knows it by the kludges, by
  your address in the MSGID or the Origin line, and by the post's address in the text
  when other software made a new message of it. A message without a MSGID doesn't go
  there.
* What went out is in `SENT.TXT`, by MSGID, and is written down before it is sent.
* **Only one board may bridge a community to an echo.** When another PB-X does it too,
  posts that came over the echo already aren't posted again, but its callers'
  messages come twice.

## Safety

* Only what a followed area has signed is taken in. Everything else is refused.
  When their key changes, PB-X fetches the new one.
* PB-X only calls the servers in your `Follow` lines, only over https.
* The people who run the other server decide what is in their area. The author's
  name is what that server says it is.

## Files

In `DATA\FEDI`: `BOARD.KEY` (the board's secret key: **back it up and give it to
nobody**; without it nobody believes this board any more), `ACTOR.TXT` (the name it
has), `FOLLOWS.TXT`, `SEEN.TXT` (what came in, so nothing comes twice), `SENT.TXT` (what
went out), `P` (the posts that went out: other servers may ask for them),
`LONGIDS.TXT` (addresses too long for a message), `NAMES.TXT` (names of people whose address is a number), `BRIDGED.TXT` (echoes of a bridge), `IN` and `OUT` (waiting), `PBXFEDI.LOG`. What other servers ask and what is refused is in
`LOGS\WEB.LOG`.

A busy community sends every vote. When WEB.LOG or their sysop says that this board
answers "Too Many Requests", raise the web server's requests a minute (docs/WEB.md).
