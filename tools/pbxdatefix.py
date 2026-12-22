#!/usr/bin/env python3
"""pbxdatefix.py - find and repair broken dates in ProBoard 2.x user files.

Usage: pbxdatefix.py <dir with USERS.BBS + USERSPB.BBS> [--fix]

Without --fix it only reports.  With --fix the files are rewritten
(USERS.BBS.pre-datefix / USERSPB.BBS.pre-datefix are kept).

Repairs, each one reported:
  * USERSPB.BBS 3-byte dates (last password change, last new-files check,
    time bank paybacks) whose year byte is 1..79 (1901-1979): written by a
    2-digit-year import (26 meant 2026) -> year + 100.
  * USERS.BBS text dates broken by ProBoard 2.30, which wrote 3-digit years
    ("11-07-126") into the 8-character RA fields: the last digit spilled
    into the next field ("600-00-0").  The year is rebuilt from the two
    pieces and the fields after it are cleared.
  * Any other text date that isn't MM-DD-YY -> 00-00-00.
"""
import re, sys, shutil, os

USERS_REC, PB_REC = 1016, 711
TEXT_DATES = [('LastDate', 425), ('FirstDate', 887), ('BirthDate', 896), ('SubDate', 905)]
PB_DATES = [('lastPwdChange', 129), ('lastNewFilesCheck', 132)]
OK = re.compile(r'^\d\d-\d\d-\d\d$')

def pstr(r, o):
    return r[o + 1:o + 1 + min(r[o], 8)].decode('cp437', 'replace')

def put(r, o, s):
    b = s.encode('cp437')[:8]
    r[o] = len(b); r[o + 1:o + 9] = b.ljust(8, b'\0')

def main():
    d = sys.argv[1]; fix = '--fix' in sys.argv
    up = os.path.join(d, 'USERS.BBS'); pp = os.path.join(d, 'USERSPB.BBS')
    u = bytearray(open(up, 'rb').read()); p = bytearray(open(pp, 'rb').read())
    changes = 0
    for i in range(len(u) // USERS_REC):
        r = memoryview(u)[i * USERS_REC:(i + 1) * USERS_REC]
        name = pstr(bytes(r), 0) if False else bytes(r[1:1 + min(r[0], 35)]).decode('cp437', 'replace')
        vals = [(n, o, bytes(r[o + 1:o + 1 + min(r[o], 8)]).decode('cp437', 'replace')) for n, o in TEXT_DATES]
        for k, (n, o, v) in enumerate(vals):
            if OK.match(v):
                nxt = vals[k + 1][2] if k + 1 < len(vals) else ''
                if nxt and not OK.match(nxt) and nxt[:1].isdigit() and int(v[6:]) in range(10, 26):
                    y3 = int(v[6:]) * 10 + int(nxt[0])          # 12 + "6" -> 126 = 2026
                    if 100 <= y3 <= 155:
                        new = v[:6] + '%02d' % (y3 - 100)
                        print(f'{name}: {n} {v} -> {new} (2.30 wrote a 3-digit year)'); changes += 1
                        put(r, o, new); vals[k] = (n, o, new)
                continue
            print(f'{name}: {n} "{v}" is not a date -> 00-00-00'); changes += 1
            put(r, o, '00-00-00'); vals[k] = (n, o, '00-00-00')
    for i in range(len(p) // PB_REC):
        r = memoryview(p)[i * PB_REC:(i + 1) * PB_REC]
        name = bytes(r[0:36]).split(b'\0')[0].decode('cp437', 'replace')
        for n, o in PB_DATES:
            day, mon, yr = r[o], r[o + 1], r[o + 2]
            if day and 1 <= yr < 80:
                print(f'{name}: {n} {mon:02d}-{day:02d}-{1900 + yr} -> {2000 + yr}'); changes += 1
                r[o + 2] = yr + 100
    print(f'{changes} change(s)' + ('' if fix else ' (report only; --fix to write)'))
    if fix and changes:
        for f, data in ((up, u), (pp, p)):
            if not os.path.exists(f + '.pre-datefix'): shutil.copy2(f, f + '.pre-datefix')
            open(f, 'wb').write(data)

if __name__ == '__main__':
    main()
