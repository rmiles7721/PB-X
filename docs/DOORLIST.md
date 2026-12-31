# Lightbar door list (DOORLIST.PEX)

A choice: the door menus stay and work as before.  To use the list, point a
menu item at it: function 60, data `DOORLIST` (or `DOORLIST CATS`, or
`DOORLIST CAT <category>`).  It is Shadowscope's Mystic `doorlist.mps`:
first screen, categories, games with type / author / description, `/` search.

* `DATA\DOORLIST.DAT` - what it shows (tab separated; the lines are explained
  at the top of the file).  A game is started by its place in the door menus:
  `X KEY - RPG4 A` = key A of menu RPG4, so a door is set up once, in its menu.
* `DOORLIST.INI` in the theme's TXTFILES - colours, positions, words (the same
  file as Mystic's `doorlist.ini`), else `DATA\DOORLIST.INI`, else built in.
* `DLCATS.ANS`, `DLGAMES.ANS` in TXTFILES - the backgrounds.
  `TRANSPARENT=1` lets the art show behind the text.  The title keeps a bright
  colour behind it (iCE colours); the lists use its dark one.

* `DOORLIST.DAT` in the theme's TXTFILES is used instead of the one in `DATA`:
  for a theme whose door menus have the doors on other keys (sorted by their
  Spanish names, say).  `tools/mystic2pbx/doorlist_theme.py` makes it from
  `DATA\DOORLIST.DAT` and the menus; run it again when either changes, or the
  list starts the wrong doors.

`tools/mystic2pbx/doorlist2pbx.py` makes DOORLIST.DAT from Mystic's
`doors.dat`; run again, it keeps the entries already there and adds new ones.

## Menu function 91 - run a key of another menu
Data `<menu> <key>` (`#91` = a key by its code).  Runs what that key does in
that menu with the caller's own access and comes back.  If the key opens a
menu (LORD's "play / instructions"), that menu runs until the caller leaves
it.  Nothing is needed to "go back into the door list" from such menus.
No access or no such key: prompt 533.

Source: `tools/pexsdk/shadowscope/DOORLIST.C`.
