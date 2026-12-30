# Bringing a Mystic board into PB-X

`pbximport` reads the files of a Mystic BBS 1.12 (A49) board and writes PB-X's.
It never writes to Mystic's folder. So far it does the **users**.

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
* **The numbers stay.** Mystic's user 12 is user 12 in PB-X (record 11), so doors that
  know players by number still find them. Numbers missing in Mystic stay empty
  and no new caller gets them.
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
* **Last-read marks** (see below) and Mystic's login history.
* Users marked **deleted**.
* A **birth date in the future** is left empty.

It prints counts only: no addresses, birth dates or passwords. User names appear
only when two users share one.

**Handles.** "Allow alias" in pbxcfg must be on for callers to log in with their handle.

## For the message import

* A user's number (`PermIdx` in Mystic) is PB-X's record + 1. Import the users first.
* `LASTREAD.BBS` goes by record, and the `.JLR` files of JAM bases have marks by user. The
  user import touches neither, so start with clean ones: marks left by test
  users would go to whoever has their number now.
* Keep `pbxmail` stopped while old mail comes in, or callers with forwarding on get
  all of it by email.

Tests: ctest `import` (files) and `import_login` (a login in the real `pbx`). All users
in them are made up.
