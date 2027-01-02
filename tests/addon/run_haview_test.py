#!/usr/bin/env python3
"""The HAVIEW add-on with a pretend board, terminal and Home Assistant: run_haview_test.py <haview.so> <src/addons> <work folder>"""
import ctypes as C, http.server, json, os, re, shutil, struct, sys, threading, time, zlib
so, src, work = [os.path.abspath(a) for a in sys.argv[1:4]]
here = os.path.dirname(os.path.abspath(__file__))
s = open(here + '/../bbs/run_msgart_test.py').read(); exec(s[s.index('class Term:'):s.index('def same(')])   # the same terminal
shutil.rmtree(work, ignore_errors=True); os.makedirs(work + '/DATA/HA'); os.makedirs(work + '/ADDONS/HAVIEW')
for f in os.listdir(src + '/haview'):
    if f.endswith(('.LNG', '.INI')): shutil.copy(src + '/haview/' + f, work + '/ADDONS/HAVIEW')
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what[:900]); fails += not ok
# ---- Home Assistant
def png(w, h, px):
    def c(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(b''.join(b'\0' + b''.join(bytes(px(x, y)) for x in range(w)) for y in range(h)))) + c(b'IEND', b'')
PIC = png(200, 100, lambda x, y: (255, 0, 0) if x < 100 else (0, 0, 255) if y < 50 else (0, 255, 0)); asked = []
class HA(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        asked.append(self.path); ok = self.path.endswith('token=good'); b = PIC if ok else b'junk' if 'junk' in self.path else b'403'
        if 'away' in self.path: self.send_response(302); self.send_header('Location', '/api/x?token=good'); self.end_headers(); return
        self.send_response(200 if ok or 'junk' in self.path else 403); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    do_POST = do_GET
    def log_message(self, *a): pass
web = http.server.ThreadingHTTPServer(('127.0.0.1', 0), HA); threading.Thread(target=web.serve_forever, daemon=True).start()
def ini(server='http://127.0.0.1:%d/' % web.server_port, folder='DATA\\HA'): open(work + '/ADDONS/HAVIEW/HAVIEW.INI', 'w').write('[HAView]\nServer = %s\nFolder = %s\nOldMinutes = 10\nWidth = 640\nColors = 64\n' % (server, folder))
def page(name, d, age=0):
    f = work + '/DATA/HA/' + name + '.JSN'; open(f, 'wb').write(d if isinstance(d, bytes) else json.dumps(d, ensure_ascii=False).encode())
    if age: os.utime(f, (time.time() - age,) * 2)
def printer(**k): return dict({'title': 'Creality K2 Plus', 'time': '09:31', 'rows': [{'h': 'Print job', 'w': 1}, {'l': 'Status', 'v': 'Printing'}, {'l': 'File', 'v': 'Marine_PLA_23h8m8s.gcode and a name that is far too long for a screen of eighty columns, really'}, {'l': 'Progress', 'p': 45}, {'l': 'Layer', 'v': '120 of 300'},
    {'h': 'Temperatures'}, {'l': 'Nozzle', 'v': '220 °C (set to 220)'}, {'l': 'Bed', 'v': '60 °C'}, {'l': 'Chamber', 'v': '35 °C'}, {'h': 'Speed and fans'}, {'l': 'Speed', 'v': '100%'}, {'l': 'Model fan', 'v': 'On'}, {'h': 'Nothing in it'},
    {'h': 'Filament box'}, {'l': 'Slot 1', 'v': 'Hyper PLA', 'c': '#ff1e1e'}, {'l': 'Slot 2', 'v': 'PETG', 'c': '#000000FF'}, {'l': 'Slot 3', 'v': 'Empty'}, {'l': 'Slot 4', 'v': '🎵 Łódź ❤️ “x” |12@<NAME>@ \x1b[31m', 'c': 'nonsense'}],
    'pics': [{'k': 'P', 'l': 'Print preview', 'u': '/api/image_proxy/image.x?token=good'}, {'k': 'X', 'l': 'Bad', 'u': 'http://evil/api/'}, {'k': 'Q', 'l': 'Bad', 'u': '/api/q'}]}, **k)
# ---- the board: as the WEBSITES test has it
s = open(here + '/run_websites_test.py').read(); exec(s[s.index('P, I, V, F ='):s.index('UP, DOWN, ENTER')])
def link(p, n):
    d = C.string_at(p, n)
    if b'\x1b[6n' in d and T.answer: T.keys[:0] = list(T.says + b'\x1b[%d;%dR' % (T.real, T.cols))
    i = d.find(b'\x1bP')
    if i >= 0: e = d.index(b'\x1b\\', i); T.six.append((d[i:e + 2], re.findall(rb'\x1b\[(\d+);(\d+)H', d[:i])[-1])); d = d[:i] + d[e + 2:]
    T.term.feed(re.sub(rb'\x1b\[(c|<c|\?2;1S|1[46]t)', b'', d)); return -2 if T.gone else n             # questions only
cb = ty['link_write'](link); h.link_write = cb; T.real = 25
def run(args, *keys, **k):
    for x, y in dict(dict(cols=80, rows=25, real=0, theme='OZ', ansi=1, answer=True, says=b''), **k).items(): setattr(T, x, y)
    T.real = T.real or T.rows; T.term = Term(T.real, True, T.cols); T.gone = False; T.out = ''; T.keys = []; T.status = []; T.logs = []; T.six = []
    def snap(x): x.append([T.term.text(y) for y in range(T.term.h)])
    for x in keys: T.keys += list(x) if isinstance(x, bytes) else [x if callable(x) else lambda x=x: snap(x)]
    A.run(args.encode()); check(not T.term.odd, 'no strange codes: %r' % T.term.odd[:3]) if T.term.odd else None
    return T.out
def shot(args, *keys, **k): a = []; run(args, *(keys + (a, b'q', b'q')), **k); return '\n'.join(a[0]) if a else '(ended)'
SIX = b'\x1b[?62;4;22c'; ini(); page('k2', printer())
# ---- a screen
t = shot('k2'); print(t); l = t.split('\n')
check('Creality K2 Plus' in l[0] and l[0].endswith('as of 09:31'), 'title and time'); check(T.status == ['Looking around the house', ''] and not any(T.term.text(y) for y in range(25)), "who's online, and an empty screen at the end")
check('Temperatures' in t and [x for x in l if 'Temperatures' in x] and any('Temperatures' in x and ('Speed' in x or 'Filament' in x) for x in l), 'two columns'); check('220 °C (set to 220)' in t and re.search('█+░+ 45%', t), 'degrees and a bar'); check('██ Hyper PLA, Red' in t and '██ PETG, Black' in t, 'colours have names')
check('Nothing in it' not in t, 'no heading without rows'); check('"x" |12@<NAME>@ [31m' in t and '?' not in t, 'small pictures left out, codes are only text: %r' % [x for x in l if 'NAME' in x]); check('P = Print preview' in l[-1] and 'Bad' not in l[-1], 'the key for the picture, only of Home Assistant')
for cols, rows in ((40, 25), (80, 25), (132, 37), (80, 50)):
    for th in ('OZ', 'DEUTSCH', 'SPANISH'):
        t = shot('k2', cols=cols, rows=rows, theme=th); l = t.split('\n')
        if max(map(len, l)) >= cols or not l[rows - 1] or not l[0]: check(False, '%d %s: %r' % (cols, th, l))
    print(t); check(True, '%d x %d in three languages: nothing in the last column' % (cols, rows))
t = shot('k2', cols=40, rows=16); check('Space = more' in t, '40 columns: more than one screen'); u = shot('k2', b' ', cols=40, rows=16); check(u != t and 'Slot 4' in u + shot('k2', b'  ', cols=40, rows=16), 'Space')
t = shot('k2', theme='DEUTSCH'); check('Düse' in t and 'Druckvorschau' in t and 'Rot' in t and 'Stand 09:31' in t, 'German'); t = shot('k2', theme='SPANISH'); check('Boquilla' in t and 'Cámara' in t, 'Spanish')
t = shot('k2', rows=24, real=50); check('Q = quit' in t.split('\n')[49], 'a window of 50 rows and a user record that says 24')
# ---- new, old, none
def quiet(ms):                                                       # 'wait': nothing typed for two seconds
    while T.keys and callable(T.keys[0]): T.keys.pop(0)()
    if T.keys and T.keys[0] == 'wait': T.keys.pop(0); return -1
    return key(ms)
kq = ty['get_key'](quiet); h.get_key = kq
page('k2', printer()); a = []; b = []
def wait(f): f(); T.keys.insert(0, 'wait')
run('k2', a, lambda: wait(lambda: page('k2', printer(title='Second'))), b, b'q'); check('Creality' in a[0][0] and 'Second' in b[0][0], 'something new comes on the screen by itself: %r' % b[0][0])
page('k2', printer(), 3600); t = shot('k2'); check("hasn't sent anything since 09:31" in t, 'old: it says so')
for x in (b'', b'{"rows":', b'[]', b'7'): page('bad', x); t = shot('bad'); check('nothing from Home Assistant' in t, 'no good JSON: %r' % x)
t = shot('nothere'); check('nothing from Home Assistant' in t and any('NOTHERE' in x.upper() for x in T.logs), 'no file: on the screen and in the log')
for x in ('../HA/k2', '..', '', 'a b/c'): t = shot(x); check('Creality' not in t, 'a menu item for %r' % x)
page('media', {'title': 'Media Players', 'time': '1', 'rows': [], 'empty': 'Nothing is playing right now.'}); check('Nothing is playing right now.' in shot('media') and 'Gerade läuft nichts.' in shot('media', theme='DEUTSCH'), 'nothing playing')
check('needs ANSI' in run('k2', b'q', ansi=0), 'no ANSI')
# ---- pictures
def decode(b):                                                       # Sixel to pixels
    m = re.match(rb'\x1bP[\d;]*q"1;1;(\d+);(\d+)', b); w, hh = int(m[1]), int(m[2]); pal = {}; img = [[None] * w for _ in range(hh)]; x = y = c = 0; i = m.end()
    while b[i] != 27:
        ch = b[i:i + 1]
        if ch == b'#':
            m = re.compile(rb'#(\d+)(?:;2;(\d+);(\d+);(\d+))?').match(b, i); c = int(m[1]); i = m.end()
            if m[2]: pal[c] = tuple(int(v) for v in m.groups()[1:])
            continue
        n = 1
        if ch == b'!': m = re.compile(rb'!(\d+)').match(b, i); n = int(m[1]); i = m.end()
        if ch == b'$': x = 0
        elif ch == b'-': x = 0; y += 6
        else:
            v = b[i] - 63
            for k in range(6):
                if v >> k & 1:
                    for q in range(x, x + n): img[y + k][q] = pal[c]
            x += n
        i += 1
    return w, hh, img
page('k2', printer()); asked.clear(); t = shot('k2', b'p', says=SIX)
check(len(T.six) == 1 and asked == ['/api/image_proxy/image.x?token=good'], 'P: one picture from Home Assistant: %r %r' % (asked, T.logs)); w, hh, img = decode(T.six[0][0]); print('     %d x %d, %d bytes at %r' % (w, hh, len(T.six[0][0]), T.six[0][1]))
def near(a, b): return a and all(abs(p - q) < 6 for p, q in zip(a, b))
check(hh <= 21 * 16 and w <= 632 and abs(w - 2 * hh) < 3, 'it fits'); check(near(img[hh // 2][10], (100, 0, 0)) and near(img[5][w - 9], (0, 0, 100)) and near(img[hh - 5][w - 9], (0, 100, 0)) and not any(None in r for r in img), 'the right colours in the right places')
check('Creality K2 Plus - Print preview' in t and 'R = new picture' in t, 'title and keys'); run('k2', b'p', b'r', b'q', b'q', says=SIX); check(len(T.six) == 2, 'R: another one')
a = []; run('k2', b'p', b'q', a, b'q', says=SIX); check('Nozzle' in '\n'.join(a[0]), 'Q: back to the screen')
for n, x in (('its first answer', SIX), ('SyncTERM', b'\x1b[=67;84c\x1b[<0;1;2;4c'), ('its size in pixels', b'\x1b[?1;2c\x1b[?2;0;1280;800S\x1b[6;20;10t')): run('k2', b'p', b'q', b'q', says=x); check(len(T.six) == 1, 'a terminal with Sixel, by ' + n)
check(T.six[0][1] == (b'3', b'21'), 'in the middle too with larger letters: %r' % (T.six[0][1],))
for n, x in (('says no', b'\x1b[?1;2c'), ('says nothing', b'')):
    t = shot('k2', b'p', says=x); check("doesn't say" in t and not T.six, 'a terminal that %s: asked' % n); run('k2', b'p', b'y', b'q', b'q', says=x); check(len(T.six) == 1, '... Y'); a = []; run('k2', b'p', b'\r', a, b'q', says=x); check(not T.six and 'Nozzle' in '\n'.join(a[0]), '... Enter is no')
page('doorbell', {'title': 'Front Door', 'time': '1', 'pics': [{'k': 'P', 'l': '', 'u': '/api/camera_proxy/camera.d?token=good'}]}); t = shot('doorbell /PIC', says=SIX); check(len(T.six) == 1 and t.startswith('Front Door'), '/PIC: the picture at once')
run('doorbell /PIC', b'q', says=SIX); check(not T.gone, '... and Q is out of it')
for n, u in (('a key that is too old', '/api/camera_proxy/camera.d?token=SECRETOLD'), ('no picture', '/api/junk'), ('sent elsewhere', '/api/away')):
    page('doorbell', {'title': 'Front Door', 'pics': [{'k': 'P', 'l': '', 'u': u}]}); t = shot('doorbell /PIC', says=SIX); check('no picture at the moment' in t and not T.six and T.logs and 'SECRET' not in ''.join(T.logs), n + ': %r' % T.logs)
page('doorbell', {'title': 'Front Door', 'pics': []}); t = shot('doorbell /PIC', says=SIX); check('no picture at the moment' in t, 'no picture in the JSON')
ini(''); t = shot('k2', b'p', says=SIX); check('no picture' in t and any("isn't set" in x for x in T.logs), 'no address'); ini('http://127.0.0.1:9'); t = shot('k2', b'p', says=SIX); check('no picture' in t, 'Home Assistant is down')
ini(); run('k2', b'p', says=SIX); check(T.gone, 'the caller hangs up at a picture')
def words(l): return dict(re.findall(r'(?m)^(\w+) = (.*?)\s*$', open('%s/ADDONS/HAVIEW/%s.LNG' % (work, l), encoding='cp437').read()))
for l in ('DEUTSCH', 'SPANISH'): e, x = words('ENGLISH'), words(l); check(not [k for k in x if k not in e and not k.startswith('T_')] and len(x['Status']) <= 26, l + ': no words the program does not know')
sys.exit(1 if fails else 0)
