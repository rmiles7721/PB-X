#!/usr/bin/env python3
"""Menus with a light bar (a picture with NAME.INI [Lightbar]) in the real pbx: what the bar looks like and puts back, arrow keys in one
piece and in several, Escape, long keys, items the caller may not use, TIMER, 40 / 80 / 132 columns, windows that are too small or
change, line mode, no ANSI; and menus without the file.
run_lightbar_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch [--old pbx]
--old: another pbx; what it sends for a menu without the file must be the same, byte for byte.  Everybody in here is made up."""
import concurrent.futures, os, re, shutil, socket, struct, subprocess, sys, time
av = sys.argv[1:]; OLD = None
if '--old' in av: i = av.index('--old'); OLD = os.path.abspath(av[i + 1]); del av[i:i + 2]
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in av[:6]]
s = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'run_msgart_test.py')).read(); exec(s[s.index('class Term:'):s.index('def same(')])   # the same terminal
PROMPT = 'PICK-ONE:'
def menu(items, prompt='|[X02|[Y22|07' + PROMPT, more=''):
    return '[Menu]\r\nPrompt = "%s"\r\n%sColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' % (prompt, more) + ''.join(i + ' terminals=255\r\n' for i in items)
RUN = ['%s 5 7 "RAN-%s" ";"' % (k, n) for k, n in (('B', 'B'), ('/L', 'L'), ('/LX', 'LX'), ('S', 'S'), ('#91', 'BRACKET'), ('#27', 'ESC'), ('#13', 'ENTER'), ('A', 'A'), ('C', 'C'), ('D', 'D'), ('H', 'H'), ('O', 'O'), ('Z', 'Z'))] + ['B 5 7 "RAN-B2" ";"', 'P 5 7 "RAN-P" ";" level=200-255']
MENUS = {
 'GLOBAL': menu(['G 5 7 "RAN-G" ";"']),
 'TOP':    menu(['#1 40 7 "MAIN" ";"', '#1 5 7 "HEAD" ";"', '2 2 7 "TIMED" ";"', '3 2 7 "PLAIN" ";"', '4 2 7 "WRONG" ";"', '5 42 7 "" ";"', '6 21 7 "OFF /Q" ";"', '7 2 7 "TYPED" ";"', '8 2 7 "ANIM" ";"', '9 90 7 "%s" ";"' % r'C:\PB\GFILES'] + RUN, '|DFPMPT|', 'Prompt.C132 = "|[X02|[Y30WIDE-PICK-ONE:"\r\n'),
 'TIMED':  menu(['#1 40 7 "MAIN" ";"', 'TIMER 5 7 "RAN-TIMER" ";" timer=2', 'Q 3 7 "" ";"'] + RUN),
 'TYPED':  menu(['#1 40 7 "MAIN" ";"', 'Q 3 7 "" ";"'] + RUN, more='Keys = Typed\r\n'),
 'ANIM':   menu(['#1 40 7 "MAIN" ";"', 'Q 3 7 "" ";"'] + RUN, '|[X02|[Y22|07' + PROMPT + '|ANDOTS|'),
 'PLAIN':  menu(['#1 40 7 "NOBAR" ";"', 'TIMER 5 7 "RAN-TIMER" ";" timer=2', 'Q 3 7 "" ";"', '# 0 7 "" "a line"'.replace('# ', 'X ')] + RUN),
 'WRONG':  menu(['#1 40 7 "SIZED" ";"', 'Q 3 7 "" ";"'] + RUN)}
# the bars: column, row, width.  Two columns; P is for level 200
BARS = (('B', 4, 8, 12), ('/L', 4, 9, 12), ('P', 4, 10, 12), ('S', 4, 12, 12), ('#91', 22, 9, 10), ('Z', 22, 20, 10))
COLOR = {'B': '1;33;44', '/L': '0;36', 'P': '0;31', 'S': '1;37;45', '#91': '0;32', 'Z': '1;30'}
def picture(mark, bars, cols):
    t = '\x1b[0m\x1b[2J\x1b[1;%dH%s' % (cols - len(mark), mark)
    for k, x, y, w in bars: t += '\x1b[%d;%dH\x1b[0;35m<\x1b[%sm%s\x1b[0;35m>' % (y, x - 1, COLOR[k], ('\x10' + k + ' \xdb\xb0item').ljust(w, '.')[:w])
    return t + '\x1b[1;1H'
def ini(bars, rows, color=79): return '; a remark\r\n[Lightbar]\r\nColor = %d     ; the bar\r\nRows = %d\r\n' % (color, rows) + ''.join('Item%d = %s,%d,%d,%d ; %s, a remark\r\n' % (i, *b, b[0]) for i, b in enumerate(bars, 1))
moved = lambda dx, dy: [(k, x + dx, y + dy, w) for k, x, y, w in BARS]
def board(D):
    B = D + '/PB'; L = B + '/LANG/ENGLISH'; q = dict(stdout=subprocess.DEVNULL); shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
    subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B], **q); os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
    shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
    subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
    for n in os.listdir(L + '/MENUS'): os.remove(L + '/MENUS/' + n)
    for n, t in MENUS.items(): open(L + '/MENUS/%s.MNU' % n, 'w', newline='').write(t)
    def put(n, t): open(L + '/TXTFILES/' + n, 'w', encoding='latin-1', newline='').write(t)
    put('MAIN.ANS', picture('EIGHTY', BARS, 80)); put('MAIN.INI', ini(BARS, 24)); put('NOBAR.ANS', picture('NOBAR', BARS, 80)); put('MAIN.ASC', 'PLAINTEXT\r\n')
    put('MAIN.C40.ANS', picture('FORTY', moved(-1, 1), 40)); put('MAIN.C40.INI', ini(moved(-1, 1), 24)); put('MAIN.C132.ANS', picture('HUGE', moved(60, 9), 132)); put('MAIN.C132.INI', ini(moved(60, 9), 37))
    put('SIZED.ANS', picture('SZ', BARS, 80)); put('SIZED.C40.ANS', picture('SZ40', moved(-2, 0), 40)); put('SIZED.INI', ini(BARS, 24))      # no .INI for the 40 column one
    for a, b in (('', 'EIGHTY'), ('.C40', 'FORTY'), ('.C132', 'HUGE')):
        put('HEAD%s.ANS' % a, '\x1b[1;1HHEAD-%s' % b); put('PMPT%s.ANS' % a, '\x1b[22;2H\x1b[0;37m%s-%s' % (b, PROMPT))
    put('HEAD.ASC', 'HEAD\r\n'); put('PMPT.ASC', PROMPT); put('DOTS.ANM', '200\r\n|[X30|12*\r\n|[X30|12+\r\n:end |[X30|12!\r\n')
    for e in ('ANS', 'ASC'):
        for n in ('B', 'B2', 'L', 'LX', 'S', 'BRACKET', 'ESC', 'ENTER', 'A', 'C', 'D', 'H', 'O', 'Z', 'P', 'G', 'TIMER'): put('RAN-%s.%s' % (n, e), '<ran %s>\r\n' % n)
    open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 50, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
    subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '50', '', 'ansi+hot'], **q); return B
class Call:
    def __init__(s, B, cols=80, rows=25, pbx=None, naws=False):
        a, b = socket.socketpair(); s.a = a; a.settimeout(.02); s.cols, s.rows, s.naws = cols, rows, naws; s.T = Term(rows or 45, True, cols); s.got = bytearray(); s.all = bytearray()
        s.p = subprocess.Popen([pbx or PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400'] + ([] if naws else ['-RAWraw:%d:%d' % (cols, rows)]), pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
        if naws: s.size(cols, rows)
        s.until('last name'); a.sendall(b'Mia Mixed\r'); s.until('our password'); a.sendall(b'secret99\r'); assert s.until(PROMPT, 25), bytes(s.got[-300:])
        s.pump(.5); s.T.odd.clear()
    def size(s, c, r, term=True):
        if term: s.T = Term(r or 45, True, c); s.cols, s.rows = c, r
        s.a.sendall(b'\xff\xfb\x1f\xff\xfa\x1f' + struct.pack('>HH', c, r) + b'\xff\xf0')
    def pump(s, quiet=.2, secs=6):
        last = end = time.time(); end += secs
        while time.time() < end and time.time() - last < quiet:
            try: x = s.a.recv(65536)
            except socket.timeout: continue
            except OSError: break
            if not x: break
            last = time.time(); s.all += x
            if s.naws: x = re.sub(rb'\xff[\xfb-\xfe].', b'', x)
            s.got += x; s.T.feed(x)
            if b'\x1b[6n' in x: s.a.sendall(b'\x1b[%d;%dR' % (s.rows or 45, s.cols))
    def until(s, t, secs=20):
        end = time.time() + secs
        while t.encode() not in s.got and time.time() < end: s.pump(.3 if t == PROMPT else .05, 1); (t == PROMPT and t.encode() not in s.got and s.a.sendall(b'\r'))
        return t.encode() in s.got
    def key(s, *parts, gap=.1, wait=.25):
        """the pieces, one after another; gives what ran"""
        s.got.clear()
        for i, k in enumerate(parts): time.sleep(gap if i else 0); s.a.sendall(k)
        s.pump(wait); return re.findall(r'<ran (\w+)>', s.got.decode('latin-1'))
    def bar(s, bars=BARS, high=('7', '1', (1,))):
        """the items under a bar, and whether all else has the picture's colours"""
        lit, same = [], True
        for k, x, y, w in bars:
            c = s.T.c[y - 1][x - 1:x - 1 + w]; u = Term(1, True, 1); u.a = '0'; u.attr(COLOR[k]); text = ('\x10' + k + ' \xdb\xb0item').ljust(w, '.')[:w].encode('latin-1')
            if bytes(a for a, _ in c) != text: same = False
            if all(b == high for _, b in c): lit.append(k)
            elif any(b != u.col() for _, b in c): same = False
            if s.T.c[y - 1][x - 2][1][0] != '5' or s.T.c[y - 1][x - 1 + w] != (62, ('5', '0', ())): same = False
        return lit, same
    def end(s):
        s.a.close()
        try: s.p.wait(10)
        except subprocess.TimeoutExpired: s.p.kill()
UP, DN, RT, LT = b'\x1b[A', b'\x1b[B', b'\x1b[C', b'\x1b[D'; ESC = b'\x1b'
def t_keys(B, check):
    c = Call(B); check(c.bar() == (['B'], True), 'the first item has the bar, the rest is as drawn: %r' % (c.bar(),)); at = (c.T.x, c.T.y)
    check(at == (len('EIGHTY-' + PROMPT) + 1, 21), 'the cursor is at the prompt: %r' % (at,))
    seq = []
    for k in (DN, DN, DN, DN, DN, UP, UP): ran = c.key(k); b = c.bar(); seq.append(b[0]); check(b[1] and not ran and (c.T.x, c.T.y) == at, 'moved: %r' % (b,))
    check(seq == [['/L'], ['S'], ['#91'], ['Z'], ['B'], ['Z'], ['#91']], 'down and up in order, around the end, not on what she may not use: %r' % seq)
    seq = []
    for k in (LT, LT, RT, RT, b'\x1b[H', b'\x1b[F', b'\x1b[1~', b'\x1b[4~', b'\x1b[7~', b'\x1b[8~', b'\x1bOH', b'\x1bOB', b'\x1bOA', b'\x1b[K', LT, b'\x1b[5~', b'\x1b[1;5A'): check(not c.key(k), 'nothing runs'); seq.append(c.bar()[0][0])
    check(seq == ['/L', '/L', '#91', '#91', 'B', 'Z', 'B', 'Z', 'B', 'Z', 'B', '/L', 'B', 'Z', 'S', 'S', '/L'], 'left, right, Home, End and their other forms: %r' % seq)
    check(not c.T.odd, 'nothing odd was sent: %r' % c.T.odd[:3]); c.end()
def t_split(B, check):
    c = Call(B)
    for parts, g in (((ESC, b'[', b'B'), .1), ((ESC, b'[B'), .25), ((b'\x1b[', b'A'), .3), ((ESC, b'OB'), .2), ((b'\x1b[1', b'~'), .3)): check(c.key(*parts, gap=g, wait=.6) == [], 'pieces %r run nothing' % (parts,))
    check(c.bar() == (['B'], True), 'and the bar moved by them: %r' % (c.bar(),))
    check(c.key(ESC, wait=.9) == ['ESC'], 'Escape alone is its item'); check(c.key(b'\x1bz', wait=.9)[:1] == ['ESC'], 'Escape with a key right behind it is Escape')
    check(c.key(b'[') == ['BRACKET'] and c.bar()[0] == ['#91'], 'the key [, and the bar is on it then'); check(c.key(DN + DN + b'\r', wait=.5) == ['B', 'B2'], 'two arrows and Enter in one burst: both items of B')
    check(c.key(b's' + UP + b'\r', wait=.6)[0] == 'S', 'keys while the menu is drawn'); c.end()
def t_run(B, check):
    c = Call(B); check(c.key(b'\r') == ['B', 'B2'] and c.bar() == (['B'], True), 'Enter runs the items of the bar, never #13'); check(b'B\r\n' in c.got, 'its key is shown as if typed')
    c.key(DN); check(c.key(b'\r') == ['L'] and c.bar()[0] == ['/L'], 'a long key by the bar; the bar stays there'); check(b'/L\r\n' in c.got, 'and the whole key is shown')
    check(c.key(b'/', b'l', b'\r') == ['L'], 'the long key typed'); check(c.key(b'/', b'l', b'x') == ['LX'] and c.bar()[0] == ['/L'], 'one without a bar: the bar stays on the last one that has one')
    check(c.key(b'/', UP, b'l', b'\r') == ['L'], 'an arrow in the middle of a long key does nothing'); check(c.key(b'/', ESC, wait=.9) == [] and c.bar()[0] == ['/L'], 'Escape takes a started key back')
    check(c.key(b'p') == [] and c.key(b'g') == ['G'], 'no access: no key; a GLOBAL one'); check(c.key(b';') == [] and c.key(b's;b;', b'\r', wait=.5) == ['S', 'B', 'B2'], 'several with ;'); check(c.key(b';', b'\r') == [], '; and Enter: nothing runs')
    c.key(b's'); c.key(b'2', wait=.5); check(c.bar()[0] == ['B'], 'another menu starts at its first item'); c.key(b'z'); c.key(b'q', wait=.5); check(c.bar() == (['S'], True), 'and back: on the one used last: %r' % (c.bar(),))
    c.key(b'2', wait=.5); check(c.bar()[0] == ['Z'], 'the other one too'); c.end()
def t_timer(B, check):
    c = Call(B); c.key(b'2', wait=.5); c.key(DN); c.got.clear(); t = time.time(); r = False
    while time.time() - t < 1.4: r = r or c.key(DN, gap=0, wait=.3)
    check(not r, 'the TIMER waits while she moves'); t = time.time(); c.got.clear(); c.until('<ran TIMER>', 5); c.pump(.4); dt = time.time() - t
    check(b'ran TIMER' in c.got and 1.5 < dt < 4, 'then it runs: %.1f' % dt); b = c.bar(); check(len(b[0]) == 1 and b[0] != ['B'] and b[1], 'and the bar is back where it was: %r' % (b,))
    check(c.key(b'\r', wait=.5) != [], 'Enter works after it'); c.end()
def t_modes(B, check):
    c = Call(B); c.key(b'7', wait=.5); c.key(DN); check(c.key(b'\r') == ['L'], 'typed keys: Enter on the bar'); check(c.key(b's') == [] and c.key(b'\r') == ['S'], 'and a typed one needs Enter'); c.key(b'q\r', wait=.5)
    c.end()
    c = Call(B); c.key(b'8', wait=.7); check(chr(c.T.c[21][29][0]) in '*+' and c.bar() == (['B'], True), 'an animation in the prompt, with the bar'); x = (c.T.x, c.T.y)
    c.key(DN); check(chr(c.T.c[21][29][0]) == '!' and c.bar() == (['/L'], True) and (c.T.x, c.T.y) == x, 'a key ends it with its last text, then the bar moves'); check(c.key(b'\r') == ['L'], 'and Enter'); c.end()
    c = Call(B)                     # what 5 and 6 switch is kept for the next call: those two last, each with a board of its own
    c.key(b'5', wait=.8); c.key(b'\r' if PROMPT.encode() not in c.got else b'', wait=.5); c.key(DN); b = c.bar(); check(len(b[0]) == 1 and b[1], 'hotkeys off: the bar moves: %r' % (b,))
    check(c.key(b'\r', wait=.5) != [], 'hotkeys off: Enter on the bar'); check(c.key(b's') == [] and c.key(b'\r') == ['S'], 'hotkeys off: a typed line'); check(c.key(b'/lx\r') == ['LX'], 'hotkeys off: a long key'); c.end()
def t_noansi(B, check):
    c = Call(B); c.key(b'6', wait=.5); c.got.clear(); check(c.key(b's') == ['S'] and b'\x1b' not in c.got and b'PLAINTEXT' in c.got, 'no ANSI: text only, the keys work: %r' % bytes(c.got)[-200:]); check(c.key(b'\r') == ['ENTER'], 'no ANSI: Enter is #13'); c.end()
mark = lambda c: [m for m in ('EIGHTY', 'FORTY', 'HUGE') if m in c.T.text(0)[20:]]
parts = lambda c: sorted(set(re.findall(r'(HEAD-\w+|\w+-PICK-ONE|\w+(?=-PICK))', c.got.decode('latin-1'))))
def t_sizes(B, check):
    c = Call(B, 40, 25); check(mark(c) == ['FORTY'] and c.bar(moved(-1, 1)) == (['B'], True), '40 columns: %r %r' % (mark(c), c.bar(moved(-1, 1)))); c.key(DN); check(c.bar(moved(-1, 1)) == (['/L'], True) and c.key(b'\r') == ['L'], '40 columns: it works')
    c.key(b'4', wait=.5); got = c.got; check(b'SZ40' in got and b'44' not in re.sub(rb'1;33;44m', b'', got).split(b'SZ40')[1], 'a picture of another size than the .INI: no bar'); check(c.key(DN + b'\r') == ['ENTER'], 'then Enter is #13 and an arrow nothing'); c.end()
    c = Call(B, 132, 37); b = moved(60, 9); check(mark(c) == ['HUGE'] and c.bar(b) == (['B'], True), '132 x 37: %r %r' % (mark(c), c.bar(b))); c.key(RT); check(c.bar(b) == (['#91'], True) and c.key(b'\r') == ['BRACKET'], '132 x 37: it works'); check('WIDE-PICK-ONE' in c.got.decode('latin-1') and b'HEAD-HUGE' in c.got, 'with the prompt and the other screens for 132'); c.end()
    c = Call(B, 132, 25); c.key(DN); check(mark(c) == ['EIGHTY'] and c.bar() == (['/L'], True), '132 x 25: the one for 80, with its bars: %r' % (c.bar(),)); c.key(b'\r'); g = c.got.decode('latin-1'); check('HEAD-EIGHTY' in g and 'EIGHTY-PICK' in g and 'HUGE' not in g and 'WIDE' not in g, '132 x 25: and the same for what it shows with it'); c.end()
    c = Call(B, 80, 20); check(c.key(DN + b'\r') == ['ENTER'] and c.bar()[0] == [], 'too few rows: no bar, Enter is #13'); check(c.key(b's') == ['S'], 'and the keys work'); c.end()
def t_resize(B, check):
    c = Call(B, 80, 25, naws=True); c.key(DN); check(c.bar() == (['/L'], True), 'telnet, 80 x 25'); c.got.clear(); c.size(90, 30, False); time.sleep(.1); c.size(132, 40, True); c.pump(.8)
    b = moved(60, 9); check(mark(c) == ['HUGE'] and c.bar(b) == (['/L'], True) and c.got.count(b'WIDE-PICK') == 1, 'a wider window: shown again, once, with the bar on the same item: %r %r %d' % (mark(c), c.bar(b), c.got.count(b'WIDE-PICK')))
    c.size(132, 25); c.pump(.8); check(mark(c) == ['EIGHTY'] and c.bar() == (['/L'], True), 'lower: %r' % (c.bar(),)); c.size(80, 15); c.pump(.8); c.size(80, 24); c.pump(.8); check(c.bar() == (['/L'], True) and c.key(b'\r') == ['L'], 'too low for a while, and back'); c.end()
def t_short(B, check):               # narrow and low: NAME.C40S before the same theme's NAME.C40
    X = B + '/LANG/ENGLISH/TXTFILES/'; low, tall = moved(-2, -2), moved(-1, 1); show = lambda c: ('SHORT' in c.T.text(0), 'FORTY' in c.T.text(0)[20:])
    def put(x, n, t): open(x + n, 'w', encoding='latin-1', newline='').write(t)
    def files(x): put(x, 'MAIN.C40S.ANS', picture('SHORT', low, 40)); put(x, 'MAIN.C40S.INI', ini(low, 24)); put(x, 'PMPT.C40S.ANS', '\x1b[20;2H\x1b[0;37mSHORT-' + PROMPT)
    files(X)
    c = Call(B, 40, 25); check(show(c) == (True, False) and c.bar(low) == (['B'], True) and b'SHORT-PICK' in c.got and b'HEAD-FORTY' in c.got, '40 x 25: the short picture, its bars and prompt, and .C40 where there is no short one: %r %r' % (show(c), c.bar(low)))
    c.key(DN); check(c.key(b'\r') == ['L'], '40 x 25: the bar works'); c.key(b'4', wait=.5); check(b'SZ40' in c.got, '40 x 25: a menu without a short picture'); c.end()
    c = Call(B, 40, 35, naws=True); check(show(c) == (False, True) and c.bar(tall) == (['B'], True) and b'SHORT' not in c.got, '40 x 35: the .C40 one: %r' % (show(c),))
    c.key(DN); c.size(40, 34); c.pump(.8); check(show(c) == (True, False) and c.bar(low) == (['/L'], True), 'made lower: the short one, the bar on the same item'); c.end()
    c = Call(B, 40, 0, naws=True); check(show(c) == (False, True), 'rows not known: the .C40 one: %r' % (show(c),)); c.end()
    c = Call(B, 80, 25); check(mark(c) == ['EIGHTY'] and b'SHORT' not in c.got, '80 x 25: as before'); c.end()
    F = B + '/LANG/BASE/TXTFILES/'; os.makedirs(F); files(F); [os.remove(X + n) for n in ('MAIN.C40S.ANS', 'MAIN.C40S.INI', 'PMPT.C40S.ANS')]      # a theme it falls back to
    shutil.copy(B + '/LANG/ENGLISH/ENGLISH.TXT', B + '/LANG/BASE/BASE.TXT'); subprocess.check_call([TXT, 'txt2lang', B + '/LANG/BASE/BASE.TXT', B + '/LANG/BASE/BASE.PBL'], stdout=subprocess.DEVNULL)
    t = open(B + '/LANG/ENGLISH/ENGLISH.TXT', encoding='latin-1', newline='').read(); t, n = re.subn(r'(?mi)^(\[Language\]\r?\n)(FallsBackTo.*\n)?', lambda m: m[1] + 'FallsBackTo = "BASE"\r\n', re.sub(r'(?mi)^FallsBackTo.*\n', '', t), count=1); check(n == 1, 'the fallback is set')
    open(B + '/LANG/ENGLISH/ENGLISH.TXT', 'w', encoding='latin-1', newline='').write(t); subprocess.check_call([TXT, 'txt2lang', B + '/LANG/ENGLISH/ENGLISH.TXT', B + '/LANG/ENGLISH/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
    c = Call(B, 40, 25); check(show(c) == (False, True) and c.bar(tall) == (['B'], True), "the theme's own .C40 goes before a short one of the theme it falls back to: %r" % (show(c),)); c.end()
    for n in ('MAIN.C40.ANS', 'MAIN.C40.INI'): put(F, n, 'x'); os.remove(X + n)
    c = Call(B, 40, 25); check(show(c) == (True, False) and c.bar(low) == (['B'], True), 'without its own: the short one from there: %r %r' % (show(c), c.bar(low))); c.end()
def plain(B, pbx):
    c = Call(B, pbx=pbx); c.key(b'3', wait=.5); c.all.clear()
    for k in (b's', b'\r', b'/', b'l\r', b'b', b'/lx', b'[', ESC, b'p', b';', b's;b\r', DN): c.key(k, wait=.3)
    c.key(b'', wait=2.6); c.key(b'q', wait=.5); c.end(); return bytes(c.all)
def t_plain(B, check):
    a = plain(B, PBX); check(all(('<ran %s>' % n).encode() in a for n in ('S', 'ENTER', 'L', 'B2', 'LX', 'ESC', 'TIMER')) and b'NOBAR' in a, 'a menu without the file works as before')
    if OLD: cut = lambda x: x[:x.rindex(b'NOBAR')]; b = plain(B, OLD); check(cut(a) == cut(b), 'byte for byte: %d and %d' % (len(a), len(b))); open(D + '/new.bin', 'wb').write(a); open(D + '/old.bin', 'wb').write(b)
def t_library(B, check):             # function 90 takes GFMAIN / GFHI / GFLO for 132 columns, all three or none
    X = B + '/LANG/ENGLISH/TXTFILES/'; os.makedirs(B + '/GFILES'); [open(B + '/GFILES/%s.TXT' % n, 'w').write('words') for n in ('ONE', 'TWO')]
    for a, y in (('', 20), ('.C132', 33)):
        open(X + 'GFMAIN%s.ANS' % a, 'w').write('\x1b[2J\x1b[1;1HLIST%s\x1b[4;2H|!1\x1b[%d;70H|!2' % (a, y)); [open(X + 'GF%s%s.ANS' % (n, a), 'w').write('%s%s |$R20|&6' % (n, a)) for n in ('HI', 'LO')]
    open(X + 'GFMAIN.C132.INI', 'w').write('[Screen]\r\nRows = 37\r\n')
    for c, r, a in ((80, 25, ''), (132, 37, '.C132'), (132, 25, '')):
        k = Call(B, c, r); k.key(b'9', wait=.8); g = k.got.decode('latin-1'); check('LIST%s\x1b' % a in g and 'HI%s ' % a in g and 'LO%s ' % a in g and ('.C132' in g) == bool(a), 'library at %d x %d: %r' % (c, r, g[-300:])); k.key(ESC, wait=.5); k.end()
def t_mail(B, check):
    c = Call(B); c.key(DN); c.got.clear(); subprocess.check_call([SN, 'bbsmail', B, '1', 'Pat Poster', 'Mia Mixed', 'Hello', 'Hi'], stdout=subprocess.DEVNULL); n = c.until('to continue', 25); c.key(b'\r', wait=.6)
    check(n and c.bar() == (['/L'], True), "You've got mail, then the menu with the bar where it was: %r %r" % (c.bar(), bytes(c.got[:200]))); c.end()
def one(t):
    out = []; n = t.__name__[2:]
    def check(ok, what): out.append(('ok   ' if ok else 'FAIL ') + n + ': ' + what)
    try: t(board(D + '/' + n), check)
    except Exception as e: import traceback; check(False, traceback.format_exc())
    return out
want = os.environ.get('PART', ''); TESTS = [t for k, t in list(globals().items()) if k.startswith('t_') and want in k]
os.makedirs(D, exist_ok=True)
with concurrent.futures.ThreadPoolExecutor(6) as ex: lines = [l for r in ex.map(one, TESTS) for l in r]
print('\n'.join(lines)); fails = sum(l.startswith('FAIL') for l in lines); print('%d failures' % fails); sys.exit(fails != 0)
