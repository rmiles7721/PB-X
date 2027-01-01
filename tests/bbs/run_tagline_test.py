#!/usr/bin/env python3
"""The quote window's first line ("On ..., ... said the following") and the tagline menu, in the real pbx: 80 and 40 columns, with the
theme's TAGLINES screen and without it, and without ANSI.  Also the
editor, the message list and the reader when the theme's 40 column screens are for 50 rows and the caller has 24 or 25.
run_tagline_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch [folder of theme files, screens saved as scratch/shots.pkl]
Everybody in here is made up."""
import os, pickle, re, shutil, socket, struct, subprocess, sys, time, zlib
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
THEMES = os.path.abspath(sys.argv[7]) if len(sys.argv) > 7 else None
s = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'run_msgart_test.py')).read(); exec(s[s.index('class Term:'):s.index('def same(')])   # the same terminal
PARTS = ('theme 80', 'theme 40', 'wide theme 40', 'own 80', 'own 40', 'no ansi', 'tall 40')
if not THEMES and 'PART' not in os.environ:       # all of them at the same time, each with its own board
    shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
    ps = [subprocess.Popen([sys.executable, '-u', __file__, *sys.argv[1:6], D + '/' + n.replace(' ', '-')], env=dict(os.environ, PART=n), stdout=subprocess.PIPE) for n in PARTS]
    outs = [p.communicate()[0] for p in ps]; sys.stdout.buffer.write(b''.join(outs)); sys.exit(any(p.returncode for p in ps))
PART = os.environ.get('PART', '')
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
low = lambda b: bytes(c + 32 if 65 <= c <= 90 else c for c in b)
crc = lambda b: zlib.crc32(low(b)) ^ 0xFFFFFFFF
NAME = b'Pat Poster With A Long Name Indeed'
def board(B):
    L = B + '/LANG/ENGLISH'; q = dict(stdout=subprocess.DEVNULL)
    subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L); os.makedirs(B + '/JAM', exist_ok=True)
    shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
    subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
    open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 82 7 "list /A=1" "" terminals=255\r\nB 21 7 "OFF /Q" "" terminals=255\r\n')
    open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
    subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '25', '', 'ansi'], **q)
    rec = open(B + '/MESSAGES.PB', 'rb').read(); r = bytearray(rec[:len(rec) // 2]); struct.pack_into('<HH', r, 0, 1, 1)
    r[4:85] = b'Talk'.ljust(81, b'\0'); r[88:169] = b'C:\\PB\\JAM\\A1'.ljust(81, b'\0'); struct.pack_into('<H', r, 170, 0); struct.pack_into('<H', r, 190, 255); open(B + '/MESSAGES.PB', 'wb').write(bytes(r))
    open(B + '/DATA/TAGLINES.DAT', 'wb').write(b''.join(b'%s\r\n' % t for t in TAGS))
TAGS = [(b'Tagline %03d ' % i + b'and some more words until the line is full ' * 2)[:75] if i % 3 else b'Tagline %03d' % i for i in range(1, 101)]
def base(B):
    f = b''.join(struct.pack('<HHI', k, 0, len(v)) + v for k, v in ((2, NAME), (3, b'All'), (6, b'Hello'), (4, b'1:2/3 1'))); t = b'First words\r\rLast words\r'; p = B + '/JAM/A1'
    open(p + '.JHR', 'wb').write(struct.pack('<4sIIIII1000x', b'JAM\0', 1, 1, 1, 0xFFFFFFFF, 1) + struct.pack('<4sHH17I', b'JAM\0', 1, 0, len(f), 0, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0, 0, 1750000000, 0, 1750000000, 1, 0x00800000, 0, 0, len(t), 0xFFFFFFFF, 0) + f)
    open(p + '.JDX', 'wb').write(struct.pack('<II', crc(b'All'), 1024)); open(p + '.JDT', 'wb').write(t); open(p + '.JLR', 'wb').write(b'')
def session(B, cols=80, ansi=True, high=25, late=False, start=(b'1\r', b'\r'), most=8):
    """logged in, the message open; gives the terminal, what sends keys, and everything that came"""
    base(B); a, b = socket.socketpair(); a.settimeout(.05); T = Term(high, late, cols); got = bytearray()
    p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw:%d:%d' % (cols, high)], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
    def pump(quiet=.15, secs=most):
        last = end = time.time(); end += secs
        while time.time() < end and time.time() - last < quiet:
            try: x = a.recv(65536)
            except socket.timeout: continue
            if not x: break
            last = time.time(); got.extend(x); T.feed(x)
            if b'\x1b[6n' in x: a.sendall(b'\x1b[%d;%dR' % (high, cols))
    def until(t, secs=20):
        end = time.time() + secs
        while t not in got and time.time() < end: pump(.1, .5); (b'PICK' in t and a.sendall(b'\r'))
        return t in got
    def key(k, wait=.15): a.sendall(k); pump(wait)
    try:
        until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(b'secret99\r')
        if not until(b'PICK-ONE:'): check(False, 'logged in: %r' % bytes(got[-300:])); return
        pump(.6)
        if not ansi: key(b'B\r', .5)
        got.clear(); T.odd.clear(); key(start[0], .5); [key(k) for k in start[1:]]; yield T, key, got
    finally:
        a.close()
        try: p.wait(10)
        except subprocess.TimeoutExpired: p.kill()
rows = lambda T: [T.text(y) for y in range(25)]
def bar(T, pat=r'Tagline (\d+)'):           # the rows with a tagline, and the one under the bar: the colour behind it is another one
    at = [(y, m) for y in range(25) for m in [re.search(pat, T.text(y))] if m]; bg = [T.c[y][m.start()][1] for y, m in at]
    lit = [i for i, c in enumerate(bg) if c and c[1] != '0']
    return [int(m[1]) for _, m in at], lit
def saved(B): return open(B + '/JAM/A1.JDT', 'rb').read()[len(b'First words\r\rLast words\r'):].replace(b'\n', b'')
HEADER = b'Pat Poster With A Long Name Indeed said the following...'
U, DN = b'\x1b[A', b'\x1b[B'
def write(key, quote): key(b'r'); key(b'\r'); key(b'\r'); key(b'\x11'); [key(k) for k in quote]; key(b'\x1b', .4); key(b'\x1a', .5)
def menu(B, cols, what):
    for T, key, got in session(B, cols):
        write(key, [DN, b'\r']); nums, lit = bar(T); r = rows(T)
        check(len(nums) > 5 and nums == list(range(nums[0], nums[0] + len(nums))) and len(lit) == 1, '%s: taglines around one under the bar: %r, %r' % (what, nums, lit))
        if not lit: print('\n'.join(r)); return
        check(0 < lit[0] < len(nums) - 1 or nums[0] == 1 or nums[-1] == 100, '%s: with ones above and below it' % what)
        check(all(x in '\n'.join(r) for x in ('Enter', 'Up/Down', 'Esc')), '%s: the keys are there' % what); head = [x for y, x in enumerate(r) if 'agline' not in x]
        n = nums[lit[0]]; key(U); n2, l2 = bar(T); check(n2[l2[0]] == max(1, n - 1), '%s: up: %r' % (what, (n, n2[l2[0]])))
        key(DN); key(DN); n3, l3 = bar(T); n3 = n3[l3[0]]; check(n3 == min(100, max(1, n - 1) + 2), '%s: down twice: %r' % (what, n3)); key(b'\r', .4)
        t = saved(B); check(b'\r... ' + TAGS[n3 - 1] + b'\r' in t + b'\r' and b'said the following' not in t and b'First words' in t, '%s: Enter takes it; the line above the quote was not picked: %r' % (what, t))
        check(not T.odd, '%s: %r' % (what, T.odd[:2]))
    firsts = set()
    for T, key, got in session(B, cols):
        write(key, [b'\r', b'\r']); key(b'\x1b[F'); nums, lit = bar(T); check(nums[-1] == 100 and lit == [len(nums) - 1], '%s: End' % what)
        key(b'042', .3); nums, lit = bar(T); check(nums[lit[0]] == 42 and '042' in '\n'.join(x for x in rows(T) if 'Tagline 0' not in x), '%s: typing searches, and shows what was typed: %r' % (what, nums[lit[0]]))
        for _ in range(6): key(b'\x12'); nums, lit = bar(T); firsts.add(nums[lit[0]])
        check(len(firsts) > 2, '%s: Ctrl-R, another one: %r' % (what, sorted(firsts))); key(b'\x1b', .6)
        t = saved(B); check(b'... Tag' not in t and b'First words' in t, '%s: Esc, none: %r' % (what, t))
        check(re.match(rb'On \d\d \w+ \d{4}, ' + HEADER.replace(b'.', rb'\.') + rb'\r\r \w+> First words', re.sub(rb'(?<=\w)\r(?=\w)', b' ', t)), '%s: the header line, picked, with an empty line after it: %r' % (what, t[:90]))
def quotes(B, cols):
    for T, key, got in session(B, cols):
        key(b'r'); key(b'\r'); key(b'\r'); before = [x for x in rows(T) if 'said the' in x]; key(b'\x11')
        r = rows(T); q = [y for y in range(25) if re.match(r'On \d\d', r[y])]; w = [y for y in range(25) if 'First words' in r[y]]
        check(not before and len(q) == 1 and w == [q[0] + 1] and T.c[q[0]][1][1][1] != '0' and T.c[w[0]][1][1][1] == '0', '%d columns: the header line is the first one to quote, under the bar: %r' % (cols, [r[y] for y in q + w]))
        key(b'\x1b', .4)
def tall(X):                                # a theme's 40 column screens, 45 rows high
    at = lambda y, t: b'\x1b[%d;1H%s' % (y, t); w = lambda n, *l: open(X + n, 'wb').write(b'\x1b[0m\x1b[2J' + b''.join(l))
    w('MSG_EDITOR.C40.ANS', at(1, b'THEME EDITOR'), at(41, b'THEME FOOT'), at(45, b'THEME END')); w('MSG_EDITOR_QUOTE.C40.ANS', at(24, b'THEME QUOTE'), at(40, b'THEME QFOOT'))
    open(X + 'MSG_EDITOR.C40.INI', 'w', newline='').write('[Coords]\r\nCoord1 = 1,6,7\r\nCoord2 = 39,40,7\r\nCoord3 = 1,22,7\r\nCoord4 = 1,25,7\r\nCoord5 = 1,39,31\r\nCoord6 = 1,43,7\r\n[Prompts]\r\nstr1 = |[X02|[Y02TO-FIELD\r\n')
    w('ANSIMLST.C40.ANS', at(1, b'THEME LIST'), at(9, b'|07|!1'), at(41, b'|!2'), at(45, b'|!3')); w('ANSIMRD.C40.ANS', at(1, b'THEME READER'), at(10, b'|07|!1'), at(42, b'|!2'), at(44, b'|!3'))
def editor(B, high):
    for T, key, got in session(B, 40, True, high):
        what = '40 x %d' % high; R = lambda: [T.text(y) for y in range(high)]; has = lambda t: [y for y, x in enumerate(R()) if t in x]; theirs = high >= 45
        check(bool(has('THEME READER')) == theirs and has('First words') and has('Last words'), '%s: the reader: %r' % (what, R()))
        key(b'r'); key(b'\r'); key(b'\r'); r = R()
        check(bool(has('THEME EDITOR')) == theirs and bool(has('TO-FIELD')) == theirs and (theirs or has('Pat Poster')), '%s: the editor: %r' % (what, r))
        key(b'Typed here'); y = has('Typed here'); check(len(y) == 1 and y[0] == (5 if theirs else 3), '%s: what is typed: %r' % (what, y)); key(b'\r')
        key(b'\x11'); q, f = has('On '), has('First words'); r = R()
        check(len(q) == 1 and f == [q[0] + 1] and bool(has('THEME QUOTE')) == theirs and T.c[q[0]][1][1][1] != '0' and len(has('Typed here')) == 1 and has('Typed here')[0] < q[0] - 1, '%s: the quote window, its bar on the first line: %r' % (what, r))
        key(DN); key(b'\r'); check(len(has('First words')) == 2, '%s: the line is in the message: %r' % (what, R())); key(b'\x1b', .4)
        check(len(has('First words')) == 1 and len(has('Typed here')) == 1 and bool(has('THEME EDITOR')) == theirs, '%s: back in the editor: %r' % (what, R()))
        for i in range(high): key(b'Line %02d\r' % i, .03)
        key(b'x', .3); r = R(); check(has('Line %02d' % (high - 1)) and (theirs or has('Pat Poster')), '%s: a long message scrolls inside the window: %r' % (what, r))
        check(not T.odd, '%s: %r' % (what, T.odd[:2]))
shutil.rmtree(D, ignore_errors=True); os.makedirs(D); B = D + '/PB'; board(B); X = B + '/LANG/ENGLISH/TXTFILES/'
if THEMES:
    shots = {}
    for t in sorted(os.listdir(THEMES)):
        shutil.copytree('%s/%s/TXTFILES' % (THEMES, t), X, dirs_exist_ok=True)
        for cols in (80, 40):
            for T, key, got in session(B, cols): write(key, [DN, b'\r']); shots[t, cols] = [list(r) for r in T.c]
    pickle.dump(shots, open(D + '/shots.pkl', 'wb')); sys.exit()
cols = 40 if PART.endswith('40') else 80
for f in os.listdir(X):                # which of the theme's files there are
    if f.startswith('TAGLINES.') and (PART.startswith(('own', 'no')) or (PART.startswith('wide') and '.C40' in f)): os.remove(X + f)
if PART.startswith('theme'): quotes(B, cols)
if PART == 'tall 40': tall(X); [editor(B, h) for h in (24, 25, 50)]
elif PART != 'no ansi': menu(B, cols, PART)
else:
  for T, key, got in session(B, 80, False):
      got.clear(); key(b'r'); key(b'\r'); key(b'\r'); key(b'\x11'); key(b'\r'); key(b'\r'); key(b'\x1b', .4); got.clear(); key(b'\x1a', .6)
      check(b'... Tagline' in got and b'random' in got and b'\x1b' not in got, 'no ANSI: one tagline and the question: %r' % bytes(got)); got.clear(); key(b'\r', .6); check(b'\r... Tagline' in saved(B), 'and Enter takes it %r' % saved(B))
print('%d failures' % fails); sys.exit(fails != 0)
