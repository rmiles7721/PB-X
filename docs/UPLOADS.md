# Uploads and file search

## What happens to an upload

1. **Name.** Characters that mean something to a command line (`& ; $ ( ) %` ...)
   become `_`. A file that can't be renamed is removed.
2. **Virus scan** by ClamAV: PB-X sends the file to `clamd` over TCP
   (INSTREAM), so clamd can run on another computer. An infected file goes to
   the bad file area when "action" is Move, otherwise it is deleted.
3. **The scanner command** of pbxcfg, when one is set, runs after ClamAV. Use
   it for any other scanner that has a command-line version.
4. **Description.** From the archive: `FILE_ID.DIZ`, else `DESC.SDI`, an
   `.NFO`, or `README`. The caller sees it and can use it or type another.
   ZIP needs nothing else; for RAR, 7Z, ARJ, LZH and TAR set a command that
   prints the file.
5. **Tags.** The caller can add words; they are kept as `#tag` in the
   description.

## File search (menu function 35)

The search looks in the file name and the whole description.

| Typed | Finds |
|---|---|
| `space game` | both words |
| `"space game"` | the phrase |
| `game -demo` | game, without demo |
| `#doors` | the tag |
| `#` | lists the tags in use |

Any `#word` in a description is a tag, also in descriptions typed by the sysop.
The menu item's data says which areas are searched (`*` = all).

## Settings

pbxcfg, Options, File Transfer; PBX.INI:

```
[Uploads]
VirusScan        = ClamAV            ; or None
ClamAV           = 127.0.0.1:3310    ; clamd's TCPAddr / TCPSocket
WithoutScanner   = Keep              ; clamd doesn't answer: Keep (and log) or Reject
Description      = Yes
DescriptionLines = 12
Unpack           =                   ; e.g. 7z e -so %s file_id.diz
```

ClamAV on Windows: install it, run `freshclam` once, and in `clamd.conf` set
`TCPSocket 3310` and `TCPAddr 127.0.0.1`. clamd refuses files larger than its
`StreamMaxLength`; those count as not scanned.

Test: `tests/smoke_upload.cpp`.

## Colours in descriptions

A FILE_ID.DIZ can have ANSI (colours, and the cursor movements that place its
text) and the codes `|00` to `|23`.  PB-X draws it, keeps the result in the
file list with `|` codes, and shows it in colour in the file lists.  Lines that
are already in a list with ANSI colours show in colour too.  No other code or
escape sequence of a description is ever carried out.  Callers without ANSI,
the web pages and the file search get the plain text.
