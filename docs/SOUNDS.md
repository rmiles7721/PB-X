# Library of sounds (menu function 104)

A folder of sound files as a library: callers look through categories, read what
each sound is, hear it in their terminal and download it.

Data of the menu item: `<folder>[;title[;seconds]]`, for example

    S  104 7 "C:\BBS\soundlib;Sound Library" ";"

`seconds` is how much of a long sound is played (20 without it, 60 at most). The
download is always the whole file.

![A category](images/sounds.png)

Folders in the library are the categories. With 300 sounds or fewer below it, a category is
one list; a bigger one shows its own folders first. WAV, MP3 and Ogg can be played;
FLAC, AIFF, VOC and other kinds of sound are listed and can be downloaded. Other files are not shown.

## Keys

| Key | |
|---|---|
| Enter | opens a category, plays a sound |
| S | stops it |
| Space | tags or untags, and goes to the next one |
| A | tags all in this list, or none |
| T | shows the tagged ones |
| C | clears the tags |
| D | downloads this sound as it is |
| B | downloads the tagged ones: one as it is, more in `SOUNDS.ZIP` with a list of what they are (`ABOUT.TXT`) |
| F or / | finds by words in names and descriptions |
| E | the sysop: description, source and license |
| ? | help |
| Esc | back |

Callers without ANSI get a list with numbers.

A batch holds up to 100 sounds or 300 MB. Tags stay until they are downloaded or cleared, also when the
line drops (`DATA\SOUNDTAG`, a file for each caller). At logoff (menu function 9)
callers with tagged sounds or [tagged files](MENU-COMMANDS.md) are asked whether to download them,
clear the list or keep it for the next call.

## Which terminals play sounds

SyncTERM, Carrier (with its CTerm setting on), IcyTerm and PB-X's own web terminal. PB-X asks the
terminal when the library opens; any other terminal is sent no sound, and Enter says so. What is played is a
copy with 16 bits, one channel and at most 22050 Hz, so it arrives quickly.

## Descriptions: SOUNDS.TXT

A text file in the library's folder, or in any folder below it, one line for each sound, with tabs between the parts:

    path <TAB> description <TAB> source <TAB> license

    # a remark
    Doors/                 Doors and gates    The Door Tape    CC0
    Doors/creak01.wav      Old cellar door, slow creak
    Doors/slam.wav         Front door slams   Recorded at home   CC BY 4.0

* Paths start at the folder the file is in. A path that ends in `/` is a folder: its description is
  the category's name, and its source and license hold for all in it that has none of its own. `/` alone is the whole library.
* Only letters and digits of a path are compared, and not the ending: a list fits the WAV and
  the MP3 of a sound, and names that a download program changed.
* A file or folder that was moved keeps its description as long as its name is in the list once (8 letters or more).
* When two lists name the same sound, the one nearer to the top wins. What the sysop changes with E goes into the one at the top.
* Without a line, the comment in the WAV file is shown, or else the file name.

## A screen of the theme

Without one, PB-X draws a plain list. `SOUNDLIB` in the theme's TXTFILES is used when it has these places:

| Code | Place |
|---|---|
| `\|!1` `\|!2` | the list: left and top, right and bottom |
| `\|!3` `\|!4` | the title is centred between them |
| `\|!5` `\|!6` | below the list, four lines: name, description (two), source; `\|!6` is the right end |
| `\|!7` | the line for the count and messages |

`SOUNDLIB.C40` and `SOUNDLIB.C132` are the ones for 40 and 132 columns ([THEMES.md](THEMES.md)). `SOUNDHLP` is the help.
The rows, colors and texts are prompts 875 to 913 ([PROMPTS.md](PROMPTS.md)).
