#!/usr/bin/env python3
"""pbxmaint messages, files, weekly: run_maint_test.py pbxmaint smoke_news scratch [wine]"""
import binascii, calendar, os, random, shutil, struct, subprocess, sys, time
PM, SN, D = [os.path.abspath(a) for a in sys.argv[1:4]]
shutil.rmtree(D, ignore_errors=True); os.makedirs(D); B = D + '/pb'
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)
def run(*a, env=None):
    r = subprocess.run([PM, '-D' + B] + list(a), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=dict(os.environ, **(env or {})))
    return r.returncode, r.stdout.decode('cp437').replace('\r', '')
rd = lambda p: open(p, 'rb').read()
def wr(p, d): open(p, 'wb').write(d)
now = calendar.timegm(time.localtime()); DAY = 86400
crc = lambda s: (~binascii.crc32(s.lower().encode()) & 0xffffffff)
KEYS = 'sig rev res sub read idc rec to first next written received processed num attr attr2 off len pw cost'.split()
SZ = struct.calcsize('<4sHH' + 'I' * 17); assert SZ == 76

def make(base, msgs, first=1):
    """msgs: dicts or None (a deleted one)"""
    hr = b''; dt = b''; dx = b''; act = 0
    for i, m in enumerate(msgs):
        n = first + i; dead = m is None; m = m or dict(subj='gone')
        sf = b''
        for k, v in [(2, m.get('frm', 'Joe')), (3, m.get('to', 'All')), (6, m['subj'])] + ([(4, m['id'])] if 'id' in m else []) + ([(5, m['reply'])] if 'reply' in m else []) + [(2001, '250/1 2'), (2002, '250/1'), (2000, 'TID: x %d' % n)]:
            v = v.encode() if isinstance(v, str) else v; sf += struct.pack('<HHI', k, 0, len(v)) + v
        text = m.get('text', 'Text of %d\r' % n).encode() * (1 + n % 5)
        attr = m.get('attr', 0x01000000) | (0x80000000 if dead else 0)
        h = struct.pack('<4sHH' + 'I' * 17, b'JAM\0', 1, 0, len(sf), n % 7, 1, 2, m.get('rto', 0), 0, 0, now - m.get('age', 0) * DAY, now - m['rcv'] * DAY if 'rcv' in m else 0,
                        now - m['proc'] * DAY if 'proc' in m else 0, n, attr, 0, len(dt), 0 if dead else len(text), 0xffffffff, 0)
        dx += struct.pack('<II', 0xffffffff if dead else crc(m.get('to', 'All')), 1024 + len(hr))
        hr += h + sf; dt += text; act += not dead
    wr(base + '.JHR', b'JAM\0' + struct.pack('<5I', 1, 5, act, 0xffffffff, first) + bytes(1000) + hr); wr(base + '.JDT', dt); wr(base + '.JDX', dx)
    wr(base + '.JLR', struct.pack('<4I', 7, 7, first + 3, first + 3))

def read(base):
    hr, dt, dx = rd(base + '.JHR'), rd(base + '.JDT'), rd(base + '.JDX')
    _, _, act, _, first = struct.unpack('<5I', hr[4:24]); out = {}
    for i in range(len(dx) // 8):
        c, o = struct.unpack('<II', dx[i * 8:i * 8 + 8])
        if c == 0xffffffff: continue
        h = dict(zip(KEYS, struct.unpack('<4sHH' + 'I' * 17, hr[o:o + 76])))
        assert h['sig'] == b'JAM\0' and h['num'] == first + i and not h['attr'] & 0x80000000, (base, first + i, h)
        h['sf'] = hr[o + 76:o + 76 + h['sub']]; h['text'] = dt[h['off']:h['off'] + h['len']]; h['crc'] = c
        out[h['num']] = h
    return act, first, out, len(hr), len(dt)
body = lambda h: {k: v for k, v in h.items() if k not in ('off', 'to', 'first', 'next')}

L, E = B + '/JAM/LOCAL', B + '/JAM/ECHO'
rec = bytearray(rd(B + '/MESSAGES.PB')); RS = len(rec) // 2
def limits(area, rcv, kill, mx): struct.pack_into('<3H', rec, (area - 1) * RS + 264, rcv, kill, mx); wr(B + '/MESSAGES.PB', rec)

# ---- pack and link: nothing else may change
random.seed(5)
ms = []
for i in range(300):
    if i < 4 or i in (120, 121, 299) or random.random() < .3: ms.append(None); continue
    m = dict(subj='Subject %d' % i, id='2:250/1 %08x' % i, age=i % 50)
    live = [k for k, x in enumerate(ms) if x]
    if live and random.random() < .5: k = random.choice(live); m['reply'] = ms[k]['id']; m['parent'] = k + 1
    ms.append(m)
make(L, ms); make(E, [dict(subj='Hi'), dict(subj='Re: hi'), None, dict(subj='RE:  Hi', rto=1), dict(subj='other', rto=3), dict(subj='Re[2]: other')])
before = read(L); jlr = rd(L + '.JLR'); raw = rd(L + '.JHR')
rc, t = run('weekly', '-n'); check(rc == 0 and 'nothing changed' in t and rd(L + '.JHR') == raw, 'dry run ' + t)
rc, t = run('weekly'); check(rc == 0 and 'packed' in t, 'weekly ' + t)
a = read(L)
check(set(a[2]) == set(before[2]) and all(body(a[2][n]) == body(before[2][n]) for n in a[2]), 'the messages are the same')
check(a[0] == len(a[2]) and a[1] == 5 and rd(L + '.JLR') == jlr, 'counted, first number, last read %r' % (a[:2],))
check(a[4] == sum(h['len'] for h in a[2].values()) and a[3] == 1024 + sum(76 + h['sub'] for h in a[2].values()), 'no gaps left')
check(len(rd(L + '.JDX')) // 8 + a[1] - 1 == 300, 'the last number is never given twice')
kids = {}
for i, m in enumerate(ms):
    if m and 'parent' in m: kids.setdefault(m['parent'], []).append(i + 1)
def chain(h, v):
    o = []; n = h['first']
    while n: o.append(n); n = v[n]['next']
    return o
check(all(h['to'] == ms[n - 1].get('parent', 0) and chain(h, a[2]) == kids.get(n, []) for n, h in a[2].items()), 'reply links')
e = read(E)[2]
check([(n, e[n]['to'], e[n]['first'], e[n]['next']) for n in e] == [(1, 0, 2, 0), (2, 1, 0, 4), (4, 1, 0, 0), (5, 0, 6, 0), (6, 5, 0, 0)] or
      [(n, e[n]['to']) for n in e] == [(1, 0), (2, 1), (4, 1), (5, 0), (6, 5)], 'by subject %r' % [(n, e[n]['to'], e[n]['first'], e[n]['next']) for n in e])
raw = [rd(L + x) for x in ('.JHR', '.JDT', '.JDX')]
rc, t = run('messages'); check(rc == 0 and '0 messages removed, reply links of 0 set, 0 areas packed' in t and raw == [rd(L + x) for x in ('.JHR', '.JDT', '.JDX')], 'the second time nothing ' + t)
check(not [x for x in os.listdir(B + '/JAM') if x[-4:] in ('.PHR', '.PDT', '.PDX')], 'no leftovers')
# a new message gets the next number, and the program still reads all
r = subprocess.run([SN, 'post', B, '1', 'Joe', 'New one', 'New text'], stdout=subprocess.PIPE).stdout.decode()
n = max(read(L)[2]); check(n == 301 and 0 <= now - read(L)[2][n]['processed'] + 60 < 200, 'post after it %s %d' % (r, n))

# ---- circle, answer before its question, long chain
make(L, [dict(subj='a', id='1', reply='2'), dict(subj='b', id='2', reply='1'), dict(subj='c', id='3', reply='5'), dict(subj='x', id='4', reply='4'), dict(subj='d', id='5')] + [dict(subj='Re: long') for _ in range(3000)])
rc, t = run('messages'); a = read(L)[2]
check(rc == 0 and sorted((a[1]['to'], a[2]['to'])) == [0, 1] or sorted((a[1]['to'], a[2]['to'])) == [0, 2], 'circle')
check(a[3]['to'] == 5 and a[5]['first'] == 3 and a[4]['to'] == 0 and all(a[n]['to'] == n - 1 for n in range(7, 3006)), 'before its question, long chain')

# ---- purge
limits(1, 0, 30, 0); limits(2, 14, 30, 6)
make(L, [dict(subj='old', age=31), dict(subj='locked', age=99, attr=0x40000000), dict(subj='30', age=30), dict(subj='old, came today', age=300, proc=0), dict(subj='mine', age=40, attr=1)])
EC = 0x01000000
make(E, [dict(subj='unsent', age=90, attr=EC | 1), dict(subj='sent', age=90, attr=EC | 0x11), dict(subj='rcv', age=20, rcv=15, attr=EC | 8), dict(subj='rcv2', age=20, rcv=3, attr=EC | 8)] + [dict(subj='n%d' % i, age=9 - i) for i in range(8)])
rc, t = run('messages', '-n'); check('2 of 5 messages to remove' in t and '6 of 12 messages to remove' in t and len(read(L)[2]) == 5, 'purge -n ' + t)
rc, t = run('messages'); check(rc == 0 and sorted(read(L)[2]) == [2, 3, 4] and sorted(read(E)[2]) == [1, 8, 9, 10, 11, 12], 'purge %s %r %r' % (t, sorted(read(L)[2]), sorted(read(E)[2])))
check(read(E)[0] == 6 and read(L)[0] == 3, 'counted after the purge')
with open(B + '/PBX.INI', 'a') as f: f.write('\n[Maintenance]\nPurgeMessages = No\n')
make(L, [dict(subj='old', age=31), None]); rc, t = run('messages'); check(len(read(L)[2]) == 1, 'purge off')

# ---- somebody has it open; pbxtoss is busy; cut off; damaged
make(L, [dict(subj='a'), None, dict(subj='b')]); raw = rd(L + '.JHR')
h = subprocess.Popen(sys.argv[5:] + ["C:\\PB\\JAM\\LOCAL.JHR"]) if len(sys.argv) > 5 else open(L + ".JHR", "rb+")
if len(sys.argv) > 5: time.sleep(3)
rc, t = run("messages")
h.wait() if len(sys.argv) > 5 else h.close()
check('not packed: somebody has it open' in t and rd(L + '.JHR') == raw, 'in use ' + t)
good = [rd(L + x) for x in ('.JHR', '.JDT', '.JDX')]
rc, t = run('messages'); new = [rd(L + x) for x in ('.JHR', '.JDT', '.JDX')]; check(new != good, 'free again ' + t)
for x, d in zip(('.PHR', '.PDT', '.PDX'), new): wr(L + x, d)
wr(L + '.JHR', good[0]); wr(L + '.JDT', new[1] + good[1][len(new[1]):]); wr(L + '.JDX', good[2][:9])
wr(B + '/PACKING.FLG', (b'Z:' if len(sys.argv) > 4 else b'') + L.encode() + b'\n')
rc, t = run('messages'); check('finished now' in t and [rd(L + x) for x in ('.JHR', '.JDT', '.JDX')] == new and not os.path.exists(B + '/PACKING.FLG') and not os.path.exists(L + '.PHR'), 'finished after a crash ' + t)
make(L, [dict(subj='a'), None, dict(subj='b')]); d = bytearray(rd(L + '.JHR')); d[1024:1027] = b'XXX'; wr(L + '.JHR', d)
rc, t = run('messages'); check('damaged' in t and rd(L + '.JHR')[1024:1027] == b'XXX' and os.path.getsize(L + '.JHR') == len(d), 'damaged ' + t)

# ---- files
z = lambda t, n: t.encode().ljust(n, b'\0')
def area(name, path, lst='', cd=0): return z(name, 80) + z(lst, 80) + z(path, 80) + struct.pack('<H4sBhhBB4sBB4sB2s', 10, b'', cd, 0, 0, 0, 0, b'\0' * 4, 1, 0, b'', 1, b'')
for d in 'F1', 'F1B', 'F3', 'F4', 'REAL/F5': os.makedirs(B + '/' + d)
F1 = b'\r\n; comment\r\nA.ZIP  [3] First file\r\n+ more of it\r\n\r\nGONE.ZIP not here\r\n+ its text\r\n   | and more\r\n--- line ---\r\n"Long name.zip" 01-02-2020 5 [0] Long\r\n   | x\r\n"Long gone.zip"  here not\r\n   | y\r\nempty.zip nothing in it\r\nother.zip in the second folder\r\n\x82t\x82.zip accents\r\n'
wr(B + '/F1/FILES.BBS', F1); wr(B + '/F1/a.zip', b'x'); wr(B + '/F1/Long name.zip', b'x'); wr(B + '/F1/empty.zip', b''); wr(B + '/F1B/OTHER.ZIP', b'x'); wr(B + '/FA_1.CTL', b'C:\\PB\\F1B\r\n')
wr(B + '/F2.BBS', b'A.ZIP no folder\r\n'); wr(B + '/F3/FILES.BBS', b'A.ZIP a\r\nB.ZIP b\r\n'); wr(B + '/F4/FILES.BBS', b'A.ZIP a\r\n'); wr(B + '/F5.BBS', b'A.ZIP a\r\nB.ZIP b\r\n'); wr(B + '/REAL/F5/A.ZIP', b'x')
wr(B + '/FILECFG.PRO', area('Games', 'C:\\PB\\F1\\') + area('No folder', 'C:\\PB\\F2\\', 'C:\\PB\\F2.BBS') + area('All gone', 'C:\\PB\\F3\\') + area('CD', 'C:\\PB\\F4\\', cd=1) + area('Mapped', 'C:\\BBS\\F5\\', 'C:\\PB\\F5.BBS'))
ix = lambda n, a: z(n, 13) + struct.pack('<H', a)
wr(B + '/FILESIDX.PB', ix('A.ZIP', 1) + ix('GONE.ZIP', 1) + ix('GONE.ZIP', 3) + ix('EMPTY.ZIP', 1)); wr(B + '/FILESIDX.PBX', b'1\tLong name.zip\r\n1\tLong gone.zip\r\n')
rc, t = run('files', '-n'); check(rc == 0 and rd(B + '/F1/FILES.BBS') == F1 and '; 3 in 1 areas' in t, 'files -n ' + t)
idx = lambda n: B + '/' + n
real = B + '/REAL/F5'
rc, t = run('files', env={'PBX_MAP': 'C:\\BBS\\F5=' + ('Z:' if len(sys.argv) > 4 else '') + real})
check(rd(B + '/F1/FILES.BBS') == b'\r\n; comment\r\nA.ZIP  [3] First file\r\n+ more of it\r\n\r\n--- line ---\r\n"Long name.zip" 01-02-2020 5 [0] Long\r\n   | x\r\nother.zip in the second folder\r\n\x82t\x82.zip accents\r\n', 'the list %r' % rd(B + '/F1/FILES.BBS'))
check(rd(B + '/F5.BBS') == b'A.ZIP a\r\n', 'the folder of PBX_MAP ' + t)
check(rd(B + '/F3/FILES.BBS').count(b'ZIP') == 2 and 'is that folder right' in t and rd(B + '/F2.BBS') and "can't be read" in t and rd(B + '/F4/FILES.BBS').count(b'ZIP') == 1, 'left alone ' + t)
check(rd(B + '/LISTBAK/1.BBS') == F1, 'the old list is kept')
check(rd(idx('FILESIDX.PB')) == ix('A.ZIP', 1) + ix('GONE.ZIP', 3) and rd(idx('FILESIDX.PBX')) == b'1\tLong name.zip\r\n', 'the index %r' % rd(idx('FILESIDX.PB')))
check(run('nothing')[0] == 2, 'usage')
sys.exit(1 if fails else 0)
