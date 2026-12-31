# Questionnaires: every command

A questionnaire asks the caller questions and writes the answers in a file.
[All pages](README.md) · [Menu commands](MENU-COMMANDS.md)

It is a text file `NAME.Q-A` in the theme's `QUEST` folder (or in PB-X's own
folder when the theme has none).  Run it with menu function 12 and the data
`NAME`.  `NEWUSER.Q-A` runs by itself for every new caller, after the standard
questions.

One command on each line, in capitals.  A text with blanks in it goes between
`"` signs.  Answers have numbers, 1 to 30.  A line that starts with anything
else is ignored, so you can write remarks.

| Command | |
|---|---|
| `DISPLAY "text"` | shows the text.  A `\|` in it starts a new line, but `\|00` to `\|31` are the pipe colours.  For other display codes use `DISPLAYFILE` |
| `DISPLAYFILE name` | shows a display file, with all display codes |
| `CLEARSCREEN` | clears the screen |
| `CHANGECOLOR n` | text colour n, 0-15 |
| `ASK length n` | the caller types an answer of at most `length` characters (79 at most); it becomes answer n |
| `GETCHOICE keys n` | waits for one of these keys: `GETCHOICE YN 3`.  The key becomes answer n |
| `CAPITALISE ON` / `OFF` | from here on `ASK` starts every word with a capital |
| `LISTANSWER n` | shows answer n |
| `WAITENTER` | "Press Enter to continue" |
| `IF n = "text"` | the lines down to `ENDIF` run only when answer n is this text.  Blanks around the `=`.  No `IF` inside an `IF` |
| `ENDIF` | ends the `IF` |
| `POSTINFO` | writes the caller's name, the time and the date in the answer file |
| `OUTPUTANSWER "text" n` | writes the text and answer n in the answer file.  The text can be left out |
| `SETFLAG x ON` / `OFF` | the caller's flag x (A-Z, 1-6) |
| `SETSECURITY level` | the caller's level |
| `MENUCMND n "data"` | runs [menu function](MENU-COMMANDS.md) n.  A number that doesn't exist is only logged |
| `EXEC "command"` | runs a program, as menu function 7 |
| `QUIT` | stops here |

The answers go to `NAME.ASW`, at the end of what is already there.

## Example

    CLEARSCREEN
    CHANGECOLOR 14
    DISPLAY "|How did you find this board?  "
    CHANGECOLOR 15
    ASK 40 1
    DISPLAY "|Do you run a board yourself? (Y/N) "
    GETCHOICE YN 2
    IF 2 = "Y"
    DISPLAY "|What is its name? "
    ASK 40 3
    ENDIF
    POSTINFO
    OUTPUTANSWER "Found us: " 1
    OUTPUTANSWER "Sysop   : " 2
    OUTPUTANSWER "Board   : " 3
    DISPLAY "|Thank you!|"
    WAITENTER
