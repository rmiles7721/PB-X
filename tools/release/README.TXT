PB-X @VERSION@ for Windows, @KIND@
==============================

PB-X is ProBoard 2.22 made to run on today's Windows.  Free software, GNU
General Public License 3 (LICENSE.TXT).  Who wrote what: DOCS\CREDITS.md.
Source: https://github.com/rmiles7721/PB-X

What is new: WHATSNEW.TXT.  How things work: DOCS.


WHAT YOU NEED

A board.  This package has the programs, not a ready-made empty board: it
works with the folder of a ProBoard 2.x or PB-X board (CONFIG.PRO, menus,
message and file areas).


WHAT IS IN IT

  *.exe        the programs, for the main folder of the board
  DOCS         the documents
  NEW          files you may have changed yourself on your board.  Nothing in
               here is used from here; copy what you want:
    NEW\LANG\ENGLISH   the stock theme               -> LANG\ENGLISH
    NEW\WEB            the web pages (DOCS\WEB.md)   -> WEB
    NEW\SYSTOOLS       Python scripts, such as mass upload -> SYSTOOLS
    NEW\DATA           a protocol list for sexyz (DOCS\DOORS.md) -> DATA

Add-ons are separate: pbxcfg, Shift-F6, "Get add-ons from GitHub".


UPDATE A PB-X BOARD

  1. Make a copy of the board's folder.
  2. When nobody is on, stop pbxd and everything else of PB-X that runs
     (pbxmail, pbxweb, pbxftp, pbxjs).
  3. Unpack this zip over the board's folder.  It replaces the programs and
     DOCS; your settings, users, messages, menus and screens stay.
     Replace all the programs together, not only some.
  4. Compare NEW with yours if WHATSNEW.TXT says that a theme or web page
     has changed.
  5. Start pbxd again.


START WITH A PROBOARD 2.x BOARD

  1. Work on a COPY of the board, for example in C:\PB.
  2. Unpack this zip over the copy.
  3. Start pbxcfg.exe there and go through the settings.
  4. Start pbxd.exe: it answers telnet calls and starts a node for each
     caller (DOCS\NODE.md).


WHICH VERSION IS THIS PROGRAM?

Right-click the .exe in Windows, Properties, Details.  "Product version" has
the number and the commit of the source it was made from.  The programs show
the number too, and so do the login header and the tear line of messages.
