# Web server

pbxd serves the board's web site: a front page with the web terminal in it
(callers use the whole BBS and its doors in a browser), games, pictures of
screens and banners of other boards; files, messages, links and tutorials; and
a web login with a page where callers see and change their account.  Off by
default.

pbxd owns the ports.  It does https, the allow and deny lists, bans and limits,
and the web terminal's callers (a node sees their real address).  `pbxweb`
makes the pages; pbxd starts it, and starts it again if it ends.

## Set it up

1. Copy the folder `web` of the source (or the package) to `WEB` in the system
   folder: `WEB\PAGES`, `WEB\WWW`, `WEB\SCREENS`, `WEB\PBXPNG.INI`.
2. pbxcfg: PB-X Settings (Shift-F4), "Web server": on, and the host name.
3. The certificate: `docs/SECURE.md`.  With `[Certificate] Domain` filled in,
   pbxd gets it from Let's Encrypt itself; the web server's port 80 answers the
   check, so leave `HttpPort` at 0.
4. Router and firewall: ports 80 and 443 to this computer.

To try it first: `Port = 8088`, `TLSPort = 0`, no host name, and open
`http://localhost:8088` on the same computer.

## PBX.INI [Web]

| Key | Default | |
|---|---|---|
| `Enabled` | No | |
| `HostName` | | the name people type. Other names are sent there. Empty = any |
| `Port`, `TLSPort` | 80, 443 | 0 = off |
| `RedirectToTLS` | Yes | http callers are sent to https once there is a certificate |
| `HSTS` | Yes | browsers remember to use https only |
| `ExtraOrigins` | | other names of this site, or sites whose pages may open the terminal |
| `FrameSites` | | sites that may show the terminal and the watch page inside their own pages, such as `example.com www.example.com` (see below) |
| `Title` | the BBS name | |
| `TelnetAddress` | | shown under the terminal |
| `FrontPage` | Home | `Terminal`: visitors who aren't logged in get the terminal first |
| `PublicLists` | Yes | everybody sees who's online, last callers and tops. No = only after logging in |
| `Messages`, `Posting`, `Files` | Yes | |
| `Uploads`, `UploadLevel` | Yes, 0 | uploading, from this level |
| `UploadArea` | 0 | the file area uploads go to; 0 = the upload folder of pbxcfg |
| `MaxUploadMB` | 50 | |
| `SignUp` | No | new callers can make an account on the web site |
| `SignUpsPerDay` | 3 | accounts a day from one address; 0 = no limit |
| `Wiki` | No | the wiki at `/wiki/`: everybody can read it |
| `WikiLevel` | 25 | level needed to write in it. 0 = every caller; blank or no number = 25 |
| `WikiChangesPerHour` | 30 | changes one caller can save in an hour; 0 = no limit. The sysop has none |
| `Watch` | No | the page `/watch`: who is on now, for everybody (see below) |
| `LoginLevel` | 0 | level needed for the web login |
| `LoginNeedsTLS` | Yes | no passwords over plain http (except on this computer) |
| `SessionMinutes` | 60 | logged out after so long without a click |
| `Root`, `Pages` | `WEB\WWW`, `WEB\PAGES` | |
| `MaxSessions`, `SessionsPerAddress` | 20, 3 | web terminals at once |
| `ConnectsPerMinute` | 10 | terminals started from one address |
| `IdleMinutes` | 30 | a terminal without traffic is hung up |
| `RequestsPerMinute` | 600 | pages and files for one address |
| `FailedLogins`, `WindowMinutes`, `BanMinutes` | 5, 30, 60 | so many terminals that never logged in, or wrong web logins, within the window: banned. FailedLogins 0 = never |
| `BanConnectFloods` | Yes | ban who goes over ConnectsPerMinute |
| `AddToDenyList` | No | a ban also goes in DENYLIST.TXT (every service, until taken out) |
| `BansFile` | `DATA\WEBBANS.TXT` | take a line out to end a ban |
| `NodeAddressFolder` | | a folder where `node<N>.txt` has a web caller's address while they are on |
| `LogFile` | `LOGS\WEB.LOG` | logins, posts, downloads. The connections are in PBXD.LOG |
| `TLSFailRepeatMinutes` | 10 | failed https handshakes are logged once per address in this time |
| `Capture`, `CaptureFolder` | No, `LOGS\WEBCAP` | record web terminals byte for byte, for finding faults. Keys only after the login |

ALLOWLIST.TXT, DENYLIST.TXT and the country lists count here as everywhere
(docs/ACCESS.md).  MQTT: "Web Terminal", "Web Callers" and "Web Certificate
Days Left" include it.

## The web login

The BBS name (or alias) and password, and the authenticator code when the
caller has one (docs/2FA.md).  Wrong passwords count for `[Login] LockAfter`.
Guests, locked and local-only accounts can't log in.  Areas follow the level,
flags and age set in pbxcfg; private messages are shown only to the people they
are from and to.  Signatures (function 94) go under messages here too.
Downloads count for the daily limit and need an upload when the level says so.

"My account" shows a caller's own numbers (calls, time, level, messages, files,
daily limit) and changes the password, email address, city, signature and the
settings of function 94.  A new password or address needs the old password.  A
new address must be confirmed on the BBS again (function 84); a new password
ends the web logins in other browsers.

Invisible callers are never on the pages or in the pictures.

Callers are shown by their handle: who's online, last callers, tops, the uploader
of a file, the sysop at the foot of the page. One without a handle is "A caller";
the real name is only on the caller's own account page. Messages show the names
they were written under, which each message area's own setting decides.

## Uploading

"Upload a file" on the page Files.  The same rules as on the BBS (docs/UPLOADS.md):
safe names, no file twice, ClamAV and then the scanner command of pbxcfg, a bad
file goes where pbxcfg says, the description from inside the archive when the caller
types none, tags, the uploader's name.  It counts as an upload of the caller.  A
file is written to `WEB\TMP` while it comes in and moved when it is accepted.

## Signing up

With `SignUp = Yes` there is a page "Sign up".  It asks what pbxcfg's new user
settings ask (alias, state, country, phone, birth date, sex; the email address
with `[NewUsers] AskEmail`), and the theme.  Names are checked as at the login:
TRASHCAN.CTL, two words when one isn't allowed, no name or alias twice.  The
account gets the new user level, flags and log level, and the caller is logged in.
With a new user level of 0 the board is private and nobody can sign up.

Against programs: a small sum that works once, a field people don't see, nothing
accepted within 3 seconds, and `SignUpsPerDay`.  The screens and the questionnaire
of new callers (NEWUSER, NEWUSER1, NEWUSER2) are not shown on the web.

## The wiki

With `Wiki = Yes` the site has a wiki at `/wiki/`: pages the callers write
together.  Everybody can read it, also without logging in.  Callers from
`WikiLevel` can write new pages and change all others.  Set the level to the one
callers get when their email address is verified (docs/EMAILVAL.md), so a new
account can't fill the wiki with advertising.  Changed settings
count at once.

Pages are written in Markdown: headings, lists, tables, quotes, code.
`[[Door games]]` links to the page "Door games", `[[Door games|other words]]`
shows other words, `[[Door games#LORD]]` goes to a heading.  A link to a page
nobody has written is red, and starts it.  "How to write a page" under the text
box has it all.  A page called Home is the wiki's front page.

Every version is kept.  "History" shows them, compares any two and brings an old
one back, which makes a new version of it.  When two callers change a page at the
same time, the second one sees what the first one changed and keeps their own
text.  Recent changes, All pages, Wanted (linked to, not written), Orphans
(nothing links to them) and the search are at the top.

The sysop (level 255 or the sysop's name) also has, under "Sysop" at the foot of a page:

| | |
|---|---|
| Lock | only the sysop can change the page |
| Delete, Restore | the page and its history are gone for everybody else until it is restored ("Deleted") |
| Erase for good | after Delete: the file goes, with every version |
| Change address | the old address keeps working |
| Hide, in History | one version with something that must not be read. Bring an older one back first |

Changes show the caller's handle, never the real name.  `WEB.LOG` has who saved
or changed what, with the address.  HTML in a page is shown as text; links go only to
web pages, mail, telnet, ssh, ftp, gopher, gemini and irc addresses, and tell search
engines not to count them; pictures come only from this site (`![Callers](/pictures/lastcallers.png)`).

A page can have 60000 bytes.  Each is one file in the data folder, `WIKI\DOOR-GAMES.WIK`,
which holds all its versions as plain text and only grows; copy the folder to
back it up.  Don't edit the files while pbxweb runs.

The pages are `wiki.html`, `wikiedit.html`, `wikihistory.html`, `wikidiff.html`,
`wikilist.html` and `wikibar.html`.  A `layout.html` or `TEXTS.INI` of your own
needs the new lines for the wiki from the ones in the package.

## The front page, links and tutorials

`WEB\PAGES\HOME.INI` has the games (`[Games]`) and the other boards
(`[Banners]`), `WEB\PAGES\LINKS.INI` the page "Links & tutorials", with a
`[Heading]` for every list:

    Name = address | text | picture

Text and picture may be left out.  Pictures are files in `WEB\WWW\BANNERS`; a
banner without one shows its name.  A game without an address goes to the
terminal.  Both are read for every visitor, so a change shows at once.  Under
the links come the news feeds with "On the web pages" (docs/RSS.md).

The terminal is `term.html`, on the front page and full screen on `/terminal`.
While a call is on, links open in a new tab, and the browser asks before the
page is left: leaving it hangs up.

## The terminal on another web site

No page of the board can be shown inside another site, so nobody can trick a
caller who is logged in.  `FrameSites` makes one exception: the sites in it may
show `/terminal` and `/watch`, and only those pages, in an iframe.  Write names with spaces
between them; `www.example.com` and `example.com` are two names.  A name counts
for https; for an http site write `http://` in front.  A change counts
at once.  In the page of the other site:

    <iframe src="https://bbs.example.com/terminal" title="BBS terminal"
      allow="autoplay; fullscreen; clipboard-read; clipboard-write"
      style="width:100%;height:600px;border:0"></iframe>

The font follows the size of the frame: 648 x 440 pixels gives 16 pixel letters,
808 x 540 gives 20, 976 x 640 gives 24.  Touch screens need 54 more for the key
bar.  Phones get 40 columns.

## Who is on now: /watch

With `Watch = Yes` everybody can open `/watch`: who is on and what they do, calls
today, the newest [badges](BADGES.md) and the last callers.  It looks like an old
text screen and brings itself up to date every ten seconds.  The menu of the site
gets a link to it.  In pbxcfg: PB-X Settings, Web server, Site, "Watch page".

It shows handles, never real names; the city only in the list of last callers.
Callers who logged on invisibly aren't on it.  With `PublicLists = No` it shows
only the numbers.  The sites under `FrameSites` may show it in their own page:

    <iframe src="https://bbs.example.com/watch" title="Who is on the BBS"
      style="width:100%;height:520px;border:0"></iframe>

`watch.html` is the page, `watchnow.html` the part that changes, and `watch.js`
in `WEB\WWW` asks for it.

## Changing the pages

`WEB\PAGES` has a file for every page, `layout.html` around all of them, and
`TEXTS.INI` with every sentence the server itself says.  `news.html` is your
own text on the front page.  Colours: `WEB\WWW\style.css`.  Everything you put
in `WEB\WWW` can be fetched by everybody.  Fields:

    {{name}}                  a value
    {{#callers}} .. {{/callers}}   once for every caller; or when a value isn't empty
    {{^callers}} .. {{/callers}}   when there are none
    {{>news}}                 another page file

## Pictures of screens: pbxpng

    pbxpng screen.ans picture.png [-w80] [-r25] [-x2] [-ice] [-nocodes]
    pbxpng              every picture in WEB\PBXPNG.INI
    pbxpng lastcallers  one of them

Pictures go to `WEB\WWW\PICTURES`; the front page shows every PNG there.
PBXPNG.INI has the kinds (any ANSI screen, last callers, who's online, most
played doors, tops) and how the lines look.  To keep them fresh, make a Command
event in pbxcfg (Events), or in PBX.INI:

    [Schedule]
    Every = 10 C:\PB\pbxpng.exe

Most played doors come from the DOORSTAT add-on's DATA\DOORSTAT.CSV.

## From others

The wiki follows the one of ANetBBS (anetonline, MIT) and reads Markdown with
MD4C (Martin Mitas, MIT).  xterm.js and its image addon (MIT), zmodem.js (Apache 2.0), the IBM VGA font of
The Ultimate Oldschool PC Font Pack by VileR (CC BY-SA 4.0).  Their licenses
are in `WEB\WWW\term\licenses`.
