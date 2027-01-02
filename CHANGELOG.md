# What is new in PB-X

The newest version is on top. How the numbers work: [docs/RELEASES.md](docs/RELEASES.md).

## 0.4.0 - not released yet

**Callers' screens**
- Menus can have HD pictures: a PNG beside a menu's ANSI screen is drawn over it for callers with SyncTERM, IcyTerm, BBSTerm,
  the web terminal and others that can show pictures. Items, light bar and prompt stay text. The message reader's heading and
  the "press Enter" prompt can have one too. Menu function 94 `hd` switches
  them on and off ([docs/HD-MENUS.md](docs/HD-MENUS.md)); without the files nothing changes
- Menus with a picture can have a light bar: Up, Down, Left, Right and Enter, and the hotkeys as before. A theme switches it on
  for a menu with a small file beside the picture ([docs/MENUKEYS.md](docs/MENUKEYS.md#a-light-bar)); without it nothing changes
- A theme can have short screens for narrow, low windows such as 40 x 25, `NAME.C40S.ANS`, beside the tall `NAME.C40.ANS`
  ([docs/THEMES.md](docs/THEMES.md#short-screens-for-40-x-25)); without them nothing changes
- The library of text files has lines for 132 columns too, `GFHI.C132` and `GFLO.C132`, beside `GFMAIN.C132`
- Callers earn badges for calls, messages, files, hours and years; a new one is shown like a node message,
  and menu function 102 lists them. Off until you switch it on ([docs/BADGES.md](docs/BADGES.md))
- Badges show in more places: the newest ones at login (menu function 102 `newest`), a leaderboard with most badges, most played
  games, messages, uploads, hours and longest with the board (102 `leaders`), a column in the user list (`{badges}`), and the number
  behind the name in who's online and last callers (add-ons NODES 1.2 and LASTCALL 1.5). A theme's `BADGES.INI` has their look
- The list of message groups can have a heading of the theme, `MG_HEAD`, and a group's own screen comes on an empty screen
- The AI chats (menu function 100) start on an empty screen, with a heading that stays in view while the chat scrolls.
  A theme can have its own, `AI_CLAUDE` ([docs/AI.md](docs/AI.md))
- SSH and rlogin callers get the screens for the size of their window, as telnet callers do, also when they change it while they are on
- The list of themes in the settings (menu function 69) has the order of PBX.INI `[Themes]`, as the one before the login,
  and its question says that Enter keeps the theme (new prompt 843)
- At a More prompt the right arrow shows the next screen, as Down and Page Down do. Before, it was taken for C, Continuous,
  and the rest of a new file scan ran past without a stop. Other arrow and function keys do nothing at prompts that want a letter
- `|PO` in a screen file turns the More prompt off for that screen, as in Mystic. It was read and ignored
- A moving "Press Enter" (`|AN`) is no longer drawn twice under a screen with lines that fill the whole width.
  Such screens have the same rows on every terminal now; some showed an empty row after each of those lines
- The "OO" at the end of a Zmodem upload no longer gets into the file's description
- Lists of groups start with the group that has everything, "All Message Bases" or "All File Bases"; the rest stay in order of name
- A prompt can have a smaller box for its answer, `|IW##`, so that the login's name and password don't wipe out a picture beside them.
  The answer can be as long as before ([docs/DISPLAY-CODES.md](docs/DISPLAY-CODES.md#a-smaller-box-for-an-answer))

- A library of sounds, menu function 104: categories, a description beside each name, Enter plays a sound in terminals that can
  (SyncTERM, Carrier, IcyTerm, the web terminal). One is downloaded as it is, tagged ones come in one ZIP ([docs/SOUNDS.md](docs/SOUNDS.md))
- A caller who logs off with tagged files or sounds is asked: download now, clear the list, or keep it for the next call
- Saved web sites (new add-on WEBSITES 1.0): callers read copies of web sites on your disk, made with HTTrack or wget, as pages of
  text, and follow the links in them with a light bar or numbers ([docs/ADDONS.md](docs/ADDONS.md#websites---saved-web-sites))
- Home Assistant screens (new add-on HAVIEW 1.0): callers look at what your Home Assistant says, such as 3D printers, climate and
  media players, and see a print preview or a camera as a Sixel picture ([docs/ADDONS.md](docs/ADDONS.md#haview---home-assistant-for-callers))
- New file scans can leave file areas out: **New files** = No in pbxcfg, for collections, CD-ROMs, backups and the like.
  The areas stay in the lists, and a caller can still scan one by its number or switch it on in FSCAN
- New files are the ones that came into the lists since then, whatever date they have: PB-X keeps the day each file was first
  listed beside the file's own date (`DATA\LISTED`, [docs/UPLOADS.md](docs/UPLOADS.md#two-dates-the-files-own-and-the-day-it-was-listed)).
  An old file you add shows as new; mass upload writes the file's own date in the list, today's only for a date in the
  future or before 1980. The new files announcer (NEWFANN 2.2) goes by that day too. New: `pbxpost listed`
- The new files announcer no longer leaves out files of a new area when it runs in the afternoon or evening: a file that was
  listed that day counted as 12 noon, and a run after that took it for one it had seen
- Downloads of files with spaces in the name or folder are counted; they were taken as not sent, and stayed tagged

**Mail and messages**
- Callers with a verified email address can get an email when somebody writes to them or answers them in the echomail areas: immediately,
  once a day, or not at all. They pick it with menu function 94 `echomail` or on the web site. Off until you switch it on
  ([docs/EMAIL.md](docs/EMAIL.md#email-to-callers-about-echomail))
- Where callers type their email address, at the sign-up, when they verify it and on the web site, they read which domain to whitelist
  so that the board's mail doesn't go to spam (new prompt 979)
- Message areas of other boards on the fediverse (bbs-rs) and Lemmy communities can be followed into a local area (docs/FEDIVERSE.md).
  A server that doesn't answer is asked again after 15 minutes, then less and less often
- Where the sysop allows it, callers can post and answer in those areas; the post comes from the board's account and names the caller's handle
- A bridge between a Lemmy community and a new echo of your own: linked boards read its posts and write in it
  ([docs/FEDIVERSE.md](docs/FEDIVERSE.md#a-bridge-to-echomail)). An echo that other boards have already is refused
- The board can have its own Bluesky account: new program `pbxsky`. It announces new files, badges, new games and texts at set times,
  logons and logoffs of callers who want that, each with its own switch, and posts what callers write with menu function 103 once the sysop approves it. Off until you switch it on
  ([docs/BLUESKY.md](docs/BLUESKY.md))
- Callers can read the newest posts of the board's Bluesky account: menu function 103 with data `read`
- The board can post on its own Facebook Page: new program `pbxface`, menu function 105. New files, badges, new games, the board's news and
  texts at set times, each with its own switch, and callers' posts once the sysop approves them. The sysop can read and answer comments
  and private messages on the board. Off until you switch it on ([docs/FACEBOOK.md](docs/FACEBOOK.md))
- The counter beside the line you write a post on has room for four digits; for Facebook it showed 150 instead of 1500 (prompt 850)
- Menu functions 103 and 105 without data tell the sysop when no posts are waiting. They opened the write screen then;
  a menu item with data `write` opens it for the sysop too
- Posts for Bluesky and Facebook, and answers to comments, are written in the full screen editor: lines wrap by themselves, Enter
  starts a new paragraph, and the characters left are in the place of the subject. The sysop rewords a waiting post instead of
  typing it anew. Callers without ANSI still type line by line
- Callers can be asked once, after their email address is verified, whether they want access to social media. A yes sets an access flag (S)
  for menus; without it nothing is posted by or about them. The sign-up says what verifying the address is good for. Off until you switch
  it on ([docs/EMAILVAL.md](docs/EMAILVAL.md#two-flags-verified-and-social-media))
- Callers' automatic signatures are left out of messages in areas that go to the fediverse: they can have a real name in them
- Authors from servers that have only numbers in their addresses, such as `2@forum.example`, have their name in new messages
- Posts for a followed area that can't be used for a while wait now. Before, they were thrown away
- What a caller writes while reading an area or its new messages comes up as the newest one before they leave it,
  and so does what came in meanwhile. Next, Quit and Next area all show it first; the older new ones stay new
- With the header lines on (V or K in the reader), a reply can quote them too: `@MSGID`, `@SEEN-BY`, `@PATH`, as plain text
- Color codes in messages, `|00` to `|31`, are shown as colors, in every area; pbxcfg has a Yes/No for each area ("Color codes").
  No other code in a message does anything, and replies and the stored text keep the codes as they are
- "On <date>, <name> said the following..." is the first line of the quote window now, and is added only when the caller picks it.
  The words are prompt 427 of each theme's language
- Taglines are picked from a list with a random one under the bar: Up and Down move, Enter takes it, Esc is none. Before,
  a theme without `TAGLINES.INI` had only one line with keys. It fits 40 columns too ([docs/MSGCENTER.md](docs/MSGCENTER.md))
- On 40 columns with 24 or 25 rows, the editor, its quote window, the message list, the reader and the mailbox stay on the screen:
  a theme's `.C40` screen made for more rows than the caller has is not used, PB-X draws its own

**For the sysop**
- pbxcfg's language editor shows a prompt as a caller sees it, with its pictures, on a black screen: V in the list, Alt-V while
  you edit it ([docs/PBXCFG.md](docs/PBXCFG.md#see-a-prompt-as-a-caller-does-v-in-the-language-editor))
- You decide what C does under a message from another node: page the sysop, nothing, or write to the board's Telegram group (pbxcfg,
  Options, Yelling). Telegram is a choice only with the add-on TGRELAY, now 1.2. C does nothing until you set it; before, it asked
  the sender for a chat, which menu function 53 still does ([docs/NODEMSG.md](docs/NODEMSG.md#what-c-does))
- The board's entry for the Synchronet BBS List goes out by itself once a month in the echo SYNCDATA, with the numbers of that day:
  `pbxpost bbslist`, settings in pbxcfg under Networks. It can't go out twice. Off until you switch it on ([docs/POST.md](docs/POST.md#the-synchronet-bbs-list))
  Its networks have the names people know, such as Zer0net for `zeronet`
- What is saved in pbxcfg counts at once: ports, nodes, web, FTP, mail, MQTT, MRC, programs, add-ons, limits.
  Callers stay on, and pbxd needs no restart. What still does: [docs/SETTINGS.md](docs/SETTINGS.md)
- PBX.INI is never left half written, and a port that can't be used leaves the old one open. pbxcfg takes telnet and rlogin ports above 32767
- A page on the web site that shows live who is on and what they do, `/watch`. Off until you switch it on
- Logons, new messages, files and badges can be posted to Discord, Slack or any web hook ([docs/WEBHOOKS.md](docs/WEBHOOKS.md))
- With MQTT on, pbxd no longer reads the file lists and sends everything to Home Assistant several times a second.
  It happened with a broker that keeps Home Assistant's "online" message, and kept the disk busy all the time
- Descriptions from a README are ten lines at most, start with a real title, and have no addresses or phone numbers.
  A text with the archive's name (`TOP40.DOC` in `TOP40.ZIP`) is used when there is nothing else
- Descriptions are read from ZIP files of before 1993 too (PKZIP 1: Shrink, Reduce and Implode)
- Nothing of a call goes into a user's record before the login is complete. Somebody who only typed the name and hung up changed
  the theme, the last call, the number of calls and the time used of that user, and was in the last callers under that name
- A `[MQTT Sub]` action no longer runs again and again for a message that the broker keeps
- `MASSUPLD.PY -c` finds descriptions that lost their beginning or their other lines in an import, and shows the whole text
  from the archive's `FILE_ID.DIZ`; `-c -w` puts it in ([docs/UPLOADS.md](docs/UPLOADS.md))
- A level that is blank or no number in PBX.INI counted as 0: then every caller could approve uploads, write in the wiki or get the
  matrix password. Now it counts as the usual level (100, 255, 25, 25), and pbxcfg no longer keeps such a value
- **New files** Yes/No for each file area, for many at once with Alt-W in pbxcfg's list or with `SYSTOOLS\NEWFILES.PY`. New file scans,
  Bluesky and the new files announcer all go by it ([docs/PBXCFG.md](docs/PBXCFG.md#new-files-yes-or-no))
- pbxcfg's text fields no longer cut off a setting that is longer in PBX.INI or FTN.INI than the field was made for
- The web file pages and scripts (`FileBase`) no longer show a file's date, size and counter from the list as part of its description.
  A script that changes a description keeps them in the list
- A file's description that starts with a number keeps it in the callers' lists: "10 games" was shown as a file of 10 bytes,
  "3.11 for Workgroups" lost its 3.11, and "Pack [1994] of games" everything up to the bracket
- The new files scan lists files with small letters in their name and files with long names; it left them out. It lists all new files
  of an area, not only the first 200, and no longer those dated after tomorrow, which were new in every scan (scripts too: `get_list`)
- In the new files scan each area with new files has a screen of its own, and a caller can go back to the area's earlier screens to
  tag a file there: P, Up, Left or PgUp at the prompt (new prompt 934). In all file lists a size from 10 MB up no longer runs into the date
- A file area's minimum age counts for callers on a terminal too: area lists, file lists, searches, new files, viewing, downloads, tagged
  files and scripts. Before, only the web site, FTP and file requests went by it. Without a birth date on record a caller is too young,
  and so is a sysop. Listing the current area, or an area named in a menu, looks at its level now as well
- After a door or any other outside program the caller is still known as verified. PB-X forgot the email address and its mark until the
  caller logged off: Social Media asked to verify again, Internet email was refused, and switching social media off erased the address
- A caller who left with two or more tagged files with short names could not log in again: PB-X crashed when it read the saved tags.
  The same happened after a door
- MQTT subscriptions: one with `+` in its topic can keep a file for each topic (`{topic}` in `File`), and messages can be 64 KB long.
  A value with `{value}` in it no longer stops `pbxd` ([docs/MQTT.md](docs/MQTT.md#subscriptions-mqtt-sub-1--mqtt-sub-8))
- The list of tagged files shows long file names in full, as far as the line has room for them, and not only their first 12 characters
- File lists on 40 columns keep room for a More prompt of two or three lines, as in the German and Spanish themes; the top line went out
  of sight. A long question for the letters to tag no longer leaves a piece of itself behind
- Q and Esc go back from the list of protocols, as the prompt says, and not only the minus key. In the settings (menu function 74)
  they leave the default protocol as it is. A protocol with the key Q keeps it
- Setting up two-factor login no longer says "scan the code below" where no QR code fits, such as 40 columns (new prompt 988), and
  on 80x25 the text above the code stays on the screen (prompt 484 is shorter; a theme with its own needs two lines at most)

**Add-ons**
- FSCAN 1.1: areas with "New files" = No are off until the caller switches them on; more than 1000 areas; fits 40 columns
- NEWFANN 2.1: leaves out areas with "New files" = No, and with `NotBefore` all files that came in before a day

## 0.3.0 - 2026-12-31

The first version with a release on GitHub. Before it every PB-X called itself 0.2.
This is what was added since 26 December 2026.

**Mail and messages**
- Internet email needs a confirmed email address, and shows the caller's handle, never the real name
- "You've got mail" while a caller sits at a menu; after reading a mail you are back in the list
- A second reply to the same Internet email is sent too
- ANSI pictures in messages stay in the reader's window and are quoted as text; long subjects are cut in the list
- New message scans go back to older messages; after the last message of an area you are asked whether to post one
- The scan for personal mail at login reads only what is new
- Much stronger check for duplicate messages in FidoNet mail
- Echo lists, pass-through for new echoes, and AreaFix and FileFix for your links

**Callers' screens**
- The welcome screen shows once before the name question, no longer twice with the stock theme
- No built-in notice before the mailbox any more: each sysop writes one, or none ([docs/MAILBOX.md](docs/MAILBOX.md))
- PB-X's own screens fit terminals with 40 columns, in every theme
- Message and file areas are numbered 1, 2, 3 in the lists; a number typed at a More prompt works
- The look of the user list is a file in the theme, `USERLIST.INI`
- Handles instead of real names in node messages, chat, the user list, the web site and Telegram posts
- The file group is asked before the file area
- MRC chat follows protocol 1.3.7, joins again by itself, and has mentions and a chat log

**For the sysop**
- `pbximport` brings the users and messages of a Mystic board into PB-X
- pbxcfg starts at once, picks groups from a list, and adds many areas to a group in one go
- Virus scan Yes/No on every file area; a flagged file is only deleted when you asked for that
- New areas from a FidoNet link can go into up to four groups, picked from a list
- A wiki on the web site: everybody reads, callers write, with the history of every page. Off until you turn it on
- The web terminal can be shown on other web sites that you list
- Deleting a network address leaves the message areas of the other networks alone
- Complete lists of all display codes, menu commands, display files, templates and prompts in the documents
- Mass upload: files copied into the file areas go into the lists (`MASSUPLD.PY`)
- File descriptions also come from a README or DESCRIPT.ION when there is no FILE_ID.DIZ, and from TAR (GZ, BZ2, XZ),
  7Z and LHA archives. The new program `pbxdiz` must be beside `pbx`
- `MASSUPLD.PY -u` looks for descriptions of the files that say "No description" and shows them; `-u -w` puts them in
- Area numbers are permanent; moving and sorting only changes the order
- Every program has its version number and the commit it was built from in its file properties

**Doors**
- JavaScript doors: working sockets in background scripts, `console.term_supports()` and `console.print()` as in Synchronet
- A theme can have its own door list
- Sound for web callers

**Fixed**
- Menu functions 1, 2 and 4 with only options, such as `/M=+`, stay in the menu
- Questionnaires: too high numbers for `ASK`, `MENUCMND` and answers no longer crash the node, and `DISPLAY` knows the colours `|00` to `|31`
- `SAVE OFF` works as well as `OFF SAVE` in the on/off menu functions
- `%M#`, and `@<CURMSGAREA#>@` and `@<CURFILEAREA#>@` in prompts and menu texts, show the number callers see in their list
- `^KD`, `^KE`, `@<LOWMSG>@` and `@<HIGHMSG>@` show the area's first and last message
- Messages that JavaScript doors save keep their line breaks; InterBBS last callers sent one long line that other boards couldn't read
- A missing file ends a program cleanly instead of crashing it, and no `.bsy` file stays behind
- pbxd needs far less of the processor when nothing happens

**Add-ons**
- New: DIALUP, VOTE, TIMEBANK. BBSLINK, DOORPARTY and QWKMENU were part of PB-X before
- DOORLIST 1.1: a door list for one theme; the title keeps the art's bright background
- WEATHER 1.2: no More prompt in the middle of the weather screens
- BBSLINK 1.1: connects quickly when IPv6 doesn't work
- LASTCALL 1.4: the newest caller is at the bottom
