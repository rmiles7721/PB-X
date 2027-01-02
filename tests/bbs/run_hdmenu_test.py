#!/usr/bin/env python3
"""HD pictures over menus (docs/HD-MENUS.md) in the real pbx, with made-up terminals: SyncTERM with JPEG XL and its cache, SyncTERM without,
one with Sixel and letters of 10 x 20, IcyTerm, PB-X's web page, one without pictures, one that says nothing.  What is drawn and where the
holes are, the item that switches it and who gets it, other sizes, keys typed meanwhile, and that the text screen is as without the picture.
run_hdmenu_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch.   PART=name runs one part"""
import base64, hashlib, zlib
s = open(__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)), 'run_lightbar_test.py')).read(); exec(s[s.index('import concurrent'):s.index('def t_keys(')])
MENUS['GLOBAL'] = menu(['G 5 7 "RAN-G" ";"', '/V 94 7 "hd" ";"'])
MENUS['EARLY'] = menu(['#1 40 7 "MAIN" ";"', 'Q 3 7 "" ";"'] + RUN); MENUS['TOP'] = MENUS['TOP'].replace('"TIMED"', '"EARLY"').replace('"ANIM"', '"ODD"'); MENUS['ODD'] = menu(['#1 40 7 "ODD" ";"', 'Q 3 7 "" ";"'] + RUN)
MENUS['TOP'] += '0 2 7 "PAUSE" ";" terminals=255\r\nW 82 7 "list /A=1" ";" terminals=255\r\n'; MENUS['PAUSE'] = menu(['#1 5 7 "EMPTY" ";"', 'Q 3 7 "" ";"', 'S 5 7 "RAN-S" ";"', 'X 2 7 "LOW" ";"'], '|[X01|[Y20|07|ANWAIT|'); MENUS['LOW'] = MENUS['PAUSE'].replace('|[Y20', '|[Y25')
m = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'run_msgart_test.py')).read(); exec(m[m.index('low = lambda'):m.index('FULL = ')])      # base(): a message area
def png(w, h):                                                     # stripes of 16 colours, each character another
    rows = b''.join(b'\0' + b''.join(bytes((40 + 13 * ((x // 8 + y // 16) % 16), 20 * (y // 16 % 10), 200 - 12 * (x // 8 % 16))) for x in range(w)) for y in range(h))
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(rows)) + ch(b'IEND', b'')
def sixel(d):
    """the pixels that are drawn"""
    m = re.match(rb'0;1;0q"1;1;(\d+);(\d+)', d); w, h = int(m[1]), int(m[2]); got = [bytearray(w) for _ in range(h + 6)]; x = y = 0; n = 1
    for t in re.finditer(rb'#\d+(?:;2;\d+;\d+;\d+)?|!(\d+)(.)|[$-]|[?-~]', d[m.end():]):
        c = t[0]
        if c[:1] == b'#': continue
        if c == b'$': x = 0; continue
        if c == b'-': x = 0; y += 6; continue
        n, v = (int(t[1]), t[2][0] - 63) if t[1] else (1, c[0] - 63)
        for k in range(6):
            if v >> k & 1:
                for i in range(x, x + n): assert not got[y + k][i], 'drawn twice'; got[y + k][i] = 1
        x += n
    return w, h, got
class HD(Call):
    """kind: what the terminal is.  drawn: 'jxl' or 'sixel' and, per character, whether it was drawn"""
    def __init__(s, B, kind, cols=80, rows=25, cache=None): s.kind, s.cache, s.drawn, s.pending, s.stores, s.keep, s.off, s.where = kind, {} if cache is None else cache, [], b'', 0, True, (0, 0), None; super().__init__(B, cols, rows)
    def say(s, b): s.a.sendall(b)
    def string(s, t):
        k = s.kind
        if t[:1] == b'P': s.where = (s.T.x, s.T.y); w, h, got = sixel(t[1:]); cw, ch = (10, 20) if k == 'sixel' else (8, 16); s.drawn.append(('sixel', {(x, y) for y in range(h // ch) for x in range(w // cw) if sum(got[y * ch + j][x * cw + i] for j in range(ch) for i in range(cw)) == cw * ch}, {(x, y) for y in range(h // ch) for x in range(w // cw) if not any(got[y * ch + j][x * cw + i] for j in range(ch) for i in range(cw))}, (w, h))); return
        if k not in ('sync', 'nojxl', 'full'): assert k == 'web' and t.startswith(b'_SyncTERM:Q;'), (k, t[:40]); return
        t = t[1:]; f = t.split(b';')
        if t == b'SyncTERM:Q;JXL': s.say(b'\x1b[=1;%d-n' % (k != 'nojxl'))
        elif t.startswith(b'SyncTERM:C;S;'): s.stores += 1; (k != 'full' and s.cache.__setitem__(f[2], base64.b64decode(f[3])))
        elif t.startswith(b'SyncTERM:C;L;'): import fnmatch; s.say(b'\x1b_SyncTERM:C;L\n' + b''.join(n + b'\t' + hashlib.md5(d).hexdigest().encode() + b'\n' for n, d in s.cache.items() if fnmatch.fnmatch(n.decode(), f[2].decode())) + b'\x1b\\')
        elif t.startswith(b'SyncTERM:C;LoadJXL;B=1;'): assert f[3] in s.cache; s.drawn.append(('jxl', set(), set(), s.cache[f[3]]))
        elif t.startswith(b'SyncTERM:P;Paste;'):
            v = {p.split(b'=')[0]: int(p.split(b'=')[1]) for p in f[2:]}; assert v[b'DX'] - v[b'SX'] == 8 * s.off[0] and v[b'DY'] - v[b'SY'] == 16 * s.off[1] and v[b'B'] == 1
            for y in range(v[b'SY'] // 16, (v[b'SY'] + v[b'SH']) // 16):
                for x in range(v[b'SX'] // 8, (v[b'SX'] + v[b'SW']) // 8): assert (x, y) not in s.drawn[-1][1]; s.drawn[-1][1].add((x, y))
        else: assert 0, t[:60]
    def csi(s, q):
        k = s.kind; ct = k in ('sync', 'nojxl', 'full')
        if k == 'mute': return
        if q == b'6n': s.say(b'\x1b[%d;%dR' % (s.T.y + 1, s.T.x + 1))
        elif q == b'c': s.say({'sixel': b'\x1b[?62;4c', 'plain': b'\x1b[?1;0c', 'icy': b'\x1b[=73;99;121;84;101;114;109;0;8;1c'}.get(k, b'\x1b[=67;84;101;114;109;1;330c'))
        elif q == b'<c': s.say(b'\x1b[<0;1;2;3;4;5;6;7c' if ct else b'\x1b[=7;100;0;1c' if k == 'web' else b'')
        elif q == b'16t' and k == 'sixel': s.say(b'\x1b[6;20;10t')
        elif q == b'=3n': assert ct or k == 'web'; ct and s.say(b'\x1b[=3;16;8n')
    def pump(s, quiet=.2, secs=6):
        last = end = time.time(); end += secs
        while time.time() < end and time.time() - last < quiet:
            try: x = s.a.recv(65536)
            except socket.timeout: continue
            except OSError: break
            if not x: break
            last = time.time(); s.all += x; d = s.pending + x; s.pending = b''
            while d:
                m = re.search(rb'\x1b([P_])', d)
                if not m and d[-1:] == b'\x1b': s.pending = b'\x1b'; d = d[:-1]
                t, d = (d, b'') if not m else (d[:m.start()], d[m.start():]); s.got += t
                for p in re.split(rb'(\x1b\[(?:6n|<?c|16t|14t|=3n))', t):
                    if re.fullmatch(rb'\x1b\[(6n|<?c|16t|14t|=3n)', p): s.csi(p[2:])
                    else: s.T.feed(p)
                if m:
                    e = d.find(b'\x1b\\')
                    if e < 0: s.pending = d; break
                    s.string(d[1:e]); d = d[e + 2:]
def spots(c, bars, head='HEAD-EIGHTY', prompt='EIGHTY-' + PROMPT):                            # IcyTerm: also where she types
    """where text has to stay"""
    h = {(x - 1 + i, y - 1) for k, x, y, w in bars for i in range(w)} | {(i, 0) for i in range(len(head))} | {(1 + i, 21) for i in range(len(prompt) + 10 * (c.kind == 'icy'))}; return h
def look(c, check, what, how, bars=BARS, rows=24, cols=80, more=frozenset(), **k):
    if not c.drawn: check(False, what + ': nothing drawn'); return
    kind, drawn, empty, _ = c.drawn[-1]; h = spots(c, bars, **k) | set(more); every = {(x, y) for y in range(rows) for x in range(cols)}
    check(kind == how, '%s: %s' % (what, kind)); check(drawn == every - h, '%s: drawn everywhere but over the words: too much %r, missing %r' % (what, sorted(drawn - (every - h))[:8], sorted(every - h - drawn)[:8]))
    if kind == 'sixel': check(empty == every & h, what + ': and the holes are quite empty')
def files(B, n='', c=80, r=25): X = B + '/LANG/ENGLISH/TXTFILES/MAIN' + n; open(X + '.PNG', 'wb').write(png(c * 8, r * 16)); open(X + '.JXL', 'wb').write(b'not really JPEG XL, but the terminal is made up too ' + n.encode() * 9)
SETIT = lambda c, on: b'HD pictures in menus' in c.got and (b'On' if on else b'Off') in c.got.split(b'HD pictures')[1]
def t_jxl(B, check):
    files(B); cache = {}; c = HD(B, 'sync', cache=cache); look(c, check, 'SyncTERM', 'jxl', rows=25); check(c.stores == 1 and len(cache) == 1 and re.fullmatch(rb'pbxhd_[0-9a-f]{16}\.jxl', list(cache)[0]), 'stored once: %r' % list(cache))
    check(c.bar() == (['B'], True), 'the bar is there, the text under it too'); c.key(DN); check(c.bar() == (['/L'], True), 'and moves'); n = len(c.all); c.drawn.clear(); check(c.key(b'\r') == ['L'], 'Enter'); look(c, check, 'again', 'jxl', rows=25); check(len(c.all) - n < 9000, 'shown again with few bytes: %d' % (len(c.all) - n)); c.end()
    c = HD(B, 'sync', cache=cache); check(c.stores == 0 and c.drawn, 'the next call: it has the picture already'); c.end()
    c = HD(B, 'full'); look(c, check, 'a cache that keeps nothing', 'sixel'); n = c.stores; c.key(b's'); check(n == c.stores == 1, 'then it is not tried again'); c.end()
def t_sixel(B, check):
    files(B); c = HD(B, 'sixel'); look(c, check, 'Sixel', 'sixel'); check(c.drawn[-1][3] == (800, 480), 'for letters of 10 x 20, without the last row: %r' % (c.drawn[-1][3],)); check(c.bar() == (['B'], True) and not c.T.odd, 'the bar'); at = (c.T.x, c.T.y); check(at == (len('EIGHTY-' + PROMPT) + 1, 21), 'the cursor is at the prompt: %r' % (at,))
    c.drawn.clear(); c.key(b'sb', wait=.5); check(len(c.drawn) == 1, 'typed ahead: one picture at the end, %d' % len(c.drawn)); c.end()
    c = HD(B, 'nojxl'); look(c, check, 'SyncTERM without JPEG XL', 'sixel'); c.end(); c = HD(B, 'web'); look(c, check, 'the web page', 'sixel', rows=25); check(c.drawn[-1][3] == (640, 400), 'as for letters of 8 x 16'); c.end()
    c = HD(B, 'icy'); look(c, check, 'IcyTerm', 'sixel'); c.got.clear(); c.key(b's'); check(b'\x1b[2J' in c.got.split(b'<ran S>')[0], 'the picture is taken off before something else is shown'); c.end()
    open(B + '/LANG/ENGLISH/TXTFILES/MAIN.INI', 'a').write('[HD]\r\nText1 = 40,3,20,2\r\nText2 = nonsense\r\n'); c = HD(B, 'sixel'); look(c, check, '[HD] Text1', 'sixel', more={(39 + i, 2 + j) for i in range(20) for j in range(2)}); c.end()
def t_toggle(B, check):
    files(B); c = HD(B, 'sync'); c.drawn.clear(); c.key(b'/', b'v', b'\r', wait=.6); check(SETIT(c, False) and not c.drawn, '/V: off, and no picture: %r' % bytes(c.got)[-300:]); c.key(b's'); check(not c.drawn and c.bar()[1], 'the menu as it was'); c.end()
    c = HD(B, 'sync'); check(not c.drawn, 'the next call: still off'); c.key(b'/', b'v', b'\r', wait=.6); check(SETIT(c, True) and c.drawn, 'on again'); c.end()
def t_others(B, check):
    c = HD(B, 'plain'); text = c.T.text(0) if hasattr(c.T, 'text') else ''; a = bytes(c.all); c.key(b'/', b'v', b'\r', wait=.6); check(not SETIT(c, False) and not SETIT(c, True), 'a terminal without pictures: no /V'); c.end(); n = a.count(b'\x1b[<c')
    check(n == 1, 'asked once: %d' % n); files(B); c = HD(B, 'plain'); check(not c.drawn and b'\x1bP' not in c.all and b'\x1b_' not in c.all and c.T.text(0) == text, 'and the screen is the same with the files'); check(c.key(b's') == ['S'], 'keys work'); c.end()
    t = time.time(); c = HD(B, 'mute'); check(not c.drawn and c.key(b's') == ['S'], 'one that says nothing'); check(time.time() - t < 25, 'and it does not take forever: %.0f' % (time.time() - t)); c.end()
def t_sizes(B, check):
    files(B); open(B + '/LANG/ENGLISH/TXTFILES/ODD.ANS', 'w').write('odd one'); open(B + '/LANG/ENGLISH/TXTFILES/ODD.PNG', 'wb').write(png(100, 50)); c = HD(B, 'sync', 40, 25); check(not c.drawn and c.bar(moved(-1, 1))[1], '40 columns: the 80 column picture is not for it'); c.end()
    files(B, '.C132', 132, 37); c = HD(B, 'sync', 132, 37); check(c.drawn and len(c.drawn[-1][1]) > 3000 and max(c.drawn[-1][1]) == (131, 36), 'its own for 132 x 37'); c.end()
    c = HD(B, 'sync', 132, 25); check(c.drawn and max(c.drawn[-1][1]) == (79, 24), '132 x 25: the one for 80, as the screen'); c.end(); c = HD(B, 'sync', 80, 24); check(not c.drawn, 'a picture of more rows than the window'); c.drawn.clear(); c.key(b'8', wait=.5); check(not c.drawn and b'odd one' in c.got, 'a picture of a wrong size: the text only'); c.end()
HEADTEXT = '\x1b[2JHEADER\x1b[2;3HFrom |$L20|&1\x1b[3;3HSubj |$L30|&3\x1b[4;3HWith text\x1b[6;1H|!1\x1b[22;1H|!2\x1b[23;1H|DFFOOTER|'
def t_header(B, check):
    X = B + '/LANG/ENGLISH/TXTFILES/ANSIMRD'; open(X + '.ANS', 'w', newline='').write(HEADTEXT); open(X[:-7] + 'FOOTER.ANS', 'w').write('footer'); rec = open(B + '/MESSAGES.PB', 'rb').read(); q = bytearray(rec[:len(rec) // 2]); struct.pack_into('<HH', q, 0, 1, 1); os.makedirs(B + '/JAM', exist_ok=True)
    q[4:85] = b'Pictures'.ljust(81, b'\0'); q[88:169] = b'C:\\PB\\JAM\\A1'.ljust(81, b'\0'); struct.pack_into('<H', q, 170, 0); struct.pack_into('<H', q, 190, 255); open(B + '/MESSAGES.PB', 'wb').write(bytes(q))
    def text(kind):
        base(B + '/JAM/A1', [(b'Writer %d' % n, b'All', b'Number %d' % n, b'\r'.join(b'Line %d of %d' % (i, n) for i in range(40)) + b'\r') for n in range(1, 4)]); c = HD(B, kind); c.key(b'w', wait=.8); c.key(b'\x1b[H', wait=.4); c.key(b'\r', wait=.8); return c
    c = text('sync'); plain = [c.T.text(y) for y in range(25)]; check('Writer' in plain[1] and not c.drawn, 'the reader, no picture: %r' % plain[:6]); c.end()
    open(X + '.PNG', 'wb').write(png(640, 80)); open(X + '.JXL', 'wb').write(b'a heading, made up as well'); open(X + '.INI', 'w').write('[HD]\r\nText1 = 3,4,9\r\n')
    hole = {(7 + i, 1) for i in range(20)} | {(7 + i, 2) for i in range(30)} | {(2 + i, 3) for i in range(9)}; want = {(x, y) for x in range(80) for y in range(5)} - hole
    for kind, how in (('sync', 'jxl'), ('sixel', 'sixel'), ('icy', 'sixel')):
        c = text(kind); check([c.T.text(y) for y in range(25)] == plain, kind + ': the same text'); check(len(c.drawn) == 1 and c.drawn[-1][0] == how and c.drawn[-1][1] - {(x, y) for x, y in want} == set() and want - c.drawn[-1][1] == set(), '%s: over the heading, without the values: %d, %r' % (kind, len(c.drawn), c.drawn and sorted(want ^ c.drawn[-1][1])[:9]))
        c.drawn.clear(); c.key(DN, wait=.5); check(not c.drawn and 'Line 1 ' in c.T.text(5), 'down: only the text'); c.key(RT, wait=.8); check(len(c.drawn) == 1 and 'Writer 2' in c.T.text(1), 'the next message has it again'); c.end()
    c = text('plain'); check(not c.drawn and [c.T.text(y) for y in range(25)] == plain, 'a terminal without pictures'); c.end()
def t_enter(B, check):
    X = B + '/LANG/ENGLISH/TXTFILES/'; open(X + 'WAIT.ANM', 'w').write('100\n|[X30|12MOVING-1\n|[X30|12MOVING-2\n:end |[X30        \n'); open(X + 'EMPTY.ANS', 'w').write('\x1b[2J')
    def go(kind, *k):
        c = HD(B, kind); c.off = (28, 19); c.drawn.clear(); c.key(b'0', *k, gap=.7, wait=.2); c.pump(.3, 1.2); return c
    c = go('sync'); check(b'MOVING-2' in c.got, 'no picture: it moves'); c.end(); open(X + 'WAIT.PNG', 'wb').write(png(24 * 8, 32)); open(X + 'WAIT.JXL', 'wb').write(b'press enter, made up as well')
    c = go('sync'); check(len(c.drawn) == 1 and c.drawn[0][0] == 'jxl' and c.drawn[0][1] == {(x, y) for x in range(24) for y in range(2)} and b'MOVING' not in c.got, 'SyncTERM: the picture, and nothing moves: %r' % c.drawn[:1]); check((c.T.x, c.T.y) == (0, 19), 'the cursor: %r' % ((c.T.x, c.T.y),))
    check(c.key(b's') == ['S'] and b'\x1b[20;29H' in c.got and b'\x1b[21;29H' in c.got, 'a key: taken away, and it runs'); c.end()
    c = go('sixel'); check(len(c.drawn) == 1 and c.where == (28, 19) and b'MOVING' not in c.got, 'Sixel: %r' % (c.where,)); c.end()
    c = go('sixel', b'x'); check(len(c.drawn) == 1 and b'MOVING' in c.got, 'Sixel, down to the last row: it moves'); c.end()
    c = go('web', b'x'); check(len(c.drawn) == 1 and b'MOVING' in c.got, 'two rows do not fit there on the web page either'); c.end(); open(X + 'WAIT.PNG', 'wb').write(png(24 * 8, 16)); c = go('web', b'x')
    check(len(c.drawn) == 2 and c.where == (28, 24) and b'MOVING' not in c.got, 'one row does: %r' % (c.where,)); c.end()
    for kind in ('icy', 'plain', 'mute'): c = go(kind); check(not c.drawn and b'MOVING-2' in c.got, kind + ': it moves'); c.end()
def t_bar(B, check):
    files(B); X = B + '/LANG/ENGLISH/TXTFILES/'; open(X + 'LIGHTBAR.PNG', 'wb').write(png(64, 16)); t = open(X + 'MAIN.ANS', encoding='latin-1', newline='').read(); i = t.index('\x1b[8;3H'); t = t[:i] + t[i:].replace('\x1b[0;35m<', '\x1b[0m ', 1) + '\x1b[8;1H\x1b[0;1;41mB \x1b[0m\x1b[1;1H'; open(X + 'MAIN.ANS', 'w', encoding='latin-1', newline='').write(t)
    c = HD(B, 'sixel'); check(len(c.drawn) == 2 and c.drawn[-1][3] == (150, 20) and c.where == (0, 7), 'the bar is a picture over the key and the item: %r %r' % (c.drawn[-1][3], c.where)); check(c.bar()[0] == [], 'and no text bar'); at = (c.T.x, c.T.y); check(at == (len('EIGHTY-' + PROMPT) + 1, 21), 'the cursor: %r' % (at,))
    c.drawn.clear(); time.sleep(.3); c.key(DN, wait=.4); check(len(c.drawn) == 1 and c.where == (3, 8) and c.drawn[-1][3] == (120, 20), 'down: one picture, there: %r' % (c.where,)); check(b'\x1b[8;1H' in c.got and (c.T.x, c.T.y) == at, 'and key and item are text again where it was'); n = len(c.got)
    c.drawn.clear(); time.sleep(.3); c.key(DN + DN + DN, wait=.5); check(len(c.drawn) < 3 and c.where == (21, 19), 'three at once: not a picture for each, and one at the end: %d %r' % (len(c.drawn), c.where)); check(c.key(b'\r') == ['Z'], 'Enter'); c.end()
    for kind in ('icy', 'plain'): c = HD(B, kind); check(c.bar()[0] == ['B'], kind + ': the text bar'); c.end()
    open(X + 'LIGHTBAR.PNG', 'wb').write(png(16, 16)); c = HD(B, 'sixel'); check(len(c.drawn) == 1 and c.bar()[0] == ['B'], 'a picture that is no bar: the text bar'); c.end()
def t_screens(B, check):
    X = B + '/LANG/ENGLISH/TXTFILES/'; open(X + 'RAN-G.ANS', 'w').write('\x05\x1b[2J\x1b[1;1H<ran G>\x1b[5;5H|UN\x1b[9;9HEYES'); open(X + 'RAN-G.PNG', 'wb').write(png(640, 320)); open(X + 'RAN-S.PNG', 'wb').write(png(640, 320))
    c = HD(B, 'sixel'); c.key(b'g', wait=.5); d = c.drawn; every = {(x, y) for x in range(80) for y in range(20)}; check(len(d) == 1 and every - d[0][1] == {(4 + i, 4) for i in range(9)}, 'a screen of its own: drawn, but not over the name on it: %r' % (d and sorted(every - d[0][1])[:12]))
    c.drawn.clear(); c.key(b's', wait=.5); check(not c.drawn, 'one that is not at the top of the screen: text only'); c.end()
    c = HD(B, 'icy'); c.key(b'g', wait=.5); check(not c.drawn, 'IcyTerm: text only, lists on it would be under it'); c.end(); c = HD(B, 'plain'); c.key(b'g', wait=.5); check(not c.drawn, 'no pictures'); c.end()
    # a prompt that moves, on such a screen: what moves over the picture stands still
    open(X + 'EMPTY.ANS', 'w').write('\x1b[2J\x1b[9;9HEYES'); open(X + 'EMPTY.PNG', 'wb').write(png(640, 320)); anm = '100\n\x1b[20;30HMOVING-1\n:wait 99999\n100\n\x1b[9;9HOOOO\n\x1b[9;9HEYES\n:end \x1b[20;30HMOVING-E\n'; open(X + 'WAIT.ANM', 'w').write(anm)
    def go(kind='sixel'): c = HD(B, kind); c.drawn.clear(); c.key(b'0', gap=.7, wait=.2); c.pump(.3, 1.2); return c
    c = go(); check(len(c.drawn) == 1 and b'OOOO' not in c.got and b'MOVING-1' in c.got, 'the prompt is there, the eyes stand still: %d' % len(c.drawn)); c.end(); c = go('plain'); check(b'OOOO' in c.got, 'without the picture they move'); c.end()
    open(X + 'WAIT.ANM.PNG', 'wb').write(png(96, 32)); open(X + 'WAIT.INI', 'w').write('[HD]\r\nPrompt = 29,20\r\n'); c = go(); check(len(c.drawn) == 2 and c.where == (28, 19) and c.drawn[1][3] == (120, 40), 'the prompt has a picture with its own place: %r' % (c.where,)); c.drawn.clear(); check(c.key(b's') == ['S'], 'a key'); c.end()
if __name__ == '__main__':
    bad = []; names = [n for n in ('jxl', 'sixel', 'toggle', 'others', 'sizes', 'header', 'enter', 'bar', 'screens') if os.environ.get('PART', n) == n]
    def part(n):
        out = []; ck = lambda ok, t: (out.append((ok, n + ': ' + t)))
        try: globals()['t_' + n](board(D + '/' + n), ck)
        except BaseException as e: import traceback; out.append((False, n + ': ' + traceback.format_exc()))
        return out
    with concurrent.futures.ThreadPoolExecutor(7) as ex:
        for out in ex.map(part, names):
            for ok, t in out: print('  ok   ' if ok else '  FAIL ', t); ok or bad.append(t)
    print('%d failed' % len(bad)); sys.exit(1 if bad else 0)
