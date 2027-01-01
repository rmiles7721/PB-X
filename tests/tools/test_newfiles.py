#!/usr/bin/env python3
"""newfiles.py: areas by number, name, group and from a file; nothing is written without -w or after a mistake"""
import os, shutil, struct, subprocess, sys, tempfile
TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools', 'scripts', 'newfiles.py')
D = tempfile.mkdtemp(); P = D + '/FILECFG.PRO'; fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def rec(name, group, everywhere=0): return struct.pack('<80s80s80sHIBhhBB4sBBIBBB', name, b'', b'C:\\F\\', 10, 0, 0, 0, 0, 0, 0, bytes([0, group, 0, 0]), everywhere, 0, 0, 2, 1, 0)
def run(*a): r = subprocess.run([sys.executable, TOOL, '-D' + D, *a], capture_output=True, text=True); return r.returncode, r.stdout
def off(): d = open(P, 'rb').read(); return [i // 266 + 1 for i in range(0, len(d) // 266 * 266, 266) if d[i + 265] & 1]
try:
    was = rec(b'Utilities', 1) + rec(b'Simtel 1', 2) + rec(b'', 2) + rec(b'Simtel 2', 2, 1) + rec(b'BBS - Cracks', 1) + rec(b'OS/2 Apps', 3)
    open(P, 'wb').write(was)
    open(D + '/FGROUPS.PB', 'wb').write(b''.join(struct.pack('<80sHII10x', n, 0, 0, 0) for n in (b'All', b'Simtel CD', b'OS/2')))
    rc, t = run('no', '*crack*', '2'); check(rc == 0 and '2 of them would change to No' in t and off() == [], 'shows only ' + t)
    rc, t = run('no', '-w', '*crack*', '2-4'); check(rc == 0 and off() == [2, 4, 5] and open(D + '/FILECFG.BAK', 'rb').read() == was, 'a name and numbers ' + t)
    d = open(P, 'rb').read(); check(all(x == y or i % 266 == 265 for i, (x, y) in enumerate(zip(was, d))) and len(d) == len(was), 'nothing else changed')
    rc, t = run(); check('3 of 5 file areas say New files: No' in t, 'the list ' + t)
    rc, t = run('yes', '-w', '2-5'); check(off() == [], 'back to Yes ' + t)
    rc, t = run('no', '-w', 'group:simtel*'); check(off() == [2], 'a group: not the area that is in all of them ' + t)
    rc, t = run('no', '-w', '5', 'nothing like it'); check(rc == 1 and off() == [2] and 'no area fits' in t, 'a mistake: nothing written ' + t)
    open(D + '/l.txt', 'w').write('OS/2 Apps\n\n1\n'); rc, t = run('no', '-w', '@' + D + '/l.txt'); check(rc == 0 and off() == [1, 2, 6], 'from a file ' + t)
    open(D + '/l.txt', 'w').write('1\tUtilities\n6\tOS/2 apps \n'); rc, t = run('yes', '-w', '@' + D + '/l.txt'); check(rc == 0 and off() == [2], 'numbers with names ' + t)
    open(D + '/l.txt', 'w').write('1\tUtilities\n5\tSomething else\n'); rc, t = run('no', '-w', '@' + D + '/l.txt'); check(rc == 1 and off() == [2] and 'no area fits "5 Something else"' in t, 'another name there: nothing written ' + t)
    open(P, 'ab').write(b'x'); check(run('no', '-w', '5')[0] == 1 and off() == [2], 'a broken file is left alone')
finally: shutil.rmtree(D)
print('%d failed' % fails); sys.exit(1 if fails else 0)
