# AI chats (menu function 100)

Up to nine chats, each with its own **lowest security level**.  All are off until you
switch them on: pbxcfg, PB-X Settings (Shift-F4), "AI chats", or PBX.INI `[AI 1]` ... `[AI 9]`.

| Setting | |
|---|---|
| Enabled | Yes / No (No) |
| Name | the name callers see, and the name for function 100 |
| MinLevel | lowest security level.  Blank = 25, for the kind Claude 255 |
| Kind | Program, Model or Claude |

`100 "Elsie"` in a menu starts the chat with that name.  Without a name: the first one that
is on and open to this caller.  The level counts wherever the menu item is.

In a chat: `/new` starts over, `/q` goes back, Esc stops waiting, `/help`.

Kinds Model and Claude start on an empty screen with a heading, which stays in view while the
chat scrolls under it (ANSI callers).  A theme's own heading is the screen `AI_` and the chat's
name, letters and digits only: `AI_CLAUDE.ANS`, `.C40.ANS` for 40 columns, `.ASC` for plain text
([THEMES.md](THEMES.md)).  It is shown in place of prompts 779 and 780, so it should say the keys.
Keep it low: the chat gets the lines under it, and with fewer than 10 left the heading scrolls away.
A Program draws its own screen.

## Program: a chat door

`Command` is a command line as in menu function 7.  `%s` in it is what comes after the name
in the menu (`100 "Elsie oz"` gives `oz`).

## Model: PB-X asks the provider itself

| | |
|---|---|
| Provider | Gemini, OpenAI (and everything with the same interface) or Anthropic |
| Model, Fallback | the provider's name for the model; the second is tried when the first fails |
| ApiKey | your key.  Or `KeyFile`: a file with a line `api_key = ...` |
| BaseUrl | another address, for example `http://127.0.0.1:11434/v1` for Ollama |
| Persona | a text file that says who the AI is and what it knows about your board |
| MaxMessages | messages in one visit (50) |
| Timeout | seconds (60) |

What callers type goes to the provider, and you pay for it: tell your callers, and set a
limit at the provider.  PB-X doesn't log what is said.  The key isn't logged.

## Claude: Claude Code on your own computer

For the sysop.  Claude can look at the board and, if you allow it, change it.  Claude Code
needs 64-bit Windows, so it may run on another computer than the BBS.

1. Copy `tools/claudebridge` to `C:\PB\CLAUDE`.
2. In `PBXCLAUDE.INI` set the folders and what Claude may do.  As it comes it can only read.
3. `BRIDGE.BAT test` must answer.  Then `BRIDGE.BAT`, and leave the window open.  Or let pbxd
   start it: pbxcfg, Events (Shift-F1), "Claude bridge" = Yes (PBX.INI `[AI Bridge] Enabled`,
   off unless you switch it on), which starts it at once.  Close your own window first.
4. The chat: Kind = Claude, Folder = `C:\PB\CLAUDE\CHAT`.  On two computers it is the
   same folder, shared.

**Who gets in can do with your computer what `tools` allows.**  With Bash or PowerShell that
is everything your Windows user can do.  Leave the level at 255 and keep the folder out of
file areas and web folders: who can write into `CHAT\req` can give Claude orders.
Files with passwords (PBX.INI, FTN.INI, user files, keys) are refused, but with Bash or
PowerShell that is a fence, not a wall.  Edit and Write keep the old file as `.pre-claude-...`.
