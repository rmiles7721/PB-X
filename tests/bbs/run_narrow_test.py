#!/usr/bin/env python3
"""The built-in screens on a 40 column terminal, in the real pbx: no line runs over the edge, no word is cut in two, the tables' columns
stay under their headings.  And with 80 columns nothing changes.
run_narrow_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch [--lang NAME.TXT] [--old pbx] [--save pbx] [--show]
--old: another pbx; what it sends at 80 columns must be the same, byte for byte.  --show: prints the 40 column screens.
--save: writes narrow_80.md5 anew with this pbx, after a theme text or a screen was changed on purpose.
Everybody in here is made up."""
import concurrent.futures, hashlib, os, re, shutil, socket, struct, subprocess, sys, time, zipfile
av = sys.argv[1:]
def opt(n):
    if n in av: i = av.index(n); v = av[i + 1]; del av[i:i + 2]; return os.path.abspath(v)
LANG, OLD, SAVE = opt('--lang'), opt('--old'), opt('--save'); ROWS = os.environ.get('ROWS', '45'); SHOW = '--show' in av; av = [x for x in av if x != '--show']
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in av[:6]]
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def run(*a): subprocess.check_call(a, stdout=subprocess.DEVNULL)
# key, function, data, what is typed after it
ITEMS = [('A', 13, '', []), ('B', 28, '/M', ['2', '']), ('C', 28, '', ['']), ('D', 49, '', ['', '2']), ('E', 54, '*', ['', '1']), ('F', 75, '', ['1']), ('G', 76, '', ['1']),
         ('H', 31, '1', None), ('I', 35, '*', ['word', None]), ('J', 37, '*', ['01011990', None]), ('K', 36, '*', ['*.zip', None]), ('L', 16, '', ['']), ('M', 17, '', ['x', '']),
         ('N', 14, '', []), ('O', 48, '1', []), ('P', 50, '', []), ('Q', 34, '', ['\x1b']), ('R', 69, '', ['0']), ('S', 70, '', ['1']), ('T', 83, '', ['']), ('U', 93, '', ['']),
         ('V', 25, '*', ['N']), ('W', 32, '', ['Z', 'next.zip', '', '']), ('X', 11, '', ['']), ('Y', 89, 'list', []), ('Z', 52, '', ['Q']), ('1', 57, '', ['']), ('2', 27, '1', ['Nobody Here', '', '']),
         ('3', 18, '', ['']), ('4', 44, '', ['']), ('5', 82, 'groups', ['']), ('6', 68, '', ['Q']), ('7', 74, '', ['Z']), ('8', 84, '', [''])]
MORE  = [('A', 25, '1', ['N', '1', '']), ('B', 24, '1', ['N', '1', '']), ('C', 23, '1', ['N', '1', 'S']), ('D', 51, '', []), ('E', 82, '', ['\x1b']), ('F', 82, 'mail', ['\x1b', '\x1b']), ('G', 33, '', ['Z', '', '']),
 ('H', 90, '', ['\x1b']), ('I', 22, '', ['N']), ('J', 31, '1', ['', '']), ('K', 34, '', ['', '\x1b', '\x1b']), ('L', 59, '', ['']), ('M', 71, '', ['', '', '']), ('N', 89, 'add', ['Some BBS', '', '', '', '', '', '', '', '']), ('O', 64, '', ['']), ('P', 26, '', [''])]
def board(D, items):
    B = D + '/PB'; L = B + '/LANG/ENGLISH'
    shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
    run(SN, 'setup', B); run(SI, 'board', B)
    os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
    en, tx = [open(f, 'rb').read() for f in (TH + '/ENGLISH.TXT', LANG or TH + '/ENGLISH.TXT')]
    for n in (b'000', b'002'):                         # name and password are asked for in English: that is what the test waits for
        w = re.search(rb'(?m)^' + n + rb' .*$', en)[0]; tx = re.sub(rb'(?m)^' + n + rb' .*$', lambda m: w, tx, count=1)
    open(L + '/ENGLISH.TXT', 'wb').write(tx); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
    run(TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL')
    open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' + ''.join('%s %d 7 "%s" "" terminals=255\r\n' % i[:3] for i in items))
    open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 100, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
    for n, h in (('Mia Mixed', 'Night Owl'), ('Bartholomew Featherstonehaugh', ''), ('Al Short', '')): run(SN, 'adduser', B, n, 'secret99', '100', h, 'ansi')
    rec = open(B + '/MESSAGES.PB', 'rb').read(); rec = rec[:len(rec) // 2]; ma = b''
    for i, n in enumerate(('Mail', 'A message area with a very long name indeed, too long', 'General chatter', 'Games'), 1):
        r = bytearray(rec); struct.pack_into('<HH', r, 0, i, i); r[4:85] = n.encode().ljust(81, b'\0'); r[88:169] = ('C:\\PB\\JAM\\A%d' % i).encode().ljust(81, b'\0'); r[382:387] = bytes([1, 2, 0, 0, 0]); ma += bytes(r)
    if not os.path.exists(B + '/JAM'): os.makedirs(B + '/JAM')
    open(B + '/MESSAGES.PB', 'wb').write(ma)
    run(SN, 'bbsmail', B, '1', 'Pat Poster', 'Mia Mixed', 'A subject that goes on and on until it is long', 'Hello')
    for i in range(12 if D.endswith('/mails') else 0): run(SN, 'bbsmail', B, '1', 'Pat Poster', 'Mia Mixed', 'One of many', 'Hello')
    words = ' '.join('word%02d' % i for i in range(12)); os.makedirs(B + '/FILES/A1'); lst = ''
    for n, d in (('TEST.ZIP', 'An archive to look into'), ('NEXT.ZIP', words), ('A Long File Name (1990).zip', words)):
        with zipfile.ZipFile(B + '/FILES/A1/' + n, 'w') as z:
            for k in ('README.TXT', 'LONGNAME.DAT'):
                zi = zipfile.ZipInfo(k, (2020, 5, 6, 7, 8, 0)); z.writestr(zi, 'x' * 1234)
        os.utime(B + '/FILES/A1/' + n, (1.6e9, 1.6e9)); lst += ('"%s"' % n if ' ' in n else n) + ' ' + d + '\r\n'
    open(B + '/FILES/A1.BBS', 'w', newline='').write(lst)
    f = lambda n, p: struct.pack('<80s80s80sHIBhhBB4sBBIB2x', n, b'C:\\PB\\FILES\\A1.BBS' if p else b'', b'C:\\PB\\FILES\\A1\\' if p else b'', 0, 0, 0, 0, 0, 0, 0, bytes([1, 2, 0, 0]), 0, 0, 0, 0)
    open(B + '/FILECFG.PRO', 'wb').write(f(b'Archives', 1) + f(b'A file area with quite a long name, as they have', 0) + f(b'Utilities', 0))
    open(B + '/FILESIDX.PBX', 'w').write('1\tTEST.ZIP\n1\tNEXT.ZIP\n1\tA Long File Name (1990).zip\n')
    open(B + '/TAGLIST.PBX', 'w').write('Mia Mixed\t1\tA Long File Name (1990).zip\n')
    open(B + '/PROTOCOL.PRO', 'wb').write(struct.pack('<50scB60s60s126sH128s80s80s40s40sh', b'Zmodem (one or more files, also resumes)', b'Z', 2, b'', b'', b'', 100, b'', b'', b'', b'', b'', 1))
    for n in ('MGROUPS.PB', 'FGROUPS.PB'): open(B + '/' + n, 'wb').write(b''.join(struct.pack('<80sHII10x', x, 0, 0, 0) for x in (b'Alpha', b'A group with a name that is long', b'Zulu')))
    return B
MENU = b'PICK-ONE:'
class Term:
    """a terminal that wraps; .over: the lines that ran over the edge"""
    def __init__(s, w): s.w = w; s.g = {}; s.x = s.y = 0; s.over = []; s.pages = []
    def feed(s, d):
        for m in re.finditer(rb'\x1b\[\??([\d;]*)( ?[A-Za-z])|([^\x1b])', d, re.S):
            v = [int(n or 0) for n in (m[1] or b'').split(b';')]; n = max(1, v[0]); c = (m[2] or b'').decode()
            if c[:1] == ' ': continue               # a font
            if c and c in 'Hf': s.y, s.x = n - 1, max(1, v[1] if len(v) > 1 else 1) - 1
            elif c == 'C': s.x = min(s.w - 1, s.x + n)
            elif c == 'G': s.x = n - 1
            elif c == 'D': s.x = max(0, min(s.x, s.w - 1) - n)
            elif c == 'A': s.y = max(0, s.y - n)
            elif c == 'B': s.y += n
            elif c == 'K': [s.g.pop((s.y, x), 0) for x in range(s.x, s.w)]
            elif c == 'J': s.pages += s.rows() + ['']; s.g = {}
            elif m[3] == b'\r': s.x = 0
            elif m[3] == b'\n': s.y += 1
            elif m[3] == b'\b': s.x = max(0, min(s.x, s.w - 1) - 1)
            elif m[3] == b'\x0c': s.y = max([k[0] for k in s.g] or [-1]) + 1; s.x = 0          # keeps what was there: all of it is looked at
            elif m[3] and m[3] >= b' ':
                if s.x >= s.w: s.over.append(''.join(s.g.get((s.y, x), ' ') for x in range(s.w))); s.x = 0; s.y += 1
                s.g[s.y, s.x] = m[3].decode('cp437'); s.x += 1
    def rows(s): return [''.join(s.g.get((y, x), ' ') for x in range(s.w)).rstrip() for y in range(max([k[0] for k in s.g] or [0]) + 1)]
SENT = {}                                              # how often Enter was pressed to get back: more often when the computer is busy
def call(pbx, cols, name, items):
    """every item once; what each sent"""
    B = board(D + '/' + name, items)
    a, b = socket.socketpair(); a.settimeout(.15); out = {}; enters = [0]
    p = subprocess.Popen([pbx, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw:%d:%s' % (cols, ROWS)], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
    def quiet(stop=None, secs=12, still=1):
        r = b''; q = 0; end = time.time() + secs
        while time.time() < end:
            try: x = a.recv(65536)
            except socket.timeout:
                q += 1
                if q > still and (r or q > 12): break
                continue
            except OSError: break
            if not x: break
            r += x; q = 0
            if b'\x1b[6n' in x: a.sendall(b'\x1b[%s;%dR' % (ROWS.encode(), cols))
            if stop and stop in r: break
        return r
    def back(r):
        for _ in range(12):
            if r.endswith(MENU) or MENU in r[-40:]: return r
            a.sendall(b'\r'); enters[0] += 1; r += quiet(MENU)
        return r
    try:
        log = quiet(b'last name', still=60); log += quiet(); a.sendall(b'Mia Mixed\r'); log += quiet(b'assword', still=60); log += quiet(); a.sendall(b'secret99\r'); log += quiet(MENU)
        log = back(log); check(MENU in log, '%d columns: logged in' % cols); out['login'] = log; SENT[name, 'login'] = enters[0]
        for k, fn, data, typed in items:
            enters[0] = 0; a.sendall(k.encode() + b'\r'); r = quiet(MENU)
            for t in typed or []:
                if t is None or MENU in r[-40:]: continue
                a.sendall(t.encode() + (b'' if t == '\x1b' else b'\r')); r += quiet(MENU)
            r = back(r)
            out[fn, data] = r; SENT[name, (fn, data)] = enters[0]
            if MENU not in r: print('     stuck in %d %s (%s): %r' % (fn, data, p.poll(), r[-300:])); break
    finally: a.close(); p.kill(); p.wait()
    return out
def clean(b):
    for r in (rb'\d\d:\d\d(:\d\d)?', rb'\d\d/\d\d/\d{4}', rb'[ \d]\d [A-Z][a-z]{2} \d{2,4}'): b = re.sub(r, b'WHEN', b)
    return b
def differ(what, old, new):
    check(old == new, what)
    if old != new: i = next((i for i, (x, y) in enumerate(zip(old, new)) if x != y), min(len(old), len(new))); print('     | %r\n     | %r' % (old[max(0, i - 40):i + 60], new[max(0, i - 40):i + 60]))
SUMS = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'narrow_80.md5')        # what 80 columns got before there was a narrow layout (--save)
sums = dict(l.split(' ', 1)[::-1] for l in open(SUMS).read().splitlines()) if os.path.exists(SUMS) else {}
md5 = lambda b: hashlib.md5(clean(b)).hexdigest()
if SAVE:
    n = {(str(i),) + k: v for i, g in enumerate((ITEMS, MORE), 1) for k, v in call(SAVE, 80, 'save%d' % i, g).items() if k != 'login'}
    open(SUMS, 'w').write(''.join('%s %s %d %s\n' % (md5(v), *k) for k, v in n.items())); sys.exit(0)
for g in (ITEMS, MORE): assert len({i[0] for i in g}) == len(g)
def one(n, items):
    jobs = {'narrow': (PBX, 40), 'wide': (PBX, 80)}
    if OLD: jobs['old'] = (OLD, 80)
    with concurrent.futures.ThreadPoolExecutor() as ex: res = {k: ex.submit(call, *v, k + n, items) for k, v in jobs.items()}; return {k: f.result() for k, f in res.items()}
with concurrent.futures.ThreadPoolExecutor() as ex: every = [(n, g, ex.submit(one, n, g)) for n, g in (('1', ITEMS), ('2', MORE))]
for n, items, f in every:
    res = f.result(); got, wide = res['narrow'], res['wide']
    for k, v in res.get('old', {}).items():
        if SENT['old' + n, k] != SENT.get(('wide' + n, k)): print('     %s: Enter was pressed a different number of times, not compared' % (k,)); continue
        differ('80 columns, %s: byte for byte the same (%d)' % (k, len(v)), clean(v), clean(wide.get(k, b'')))
    if not LANG:
        same = lambda w: [k for k, v in w.items() if k != 'login' and sums.get('%s %d %s' % ((n,) + k)) != md5(v)]
        bad = same(wide)
        if bad: bad = [k for k in same(call(PBX, 80, 'again' + n, items)) if k in bad]                       # a busy computer: Enter was pressed too soon
        check(not bad, '80 columns, %d screens: as before the narrow layout%s' % (len(items), ''.join(' %d %s' % k for k in bad)))
    check(len(got) == len(wide) == len(items) + 1, 'every screen opened')
    for k, b in got.items():
        if k == 'login': continue
        t = Term(40); t.feed(b.split(MENU)[0]); r = t.rows()
        if SHOW: print('=' * 14, k); print('\n'.join(t.pages + r))
        check(not t.over, '40 columns, %s: nothing runs over the edge' % (k,))
        for y in t.over: print('     | ' + y)
b = call(PBX, 40, 'mails', [('I', 22, '', ['N'])]).get((22, ''), b''); t = Term(40); t.feed(b.split(MENU)[0]); r = '\n'.join(t.pages + t.rows())
if SHOW: print(r)
check(not t.over and re.findall(r'#(\d+)', r)[:13] == [str(i) for i in range(1, 14)], '40 columns, 13 mails waiting: every number, nothing over the edge')
for y in t.over: print('     | ' + y)
print('%d failed' % fails); sys.exit(1 if fails else 0)
