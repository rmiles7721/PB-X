# Callers' own settings (menu function 94)

A menu item with function 94 changes one of the caller's settings. Data:

    <setting>            the other way round (on -> off, off -> on)
    <setting> on | off
    autosig edit         write the signature
    autosig view         show it

| Setting | On | Off | New callers |
|---|---|---|---|
| `quote` | quote window in the editor | line numbers are asked | on |
| `reader` | lightbar message reader | the text goes by, page by page | on |
| `msgindex` | reading starts at the message list | at the first message | on |
| `mailindex` | the mailbox starts at its list | at the first new mail | on |
| `filelist` | lightbar file list | ProBoard's own | off |
| `nodechat` | full screen chat between nodes | line by line | off |
| `available` | others may chat and send node messages | they are told the caller isn't available | on |
| `autosig` | the signature goes under new messages, but not in areas that go to the fediverse | not | off |
| `qwke` | mail packets (function 98) in QWKE format | plain QWK | off |
| `bluesky` | the board may post on Bluesky when the caller logs on and off ([BLUESKY.md](BLUESKY.md#logons-and-logoffs)) | never | off |
| `hd` | HD pictures over the menus ([HD-MENUS.md](HD-MENUS.md)); only for terminals that can show them, others don't have the item | ANSI screens only | on |
| `social` | access to the board's social media, by the access flag `[Login] SocialFlag` ([EMAILVAL.md](EMAILVAL.md#two-flags-verified-and-social-media)) | no access | asked |
| `echomail` | email when somebody writes to the caller in the echomail areas ([EMAIL.md](EMAIL.md#email-to-callers-about-echomail)) | never | off |

`echomail` has three states: `94 echomail` asks for one, `94 echomail off`, `now` or `daily` sets it. It needs a verified email address; without
one the caller can verify it there.

`social` needs a verified email address; without one the caller can verify it there. Switching it on shows the explanation and asks.

The caller sees what it is now (prompts 737-748, `docs/PROMPTS.md`).

What new callers get is in PBX.INI `[Callers]` (pbxcfg: PB-X Settings,
"Login, matrix, callers' settings").  Each caller's own choices are in
`DATA\USERX\<number>.INI`, the signature in `DATA\USERX\<number>.SIG`.

## Lightbar file list

Used by the menu functions that list one whole area (31 ...).  The theme can
have a screen `FILELIST.ANS`: `|!1` first line of the list, `|!2` last line,
`|!3` where the cursor waits; `|&1` the area's name, `|&2` the number of files.
Without it the prompts FL_HEAD and FL_FOOT are used.  Tagged files are
ProBoard's own: download with function 32, edit the list with 68.
