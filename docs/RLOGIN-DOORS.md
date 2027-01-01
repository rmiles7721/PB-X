# rlogin callers straight to a door, program or menu

An rlogin caller (a BBS link, a door server, the door tester) gets no
screens before the login: no pre-login PEX, LOGINHDR or INTRO.  After the
login (the account named by rlogin, as before) the rlogin terminal field
decides what happens.  Nothing is set up in PB-X for it (sysop 2026-12-23):

| Terminal field | |
|---|---|
| `xtrn=<MENU>_<KEY>` (e.g. `xtrn=doors_l`) | every item with that hotkey in that menu runs, one after another as when the key is pressed there, with the caller's access; then the call ends. If the key opens a menu of the door's own (LORD's), the caller goes on there and the call ends when they leave it.  These are the same codes the JavaScript `xtrn_area` gives "run a program" items |
| `xtrn=<MENU>` (e.g. `xtrn=MAIN`) | the caller starts in that menu, with no welcome screens, mail check or login sequence |
| no `xtrn=`, an unknown door or menu, or no access to the item | the call ends (logged in PROBOARD.LOG) |

Anything after a `/` in the field (the speed) is ignored; case doesn't
matter.  The menu is looked up like any menu: the caller's language first,
then the languages it falls back to, then MENUS.

## Window size

PB-X asks the client for the size of its window as RFC 1282 says (the byte 0x80
as urgent data) and picks the `.C40` and `.C132` screens by the answer, also by
later ones. A client that doesn't answer within half a second gets the 80 column
screens. The answer comes in with the typing, so a window that is made bigger or
smaller while a door runs sends the door 12 bytes it may not expect; that is how
rlogin works. SSH doesn't have this.
