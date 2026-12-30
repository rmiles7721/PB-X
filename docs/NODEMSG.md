# Node messages (Mystic NS) - menu function 83

- **83** with no data: asks which node (prompt 468, 0 = everybody online) and the message (469), then 470 (sent) or 471 (nobody on that node).
- **83 `<node>;<text>`**: sends `<text>` straight away, as Mystic's NS does. Node 0 = everybody online but this node, shown as a system message (prompt 473). In the text, `&1` = the sender's handle (the name without one) and `&2` = the sender's node, e.g. `0;&1 just logged in on node &2` in the login sequence.
- Messages wait in `DATA\NODEMSG\<node>.TXT` and are shown when that caller gets to the next menu: prompt 472 (`|&1` from, `|&2` node, `|&3` text) or 473 for system messages.
- Under a message from a caller: **R**eply (one line, straight back), **C**hat (asks that caller for a chat, function 53) or Enter to go on: prompt 808. A `|PA` at the end of 472 is left out, because 808 waits. System messages (473) only pause.
