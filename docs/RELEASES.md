# Version numbers and releases

## PB-X

All PB-X programs have one number, in `src/pb2/pbx_version.h`. They are built
together and share their data files, so they belong together. The number is in the
login header, the tear line and PID of messages, the drop files, each program's
help text and the file properties of the Windows programs (Properties, Details,
also with the commit). `CMakeLists.txt` and the packages read it from there.

`0.3.0` = main number, features, fixes:

| Goes up | When |
|---|---|
| `0.3.0` -> `0.3.1` | only faults were fixed |
| `0.3.1` -> `0.4.0` | something was added or works differently |
| `0.9.0` -> `1.0.0` | the sysop says that it is ready for everybody |

**With every change** a pull request adds a line to the top part of
[CHANGELOG.md](../CHANGELOG.md), in words a sysop understands:

* The top part says "not released yet": add the line there. Was it a version with
  only fixes, and this adds something? Then raise it (`0.3.1` to `0.4.0`), here and
  in `pbx_version.h`.
* The top part has a date: it is out. Start a new part above it,
  `## 0.4.0 - not released yet`, and put the number in `pbx_version.h`.

So the number goes up once after each release, not once for each change. Two builds
of a version that isn't out yet are told apart by the commit.

The **MRC protocol** has a version of its own (`MRC_PROTOCOL` in
`src/node/pbxmrc.cpp`). The hub checks it. It follows the protocol, never PB-X.
ProBoard's 2.22b, which PEX files ask for, stays too.

## Add-ons

Each add-on has its own number, in the first line of its `FILE_ID.DIZ`
(`WEATHER 1.2 - ...`). It is in the zip's name too: `SSWEPB12.ZIP`. A package that
changes in any way gets a new number, also when only a screen changed:

1. `src/addons/pkg/<NAME>`: the number in `FILE_ID.DIZ` and the `.DOC`, and "NEW IN" in the `.DOC`.
2. Make the package (`tools/mkpkg.py`), put it in `addons`, take the old one out.
3. Its name in `addons/INDEX.TXT` and `addons/README.md`, a line in `CHANGELOG.md`.

`tools/addoncheck.py` (ctest `addoncheck`) finds a package that changed without a new number.

## Making a release

Put the date in place of "not released yet" in `CHANGELOG.md` and merge that to
`master`. GitHub does the rest (`.github/workflows/release.yml`): it builds the
Windows programs from that commit, makes the packages, and publishes them with the
tag `v0.3.0` and the text from `CHANGELOG.md`. Without a date nothing is published.
A version that is out is never made again: a fault in it is fixed in the next one.

To see the packages first: Actions, "Release", Run workflow. That builds them
and keeps them with the run for a week, and publishes nothing.

A package holds the programs and files that are in the repository, nothing from a
board. By hand, with both Windows builds there ([BUILDING.md](../BUILDING.md)):

    tools/mkrelease.py zip win32 build/win32 out
    tools/mkrelease.py zip win64 build/win64 out
