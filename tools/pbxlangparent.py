#!/usr/bin/env python3
"""pbxlangparent.py - show or set the language a ProBoard language falls
back to (PB-X), the same field as pbxcfg's "Falls back to".

    pbxlangparent.py C:\\PB\\MOON.PBL            show
    pbxlangparent.py C:\\PB\\MOON.PBL OZ         set (OZ.PBL)
    pbxlangparent.py C:\\PB\\MOON.PBL -          clear
"""
import sys
EXTRA = 41 + 1 + 2 + 4 + 61 + 61 + 61 + 81 + 1     # LanguageFile.extra
p = sys.argv[1]
d = bytearray(open(p, 'rb').read())
cur = d[EXTRA + 2:EXTRA + 11].split(b'\0')[0].decode() if d[EXTRA:EXTRA + 2] == b'PX' else ''
if len(sys.argv) < 3:
    print(f'{p}: falls back to {cur or "(nothing - the system menus/screens)"}')
    sys.exit(0)
new = '' if sys.argv[2] == '-' else sys.argv[2].upper()[:8]
d[EXTRA:EXTRA + 11] = (b'PX' + new.encode().ljust(9, b'\0')) if new else b'\0' * 11
open(p, 'wb').write(d)
print(f'{p}: falls back to {new or "(nothing)"} (was {cur or "nothing"})')
