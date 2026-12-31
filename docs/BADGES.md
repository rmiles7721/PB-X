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
  Put it on a menu key of your choice; it takes no data.
* The web site shows them under "My account".  The newest badges of everybody are
  on the callers' page and on the [watch page](WEB.md#who-is-on-now-watch).
* The texts are prompts 834 to 842 ([PROMPTS.md](PROMPTS.md)).

A caller who has done a lot already gets one line for all of it ("You have 7 of
them already"), and nobody is told: that happens at the first call after you
switch badges on.  Guests get none.  Someone who logged on invisibly gets theirs
at the next normal call.

New badges can also be posted to Discord or Slack: [WEBHOOKS.md](WEBHOOKS.md).

Files: `DATA\USERX\<n>.INI` has a user's badges, `DATA\BADGES.TXT` the news.
