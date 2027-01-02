# Uploads and file search

## What happens to an upload

1. **Name.** Characters that mean something to a command line (`& ; $ ( ) %` ...)
   become `_`. A file that can't be renamed is removed.
2. **Virus scan** by ClamAV: PB-X sends the file to `clamd` over TCP
   (INSTREAM), so clamd can run on another computer. A file that fails is kept
   for the sysop, see "Files that failed a scan" below.
3. **The scanner command** of pbxcfg, when one is set, runs after ClamAV. Use
   it for any other scanner that has a command-line version.
4. **Description.** From inside the archive, see "Descriptions from archives".
   The caller sees it and can use it or type another.
5. **Tags.** The caller can add words; they are kept as `#tag` in the
   description.

## Descriptions from archives

ZIP, 7Z, TAR, TAR.GZ (TGZ), TAR.BZ2, TAR.XZ and LHA/LZH, known by what is in
them, not by their names. The first of these that has a text in it:

1. `FILE_ID.DIZ`
2. `DESC.SDI`
3. another `.DIZ`, or a text named `DESC`, `DESCRIPT`, `FILE_ID`...
4. an `.NFO`
5. `README.md`
6. `README.TXT`
7. another README (`README.1ST`, `READ.ME`, `README40.DOC`...)
8. `DESCRIPT.ION`: its line about the archive itself, else its lines about the
   files inside
9. a `.DOC`, `.TXT`, `.ASC` or `.MAN` with the archive's name (`TOP40.DOC` in
   `TOP40.ZIP`) or the name of a program in it, or the only such text, when it
   has a line that looks like a title. Word files aren't read

A text in a folder of the archive only counts when everything is in that folder,
or when it is one like `DOCS`: the `FILE_ID.DIZ` of a library that was packed
along doesn't describe the program. A file echo's own description (TIC) and one typed by a person go
before all of them. Descriptions that are in a list already are never changed.

A README, an `.NFO` and a `.DOC` are made shorter, to ten lines at most: of a
`README.md` the title and the introduction up to the next heading, without
Markdown, pictures and HTML; of the others the title and what comes after it, up
to a part such as INSTALLATION. Frames, headings such as INTRODUCTION,
disclaimers, tables, postal addresses, phone numbers and email addresses are left
out. So is a longer text under the name of a description: more than 15 lines in
`FILE_ID.DIZ` or 10 in the others, when it isn't in colour or drawn.
A text that only says how to install it gives no description. No description
is longer than "Lines used of it" (`DescriptionLines`), and one that was cut ends
with a sentence or with "...". Letters are changed from
UTF-8 to the BBS character set.

PB-X reads ZIP itself, also those of PKZIP 0.9 and 1.x (Shrink, Reduce, Implode); the program **pbxdiz** reads the other kinds and must be in
the folder of pbx. Nothing is unpacked to the disk. pbxdiz has at most 10 seconds
and 384 MB, runs at a low priority, and starts no other program: a damaged file,
or one made to hurt, only means there is no description (PB-X's log says so).
`pbxdiz FILE.7Z` shows what it finds, `pbxdiz -f FILE.7Z` also in which file.

For RAR and ARJ set a command that prints the file ("Unpack other archives").

## Approving uploads (menu function 101)

With `Approval = Yes` a new file is not in any list, and can't be downloaded,
until somebody with `ApproveLevel` or more has looked at it.  It waits in
`UPLOADS\HOLD\<number>`, outside the file areas, so no other part of PB-X
(web pages, file search, file requests, FTP) can find it either.  The caller
is told so.  Uploads of callers with `ApproveLevel` don't wait; attachments of
mail and QWK packets don't either.  It counts for uploads on the web pages too.

Menu function 101 goes through the waiting files: **A**pprove (it goes in its
area and list), **D**elete, **M**ove (another file area), **E**dit the text,
**V**iew what is in the archive, **G**et (download it), **N**ext, **P**revious,
**Q**uit.  With data `check` it only says how many are waiting, and nothing
when there are none: good for a login menu.

```
[Uploads]
Approval     = No
ApproveLevel = 100
FailedLevel  = 255
```

A level that is blank, 0 or no number counts as the one above.

## Files that failed a scan

Old DOS programs give many false alarms, so a file is only deleted when
"action" (pbxcfg, Options, File Transfer) is Delete.  With None or Move it goes
to `UPLOADS\HOLD` and the sysop decides with menu function 101, also when
`Approval` is No: **A**pprove puts it in its area, **M**ove first picks another
one.  Only callers with `FailedLevel` see these files.  With Move, a bad file
area and `Approval = No` it goes to that area instead.

**Virus Scan** = No in the file area editor of pbxcfg: new files of that area
are never scanned, by ClamAV or by the scanner command. It counts for uploads,
the web pages, FTP and mass upload. Every area starts with Yes. Uploads are
scanned (or not) by the area whose folder they arrive in; an area they are moved
to later doesn't matter. Mail has its own scan, see EMAIL.md.

## Mass upload

Files that were copied into the folders of the file areas, not uploaded, are
in no list yet. `SYSTOOLS\MASSUPLD.PY` (`tools/scripts/massupld.py`) finds
them, scans them with ClamAV when it answers, takes the description from the
archive (the rules above; pbxdiz must be in PB-X's folder) or else the file's
line in a `DESCRIPT.ION` of the same folder, and adds them to the area's list and to the index.
Menu item, function 7: `python C:\PB\SYSTOOLS\MASSUPLD.PY -p`.

| Option | |
|---|---|
| `-n` | only say what would be added |
| `-f` | look in every folder; without it, only in folders that changed since the last run |
| `-a12` | only area 12 |
| `-k` | also list the files an earlier run found infected: you looked, they were false alarms. With `-a12` only those of area 12 |
| `-u` | no upload: look for descriptions of files that have none, below |
| `-c` | no upload: look for descriptions that were cut off, below |
| `-p` | wait for a key at the end, for a menu |
| `-D<dir>`, `-M<dir>=<folder>` | as for pbxd; pbxd's own `-M` also counts |

The line in the list has the file's own date, or today's when that date is in
the future or before 1980. See [two dates](#two-dates-the-files-own-and-the-day-it-was-listed).

Lists are only added to, and files are never changed, moved or deleted. A file
newer than a minute waits for the next run, because it may still be being
copied. An infected file is reported and stays out of the lists until a run with `-k`;
areas with Virus Scan = No aren't scanned. Files named
`*.bak`, `*.tmp`, `*.part`, `*.pre-*` and the like are passed over; more masks
go in PBX.INI `[Uploads] MassIgnore`, with spaces between them. CD-ROM areas
are left alone. The scanner command of pbxcfg isn't run. The log is
`LOGS\MASSUPLD.LOG`.

### Two dates: the file's own and the day it was listed

`FILES.BBS` has room for one date, the file's own. PB-X keeps the day each file
first came into a list beside it, in `DATA\LISTED`, one small text file for each
list. New means listed since then, whatever date the file has: for the new files
scan (menu function 37, FSCAN), `added` and `since` of scripts, and `NotBefore` of NEWFANN.

* The first time PB-X looks at a list, its files get the date in the list, or the
  file's date when it has none; one in the future counts as long ago. After that,
  names it didn't know get the day it sees them. It looks at a new files scan,
  at every mass upload, and when `pbxpost listed` runs (NEWFANN does that).
* A file that comes in again through TIC under the same name is new again.
  Otherwise a name that is in the record stays as it is, also when its line is gone for a while.
* `pbxpost listed 20270101` shows what was listed since that day.
* Deleting `DATA\LISTED` is safe: PB-X starts over from the dates in the lists.

### Files that say "No description"

Files that came into the lists before PB-X could read their archive or README
can get their description afterwards, in two steps:

1. `python C:\PB\SYSTOOLS\MASSUPLD.PY -u` looks in every file whose text in a
   list is only "No description" (or FTP's "uploaded by FTP, no description"),
   and shows what it finds. All of it is in `LOGS\NEWDESC.TXT`, with the name of
   the file inside the archive that it is from. No list is
   changed. Many files take a while; the board can stay up.
2. `python C:\PB\SYSTOOLS\MASSUPLD.PY -u -w` puts exactly those into the lists,
   where they still say "No description". Every other line, the date, the size
   and the download counter stay as they are.

`-a12` with either does only area 12. The lists as they were are in
`before-descriptions-<date>` in PB-X's folder; `RESTORE.BAT` there puts them
back (files listed since then would be missing from them again). A list
the board is using at that moment is left alone and reported: run `-u -w` again.

### Descriptions that were cut off

Lists that came from another BBS can hold only a part of a description, such as
"p by step setup" for "Easy step by step setup", with the lines after it gone.
`python C:\PB\SYSTOOLS\MASSUPLD.PY -c` finds files with one line in the list that
is the end of the first line of the `FILE_ID.DIZ` in their archive, or that line
alone when the `FILE_ID.DIZ` has more. It changes nothing; `LOGS\CUTDESC.TXT` has
the text there is now and the one it found. `-c -w` puts those in, with the same
care as `-u -w`: an entry that was changed in between stays as it is, and the old
lists are kept with a `RESTORE.BAT`. Other texts, also shorter ones of your own, aren't
touched. When an archive has no `FILE_ID.DIZ`, the `FILES.BBS` in the area's own
folder is used the same way, if the board keeps its list elsewhere.
`-a12` does only area 12. Here a description may have 25 lines, whatever
"Lines used of it" says, so that drawn boxes stay whole.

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
Unpack           =                   ; RAR, ARJ: e.g. 7z e -so %s file_id.diz
```

ClamAV on Windows: install it, run `freshclam` once, and in `clamd.conf` set
`TCPSocket 3310` and `TCPAddr 127.0.0.1`. clamd refuses files larger than its
`StreamMaxLength`; those count as not scanned.

Tests: `tests/smoke_upload.cpp`, `tests/diz/run_diz_test.py`.

## Colours in descriptions

A FILE_ID.DIZ can have ANSI (colours, and the cursor movements that place its
text), the codes `|00` to `|23` and PCBoard's `@X` codes.  A picture without line
ends is wrapped at the width in its SAUCE record, empty columns on its left go
when it is wider than fits, and in the classic list one wider than 45 starts at
the left of the next line.  PB-X draws it, keeps the result in the
file list with `|` codes, and shows it in colour in the file lists.  Lines that
are already in a list with ANSI colours show in colour too.  No other code or
escape sequence of a description is ever carried out.  Callers without ANSI,
the web pages and the file search get the plain text.
