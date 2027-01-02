# Badges

The board can give its callers badges: for calling, writing messages, sending
and taking files, time online and years on the board.  It does so by itself.
When a caller earns one it is shown at the next menu, the way a node message is:

    You earned a badge: First Post
    Your first message.

Nothing happens until you switch it on: **pbxcfg, PB-X Settings, Login, Badges
callers earn**.  It counts from the next call.

| In PBX.INI, `[Badges]` | Default | |
|---|---|---|
| `Enabled` | No | callers earn badges |
| `ExcludeLevel` | 200 | the leaderboard leaves out users from this level on.  Empty: as `[TOPCALL] ExcludeLevel` of the add-on TOPCALL |
| `ExcludeNames` | | and these names or handles, with commas between them.  Empty: as `[TOPCALL] ExcludeNames` |
| `TellOthers` | No | the others who are on get a line too: "Night Owl earned the badge First Post" |
| `Badge` | 19 of them | one line for each badge, see below |

## The list

Pick "The list of badges" in the same place.  Each line is

    <what> <how many>;<name>;<text>

    calls 10;Regular;Ten calls.
    posts 100;Storyteller;A hundred messages.

| What | Counts |
|---|---|
| `calls` | calls, this one too |
| `posts` | messages written |
| `uploads`, `downloads` | files |
| `hours` | hours online |
| `years` | full years since the first call |

A name and a text can be changed at any time.  With another number it is
another badge: callers who have the old one don't keep it.

## What callers see

* Menu function **102** shows a caller's own badges and the next one of each kind.
  Put it on a menu key of your choice, without data.
* **102 `newest`**: the last five badges anybody earned (`newest 8`: eight), then
  the pause.  It is meant for the login, as an item that runs by itself (key `#1`).
  Nothing is shown while badges are off or nobody has one.
* **102 `leaders`**: the leaderboard, several lists on one screen: most badges, most
  played games, most messages, uploads and hours, and who has been with the board
  longest.  A list nobody is in is left out.  After a top ten of callers at login it
  makes a good second screen.  It works without badges too.
* The user list can have a column with the number of badges: `{badges}` in
  [USERLIST.INI](USERLIST.md).
* Who's online (add-on NODES 1.2) and last callers (add-on LASTCALL 1.5) can show
  the number behind the name, `Night Owl *5`: `[Names]` in BADGES.INI, below.  The
  built-in who's online (function 50) has `|&4` in prompt 539 for it.
* The web site shows them under "My account".  The newest badges of everybody are
  on the callers' page and on the [watch page](WEB.md#who-is-on-now-watch).
* The texts are prompts 834 to 842 ([PROMPTS.md](PROMPTS.md)).

A caller who has done a lot already gets one line for all of it ("You have 7 of
them already"), and nobody is told: that happens at the first call after you
switch badges on.  Guests get none.  Someone who logged on invisibly gets theirs
at the next normal call.

New badges can also be posted to Discord or Slack: [WEBHOOKS.md](WEBHOOKS.md).

## The look: BADGES.INI

A theme's `TXTFILES\BADGES.INI` has the look of these lists.  Without the file
they have PB-X's own, in English.  The colours, quotes and the way of writing a
field, `{name,28}`, are those of [USERLIST.INI](USERLIST.md), and so are `Head1`-`Head9`,
`Foot1`-`Foot9`, `Header`, `Footer`, `Pause` and `PauseScreen`.

| Section | Keys of its own |
|---|---|
| `[Newest]` | `Row`: one badge, `{name}` `{badge}` `{date}` `{count}`.  `Count`: how many |
| `[Leaders]` | `Lists`: which ones and their order, of `badges doors posts uploads downloads calls hours since`.  `Title`: the line over a list, `{title}`.  `Line`: one place, `{place}` `{name}` `{number}` `{date}`.  `Line.since`: another line for one list, here `since`.  `Rows`: places in each list.  `Columns`: lists side by side.  `Width`: columns on the screen for one of them, the same as Title and Line add up to |
| `[Titles]` | the names of the lists: `badges=Most badges`, `doors=` and so on |
| `[Names]` | `Mark=|14*`: colour and sign before the number of badges behind a name |

`[Newest40]` and `[Leaders40]` are for fewer than 80 columns, `[Newest132]` and
`[Leaders132]` for 132 and more.  `[Names]` is for every width; the number takes its
place from the width the name has, so the columns stay where they are.  Without
`Mark` no number is shown.

Callers who are hidden, deleted or a guest are in none of these lists, nor is the
sysop while "discrete" is on.  The leaderboard also leaves out the sysop, users who
are kept out of the top lists (pbxcfg, users), and those of `ExcludeLevel` and
`ExcludeNames`.

## For other programs

A PEX program or an add-on that runs function 102 with `counts` gets the file
`DATA\BADGECNT.<node>`: a line for each user with badges, `<number> <user name>`.
It is empty while badges are off.

Files: `DATA\USERX\<n>.INI` has a user's badges, `DATA\BADGES.TXT` the news.
