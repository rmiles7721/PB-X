# News feeds (RSS)

`pbxrss` fetches news feeds (RSS 2.0, RSS 1.0 and Atom).  Callers read them with
menu function 99, visitors under "Links & tutorials" on the web pages, and a
feed can post its new items in a message area.

## Set it up

1. pbxcfg: PB-X Settings (Shift-F4), Networks, "News feeds (RSS)".  Or PBX.INI:

        [RSS Feed 1]
        Name = BBC World
        Url  = https://feeds.bbci.co.uk/news/world/rss.xml

2. `pbxrss test` shows what is in the feeds and keeps nothing.
3. Fetch them regularly, with an event or in PBX.INI:

        [Schedule]
        Every = 30 C:\PB\pbxrss.exe

4. A menu item with function 99.

| Key | Default | |
|---|---|---|
| `Enabled` | Yes | |
| `Name` | | what callers see |
| `Url` | | the address; more than one, with spaces between: the first that works |
| `Keep` | 50 | items kept (at most 500) |
| `Level` | 0 | callers below it don't see the feed |
| `Web` | Yes | also on the web pages |
| `Area` | 0 | post new items in this message area (20 at most each time; the first time only the newest). Use a local area: in an echo they go out to the network |
| `StripTitle` | | words taken out of the titles, with `\|` between them |

Feeds are numbered 1 to 30.  `pbxrss 3` fetches only feed 3.  Items are kept in
`DATA\RSS\FEED<n>.TXT` (UTF-8), the log is `DATA\RSS\PBXRSS.LOG`.  When a feed
can't be reached the old items stay.

## Menu function 99

| Data | |
|---|---|
| (empty) | the list of feeds, then a feed's items, then the item |
| `3` | feed 3 at once |
| `BBC World` | the feed with this name |

A `*` marks what is new since the caller read that feed last.  Callers who
switched the lightbar reader off (function 94) get numbered lists.

Prompts 767 to 777.  A theme can have its own screens; `|!1` and `|!2` mark the
first and last line of the list or text (the colour at `|!1` is the text's), `|!3`
the bottom line:

| Screen | |
|---|---|
| `RSSFEEDS` | `\|&1` how many feeds |
| `RSSITEMS` | `\|&1` feed, `\|&2` how many items, `\|&3` when they were fetched |
| `RSSITEMS2`, `RSSREAD2` | the same, only for feed 2 (any feed number); looked for first |
| `RSSREAD` | `\|&1` title, `\|&2` feed, `\|&3` date, `\|&4` number, `\|&5` of |

Without `|!3` in a screen the key help (prompts 773 and 775) comes on the last
line of the caller's window.  Without a screen the header prompts (767, 770, 774)
may have more lines: the list or text starts below them.

How dates look, for every feed (pbxcfg: News feeds, S):

    [News Reader]
    ShortDate = %e %b                 ; in the lists:  4 Dec
    LongDate  = %d %b %Y %H:%M        ; 4 Dec 2026 12:07

`%d` day, `%e` day in two places, `%D` 04, `%b` the theme's month name, `%m` 12, `%y` 26,
`%Y` 2026, `%a` the theme's day name, `%H:%M` 24 hours, `%I:%M %p` 12 hours.
