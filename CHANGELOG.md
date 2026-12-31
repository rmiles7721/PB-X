# What is new in PB-X

The newest version is on top. How the numbers work: [docs/RELEASES.md](docs/RELEASES.md).

## 0.3.0 - not released yet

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
- The web terminal can be shown on other web sites that you list
- Deleting a network address leaves the message areas of the other networks alone
- Complete lists of all display codes, menu commands, display files, templates and prompts in the documents
- Mass upload: files copied into the file areas go into the lists (`MASSUPLD.PY`)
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
- A missing file ends a program cleanly instead of crashing it, and no `.bsy` file stays behind
- pbxd needs far less of the processor when nothing happens

**Add-ons**
- New: DIALUP, VOTE, TIMEBANK. BBSLINK, DOORPARTY and QWKMENU were part of PB-X before
- DOORLIST 1.1: a door list for one theme; the title keeps the art's bright background
- WEATHER 1.2: no More prompt in the middle of the weather screens
- BBSLINK 1.1: connects quickly when IPv6 doesn't work
- LASTCALL 1.4: the newest caller is at the bottom
