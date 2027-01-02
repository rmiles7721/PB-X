# Dates in PB-X

Every date PB-X reads or writes, how it is stored, how long it lasts,
and what was fixed in the date sweep (21 Dec 2026).

## How dates are kept

| Where | Format | Range | Notes |
|-------|--------|-------|-------|
| ProBoard 2.x records (`Date`, 3 bytes) | day, month, year - 1900 (unsigned byte) | 1900-2155 | CONFIG.PRO, USERSPB.BBS, BINLOG.PB, TIMELOG.PRO, PVTFILES.PB, EVENTS, PEX memory |
| QDate (3.0 TSLIB, 4 bytes) | day, month, full year (16 bit) | any | used for arithmetic; `Date::year()` returns the full year |
| RA USERS.BBS | text `MM-DD-YY` (8 chars) | pivot: past dates on today's year, expiry on 79 | ProBoard 2.30 overflowed these with 3-digit years (see below) |
| Hudson MSGHDR.BBS | text `MM-DD-YY` | read through `NormalizeYear()` (pivot on today) | |
| JAM | 32-bit unsigned Unix time | 1970-2106 | |
| Squish / *.MSG | DOS date stamp / FTS-0001 text | 1980-2107 / 2-digit | handled by Husky SMAPI |
| FILES.BBS | `MM-DD-YYYY` (or `YY`) after the file name, optional | parsed with `NormalizeYear()` | the Mystic converter writes 4-digit years |
| `DATA\LISTED\*.TXT` | `YYYYMMDD NAME` | any | the day a file was first listed ([UPLOADS.md](UPLOADS.md#two-dates-the-files-own-and-the-day-it-was-listed)) |
| Drop files | each format's own layout (DOOR.SYS `MM-DD-YY`, DOORDROP.INI ISO) | by spec | |
| `time_t` | 64-bit on Linux and MinGW (Win32 and Win64) | past 2038 | timers, inactivity, logs |
| File sizes | 32-bit `long` (ProBoard) | up to 2 GB | files of 2 GB or more now show as 2 GB - 1 instead of a wrapped number |

`NormalizeYear(y)`: a 4-digit year is used as it is; 100-255 is already
years since 1900; 0-99 is 20xx when it is not later than this year's
two digits, otherwise 19xx.

## Fixed in the sweep

* **JAM dates were wrong for every message PB-X wrote.** 2.x's
  `Date::year()` returned years since 1900; PB-X's returns the full year,
  so `PbDate2JamDate()` computed 1956 years for 2026 and the 32-bit result
  wrapped (messages showed 1 Aug 2021).  Now `year() - 1970`, unsigned.
  Test: smoke_msgbase checks that every base (Hudson, JAM, Squish, *.MSG)
  reads back today's date.  Messages PB-X posted to JAM bases before this
  fix keep their wrong date.
* **Long dates showed `YYYY` literally** (`01/23/YYYY` in file lists, the
  new-files prompt, birthdates): the 3.0 TSLIB's `QDate::format()` had no
  `YYYY` key that 2.22's `date_formats_long` uses.  Added.
* **`parse_date()`** compared `toupper(fmt[i] == 'D')` instead of
  `toupper(fmt[i]) == 'D'` (worked only because the formats are upper
  case).  Fixed; the comment claiming years stop at 2027 corrected (the
  year byte is unsigned: 2155).
* **USERSPB.BBS dates from the Mystic import** had 2-digit years in the
  1900-based byte (`26` = 1926) for every user's last password change.
  PB-X now reads a year 1901-1979 in USERSPB.BBS as 20xx, and
  `tools/pbxdatefix.py` repairs the files (`--fix`; backups `.pre-datefix`).
* **USERS.BBS dates broken by ProBoard 2.30** (it wrote `11-07-126` into
  the 8-character field; the `6` spilled into BirthDate, `600-00-0`):
  pbxdatefix rebuilds the year from both pieces and clears the broken
  fields.  PB-X itself writes `year % 100` (since the record-size fix).
* **LastDate was never updated** (2.22 had the lines commented out) - fixed
  earlier (see pb-x-status).
* File sizes of 2 GB and up (not a date, found on the way).

## Checked, no change needed

* `time_t` variables (timer, inactivity, modem, file locking) are `time_t`,
  64-bit on every PB-X build.
* `Date::set()` caps at 2155; 2-digit years only reach it through
  `NormalizeYear()` (date input requires the full 10-character field).
* Hudson write `%02d` of `year % 100`; read through `NormalizeYear()`.
* Drop files write 2-digit years where the format has them.
* PEX: dates are handed over in the 2.x 3-byte layout, as ProBoard did;
  what a PEX prints is up to the PEX.

## Known limits

* RA text dates (USERS.BBS) can't hold an expiry date after 2079.
* JAM ends in 2106, DOS date stamps (Squish, archives) in 2107, the 2.x
  `Date` byte in 2155.
* Hudson/RA 2-digit years assume nothing is dated in the future.
