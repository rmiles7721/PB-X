#!/usr/bin/env python3
"""The list of themes in the settings (menu function 69): the order of PBX.INI [Themes], the number picks the theme beside it, Enter keeps the caller's.
run_themelist_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch
Everybody in here is made up."""
import os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True)
THEMES = {'ENGLISH': 'ProBoard', 'AAA': 'First Folder', 'MMM': 'Middle', 'ZZZ': 'Last Folder', 'SYS': 'Sysops Only'}
text = open(TH + '/ENGLISH.TXT', encoding='latin-1', newline='').read()
for t, n in THEMES.items():
    L = B + '/LANG/' + t; os.makedirs(L, exist_ok=True); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
    x, k = re.subn(r'(?m)^Name  .*?"[^"]*"', 'Name        = "%s"' % n, text, count=1); assert k == 1
    if t == 'SYS': x = re.sub(r'(?m)^Level  .*?\d+', 'Level       = 255', x, count=1)
    open('%s/%s.TXT' % (L, t), 'w', encoding='latin-1', newline='').write(x)
    subprocess.check_call([TXT, 'txt2lang', '%s/%s.TXT' % (L, t), '%s/%s.PBL' % (L, t)], stdout=subprocess.DEVNULL)
    open(L + '/TXTFILES/WHERE.ASC', 'w').write('\r\n<%s>\r\n' % t)
    open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 69 7 "" "" terminals=255\r\n2 5 7 "WHERE" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '25'], stdout=subprocess.DEVNULL)
INI = B + '/DATA/PBX.INI'; base = open(INI).read() if os.path.exists(INI) else ''
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
ANSI = re.compile(rb'\x1b\[[\d;]*[A-Za-z]')
class Call:
    def __init__(s):
        s.a, b = socket.socketpair(); s.a.settimeout(.2); s.got = b''
        s.p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
        s.until(b'last name'); s.type(b'Mia Mixed\r'); s.until(b'our password'); s.type(b'secret99\r'); check(s.menu() != b'', 'logged in')
    def type(s, t): s.a.sendall(t)
    def until(s, t, enter=False, secs=20):
        quiet, end = 0, time.time() + secs
        while not (m := re.search(t, s.got)) and time.time() < end:
            try: x = s.a.recv(65536); quiet = 0
            except socket.timeout:
                quiet += 1
                if enter and quiet % 5 == 0: s.type(b'\r')
                continue
            except OSError: break
            if not x: break
            s.got += ANSI.sub(b'', x)
        if not m: print('no %r in %r' % (t, s.got[-400:])); s.got = b''; return b''
        r, s.got = s.got[:m.end()], s.got[m.end():]; return r
    def menu(s): return s.until(b'PICK-ONE:', True)
    def list(s): s.type(b'1\r'); s.text = s.until(rb'\]: ?|language:'); return [(int(n), t.decode()) for n, t in re.findall(rb'(\d+)\W+((?:ProBoard|First Folder|Middle|Last Folder|Sysops Only))', s.text)]
    def pick(s, k): s.type(k + b'\r'); s.menu()
    def where(s): s.type(b'2\r'); m = re.search(rb'<(\w+)>', s.until(rb'<\w+>')); s.menu(); return m[1].decode() if m else ''
    def end(s):
        s.a.close()
        try: s.p.wait(20)
        except subprocess.TimeoutExpired: s.p.kill(); s.p.wait()
def names(*t): return [(i + 1, THEMES[x]) for i, x in enumerate(t)]
def ini(*t): open(INI, 'w').write(base + '\n[Themes]\n' + ''.join('Theme = %s\n' % x for x in t))
ini('ZZZ', 'SYS', 'GONE', 'AAA', 'MMM', 'ENGLISH')
c = Call()
try:
    l = c.list(); check(l == names('ZZZ', 'AAA', 'MMM', 'ENGLISH'), 'the order of [Themes], numbered on without the ones that are not there or not for the caller: %r' % l)
    check(b'[Enter/Current]' in c.text, 'the question says what Enter does: %r' % c.text[-40:])
    c.pick(b''); w = c.where(); check(w == 'ENGLISH', 'Enter keeps the theme (%s)' % w)
    for i, t in enumerate(('ZZZ', 'AAA', 'MMM')):
        c.list(); c.pick(b'%d' % (i + 1)); w = c.where(); check(w == t, '%d is the theme beside it (%s)' % (i + 1, w))
    c.list(); c.pick(b''); w = c.where(); check(w == 'MMM', 'Enter keeps the one just picked, not the default (%s)' % w)
    c.list(); c.pick(b'5'); w = c.where(); check(w == 'MMM', 'a number that is not in the list changes nothing (%s)' % w)
finally: c.end()
ini(); c = Call()
try:
    w = c.where(); check(w == 'MMM', 'the theme is there at the next call (%s)' % w)
    l = c.list(); check([n for n, t in l] == [1, 2, 3, 4] and {t for n, t in l} == {THEMES[x] for x in ('AAA', 'ENGLISH', 'MMM', 'ZZZ')}, 'no [Themes] lines: every theme, in the order on the disk: %r' % l)
finally: c.end()
print('%d failures' % fails); sys.exit(fails != 0)
