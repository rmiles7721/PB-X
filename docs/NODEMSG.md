# Node messages (Mystic NS) - menu function 83

- **83** with no data: asks which node (prompt 468, 0 = everybody online) and the message (469), then 470 (sent) or 471 (nobody on that node).
- **83 `<node>;<text>`**: sends `<text>` straight away, as Mystic's NS does. Node 0 = everybody online but this node, shown as a system message (prompt 473). In the text, `&1` = the sender's handle (the name without one) and `&2` = the sender's node, e.g. `0;&1 just logged in on node &2` in the login sequence.
- Messages wait in `DATA\NODEMSG\<node>.TXT` and are shown when that caller gets to the next menu: prompt 472 (`|&1` from, `|&2` node, `|&3` text) or 473 for system messages.
- Under a message from a caller: **R**eply (one line, straight back), **C** (below) or Enter to go on. A `|PA` at the end of 472 is left out, because the keys wait. System messages (473) only pause.

## What C does

pbxcfg, Options (F1), Yelling, "C under a node message". In PBX.INI:

```
[NodeMsg]
ChatKey       = Nothing      ; Nothing, Page or Telegram
TelegramDoor  =              ; a chat program; empty = one line to the group
TelegramLevel = 25           ; callers below this level don't get C
```

| ChatKey | C | Keys |
|---|---|---|
| `Nothing` (also without this setting) | isn't shown and does nothing | prompt 981 |
| `Page` | pages the sysop, as menu function 11: paging hours and the number of pages count | prompt 808 |
| `Telegram` | the board's Telegram group | prompt 982 |

`Telegram` is a choice only while the add-on TGRELAY is loaded (`[Addons] Load`; [ADDONS.md](ADDONS.md#tgrelay---telegram-srcaddonstgrelay)). If the add-on is taken out later, C does nothing.

- Without `TelegramDoor` the caller types one line (983). It goes to the group as `[BBS] <handle>: <text>` and into the chat log, and the caller reads whether Telegram took it (985, 986). This needs TGRELAY 1.2.
- `TelegramDoor` starts a chat program instead: a command as in menu function 7, with the same [codes](MENU-COMMANDS.md#codes-in-a-door-command-line), and `{theme}` = the caller's theme in small letters. For example `python C:\BBS\tgchat.py {theme} *$`.
- Others see the handle, never the real name. `*$` is the real name of a caller without a handle, so such a caller gets the one line, from "A caller".

Before 0.4.0, C asked the sender of the message for a chat. Menu function 53 still does that.
