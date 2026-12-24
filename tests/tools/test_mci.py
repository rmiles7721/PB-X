#!/usr/bin/env python3
"""mystic2pbx: the font and colour codes PB-X knows stay in converted screens"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools', 'mystic2pbx'))
import mci
text = 'A|SF03B|TF|LF|CD|LC|CY|CN\x1b[0;37 D\x1b[?33hZ\x1b[?7h\x1b[1;2;3;4t'
bad = 0
for pbx, mode, want in ((True, 'ans', 'A|SF03B|TF|LF|CD|LC|CY|CN\x1b[0;37 D\x1b[?33hZ'),
                        (True, 'asc', 'A03BZ'), (False, 'ans', 'A03BZ')):
    got = mci.convert(text, mode, {'bbs_name': 'X', 'pbx': pbx}, lambda *a: None)
    if got != want: bad = 1; print('FAIL', pbx, mode, repr(got))
sys.exit(bad)
