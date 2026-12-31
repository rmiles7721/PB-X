#!/usr/bin/env python3
"""ANSI pictures in the Message Center's reader and long subjects in its list, in the real pbx, on a terminal that goes to the
next line right after column 80 and on one that waits.
run_msgart_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch [messages.bin [theme-files-folder]]
messages.bin (number, length, text ...): only looks whether the frame around each of those stays whole, and saves the screens."""
import os, re, shutil, socket, struct, subprocess, sys, time, zlib
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
EXTRA = sys.argv[7] if len(sys.argv) > 7 else None
THEME = sys.argv[8] if len(sys.argv) > 8 else None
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
def base(path, msgs):
    hr = bytearray(struct.pack('<4sIIIII1000x', b'JAM\0', 1, 1, len(msgs), 0xFFFFFFFF, 1)); dx = bytearray(); dt = bytearray()
    for i, (frm, to, subj, text) in enumerate(msgs):
        sf = b''.join(struct.pack('<HHI', k, 0, len(v)) + v for k, v in ((2, frm), (3, to), (6, subj), (4, b'1:2/3 %08x' % i)))
        dx += struct.pack('<II', crc(to), len(hr))
        hr += struct.pack('<4sHH17I', b'JAM\0', 1, 0, len(sf), 0, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0, 0, 1750000000, 0, 1750000000, 1 + i, 0x00800000, 0, len(dt), len(text), 0xFFFFFFFF, 0) + sf
        dt += text
    for e, b in (('.JHR', hr), ('.JDX', dx), ('.JDT', dt)): open(path + e, 'wb').write(b)
    open(path + '.JLR', 'wb').write(b'')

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
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 82 7 "list /A=1" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '25', '', 'ansi'], **q)
rec = open(B + '/MESSAGES.PB', 'rb').read(); r = bytearray(rec[:len(rec) // 2]); struct.pack_into('<HH', r, 0, 1, 1); os.makedirs(B + '/JAM', exist_ok=True)
r[4:85] = b'Pictures'.ljust(81, b'\0'); r[88:169] = b'C:\\PB\\JAM\\A1'.ljust(81, b'\0'); struct.pack_into('<H', r, 170, 0); struct.pack_into('<H', r, 190, 255)
open(B + '/MESSAGES.PB', 'wb').write(bytes(r))

def ideal(text):
    """the picture on an endless screen that waits in column 80"""
    t = Term(400, True); t.feed(re.sub(rb'\r\n?', b'\r\n', text)); return t.c

def session(late):
    base(B + '/JAM/A1', [m[1:] for m in MSGS])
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
        check(until(b'PICK-ONE:'), 'logged in'); pump(); pump(.6); got = b''; T.odd.clear(); key(b'1\r'); pump(.8)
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

for late in (False, True):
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
print('%d failures' % fails); sys.exit(fails != 0)
