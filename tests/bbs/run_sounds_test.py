#!/usr/bin/env python3
"""The sound library (menu function 104) in the real pbx: folders and descriptions, what a terminal with and without sound gets, one
file as it is and a batch in one ZIP over Zmodem, tags that wait for the next call, the question at logoff, 40 / 80 / 132 columns.
run_sounds_test.py pbx pbxtext smoke_import smoke_news sexyz theme-folder scratch      (the downloads need lrzsz's rz; without it they are left out)
The sounds are made here.  Everybody in here is made up."""
import base64, concurrent.futures, io, math, os, re, shutil, socket, struct, subprocess, sys, time, wave, zipfile
PBX, TXT, SI, SN, SX, TH, D = [os.path.abspath(a) for a in sys.argv[1:8]]
s = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'run_msgart_test.py')).read(); exec(s[s.index('class Term:'):s.index('def same(')])   # the same terminal
RZ = shutil.which('rz') or shutil.which('lrz'); PROMPT = 'PICK-ONE:'
def sound(rate=48000, bits=24, secs=.5, ch=2, comment=''):
    n = int(rate * secs); w = bits // 8; f = bytearray()
    for i in range(n):
        v = int(math.sin(i * 440 * 2 * math.pi / rate) * .5 * (1 << (bits - 1)))
        f += (v + 128 if w == 1 else v).to_bytes(w, 'little', signed=w > 1) * ch
    b = io.BytesIO(); W = wave.open(b, 'wb'); W.setparams((ch, w, rate, n, 'NONE', '')); W.writeframes(bytes(f)); W.close(); d = b.getvalue()
    if comment: c = comment.encode() + b'\0'; c += b'\0' * (len(c) % 2); l = b'INFOICMT' + struct.pack('<I', len(c)) + c; d += b'LIST' + struct.pack('<I', len(l)) + l; d = d[:4] + struct.pack('<I', len(d) - 8) + d[8:]
    return d
LONG = 'BELL/ALRMBell_Old style fire alarm bell; hand cranked, and then a name that goes on and on_CS_USC.wav'
FILES = {'Alarms/' + LONG: sound(), 'Alarms/BUZZ/buzz_one.wav': sound(8000, 8, .3, 1), 'Alarms/BUZZ/two.WAV': sound(44100, 16, 30, 1), 'Alarms/zbad.wav': b'RIFF nothing',
         'Doors/creak.wav': sound(22050, 16, .3, 1, 'Says so itself'), 'Doors/my_door-slam.wav': sound(22050, 16, .3, 1), 'Doors/readme.txt': b'not a sound', 'Doors/old.voc': b'Creative Voice File\x1a'}
LIST = ('# a remark\r\n/\tall\tThe Big Tape\tCC0\r\nAlarms/\tAlarms and bells\tThe Alarm Tape\r\n' + 'Alarms/BELL/ALRMBell-Old_style_fire_alarm_bell_ hand cranked, and then a name that goes on and on_CS_USC.mp3\tOld fire bell, cranked by hand\r\n'
        + 'from/somewhere/else/MY DOOR-SLAM.ogg\tA heavy oak door that is slammed by somebody in a very bad mood, and then it falls off its hinges\tThe Door Tape\r\n' + 'alarms/buzz/BUZZ_ONE.WAV\tA short buzz\tMade at home\tCC BY 4.0\r\n')
def board(D):
    B = D + '/PB'; L = B + '/LANG/ENGLISH'; q = dict(stdout=subprocess.DEVNULL); shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
    subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B], **q); os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
    shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
    subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
    for n in os.listdir(L + '/MENUS'): os.remove(L + '/MENUS/' + n)
    items = [r'9 104 7 "C:\PB\SOUNDLIB;Sounds to take;2" ";"', r'8 104 7 "C:\PB\NOTHERE" ";"', 'G 9 7 "/F" ";"', '6 21 7 "OFF /Q" ";"']
    for m, i in (('TOP', items), ('GLOBAL', [])): open(L + '/MENUS/%s.MNU' % m, 'w', newline='').write('[Menu]\r\nPrompt = "|CL|07%s"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' % PROMPT + ''.join(x + ' terminals=255\r\n' for x in i))
    for n in ('GOODBYE.ANS', 'GOODBYE.ASC'): open(L + '/TXTFILES/' + n, 'w').write('SO-LONG\r\n')
    for n, d in FILES.items(): p = B + '/SOUNDLIB/' + n; os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(d)
    open(B + '/SOUNDLIB/SOUNDS.TXT', 'w', newline='').write(LIST)
    p = bytearray(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../tools/protocol/PROTOCOL.PRO'), 'rb').read()); open(B + '/PROTOCOL.PRO', 'wb').write(p); shutil.copy(SX, B + '/sexyz.exe')
    open(B + '/FILECFG.PRO', 'wb').close(); open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 50, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60)); open(B + '/LIMITS.PRO', 'ab').write(struct.pack('<Hhhh6sHBHHhh3x', 255, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
    subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '50', '', 'ansi+hot'], **q); subprocess.check_call([SN, 'adduser', B, 'Sue Sysop', 'secret99', '255', '', 'ansi+hot'], **q); subprocess.check_call([SN, 'adduser', B, 'Pat Plain', 'secret99', '50', '', 'hot'], **q); return B
CTERM, SYNC, NOLIB = b'\x1b[=67;84;101;114;109;1;316c', b'\x1b[=7;100;1n', b'\x1b[=7;100;0n'
class Call:
    """kind: 'sound' a SyncTERM, 'nolib' one without its sound library, '' any other terminal"""
    def __init__(s, B, kind='sound', cols=80, rows=25, who='Mia Mixed'):
        a, b = socket.socketpair(); s.a = a; a.settimeout(.02); s.B, s.cols, s.rows, s.kind = B, cols, rows, kind; s.T = Term(rows, True, cols); s.got = bytearray(); s.apc = []; s.rest = b''
        s.p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw:%d:%d' % (cols, rows)], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
        s.until('last name'); a.sendall(who.encode() + b'\r'); s.until('our password'); a.sendall(b'secret99\r'); assert s.until(PROMPT, 25), bytes(s.got[-300:]); s.pump(.5); s.T.odd.clear()
    def pump(s, quiet=.25, secs=8):
        last = end = time.time(); end += secs
        while time.time() < end and time.time() - last < quiet:
            try: x = s.a.recv(65536)
            except socket.timeout: continue
            except OSError: break
            if not x: break
            last = time.time(); s.got += x; x = s.rest + x; s.rest = b''; i = x.rfind(b'\x1b_')
            if i >= 0 and b'\x1b\\' not in x[i:]: x, s.rest = x[:i], x[i:]
            for m in re.finditer(rb'\x1b_(.*?)\x1b\\|\x1b\[6n|\x1b\[0?c', x, re.S):
                if m[1] is not None:
                    s.apc.append(m[1])
                    if m[1].startswith(b'SyncTERM:Q;') and s.kind: s.a.sendall(SYNC if s.kind == 'sound' else NOLIB)
                elif m[0].endswith(b'n'): s.a.sendall(b'\x1b[%d;%dR' % (s.rows, s.cols))
                else: s.a.sendall(CTERM if s.kind else b'\x1b[?1;2c')
            s.T.feed(re.sub(rb'\x1b_.*?\x1b\\', b'', x, flags=re.S))
    def until(s, t, secs=20):
        end = time.time() + secs
        while t.encode() not in s.got and time.time() < end: s.pump(.3 if t == PROMPT else .05, 1); (t == PROMPT and t.encode() not in s.got and s.a.sendall(b'\r'))
        return t.encode() in s.got
    def key(s, k, wait=.3): s.got.clear(); s.apc.clear(); s.a.sendall(k); s.pump(wait); return s.text()
    def text(s): return '\n'.join(bytes(a for a, _ in l).decode('cp437').rstrip() for l in s.T.c)
    def fetch(s, k, more=b''):
        """a key that starts a download, taken with rz; what came, by name"""
        d = s.B + '/../got%d' % time.time_ns(); os.makedirs(d); s.key(k, .8); s.key(b'Z', .8); s.key(b'\r', .8); s.got.clear(); s.a.sendall(more or b'\r')
        s.a.setblocking(True); r = subprocess.run([RZ, '-b', '-y'], stdin=s.a, stdout=s.a, stderr=subprocess.DEVNULL, cwd=d, timeout=60); s.a.settimeout(.02); s.pump(1)
        return {n: open(d + '/' + n, 'rb').read() for n in os.listdir(d)}
    def end(s):
        s.a.close()
        try: s.p.wait(10)
        except subprocess.TimeoutExpired: s.p.kill()
DN = b'\x1b[B'; ESC = b'\x1b'
def t_browse(B, check):
    c = Call(B); t = c.key(b'9', .8); check('Sounds to take' in t and re.search(r'Alarms and bells +4 sounds', t) and re.search(r'Doors +3 sounds', t), 'the categories: ' + t); check('The Alarm Tape' in t and 'CC0' in t, 'where a category comes from: ' + t)
    t = c.key(b'\r'); check('Old fire bell, cranked by hand' in t and 'A short buzz' in t and re.search(r'two\.WAV +2.5M +two', t), 'one list with descriptions: ' + t); l = [x for x in t.split('\n') if 'ALRMBell' in x]
    check(l and len(l[0]) < 80 and LONG[5:80] in t and 'From: The Alarm Tape  (CC0)' in t, 'the whole name and where it is from: ' + t); t = c.key(DN); check('0.3 s' in t and 'From: Made at home  (CC BY 4.0)' in t and 'buzz_one.wav' in t, 'the next one: ' + t)
    c.key(ESC, .9); c.key(DN); t = c.key(b'\r'); check('Says so itself' in t and 'A heavy oak door' in t and 'old.voc' in t and 'readme' not in t, 'what the file says, or its name: ' + t); t = c.key(DN); check('mood, and then' in t and 'falls off its hinges\n' in t and 'From: The Door Tape  (CC0)' in t, 'a long one, and a folder that was moved: ' + t)
    t = c.key(b'/fire CRANKED\r', .6); check('Old fire bell' in t and '1 of 1' in t and 'Sounds with: fire CRANKED' in t, 'found by two words: ' + t); c.key(ESC, .9); t = c.key(b'fzebra\r', .6); check('No sound with: zebra' in t, 'nothing found: ' + t)
    t = c.key(b'?'); check('download the tagged ones' in t and 'sysop' not in t, 'help: ' + t); c.key(b' '); c.key(ESC, .9); t = c.key(ESC, .9); check(PROMPT in t, 'and out: ' + t); check(not c.T.odd, 'nothing odd: %r' % c.T.odd[:3])
    t = c.key(b'8', .6); check(PROMPT in t or 'older' in t, 'no such folder'); c.end()
def t_play(B, check):
    c = Call(B); c.key(b'9', .8); c.key(b'\r'); t = c.key(b'\r', .6); w = [a for a in c.apc if a.startswith(b'SyncTERM:C;S;')]; check(len(w) == 1 and 'Playing (0.5 s)' in t, 'Enter plays it: %r ' % c.apc[-4:] + t); d = base64.b64decode(w[0].split(b';')[3]); W = wave.open(io.BytesIO(d))
    check((W.getsampwidth(), W.getnchannels()) == (2, 1) and W.getframerate() <= 22050 and abs(W.getnframes() / W.getframerate() - .5) < .05, 'as 16 bit mono: %r' % (W.getparams(),))
    v = struct.unpack('<%dh' % W.getnframes(), W.readframes(W.getnframes())); z = sum((a < 0) != (b < 0) for a, b in zip(v, v[1:])); check(12000 < max(v) < 20000 and abs(z - 440) < 12, 'and it is the same tone: %d %d' % (max(v), z))
    names = [a.split(b';')[0:2] for a in c.apc]; check(c.apc[-1] == b'SyncTERM:A;Queue;C=2;S=250' and b'SyncTERM:A;Load;S=250;' + w[0].split(b';')[2] in c.apc, 'loaded and queued')
    t = c.key(b'\r'); check(not any(a.startswith(b'SyncTERM:C') for a in c.apc) and c.apc[-1].startswith(b'SyncTERM:A;Queue'), 'again: not sent again'); c.key(b's'); check(c.apc == [b'SyncTERM:A;Flush;C=2'], 'S stops it: %r' % c.apc)
    c.key(DN); c.key(b'\r', .6); check(any(a.startswith(b'SyncTERM:C;S') for a in c.apc), '8 bit'); c.key(DN); t = c.key(b'\r', .8); w = [a for a in c.apc if a.startswith(b'SyncTERM:C;S;')]; check('first 2 seconds' in t and w and len(w[0]) < 130000, 'a long one: its start: ' + t)
    c.key(DN); t = c.key(b'\r'); check("can't be played" in t and not any(a.startswith(b'SyncTERM:C') for a in c.apc), 'a broken one: ' + t); c.key(ESC, .9); c.key(ESC, .9); check(b'SyncTERM:A;Flush;C=2' in c.apc, 'leaving stops it'); c.end()
    for kind in ('nolib', ''):
        c = Call(B, kind); c.key(b'9', 2.5); a = list(c.apc); c.key(b'\r'); t = c.key(b'\r', .5); check("can't play sounds" in t and not c.apc and (kind or not a) and not any(b'A;' in x for x in a), '%s: no sound is sent: %r ' % (kind or 'any', a) + t); c.end()
def t_get(B, check):
    c = Call(B); c.key(b'9', .8); c.key(b'\r'); g = c.fetch(b'd'); check(g == {LONG[5:]: FILES['Alarms/' + LONG]}, 'one file as it is: %r' % [(k, len(v)) for k, v in g.items()]); c.key(b'\r', .6)
    t = c.key(b' '); t = c.key(b' '); check(t.count('\u221a') == 2 and '2 tagged' in t and '3 of 4' in t, 'Space tags and goes on: ' + t); g = c.fetch(b'b'); z = zipfile.ZipFile(io.BytesIO(g.get('SOUNDS.ZIP', b''))) if g.get('SOUNDS.ZIP') else None
    check(z and z.testzip() is None and sorted(z.namelist()) == sorted(['ABOUT.TXT', 'Alarms/' + LONG, 'Alarms/BUZZ/buzz_one.wav']) and z.read('Alarms/BUZZ/buzz_one.wav') == FILES['Alarms/BUZZ/buzz_one.wav'], 'two in a ZIP: %r %r' % (list(g), z and z.namelist()))
    a = z.read('ABOUT.TXT').decode() if z else ''; check('A short buzz' in a and 'From: Made at home' in a and 'License: CC BY 4.0' in a and 'From: The Alarm Tape' in a, 'with what they are: ' + a)
    t = c.key(b'\r', .6); check('tagged' not in t.split('\n')[23] and '\u221a' not in t, 'and the tags are gone: ' + t); check(not os.path.exists(B + '/DATA/SOUNDTAG/MIA_MIXED.LST') and not [f for p in os.walk(B) for f in p[2] if f == 'SOUNDS.ZIP'], 'nothing is left behind'); c.end()
    log = B + '/DOWNLOAD.LOG'
def t_logoff(B, check):
    c = Call(B); c.key(b'9', .8); c.key(b'\r'); t = c.key(b'a'); check(t.count('\u221a') == 4 and '4 tagged' in t, 'A tags all: ' + t); t = c.key(b'a'); check('\u221a' not in t, 'and none'); c.key(b'a'); c.key(ESC, .9); t = c.key(b't'); check('Tagged sounds' in t and '1 of 4' in t, 'T lists them: ' + t); c.a.sendall(b'x'); c.end()      # hung up
    c = Call(B); t = c.key(b'g', .6); check("Tagged sounds you haven't downloaded: 4" in t and 'SO-LONG' not in t, 'at logoff, a call later: ' + t); c.key(b'k', .6); check(b'SO-LONG' in c.got and b'SyncTERM' not in c.got, 'K keeps them'); c.end()
    if RZ:
        c = Call(B); c.key(b'g', .6); g = c.fetch(b'd'); z = zipfile.ZipFile(io.BytesIO(g['SOUNDS.ZIP'])) if 'SOUNDS.ZIP' in g else None; check(z and len(z.namelist()) == 5, 'D downloads them: %r' % list(g)); c.key(b'\r', 1); c.pump(1, 5); c.end()
        c = Call(B); c.key(b'g', .6); check(b'SO-LONG' in c.got and b'Tagged' not in c.got, 'then it asks no more'); c.end(); c = Call(B); c.key(b'9', .8); c.key(b'\r'); c.key(b' '); c.end()
        c = Call(B); c.key(b'9', .8); c.key(b'\r'); g = c.fetch(b'b', b'g'); c.key(b'\x20', 13); c.end(); check(list(g) == [LONG[5:]] and not os.path.exists(B + '/DATA/SOUNDTAG/MIA_MIXED.LST'), 'a download that ends the call takes the tag off: %r' % list(g))
        c = Call(B); c.key(b'9', .8); c.key(b'\r'); c.key(b' '); c.end()
    c = Call(B); c.key(b'g', .6); c.key(b'c', .6); check(b'empty now' in c.got and b'SO-LONG' in c.got and not os.path.exists(B + '/DATA/SOUNDTAG/MIA_MIXED.LST'), 'C clears them'); c.end()
def t_sizes(B, check):
    for w, h in ((40, 25), (132, 37), (80, 24)):
        c = Call(B, cols=w, rows=h); t = c.key(b'9', .8); t = c.key(b'\r'); l = t.split('\n'); check('Old fire bell' in t and '1 of 4' in l[22] and 'Esc' in l[23] and ('ALRMBell' in l[2]) == (w > 40), '%d x %d: ' % (w, h) + t); t = c.key(DN); check('Alarms and bells' in t.split('\n')[0], '%d: nothing moved' % w); c.end()
    os.makedirs(B + '/LANG/ENGLISH/TXTFILES', exist_ok=True); open(B + '/LANG/ENGLISH/TXTFILES/SOUNDLIB.ANS', 'w').write('\x1b[2J\x1b[1;1HMY-FRAME\x1b[1;30H|!3\x1b[1;60H|!4\x1b[5;5H|!1\x1b[12;70H|!2\x1b[14;5H|!5\x1b[14;70H|!6\x1b[18;5H|!7')
    c = Call(B); c.key(b'9', .8); t = c.key(b'\r'); l = t.split('\n'); check('MY-FRAME' in t and 'ALRMBell' in l[4] and 'Alarms and bells' in l[0] and '1 of 4' in l[17] and LONG[5:60] in l[13], 'a screen of the theme: ' + t); c.end()
def t_sysop(B, check):
    c = Call(B, who='Sue Sysop'); c.key(b'9', .8); c.key(b'\r'); c.key(DN); t = c.key(b'e', .5); check('A short buzz' in t and 'buzz_one.wav' in t, 'E: ' + t); c.key(b'\b' * 14 + b'A loud buzz\r'); c.key(b'\r'); t = c.key(b'\r', .6); check('A loud buzz' in t, 'changed: ' + t); c.end()
    x = open(B + '/SOUNDLIB/SOUNDS.TXT', newline='').read(); check(x.startswith('# a remark\r\n/\tall') and 'A loud buzz\tMade at home\tCC BY 4.0\r\n' in x and 'short buzz' not in x and x.count('\n') == 6 and not os.path.exists(B + '/SOUNDLIB/SOUNDS.NEW'), 'in the list: ' + x)
    c = Call(B); c.key(b'9', .8); c.key(b'\r'); t = c.key(b'e'); check('Description:' not in t, 'not for callers'); c.end()
def t_plain(B, check):
    c = Call(B, '', who='Pat Plain'); c.key(b'6', .6); c.key(b'9', .8); check(b'Alarms and bells' in c.got and b'\x1b' not in c.got, 'no ANSI: a list with numbers: %r' % bytes(c.got)); c.key(b'1\r', .6); check(b'A short buzz' in c.got, 'a folder'); c.key(b't2\r', .6); check(b'* buzz_one' in c.got, 'a tag: %r' % bytes(c.got)); c.key(b'\r', .6); c.key(b'\r', .6); check(PROMPT.encode() in c.got and b'\x1b' not in c.got, 'and back'); c.end()
def one(t):
    out = []; n = t.__name__[2:]
    def check(ok, what): out.append(('ok   ' if ok else 'FAIL ') + n + ': ' + (what.split('\n')[0] if ok else what))
    try: t(board(D + '/' + n), check)
    except Exception as e: import traceback; check(False, traceback.format_exc())
    return out
want = os.environ.get('PART', ''); TESTS = [t for k, t in list(globals().items()) if k.startswith('t_') and want in k and (RZ or k != 't_get')]
os.makedirs(D, exist_ok=True)
with concurrent.futures.ThreadPoolExecutor(7) as ex: lines = [l for r in ex.map(one, TESTS) for l in r]
print('\n'.join(lines)); fails = sum(l.startswith('FAIL') for l in lines); print('%d failures%s' % (fails, '' if RZ else ' (no rz: downloads not tried)')); sys.exit(fails != 0)
