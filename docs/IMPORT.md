# Bringing a Mystic board into PB-X

`pbximport` reads the files of a Mystic BBS 1.12 (A49) board and writes PB-X's.
It never writes to Mystic's folder. It does the **users** first and then the
**messages** ([below](#messages)).

    pbximport -DC:\PB users C:\mystic -n          say what it would do
    pbximport -DC:\PB users C:\mystic             do it
    pbximport -DC:\PB users C:\mystic --replace   ... also when PB-X has users already

Stop pbxd first: it refuses while somebody is online in PB-X. When pbxd was killed
with a caller on, that caller still shows as online; add `--offline` then (only with
pbxd stopped).

It needs `data\users.dat` from Mystic, and uses `data\autosig.dat`, `data\2fa\` and
`emailgw\forward.json` when they are there. A copy of those files in the same
folders does as well as the real Mystic folder.

## The PB-X user files are made anew

The import doesn't add to the users PB-X has, it replaces them. It goes ahead by
itself when there are no user files yet, no users, or only the sysop (the name in pbxcfg). With other
users it stops and asks for `--replace`.

* **The sysop** made when PB-X was set up gives way to Mystic's user 1, with that
  one's password. pbxcfg's sysop name must be a name or handle in Mystic; there
  is a note when it isn't.
* **The numbers stay.** Mystic's user 12 is user 12 in PB-X (record 11). Numbers missing in Mystic stay empty
  and no new caller gets them.
* **Doors that know players by number** can still take them for somebody else. The
  number Mystic writes in drop files is the user's place in `users.dat` (1, 2, 3
  ...), not this permanent number, which is what PB-X writes. The two differ for
  everybody after the first number missing in Mystic. Check such a door before its
  players use it: its player file may need the new numbers. Doors that go by name or
  handle aren't affected by this.
* **A backup comes first**: `DATA\USERBAK\<date>` gets the four user files, `USERX` and
  `FORWARD.TXT`. To go back, stop pbxd and copy the four files and `USERX` to
  `DATA`, and `FORWARD.TXT` to `DATA\MAIL`.
* **Run it again** as often as needed, with a newer `users.dat`: everything comes from
  Mystic again, passwords too. What a caller did in PB-X in between (calls,
  a new password) is gone. Settings only PB-X has stay with a user who has the
  same name and number.
* When something in `users.dat` isn't right (a number or name twice, a file of the
  wrong size) it says so and changes nothing.

## Passwords

Mystic doesn't keep the password itself but a scrambled form (PBKDF2, SHA-512).
It can't be turned back, but PB-X can check a typed password against it. So:

* Callers log in with the password they have. **At the first login on the BBS** PB-X
  keeps it in its own form and Mystic's is wiped.
* Until then upper and lower case count, as in Mystic. (PB-X also tries it in
  upper case, which Mystic's oldest passwords are.) After it they don't.
* Mystic uses the first 25 characters. The login takes 25, so long ones work.
  New passwords made in PB-X are 15 at most, as before.
* The web, FTP and mail servers take Mystic's form too; they don't change it.
* A password Mystic kept readable is encrypted during the import.
* A user without a password is locked until the sysop gives them one.

## What comes over

| | |
|---|---|
| Who | real name, handle, address, city, zip, country, phones, birth date, sex, note, email address |
| Access | level, expiry date and level, locked, "never delete", "ignore ratio" |
| Checked email | "verified" in PB-X, with the flag from `PBX.INI [Login] VerifiedFlag` |
| Statistics | calls, messages, downloads and uploads with their KB, first and last call, time bank |
| Settings | date format, hot keys, full-screen editor and chat, lightbar lists, quote window, taglines, QWKE, protocol |
| Signature | up to `PBX.INI [Callers] SignatureLines` lines |
| Mail forwarding | on, when it was on and there is an address (`DATA\MAIL\FORWARD.TXT`) |
| Two-factor | the key, so the caller's app goes on working. Two-factor must be on in pbxcfg ([2FA.md](2FA.md)) |
| Theme | by name, see below |

**Themes.** Built in: shadowscope = NOSIGNAL, psychodelicioux = PSYCHO, scopemoon =
MOON, oz = OZ, deutsch = DEUTSCH, spanish = SPANISH, default = ENGLISH. Others:
`--theme mystic-name=PBXNAME`, as often as needed. A theme PB-X doesn't have
becomes the default one, with a note.

## What doesn't

* **Access flags**: the letters mean other things in PB-X. It says how many users
  have some.
* The answers to Mystic's **optional questions**.
* Mystic's login history. (Last-read marks come with the messages.)
* Users marked **deleted**.
* A **birth date in the future** is left empty.

It prints counts only: no addresses, birth dates or passwords. User names appear
only when two users share one.

**Handles.** "Allow alias" in pbxcfg must be on for callers to log in with their handle.

# Messages

    pbximport -DC:\PB messages C:\mystic --make-areas -n     say what it would do
    pbximport -DC:\PB messages C:\mystic --make-areas        do it
    pbximport -DC:\PB messages C:\mystic --make-areas --replace    ... again, with newer ones

Import the **users first**: mail and last-read marks go by them. Stop pbxd and
every other PB-X program (pbxmail, pbxtoss), and on moving day Mystic too. It needs
`data\mbases.dat`, `data\users.dat`, `mystic.dat` and the message files (`msgs`); a copy
of these does as well.

Both boards keep messages in JAM files. Each area is written anew for PB-X. All
new files are complete and read back before the first old one moves, so
when something isn't right nothing is changed.

## Which area is which

By **echo tag**, never by number. The callers' mail goes to `PBX.INI [Email] MailArea`,
netmail to `FTN.INI NetmailArea`, Mystic's DUPES to `DupeArea`, areas without a tag to the one
with the same **name**. `--area "mystic=pbx"` says it by hand (tag, file or name = tag or name).

* **`--make-areas`** makes the areas PB-X doesn't have as they are in Mystic: name, tag,
  levels, limits, origin line, real names or handles, and a group for each network (local
  ones: Local Bases). Of an access string the level counts: `s25(g1|g3)` is 25 (Mystic's `g`
  only asks which group the caller is looking at). One that says more than that, such as one
  user or a "not", gets a note with the level it has now; 255 when there is none.
  Without it those areas are listed as NOT brought over.
* **Our address** in an area is looked up in PB-X's address list. When it isn't there
  yet there is a note: bring the network settings over ([FTN.md](FTN.md)), then run the import again
  before anybody posts. Links and `AREAS.BBS` are not made here.
* **Limits** (*Kill after*, *Max*) that are stricter in PB-X are set to Mystic's, or the next
  `pbxmaint` would clean away what has just come over.
* PB-X areas that Mystic doesn't have are listed and not touched.

## What happens to a message

* The text and the control lines (MSGID, REPLY, SEEN-BY ...) stay as they are, and so
  do its **number**, dates and reply links.
* **Every message is marked as sent.** Neither `pbxtoss scan` nor pbxmail sends one of them. The
  pointers of news, QWK networks and mail forwarding for these areas start
  anew, which means "nothing old", and waiting email of the old area is put away.
* The **dupe list** gets the echomail and netmail of the last `DupeDays` days, so a hub that sends old
  mail again is recognised. Older echomail is recognised by its MSGID in the area.
* **Private mail** and netmail to a caller go to the real name, because PB-X's mail
  works by that; Mystic has the handle there. In public areas names stay as they are.
  The writer's handle becomes the real name only in a mail area that is set to real names.
* All of the mail and netmail is private. Echomail isn't, also when a sender marked it so.
* **Last-read marks** come over for every user.
* Deleted messages stay behind. A message dated in the future gets the day it
  came. Subjects are cut at 65 characters, names at 35. Files attached to messages don't come over.

It prints a line for each area with the counts, and never a word out of a message.

## Again, and back

`--replace` is needed when these areas have messages. All of them come from Mystic again;
**what was written in PB-X in between goes into the backup, not into the new area**.

The backup is `DATA\MSGBAK\<date>`: the old message files (`<area>.JHR` ...), the
list of areas, and `AREAS.TXT`, which says where each was. To go back, stop
pbxd and put them there again. Backups of earlier imports are as big as the messages; delete them
when all is well.

Tests: ctest `import` (users), `import_login` (a login in the real `pbx`) and `import_msgs`. All
people and messages in them are made up.
