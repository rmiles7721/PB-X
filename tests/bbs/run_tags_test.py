#!/usr/bin/env python3
"""The tagged files a caller left (TAGLIST.PB: short names, TAGLIST.PBX: long ones) come back at login and after a door, however
many there are: with two or more short names the login crashed.
run_tags_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch"""
import os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'; os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B]); os.makedirs(L)
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 68 7 "" "" terminals=255\r\n2 7 7 "*N*Q%s/door" "" terminals=255\r\n' % D)
open(D + '/door', 'w').write('#!/bin/sh\necho x >>"%s/ran"\n' % D); os.chmod(D + '/door', 0o755)
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 100, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '100', 'Mia', 'ansi'], stdout=subprocess.DEVNULL)
with open(B + '/FILECFG.PRO', 'wb') as f: f.write(struct.pack('<80s80s80sHIBhhBB4sBBIB2x', b'Dir 1', b'C:\\PB\\FILES\\A1.BBS', b'C:\\PB\\FILES\\A1\\', 0, 0, 0, 0, 0, 0, 0, bytes(4), 0, 0, 0, 0))
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def entry(who, names): return who.encode().ljust(36, b'\0') + struct.pack('<H', len(names)) + b''.join(struct.pack('<13sH', n.encode(), 1) for n in names)
def call(short, long, named=None, size=''):
    """the tags as the list shows them after the login, and again after a door"""
    if os.path.exists(D + '/ran'): os.remove(D + '/ran')
    shorts = ['S%03d.ZIP' % i for i in range(short)]; longs = named or ['L%03d A long name.zip' % i for i in range(long)]; want = shorts + longs; got = b''; seen = []
    open(B + '/TAGLIST.PB', 'wb').write(entry('Ann Other', ['OTHER1.ZIP', 'OTHER2.ZIP']) + (entry('Mia Mixed', shorts) if short else b''))
    open(B + '/TAGLIST.PBX', 'w').write(''.join('Mia Mixed\t1\t%s\n' % n for n in longs))
    a, b = socket.socketpair(); a.settimeout(.2)
    p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw' + size], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
    def until(t, enter=False, secs=15):
        nonlocal got
        quiet, end = 0, time.time() + secs
        while not re.search(t, got) and time.time() < end:
            try: x = a.recv(65536); quiet = 0
            except socket.timeout:
                quiet += 1
                if enter and quiet % 5 == 0: a.sendall(b'\r')
                continue
            except OSError: break
            if not x: break
            got += x
            if b'\x1b[6n' in x: a.sendall(b'\x1b[24;80R')
        m = re.search(t, got)
        if not m: return None
        r, got = got[:m.end()], got[m.end():]; return r
    def tags():
        a.sendall(b'1\r'); t = until(rb'uit :|no files|No files') or b''; a.sendall(b'Q'); until(b'PICK-ONE:', True)
        t = re.sub(rb'\x1b\[[\d;]*[A-Za-z]', b'', t).decode('cp437'); seen.append(t); return re.findall(r'S\d{3}\.ZIP|L\d{3} A long name\.zip|OTHER\d\.ZIP', t)
    what = '%d short and %d long names' % (short, long)
    try:
        until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(b'secret99\r')
        ok = until(b'PICK-ONE:', True, 20) is not None; check(ok, what + ': logged in')
        if not ok: return
        if named: tags(); check_rows(seen[-1], 40 if size else 80); return
        t = tags(); check(t == want, what + ': all there, in order %s' % ('' if t == want else seen[-1]))
        a.sendall(b'2\r'); ok = until(b'PICK-ONE:', True, 20) is not None; check(ok and os.path.exists(D + '/ran'), what + ': back from a door')
        t = tags() if ok else []; check(t == want, what + ': all there after it %s' % ('' if t == want else t))
    except OSError: check(False, what + ': the program ended')
    finally: p.kill(); p.wait(); a.close()
for short, long in ((0, 0), (1, 0), (2, 0), (3, 0), (10, 0), (0, 3), (2, 2)): call(short, long)
# the list: names in full as far as the line goes, one line each, the columns in step
NAMES = ['S.ZIP', 'COUNTYWARS-98.zip', 'A Name Of Some Length (1994) (Disk 1 of 2).zip', 'x' * 90 + '.tar.gz']
def check_rows(t, wide):
    rows = [r.rstrip() for r in t.replace('\r', '').split('\n') if re.match(r'\s+\d+ - ', r)]; print('\n'.join(rows))
    check(len(rows) == 4 and max(map(len, rows)) < wide, '%d columns: a line for each file, %s wide' % (wide, [len(r) for r in rows]))
    check(len(rows) == 4 and 'COUNTYWARS-98.zip ' in rows[1] and (wide < 80 or NAMES[2] + ' ' in rows[2]) and '..' in rows[3] and 'tar.gz' in rows[3], 'the names, and the end of one that is too long')
    check(len(rows) == 4 and len({r.rindex(' (') for r in rows}) == 1, 'in step')
call(0, 4, NAMES); call(0, 4, NAMES, ':40:25')
print('%d failed' % fails); sys.exit(1 if fails else 0)
