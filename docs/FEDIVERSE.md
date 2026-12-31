# Message areas of other boards on the fediverse

The fediverse is thousands of servers that talk to each other with one protocol,
ActivityPub: Mastodon, Lemmy, and bulletin boards such as bbs-rs. PB-X follows a
**message area of a bbs-rs board** or a **Lemmy community**: its new posts come
into a local message area here, with their threads.

This is one way. Nothing that is written on this board goes out, and no caller is
named to anybody: only the board has an account there.

## Before you start

* The web server must be on (docs/WEB.md), and other servers must reach it at
  `https://<HostName>` on port 443 with a real certificate. Addresses on the
  fediverse can't have another port.
* **The host name and the account name are for ever.** Other servers remember
  them. After the first run PB-X refuses to work under another name.
* Make a **local** message area (JAM) for each area you want to follow. PB-X
  refuses an echo, the email area and an area that a QWK network or newsgroup
  uses, so nothing can get from here into a network.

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

4. Restart pbxd.
5. A bbs-rs board only talks to servers its sysop has allowed. Ask them to run
   `bbsctl ap-allow <your host name>`. Lemmy servers usually let everybody in.

`pbxfedi status` shows whether they accepted ("following") or not yet ("asked").
Nobody answers? It is tried ten times in about four days, and asked again later.

| Key | Default | |
|---|---|---|
| `Enabled` | No | |
| `HostName` | the one in `[Web]` | can't change later |
| `Name` | the BBS name, only its letters and digits | the board's account is `Name@HostName`; can't change later |
| `Title` | the BBS name | what people see |
| `FirstPosts` | 10 | posts fetched when a follow is accepted (0 to 50) |
| `Follow` | | `<area> <name@host>`, one line each. `!name@host` is fine too |

Take a line out to stop following; the messages stay. Another area number: new
posts go there from then on. Restart pbxd after a change of the other settings.

## What comes in

* The author is `name@host`, cut at 35 characters. A post without a title gets the
  title of the one it answers, or its first words.
* HTML becomes plain text, pictures and links become addresses, and the last line
  is the address of the post.
* A post that is taken back there is deleted here too. Edits are not followed: the
  first version stays. Votes are thrown away.
* At most 200 messages a run; the rest comes with the next one.
* What you delete here doesn't come back.

## Safety

* Only what a followed area has signed is taken in. Everything else is refused.
  When their key changes, PB-X fetches the new one.
* PB-X only calls the servers in your `Follow` lines, only over https.
* The people who run the other server decide what is in their area. The author's
  name is what that server says it is.

## Files

In `DATA\FEDI`: `BOARD.KEY` (the board's secret key: **back it up and give it to
nobody**; without it nobody believes this board any more), `ACTOR.TXT` (the name it
has), `FOLLOWS.TXT`, `SEEN.TXT` (what was posted, so nothing comes twice), `IN` and
`OUT` (waiting), `PBXFEDI.LOG`. What other servers ask and what is refused is in
`LOGS\WEB.LOG`.

A busy community sends every vote. When WEB.LOG or their sysop says that this board
answers "Too Many Requests", raise the web server's requests a minute (docs/WEB.md).
