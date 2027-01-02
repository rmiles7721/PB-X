# The board's own Bluesky account

PB-X can post on [Bluesky](https://bsky.app) under an account of the board:

* **Announcements** it makes by itself: new files, callers' badges, new games,
  callers' logons and logoffs, and texts of yours at set times. Each has its own switch, and all are off at first.
* **Posts people write on the board.** A caller's post waits until the sysop approves it.

Callers can read the account's newest posts on the board too (below). It doesn't read answers, follow anybody or like anything. Bluesky
asks that a program is marked as one, so the first run adds the label "bot" to the
account's profile; the rest of the profile stays as it is.

**Everything that goes out is public, for everybody on the internet.** Callers are
named by the handle, never by the real name. Messages and mail never go to Bluesky.

## Set it up

1. Make an account for the board at bsky.app, not your personal one.
2. Logged in there as the board: Settings, Privacy and security, App passwords,
   Add app password. Bluesky shows it once. It can post, but it can't take over the
   account, and you can delete it there at any time.
3. pbxcfg: PB-X Settings (Shift-F4), Networks, "Bluesky: the board's posts". Fill in
   the account (such as `myboard.bsky.social`) and the **app password**, never the
   account's own password. Set "Bluesky on" to Yes.
4. In the board's folder, `pbxsky check` logs in and posts nothing.
5. Switch on the announcements you want. `pbxsky preview` shows what they would be
   now; it posts nothing and keeps nothing. Until the first real run has noted what is
   there already, files, badges and games don't show.
6. Run it every few minutes, in PBX.INI:

        [Schedule]
        Every = 5 C:\PB\pbxsky.exe

7. For posts from the board, add an item with menu function 103 to a menu (below).

## Settings

PBX.INI, or pbxcfg as above:

    [Bluesky]
    Enabled     = Yes
    Handle      = myboard.bsky.social
    AppPassword = xxxx-xxxx-xxxx-xxxx
    NewFiles    = Yes
    Link        = https://bbs.example.com/
    LinkText    = Telnet to bbs.example.com, or call with your browser
    Say         = Fri 18:00 The board is up tonight. Come and play!

| Key | Default | |
|---|---|---|
| `Enabled` | No | |
| `Handle` | | the account's name |
| `AppPassword` | | see above |
| `AskFirst` | No | Yes: the announcements wait for the sysop's approval too |
| `ApproveLevel` | 255 | who may approve, and whose own posts don't wait. Blank, 0 or a slip counts as 255 |
| `NewFiles` | No | new files, one post a day with as many as fit |
| `AreaLevel` | a new user's level | only files of areas that this level can see. Areas that need flags are never shown |
| `SkipAreas` | `*crack*;*adult*;*xxx*` | more areas that are never shown, by name, with `*` and `?`; `;` between them. Areas with "New files" = No ([PBXCFG.md](PBXCFG.md#new-files-yes-or-no)) are never shown anyway |
| `Badges` | No | badges callers earned ([BADGES.md](BADGES.md)), one post a day |
| `NewDoors` | No | games that are new in the door list ([DOORLIST.md](DOORLIST.md)). Hidden ones and those a new user's level can't play are left out |
| `Time` | 18:00 | when those three go out |
| `Logon` `Logoff` | No | callers who log on or off, only those who want it (below) |
| `CallLevel` | 0 | ... from this level up |
| `CallGap` | 60 | ... one logon and one logoff of the same caller in so many minutes. 0 = all |
| `CallsPerDay` | 20 | ... at most so many of these posts a day |
| `Say` | | `<days> <hh:mm> <text>`, a line for each. Days: `Daily`, or `Mon,Wed,Fri` |
| `Link` | | a web address, shown as a card under each post |
| `LinkText` | | the second line of that card |
| `Title` | the BBS name | |
| `Language` | en | language of the posts |
| `Server` | `https://bsky.social` | only for an account on another server |

* What is there when you switch something on isn't new and isn't announced. The same
  goes for new files when `NewFiles` hasn't run for more than 8 days.
* A file is known by its name. One that moves to another area isn't new.
* When the board was off at the time of a `Say` line, its text still goes out up to
  three hours later, then not any more.

## Logons and logoffs

    Night Owl logged on to Example BBS

Callers can be asked first whether they want social media at all: `[Login] AskSocial`
([EMAILVAL.md](EMAILVAL.md#two-flags-verified-and-social-media)). Then only who said yes is named in a
post or can write one.

With `Logon` or `Logoff` on, the board posts this **only of callers who switched it on
for themselves**, because it tells everybody when they are online. Callers do that with
menu function 94, data `bluesky` ([CALLERSET.md](CALLERSET.md)), or on their account
page on the web. `[Callers] Bluesky = On` makes On the start for everybody who never
chose (pbxcfg: Login, matrix, callers' settings).

* Invisible callers, guests, callers without a handle, and who never got past the
  password are never posted about.
* Everybody who came or went since the last run is in one post. Somebody whose line
  dropped and who calls again within the hour isn't posted twice.
* A logon older than half an hour isn't news and is left out. So is such a post that
  couldn't be sent, or wasn't approved, within an hour.
* Bluesky's rules forbid posting the same thing again and again. Keep the numbers low;
  on a busy board leave `Logoff` off.

## Menu function 103

| Data | |
|---|---|
| empty | the sysop looks at the posts that wait, or is told that there are none; everybody else writes one |
| `write` | writes one, the sysop too |
| `read` | the account's newest posts, for everybody who may use the item |
| `check` | only says how many wait for you. For an automatic item in the sysop's menu |

The sysop gets each post with Approve, Delete, Edit, Next, Previous and Quit. The post
goes out with the next run of `pbxsky`.

A post is written in the full screen editor: lines wrap by themselves, and only Enter ends a paragraph in what goes out.
The characters left are in the place of the subject, the field `str2` of the theme's MSG_EDITOR.INI. Edit opens the waiting
post in it. Callers without ANSI type line by line.

A caller sees how many characters are left (Bluesky takes 300) and is told that the
post is public. It is signed with the handle and the board's name. Three posts of one
caller can wait; guests can't write. Give the item a level to say who may use it.

### Reading the account's posts

`103 read` shows the 20 newest posts on the account, newest first, with date and time.
Posts made or deleted at bsky.app count too; answers to other people are left out.

* `pbxsky` fetches them with every run, so callers never wait for Bluesky, and a change
  is seen after the next run. When Bluesky can't be reached, callers see the last known
  posts; after an hour the screen says from when they are.
* Emoji are left out and shortened web addresses are written in full. A picture is
  `[Picture]`, with its description if it has one.
* A theme can have a heading, `SKY_FEED.ANS` (`SKY_FEED.C40.ANS` for 40 columns). End it
  with a new line. Without it the prompt 871 is shown.

## When something goes wrong

* `pbxsky status` says what waits. `DATA\SOCIAL\PBXSKY.LOG` says what happened. The app
  password is never in it.
* **No answer from Bluesky:** the post stays and goes out with a later run, under the
  same number, so it can't appear twice. An announcement that couldn't go out for three
  days is thrown away.
* **Wrong name or app password:** PB-X tries once and then waits six hours, or until you
  change the account or the app password.
* At most five posts go out in one run.
* **A file can't be written** (a full disk): the announcement isn't noted as made and comes again
  with the next run.

To take a post back, delete it at bsky.app. PB-X doesn't post it again.

## The board's own name as the account's name

The account can be called `bbs.example.com` in place of `myboard.bsky.social`. PB-X's
web server ([WEB.md](WEB.md)) must be reachable under that name at `https://` on port
443, with a real certificate, and `pbxsky` must have posted once. Then, at bsky.app:
Settings, Account, Handle, "I have my own domain", the name, "No DNS panel", and
Verify. PB-X answers Bluesky's question by itself; you make no file. Afterwards put the
new name in `Handle`.

## Files

All in `DATA\SOCIAL`. Keep the folder in your backup.

| | |
|---|---|
| `Q\*.POST` | posts that wait |
| `SENT.TXT` | what went out: date, kind, who, address |
| `FEED.TXT` | the account's newest posts, for `103 read` |
| `PBXSKY.LOG` | what happened |
| `Q\*.CALL` `CALLS.TXT` | logons and logoffs for the next run, and who was in a post lately |
| `FILES.TXT` `DOORS.TXT` `BADGES.POS` | what is known. Without one of them, what is there then counts as known |
| `SAID.TXT` `DAILY.TXT` | what was done today. Without them, a text of today can go out again |
| `DID.TXT` `BOT.TXT` `REFUSED.TXT` | the account's number, "the label is set", and a login that was refused |
