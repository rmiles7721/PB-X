# rlogin callers straight to a game

An rlogin caller (a BBS link, a door server, the door tester) gets no
screens before the login: no pre-login PEX, LOGINHDR or INTRO.  After the
login (the account named by rlogin, as before):

* **With a door code** - the rlogin terminal field is `xtrn=CODE`
  (Synchronet / DoorParty style; anything after `/` is the speed) - PB-X
  runs that door and ends the call when it returns.  No welcome screens, no
  mail check, no menus.  A code that isn't set up ends the call (logged).
* **With no code** the logon screens (WELCOME, SEC<level>, mail check, NEWS,
  BIRTHDAY) are skipped and the caller starts in `[RLogin] Menu` (empty:
  TOP, which runs the normal login sequence menus).

## PBX.INI

```
[RLogin]
Menu = MAIN

[RLogin Door 1]
Code     = LORD
Function = 7
Data     = *J C:\BBS\doors\lord\start.bat *#
```

Up to 20 doors (`[RLogin Door 1]` .. `[RLogin Door 20]`).  Function and
Data are a menu item's: 7 (run a program) with the door command line as in
the door menus, 81 (JavaScript module), 82 (Message center) ...  The code is
matched without regard to case.

pbxcfg: Shift-F7, PB-X Settings, "RLogin doors".
