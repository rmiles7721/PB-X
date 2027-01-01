#!/usr/bin/env python3
"""A screen with lines that fill the whole width and a moving prompt (|AN) below them, in the real pbx: on a terminal that goes to the
next row at once after the last column and on one that waits for the next character, the screen is the same and the prompt is there once.
run_fullwidth_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch"""
import os, sys
os.environ['PART'] = 'board only'
F = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'run_tagline_test.py')
s = open(F).read(); __file__ = F; exec(s[:s.index('def tall(X)')])            # the same board, caller and terminal
shutil.rmtree(D, ignore_errors=True); os.makedirs(D); B = D + '/PB'; board(B); L = B + '/LANG/ENGLISH'; X = L + '/TXTFILES/'
t = open(L + '/ENGLISH.TXT', 'rb').read(); t, n = re.subn(rb'(?m)^(006 .*?"" )".*?"(\r?)$', rb'\1"|ANMOVES|"\2', t); assert n == 1
open(L + '/ENGLISH.TXT', 'wb').write(t); subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(X + 'MOVES.ANM', 'wb').write(b'100\r\n|[X10[  GO ON  ]\r\n|[X10 [ GO ON ] \r\n')
m = open(L + '/MENUS/TOP.MNU', newline='').read(); open(L + '/MENUS/TOP.MNU', 'w', newline='').write(m.replace('1 82 7 "list /A=1"', '1 5 7 "WIDE"'))
for cols in (80, 40):
    full = lambda c: c * cols
    for name, text, row in (('top', b'\x1b[0m\x1b[2J\x1b[1;1H' + full(b'=') + b'\r\nTitle\r\n\x1b[1;31m' + full(b'-') + b'\x1b[0m\r\n' + full(b'#') + b'goes on\r\nLast words\r\n|PA', 6),
                            ('bottom', b'\x1b[0m\x1b[2J\x1b[20;1HTitle\r\n' + b''.join(full(b'%d' % i) + b'\r\n' for i in range(7)) + b'Last words\r\n|PA', 24)):
        open(X + 'WIDE.ANS', 'wb').write(text); open(X + 'WIDE.C40.ANS', 'wb').write(text); got2 = []
        for late in (False, True):
            for T, key, got in session(B, cols, late=late, start=(b'1\r',), most=1.5):
                r = [T.text(y) for y in range(25)]; got2.append(r); at = [y for y in range(25) if 'GO ON' in r[y]]; w = [y for y in range(25) if 'Last words' in r[y]]
                check(at == [row] and w == [row - 1] and not T.odd, '%d columns, %s, %s: the prompt once, below the text: %r, %r' % (cols, name, 'waits' if late else 'at once', at, w if at == [row] else r))
        if name == 'top': check(len(got2) == 2 and [x.replace('[  GO ON  ]', ' [ GO ON ]') for x in got2[0]] == [x.replace('[  GO ON  ]', ' [ GO ON ]') for x in got2[1]] and got2[0][1] == 'Title', '%d columns: the same on both terminals' % cols)
print('%d failures' % fails); sys.exit(fails != 0)
