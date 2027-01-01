# Matrix login

A menu before anyone is logged in, as Mystic has it.  Off by default.
PBX.INI `[Matrix]` (pbxcfg: PB-X Settings, "Login, matrix, callers' settings"):

    Enabled   = No
    Menu      = MATRIX      the menu's name
    Password  =             asked by function 97; empty = none
    ShowLevel = 25          who is told the password by function 96 (0 = every caller) ...
    ShowFlags =             ... and has all of these flags

Without the menu in the theme the normal login is used (and the log says so).
rlogin callers never see it.

## Menu functions, for that menu only

| Function | Does |
|---|---|
| 95 | apply for an account, then back to the menu |
| 96 | look up an account (name and password): is it validated?  Then the matrix password is shown |
| 97 | log in: asks the matrix password, then the name and password as always. Data `/FULL`: without the matrix password |

The usual ones work in it too: 5 shows a screen, 9 hangs up, 11 pages the sysop.
Keys work without Enter.  A caller who types the matrix password wrong too often
is disconnected.
