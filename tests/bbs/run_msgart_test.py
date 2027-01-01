#!/usr/bin/env python3
"""ANSI pictures in the Message Center's reader and long subjects in its list, in the real pbx, on a terminal that goes to the
next line right after column 80 and on one that waits.
run_msgart_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch [messages.bin [theme-files-folder]]
messages.bin (number, length, text ...): only looks whether the frame around each of those stays whole, and saves the screens."""
import os, re, shutil, socket, struct, subprocess, sys, time, zlib
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
EXTRA = sys.argv[7] if len(sys.argv) > 7 else None
THEME = sys.argv[8] if len(sys.argv) > 8 else None
if not EXTRA and 'LATE' not in os.environ:       # both kinds of terminal at the same time
    shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
    ps = [subprocess.Popen([sys.executable, '-u', __file__, *sys.argv[1:6], D + '/' + l], env=dict(os.environ, LATE=l), stdout=subprocess.PIPE) for l in '01']
    outs = [p.communicate()[0] for p in ps]; sys.stdout.buffer.write(b''.join(outs)); sys.exit(any(p.returncode for p in ps))
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok

class Term:
    """the caller's screen; late: the cursor waits in column 80 until the next character"""
    def __init__(s, rows=25, late=False, cols=80): s.h, s.w, s.late = rows, cols, late; s.x = s.y = s.sx = s.sy = 0; s.a = '0'; s.wait = False; s.pend = b''; s.odd = []; s.c = [[(32, '')] * cols for _ in range(rows)]; s.rgb = None
    def down(s):
        if s.y < s.h - 1: s.y += 1
        else: s.c = s.c[1:] + [[(32, '')] * s.w]
    def attr(s, p):
        for v in p.split(';'): s.a = '0' if v in ('', '0') else s.a + ';' + v
    def feed(s, data):
        d = s.pend + data; i = 0; s.pend = b''
        while i < len(d):
            c = d[i]
            if c == 27:
                m = re.compile(rb'\x1b\[([0-9;?]*)( ?)([@-~])').match(d, i)
                if not m:
                    if len(d) - i < 40 and re.fullmatch(rb'\x1b(\[[0-9;? ]*)?', d[i:]): s.pend = d[i:]; return
                    s.odd.append(d[i:i + 8]); i += 2; continue
                p, sp, f = m[1].decode(), m[2], m[3].decode(); i = m.end(); n = [int(v or 0) for v in p.replace('?', '').split(';')] if p else [0]; k = max(1, n[0])
                if f == 'm': s.attr(p); continue
                s.wait = False
                if f in 'Hf': s.y = min(k, s.h) - 1; s.x = min(max(1, n[1] if len(n) > 1 else 1), s.w) - 1
                elif f == 'A': s.y = max(0, s.y - k)
                elif f == 'B': s.y = min(s.h - 1, s.y + k)
                elif f == 'C': s.x = min(s.w - 1, s.x + k)
                elif f == 'D': s.x = max(0, s.x - k)
                elif f == 'G': s.x = min(k, s.w) - 1
                elif f == 'd': s.y = min(k, s.h) - 1
                elif f == 's': s.sx, s.sy = s.x, s.y
                elif f == 'u': s.x, s.y = s.sx, s.sy
                elif f == 'K': s.c[s.y][s.x:] = [(32, s.col())] * (s.w - s.x)
                elif f == 'J' and n[0] == 2: s.c = [[(32, '')] * s.w for _ in range(s.h)]; s.x = s.y = 0
                elif sp or (f in 'hl' and p.startswith('?')) or f in 'nct': pass
                else: s.odd.append(m[0])
                continue
            i += 1
            if c == 13: s.x = 0; s.wait = False
            elif c == 10: s.down(); s.wait = False
            elif c == 8: s.x = max(0, s.x - 1)
            elif c == 12: s.c = [[(32, '')] * s.w for _ in range(s.h)]; s.x = s.y = 0
            elif c == 9: s.x = min(s.w - 1, s.x // 8 * 8 + 8)
            elif c in (0, 7, 5): s.odd.append(bytes([c])) if c else None
            else:
                if s.wait: s.wait = False; s.x = 0; s.down()
                s.c[s.y][s.x] = (c, s.col())
                if s.x < s.w - 1: s.x += 1
                elif s.late: s.wait = True
                else: s.x = 0; s.down()
    def col(s):
        """what a cell looks like: text and background colour, blinking"""
        f, b, fl, v = '7', '0', set(), s.a.split(';'); i = 0
        while i < len(v):
            x = int(v[i])
            if x == 0: f, b, fl = '7', '0', set()
            elif x in (1, 5, 7): fl.add(x)
            elif 30 <= x < 38: f = str(x - 30)
            elif 40 <= x < 48: b = str(x - 40)
            elif x >= 100: b = str(x - 92)
            elif x in (38, 48):
                k = 3 if v[i + 1] == '5' else 5; z = '/'.join(v[i + 1:i + k]); i += k - 1
                if x == 38: f = z
                else: b = z
            i += 1
        return f, b, tuple(sorted(fl))
    def text(s, y): return bytes(c for c, _ in s.c[y]).decode('cp437').rstrip()
def same(a, b):          # an empty place has only its background
    return a[0] == b[0] and (a[1] == b[1] or (a[0] == 32 and (a[1] or ('7', '0', ()))[1] == (b[1] or ('7', '0', ()))[1]))

low = lambda b: bytes(c + 32 if 65 <= c <= 90 else c for c in b)
crc = lambda b: zlib.crc32(low(b)) ^ 0xFFFFFFFF
def base(path, msgs, lastread=None):
    hr = bytearray(struct.pack('<4sIIIII1000x', b'JAM\0', 1, 1, len(msgs), 0xFFFFFFFF, 1)); dx = bytearray(); dt = bytearray()
    for i, (frm, to, subj, text) in enumerate(msgs):
        sf = b''.join(struct.pack('<HHI', k, 0, len(v)) + v for k, v in ((2, frm), (3, to), (6, subj), (4, b'1:2/3 %08x' % i), (2001, b'1/2 3 4'), (2002, b'1/2')))
        dx += struct.pack('<II', crc(to), len(hr))
        hr += struct.pack('<4sHH17I', b'JAM\0', 1, 0, len(sf), 0, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0, 0, 1750000000, 0, 1750000000, 1 + i, 0x00800000, 0, len(dt), len(text), 0xFFFFFFFF, 0) + sf
        dt += text
    for e, b in (('.JHR', hr), ('.JDX', dx), ('.JDT', dt)): open(path + e, 'wb').write(b)
    open(path + '.JLR', 'wb').write(b'' if lastread is None else struct.pack('<IIII', crc(b'Mia Mixed'), crc(b'Mia Mixed'), lastread, lastread))

FULL = b'\xdb' * 80
def split(rows):         # as the programs that post pictures do: a row in two pieces, the second put back in place
    o = b''
    for r in rows: o += b'\x1b[1;44m' + r[:33] + b'\r\x1b[A\x1b[33C\x1b[0;36m' + r[33:] + b'\x1b[B\x1b[%dD' % len(r)
    return o
PIC = [bytes([65 + i]) * 70 for i in range(20)]
PLAIN = b'Dear all,\r\r' + b'words and words ' * 12 + b'\r\r PP> quoted line\r12345\r\r--- Nobody\r * Origin: Nowhere (1:2/3)\r'
MSGS = [  # name, from, to, subject, text
 ('split rows', b'A writer', b'All', b'Split', b'\x1b[0m\x1b[1;1H' + split(PIC) + b'\r\r--- Nobody\r * Origin: Nowhere (1:2/3)\r'),
 ('80 wide, each with a line end', b'A writer with quite a long name', b'A reader whose name is long too', b'A subject line that is a lot longer than its column in the list', b'\r'.join([b'\x1b[31m' + FULL, b'\x1b[32m' + FULL, b'\x1b[33m' + FULL[:40]]) + b'\r'),
 ('80 wide, running on', b'A writer', b'All', b'Full', b'\x1b[31m' + FULL + b'\x1b[32m' + FULL + b'\x1b[33m' + FULL + b'\r'),
 ('plain', b'A writer', b'All', b'Plain', PLAIN),
 ('nasty', b'A\x1b[2Jwriter', b'All\x07', b'Bad \x1b[5;5Hsubject\x0c', b'Text in front\r\x1b]0;title\x07\x1b[2J\x1b[31mred\x1b[5n\x1bc\x1b[6n\x1b[?1049h\x1b[99;99H\x1b[1;1Hx\x1b[25;80Hcorner\x1b[s\r\x1b[u\x1b[MABC\x0e\x05\x07end\x1b[4;5r\x1b[!p\r\x1b[1;31'),
 ('control characters, no codes', b'A writer', b'All', b'Control', b'one\x0ctwo\x07\x05three\x08\x0e\r'),
 ('colours', b'A writer', b'All', b'Colours', b'\x1b[38;5;200mA\x1b[48;2;1;2;3mB\x1b[0m\x1b[1;10;20;30tC\x1b[0m\x1b[93mD\x1b[7;5mE\x1b[0mF\r' + b'\x1b[32m' + b'green words ' * 12 + b'\x1b[0m\r'),
]
if EXTRA:
    s = open(EXTRA, 'rb').read(); p = 0; MSGS = []
    while p < len(s): n, l = struct.unpack_from('<II', s, p); MSGS.append((str(n), b'Somebody', b'All', b'Number %d' % n, s[p + 8:p + 8 + l])); p += 8 + l

shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'; os.makedirs(D); q = dict(stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
t = open(TH + '/ENGLISH.TXT', encoding='latin-1', newline='').read().rstrip('\r\n') + '\r\n'
t += '410 MC_INDEX_LINE                    7  15   0   2 "" "|12|&5|07|$L05|&1 |$R39|&2 |$R15|&3 |$R15|&4"\r\n411 MC_INDEX_LINE_BAR                7  15   0   2 "" "|16|12|&5|08|23|$L05|&1|16|07 |$R39|&2 |$R15|&3 |$R15|&4"\r\n'
open(L + '/ENGLISH.TXT', 'w', encoding='latin-1', newline='').write(t)
if THEME: [shutil.copy(THEME + '/' + f, L + '/TXTFILES') for f in os.listdir(THEME)]
else:
    HEAD = [b'=' * 79, b'Title |$T16|&3', b'To    |$T16|&2', b'From  |$T16|&1', b'=' * 79]
    open(L + '/TXTFILES/ANSIMRD.ANS', 'wb').write(b'\x1b[2J' + b'\r\n'.join(HEAD) + b'\r\n|!1' + b'\x1b[19;1H|!2\x1b[20;1H' + b'-' * 79 + b'\r\nfooter')
    open(L + '/TXTFILES/ANSIMLST.ANS', 'wb').write(b'\x1b[2JList\x1b[3;1H|!1\x1b[20;1H|!2\x1b[22;1Hfooter|!3')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 82 7 "list /A=1" "" terminals=255\r\n2 82 7 "scanall" "" terminals=255\r\n3 82 7 "scanme" "" terminals=255\r\n4 82 7 "list /A=3" "" terminals=255\r\n5 82 7 "areas index" "" terminals=255\r\n6 82 7 "scanarea" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '25', '', 'ansi'], **q)
rec = open(B + '/MESSAGES.PB', 'rb').read(); r = bytearray(rec[:len(rec) // 2]); struct.pack_into('<HH', r, 0, 1, 1); os.makedirs(B + '/JAM', exist_ok=True)
r[4:85] = b'Pictures'.ljust(81, b'\0'); r[88:169] = b'C:\\PB\\JAM\\A1'.ljust(81, b'\0'); struct.pack_into('<H', r, 170, 0); struct.pack_into('<H', r, 190, 255)
r2 = bytearray(r); struct.pack_into('<HH', r2, 0, 2, 2); r2[4:85] = b'Long'.ljust(81, b'\0'); r2[88:169] = b'C:\\PB\\JAM\\A2'.ljust(81, b'\0'); r3 = bytearray(r); struct.pack_into('<HH', r3, 0, 3, 3); r3[4:85] = b'Robots'.ljust(81, b'\0'); r3[88:169] = b'C:\\PB\\JAM\\A3'.ljust(81, b'\0'); r3[270:306] = b'Mia Mixed'.ljust(36, b'\0'); r2[-1] = 1      # she is the third one's sysop: V; mandatory: always scanned
open(B + '/MESSAGES.PB', 'wb').write(bytes(r + r2 + r3))

def ideal(text):
    """the picture on an endless screen that waits in column 80"""
    t = Term(400, True); t.feed(re.sub(rb'\r\n?', b'\r\n', text)); return t.c

N = 100; NEW = 61          # the second area: all subjects too long, new from number 61 on, every tenth to the caller
LONG = [(b'Writer %d with a name that goes on' % n, b'Mia Mixed' if n % 10 == 0 else b'Everybody who reads this area', b'Number %d and a subject that is much longer than the column it is in, really' % n, b'Text of %d\r' % n) for n in range(1, N + 1)]
ROBOT = [(b'UA9278SWL test robot', (b'ROBERT WOLFE', b'Stephen Atkins')[n % 2], b'Re: test', b'Robot %d\rSEEN-BY: 7/8\r' % n) for n in range(40)]      # exactly 80 columns, or more, uncut
def session(late, start=b'1\r'):
    base(B + '/JAM/A1', [m[1:] for m in MSGS], len(MSGS) if start != b'1\r' else None); base(B + '/JAM/A2', LONG, NEW - 1); base(B + '/JAM/A3', ROBOT, len(ROBOT))
    a, b = socket.socketpair(); a.settimeout(.05); T = Term(25, late); got = b''
    p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **q); b.close()
    def pump(quiet=.06 if EXTRA else .12, secs=8):
        nonlocal got
        last = end = time.time(); end += secs
        while time.time() < end and time.time() - last < quiet:
            try: x = a.recv(65536)
            except socket.timeout: continue
            if not x: break
            last = time.time(); got += x; T.feed(x)
            if b'\x1b[6n' in x: a.sendall(b'\x1b[25;80R')
    def key(k): a.sendall(k); pump()
    def until(t, secs=20):
        end = time.time() + secs
        while t not in got and time.time() < end: pump(.1, .5); (b'PICK' in t and a.sendall(b'\r'))
        return t in got
    try:
        until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(b'secret99\r')
        check(until(b'PICK-ONE:'), 'logged in'); pump(); pump(.6); got = b''; T.odd.clear(); key(start); pump(.8)
        if os.environ.get('DBG'): print(got)
        yield T, key
        key(b'\x1b'); pump()
    finally:
        a.close()
        try: p.wait(10)
        except subprocess.TimeoutExpired: p.kill()

def frame(T, y1, y2): return [T.c[y] for y in range(25) if not y1 <= y <= y2]
def eq(a, b): return all(same(x, y) for r, s in zip(a, b) for x, y in zip(r, s))
W1, W2 = 5, 18           # the text window, from 0
if EXTRA:
    import pickle
    W1, W2 = int(os.environ.get('W1', 7)), int(os.environ.get('W2', 20)); shots = {}
    for T, key in session(False):
        key(b'\x1b[H'); key(b'\r'); base_frame = None
        for i, m in enumerate(MSGS):
            f = frame(T, W1, W2); blank = [y for y in range(25) if not W1 <= y <= W2]
            shot = [[list(r) for r in T.c]]
            # the header's own fields differ; everything else is the first message's
            t = [bytes(c for c, _ in r) for r in f]; t = [re.sub(rb'\d+|Somebody|Number', b'#', x) for x in t]
            if base_frame is None: base_frame = t
            bad = [blank[k] for k in range(len(t)) if t[k].rstrip() != base_frame[k].rstrip() and re.sub(rb'[# ]', b'', t[k]) != re.sub(rb'[# ]', b'', base_frame[k])]
            if bad or T.odd: check(False, '%s: frame rows %r, codes %r' % (m[0], bad, T.odd[:3])); T.odd.clear()
            if b'\x1b' in m[4]:
                key(b'z'); shot.append([list(r) for r in T.c]); key(b'q')
            shots[m[0]] = shot; key(b'n')
    pickle.dump(shots, open(D + '/shots.pkl', 'wb')); print(len(shots), 'messages,', fails, 'failures'); sys.exit(fails != 0)

for late in (os.environ['LATE'] == '1',):
    print('--- a terminal that %s in column 80' % ('waits' if late else 'goes on')); n = {m[0]: m for m in MSGS}
    for T, key in session(late):
        rows = [T.text(2 + i) for i in range(len(MSGS))]
        check(rows[1] == '*    2 A subject line that is a lot longer tha A writer with q A reader whose', 'long subject and names cut to their columns: %r' % rows[1])
        check(all(r[46:55] in (' A writer', ' A<[2Jwri') for r in rows) and T.text(21) == 'footer' and not T.odd, 'the list in line: %r %r' % (rows[4], T.odd))
        key(b'\x1b[H'); key(b'\r'); first = frame(T, W1, W2)
        def fr(what): check(T.text(0) == '=' * 79 and T.text(4) == '=' * 79 and T.text(19) == '-' * 79 and T.text(20) == 'footer' and T.text(1).startswith('Title') and not T.odd, what + ': header and footer whole %r' % T.odd[:3]); T.odd.clear()
        I = ideal(b'\x1b[0m\x1b[1;1H' + split(PIC))
        check(eq(T.c[W1:W2 + 1], I[:14]) and T.text(W1) == 'A' * 70, 'split rows: as drawn'); fr('split rows')
        key(b' '); check(eq(T.c[W1:W1 + 6], I[14:20]) and T.text(W1 + 8) == '--- Nobody' and T.text(W1 + 9).startswith(' * Origin'), 'its second page'); fr('second page')
        key(b'\x1b[A'); check(eq(T.c[W1:W1 + 7], I[13:20]), 'up a line')
        key(b'z'); check(eq(T.c[:20], I[:20]) and T.text(22) == '--- Nobody', 'Z: the whole picture'); key(b'x'); fr('back from it')
        key(b'n'); check(all(T.c[W1 + r][79][0] == 0xDB and T.c[W1 + r][0][1][0] == str(1 + r) for r in (0, 1)) and T.c[W1 + 2][39][0] == 0xDB and T.text(W1 + 3) == '', '80 wide with line ends: no gaps'); fr('80 wide')
        key(b'n'); check(all(T.c[W1 + r][79][0] == 0xDB and T.c[W1 + r][0][1][0] == str(1 + r) for r in (0, 1, 2)), '80 wide, running on'); fr('running on')
        key(b'n'); got = [T.text(y) for y in range(W1, W2 + 1)]
        check(got[:2] == ['Dear all,', ''] and ' '.join(got[2:5]) == ('words and words ' * 12).strip() and max(map(len, got)) <= 79 and got[5:9] == ['', ' PP> quoted line', '12345', ''] and got[9] == '--- Nobody' and T.c[W1 + 6][1][1][0] == '3', 'plain text as before %r' % got); fr('plain')
        key(b'n'); got = [T.text(y) for y in range(W1, W2 + 1)]
        check(got[0] == 'Text in front' and got[1].startswith('x') and 'BAD' not in got, 'codes that do other things are not passed on: %r' % got[:5]); fr('nasty')
        key(b'n'); check(T.text(W1).startswith('one*two'), 'control characters: %r' % T.text(W1)); fr('control')
        key(b'n'); c = T.c[W1]; check([x[1][0] for x in c[:6]] == ['5/200', '5/200', '2/10/20/30', '3', '3', '7'] and c[1][1][1] == '2/1/2/3' and c[3][1][2] == (1,) and c[5][1] == ('7', '0', ()), '256 and 24 bit colours: %r' % c[:6])
        check(T.text(W1 + 1) + ' ' + T.text(W1 + 2) == ('green words ' * 12).strip() and len(T.text(W1 + 1)) <= 79, 'coloured text breaks between words'); fr('colours')
    ROWS = 18; full = lambda n: '%s%5d %s %s %s' % ('*' if n > mark else ' ', n, LONG[n - 1][2].decode()[:39], LONG[n - 1][0].decode()[:15], LONG[n - 1][1].decode()[:15].rstrip())
    def shows(T, first, at, what, last=N):
        r = [T.text(2 + i) for i in range(ROWS)]; w = [full(n).rstrip() if n <= last else '' for n in range(first, first + ROWS)]
        bar = [i for i in range(ROWS) if T.c[2 + i][3][1] and T.c[2 + i][3][1][1] != '0']
        check(r == w and bar == [at - first] and T.text(21) == 'footer' and T.text(0) == 'List', '%s: %d at the top, the bar on %d' % (what, first, at) + ('' if r == w and bar == [at - first] else ' %r %r' % (bar, [x for x in zip(r, w) if x[0] != x[1]][:3])))
    print('the keys of the list, in a new message scan'); mark = NEW - 1; U, DN, L, R = b'\x1b[A', b'\x1b[B', b'\x1b[D', b'\x1b[C'
    for T, key in session(late, b'2\r'):
        shows(T, 61, 61, 'the scan starts at the first new one')
        key(R); shows(T, 79, 79, 'Right'); key(R); shows(T, 83, 97, 'Right again, the last page'); key(R); shows(T, 83, 100, 'Right at the end'); key(R); shows(T, 83, 100, 'and once more')
        key(U); shows(T, 83, 99, 'Up'); key(DN); shows(T, 83, 100, 'Down'); key(DN); shows(T, 83, 100, 'Down at the end')
        key(L); shows(T, 65, 82, 'Left'); key(b'\x1b[5~'); shows(T, 47, 64, 'Page up, into the older ones'); key(b'\x1b[6~'); shows(T, 65, 82, 'Page down')
        key(b'\x1b[H'); shows(T, 43, 43, 'Home') if T.text(2).split()[0] == '43' else check(False, 'Home %r' % T.text(2))
        key(U); shows(T, 42, 42, 'Up from there'); key(b'\x1b[H'); key(b'\x1b[H'); shows(T, 1, 1, 'Home twice: the first message'); key(U); shows(T, 1, 1, 'Up at the very top'); key(b'\x1b[F'); shows(T, 83, 100, 'End')
    for T, key in session(late, b'2\r'):
        key(U); shows(T, 60, 60, 'Up from the first new one'); key(U); shows(T, 59, 59, 'and again')
        key(b'\r'); check(T.text(W1) == 'Text of 59', 'an old one is read: %r' % T.text(W1)); key(b'l'); shows(T, 59, 59, 'back: nothing old became new')
        key(b'j'); key(b'5\r'); shows(T, 5, 5, 'J to an old one') if T.text(2).split()[0:1] == ['5'] else check('     5 ' in [T.text(2 + i)[:7] for i in range(ROWS)], 'J to an old one: %r' % T.text(2))
    for T, key in session(late, b'2\r'):
        key(b'\r'); check(T.text(W1) == 'Text of 61', 'read the first new one'); key(b'p'); check(T.text(W1) == 'Text of 60', 'P: the one before it %r' % T.text(W1)); key(b'p'); key(L); check(T.text(W1) == 'Text of 58', 'P, Left: further back'); key(b'n'); key(R); check(T.text(W1) == 'Text of 60', 'N, Right: forward'); key(b'l'); mark = 61; shows(T, 58, 60, 'the list after it'); mark = NEW - 1
    for T, key in session(late, b'3\r'):
        w = lambda: [T.text(2 + i)[:6].strip('* ') for i in range(ROWS)]
        check(w()[:5] == ['70', '80', '90', '100', ''], 'new ones to the caller: %r' % w()[:6]); key(U); key(b'\x1b[H'); check(w()[:11] == [str(n) for n in range(10, 101, 10)] + [''], 'and the older ones to the caller: %r' % w())
    print('arrowing over names that are too long')
    for T, key in session(late, b'4\r'):
        w = lambda a: [('%6d %-39s %s %s' % (n, 'Re: test', 'UA9278SWL test ', ('ROBERT WOLFE', 'Stephen Atkins')[(n - 1) % 2])).rstrip() for n in range(a, a + ROWS)]
        for what, k in (('Up', U * 21), ('Down', DN * 25), ('Left', L), ('Up', U * 30), ('Down', DN * 5)):
            for c in re.findall(rb'\x1b\[.', k): key(c)
            r = [T.text(2 + i) for i in range(ROWS)]; n = int(r[0].split()[0]); check(r == w(n) and T.text(21) == 'footer' and T.text(0) == 'List', '%s %d times: every row there, from %d %r' % (what, len(k) // 3, n, [x for x in zip(r, w(n)) if x[0] != x[1]][:2]))
    print('after the last message')
    ask = lambda T: any('Post a message here?' in T.text(y) for y in range(25)); menu = lambda T: any('PICK-ONE' in T.text(y) for y in range(25))
    for T, key in session(late, b'4\r'):
        key(b'\x1b[F'); key(b'\r'); check(T.text(W1) == 'Robot 39' and not ask(T), 'the last one is read'); key(b'n'); check(ask(T), 'then the question'); key(b'n'); check(menu(T), 'No, one area: the menu')
        key(b'4\r'); key(b'\r'); key(b' '); check(ask(T), 'Space asks too'); key(b'y'); check(not menu(T) and any('To' in T.text(y) for y in range(25)), 'Yes: a new message %r' % [T.text(y) for y in range(20, 25)])
    for T, key in session(late, b'5\r'):
        key(b'\x1b[F'); key(b'\r'); key(b'\x1b[F'); key(b'\r'); key(b'n'); check(ask(T), 'from the area index: asked'); key(b'n'); check(menu(T), 'No: the menu')
    for T, key in session(late, b'2\r'):
        key(b'\x1b[F'); key(b'\r'); key(b'n'); check(ask(T), 'a scan: asked'); key(b'\r'); check(not ask(T), 'No with Enter: goes on')
    for T, key in session(late, b'5\r'):          # scanarea: the area picked in the index
        key(b'\x1b[H'); key(b'\r'); key(b'\x1b'); key(b'\x1b'); check(menu(T), 'Quit, Quit: the menu')
        key(b'6\r'); shows(T, 61, 61, 'scanarea: the new ones of that area'); key(b'\x1b[F'); key(b'\r'); key(b'n'); check(ask(T), 'asked'); key(b'n'); check(menu(T), 'No: the menu')
        key(b'6\r'); check(any('No new messages' in T.text(y) for y in range(25)), 'scanarea again: nothing new')
    for T, key in session(late, b'3\r'):
        key(b'\x1b[F'); key(b'\r'); key(b'n'); check(not ask(T), 'the scan of messages to the caller: not asked')
    print('posting and replying'); scr = lambda T: [T.text(y) for y in range(25)]
    for T, key in session(late, b'2\r'):
        key(b'e'); key(b'\r'); key(b'\r'); key(b' ')
        shows(T, 61, 61, 'E and nothing written, in a scan: the same list'); key(U); shows(T, 60, 60, 'and one older one above it')
    for T, key in session(late, b'4\r'):
        key(b'\x1b[F'); key(b'\r'); key(b'n'); key(b'y')
        key(b'All\r'); key(b'Mine\r'); key(b'\r'); key(b'Hello there\r')      # not private
        key(b'\x1a'); time.sleep(.3); key(b'')
        check(T.text(W1) == 'Hello there' and not menu(T) and not ask(T), 'posted: the caller reads it %r' % T.text(W1))
        key(b'n'); check(menu(T) and not ask(T), 'then the menu, without asking again')
        hr = open(B + '/JAM/A3.JHR', 'rb').read(); lr = struct.unpack('<IIII', open(B + '/JAM/A3.JLR', 'rb').read()[:16]); check(b'Mine' in hr and lr[3] == 41, 'the message is there and not new to its writer: %r' % (lr[2:],))
    for T, key in session(late):
        key(b'\x1b[H'); key(b'\r'); T.odd.clear(); key(b'r'); key(b'\r'); key(b'\r'); key(b'\x11')
        check(any('> ' + 'A' * 70 in x for x in scr(T)) and any('> ' + 'B' * 70 in x for x in scr(T)) and not any('[A' in x or '[33C' in x for x in scr(T)) and not T.odd, 'a reply quotes what the picture shows %r' % T.odd[:2])
    print("the caller's own new ones, before the area is left")
    def write(key, text, private=b'\r'): key(private); key(text + b'\r'); key(b'\x1a'); time.sleep(.3); key(b'')
    def reply(key, text): key(b'r'); key(b'\r'); write(key, text)          # the subject stays
    def marked(a): d = open(B + '/JAM/%s.JLR' % a, 'rb').read(); return struct.unpack('<IIII', d[:16])[2:] if d else None
    for T, key in session(late, b'2\r'):
        key(b'\x1b[F'); key(b'\r'); reply(key, b'My answer'); check(T.text(W1) == 'Text of 100', 'a scan, a reply to the last one: back at it %r' % T.text(W1))
        key(b'n'); check(T.text(W1) == 'My answer', 'N: their own one %r' % T.text(W1)); key(b'n'); check(ask(T), 'then the question')
        key(b'y'); key(b'All\r'); key(b'Second\r'); write(key, b'One more'); check(T.text(W1) == 'One more', 'Yes: that one is read too %r' % T.text(W1))
        key(b'n'); check(not ask(T) and marked('A2')[1] == 102, 'and the scan goes on, all read: %r' % (marked('A2'),))
    for k, n in ((b'q', 'Q'), (b'g', 'G')):
        for T, key in session(late, b'2\r'):
            key(b'\r'); reply(key, b'My answer'); check(T.text(W1) == 'Text of 61', 'a reply to the first new one')
            key(k); check(T.text(W1) == 'My answer', n + ': first their own one %r' % T.text(W1)); check(marked('A2')[1] == 61, 'the ones between stay new: %r' % (marked('A2'),))
            key(k); check(T.text(W1) != 'My answer' and marked('A2')[1] == 61, n + ' again leaves')
    for T, key in session(late, b'2\r'):
        key(b'\r'); key(b'q'); check(menu(T), 'nothing written: Q leaves at once')
    for T, key in session(late, b'2\r'):
        key(b'e'); key(b'All\r'); key(b'From the list\r'); write(key, b'Listed')
        rows = [T.text(2 + i) for i in range(ROWS)]; bar = [i for i in range(ROWS) if T.c[2 + i][3][1] and T.c[2 + i][3][1][1] != '0']
        check(len(bar) == 1 and 'From the list' in rows[bar[0]], 'E in the list: the bar is on the new one %r' % [rows[b] for b in bar]); key(b'\r'); check(T.text(W1) == 'Listed' and marked('A2')[1] == 60, 'read, and the older new ones stay new: %r' % (marked('A2'),))
    for T, key in session(late, b'3\r'):
        key(b'\x1b[F'); key(b'\r'); reply(key, b'For you'); was = marked('A2')[1]; key(b'n'); check(T.text(W1) == 'For you', 'the scan for the caller: their answer comes too %r' % T.text(W1)); key(b'n'); check(not ask(T) and T.text(W1) != 'For you', 'and it is done')
    for T, key in session(late, b'2\r'):
        key(b'\x1b[F'); key(b'\r'); base(B + '/JAM/A2', LONG + [(b'Someone', b'All', b'Just in', b'Came in meanwhile\r')], 100); key(b'n'); check(T.text(W1) == 'Came in meanwhile', 'one that came in meanwhile is read too %r' % T.text(W1))
    print('quoting the header lines')
    for v in (False, True):
        for T, key in session(late, b'4\r'):
            key(b'\x1b[F'); key(b'\r')
            if v: key(b'v'); check(any('@SEEN-BY: 7/8' in x for x in scr(T)) and any('@MSGID: 1:2/3' in x for x in scr(T)), 'V shows them %r' % scr(T)[W1:W2])
            key(b'r'); key(b'\r'); key(b'\r'); key(b'\x11'); check(any('@MSGID' in x for x in scr(T)) == v and any('SEEN-BY' in x for x in scr(T)) == v, 'V %s: the quote window %r' % (('off', 'on')[v], [x for x in scr(T) if '> ' in x]))
            for _ in range(14): key(b'\r')
            key(b'\x1b'); key(b'\x1a'); time.sleep(.3); key(b'')
            t = open(B + '/JAM/A3.JDT', 'rb').read().split(b'SEEN-BY: 7/8\r')[-1] if not v else open(B + '/JAM/A3.JDT', 'rb').read()[len(b''.join(m[3] for m in ROBOT)):]
            lines = re.split(rb'[\r\n]+', t); ql = [l for l in lines if re.search(rb'SEEN-BY|PATH:|MSGID', l)]; new = open(B + '/JAM/A3.JHR', 'rb').read().rsplit(b'JAM\0', 1)[-1]
            check(any(b'Robot 39' in l for l in lines) and len(set(ql)) == (4 if v else 0) and all(re.match(rb' ?\w+> @', l) for l in ql) and b'\x01' not in t and b'1/2 3 4' not in new, 'saved as plain quoted text: %r' % ql[:4])
    print('colour codes in the text')
    LONGLINE = b' '.join(b'|%02dword%d' % (9 + i % 6, i) for i in range(40)); W3 = B + '/JAM/A3'
    CODES = [(b'A writer', b'All', b'Codes', b'|09Blue |15white|07.|UN|CL|CR |32 |9x |1\r Sn> |12red quote\rafter it\r|17|14on blue|16\r' + LONGLINE + b'\r|08dark\r--- Nobody\r')]
    MB = open(B + '/MESSAGES.PB', 'rb').read(); assert len(MB) == 1500
    for on in (True, False):
        open(B + '/MESSAGES.PB', 'wb').write(MB[:-1] + bytes([0 if on else 2]))
        for T, key in session(late, b''):
            base(W3, CODES); key(b'4\r'); key(b'\r'); got = [T.text(y) for y in range(W1, W2 + 1)]; at = lambda y, x: T.c[W1 + y][x][1]
            if on:
                check(got[:4] == ['Blue white.|UN|CL|CR |32 |9x |1', ' Sn> red quote', 'after it', 'on blue'], 'colours only, no other code does anything: %r' % got[:4])
                check(at(0, 0) == ('4', '0', (1,)) and at(0, 5) == ('7', '0', (1,)) and at(0, 10) == ('7', '0', ()), 'blue, white, grey: %r' % [at(0, x) for x in (0, 5, 10)])
                check(at(1, 1)[0] == '3' and at(1, 5)[0] == '1' and at(2, 0) == ('7', '0', ()), 'a quote stays yellow up to its own code, which ends with it: %r' % [at(1, 1), at(1, 5), at(2, 0)])
                check(at(3, 0) == ('3', '4', (1,)), 'background: %r' % (at(3, 0),)); j = ' '.join(x for x in got[4:] if x).split(' dark')[0]
                check(j == ' '.join('word%d' % i for i in range(40)) and max(map(len, got)) <= 79, 'the codes take no room when lines are broken: %r' % got[4:9])
                y = got.index('--- Nobody'); check(at(y - 1, 0) == ('0', '0', (1,)) and at(y, 0) == ('7', '0', ()), 'dark, and the tear line as always'); fr2 = T.text(19) == '-' * 79 and T.text(20) == 'footer' and not T.odd; check(fr2, 'the frame is whole %r' % T.odd[:2])
                key(b'r'); key(b'\r'); key(b'\r'); key(b'\x11'); check(any('> |09Blue |15white|07.|UN' in x for x in scr(T)), 'a reply quotes the codes as they are')
            else: check(got[0].startswith('|09Blue |15white|07.|UN') and at(0, 0) == ('7', '0', ()), 'the area says No: as typed %r' % got[0])
    open(B + '/MESSAGES.PB', 'wb').write(MB)
print('%d failures' % fails); sys.exit(fails != 0)
