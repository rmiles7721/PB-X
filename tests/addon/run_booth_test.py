#!/usr/bin/env python3
"""The VOTE and TIMEBANK add-ons with a pretend board.  run_booth_test.py <vote.so> <timebank.so> <src/addons> <work folder>"""
import ctypes as C, datetime, os, re, shutil, sys
vote, bank, src, work = sys.argv[1:5]
shutil.rmtree(work, ignore_errors=True); os.makedirs(work + '/DATA')
for n in ('VOTE', 'TIMEBANK'):
    os.makedirs(work + '/ADDONS/' + n)
    for f in os.listdir(src + '/' + n.lower()):
        if f.endswith(('.INI', '.LNG')): shutil.copy(src + '/' + n.lower() + '/' + f, work + '/ADDONS/' + n)
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what[:600]); fails += not ok
P, I, L, V = C.c_char_p, C.c_int, C.c_long, C.c_void_p
F = C.CFUNCTYPE
class T:                                                            # the caller
    name = 'Ann B'; level = 60; theme = 'OZ'; cols = 80; keys = []; out = ''; gone = False
    n = dict(timeleft=60, banktime=0, banktimein=0, banktimeout=0, bankdate=0)
def put(p, size, s): b = s.encode('cp437')[:size - 1] + b'\0'; C.memmove(p, b, len(b)); return len(s)
def nextkey():
    if T.gone or not T.keys: T.gone = True; return -2
    return T.keys.pop(0)
def key(ms): k = nextkey(); return k if isinstance(k, int) else ord(k[0])
def line(p, n):
    k = nextkey()
    if k == -2: return -2
    T.out += k; put(p, n, k); return len(k)
def screen(c, r):
    c[0] = T.cols; r[0] = 25; return 1
def uget(w, v):
    if w.decode() not in T.n: return -1
    v[0] = T.n[w.decode()]; return 0
def uset(w, v): T.n[w.decode()] = v; return 0
def ask(d): k = nextkey(); return k if k == -2 else 1 if k == 'y' else 0
def write(t): T.out += t.decode('cp437')
def prompt(n, f, c): T.out += '<%d>' % n; return 0
def log(t): print('     log:', t.decode('cp437'))
fields = [('api', C.c_uint), ('size', C.c_uint), ('sys', P), ('data', P), ('addon', P), ('node', I), ('program', P), ('log', F(None, P)), ('setting', V),
 ('write', F(None, P)), ('get_key', F(I, I)), ('get_line', F(I, V, I)), ('user_name', V), ('user_level', F(I)), ('user_record', F(I)), ('user_theme', F(I, V, I)),
 ('user_screen', F(I, C.POINTER(I), C.POINTER(I))), ('run_function', V), ('send_file', V), ('set_status', V), ('prompt', F(I, I, V, I)), ('ask', F(I, I)), ('config', V),
 ('user_text', F(I, P, V, I)), ('user_get', F(I, P, C.POINTER(L))), ('user_set', F(I, P, L)), ('link_write', V), ('link_read', V), ('area_count', V), ('area_get', V), ('set_last_read', V), ('msg_read', V), ('msg_post', V)]
class Host(C.Structure): _fields_ = fields
class Addon(C.Structure): _fields_ = [('api', C.c_uint), ('size', C.c_uint), ('name', P), ('version', P), ('desc', P), ('load', F(I, C.POINTER(Host))), ('unload', V), ('start', V), ('stop', V), ('event', V), ('run', F(I, P))]
W = work.encode()
h = Host(1, C.sizeof(Host), W + b'/', W + b'/DATA/', W + b'/ADDONS/', 1, b'pbx'); ty = dict(fields)
for k, f in dict(log=log, write=write, get_key=key, get_line=line, user_level=lambda: T.level, user_record=lambda: 1, user_theme=lambda p, n: put(p, n, T.theme), user_screen=screen,
                 prompt=prompt, ask=ask, user_text=lambda w, p, n: put(p, n, T.name), user_get=uget, user_set=uset).items(): setattr(h, k, ty[k](f))
h.msg_post = 1
def addon(so):
    d = C.CDLL(so); d.pbx_addon_entry.restype = C.POINTER(Addon); return d.pbx_addon_entry().contents
A, B = addon(vote), addon(bank)
h.size = 200; check(A.load(C.byref(h)) != 0, 'an older PB-X: it does not load'); h.size = C.sizeof(Host)
check(A.load(C.byref(h)) == 0 and B.load(C.byref(h)) == 0, 'loads')
def run(a, args, keys, **k):
    for x, y in k.items(): setattr(T, x, y)
    T.keys = list(keys); T.out = ''; T.gone = False
    a.run(args.encode()); return re.sub(r'\|\d\d', '', T.out)
def raw(a, args, keys): run(a, args, keys); return T.out
# ---- the booth
t = run(A, 'VOTE'[4:], []); check('no questions' in t, 'empty: %r' % t)
t = run(A, 'CHECK', []); check(t == '', 'nothing new, nothing said')
t = run(A, 'ADD', ['q'], level=20); check('no access' in t, 'level 20 may not add')
long_q = 'Which of these very old and rather long named computers did you own?'
t = run(A, 'ADD', [long_q, 'Amiga', 'Atari |12ST', '', 'n', 'y'], level=60); check('question 1' in t, 'added: %r' % t[-80:])
t = run(A, 'ADD', ['One answer?', 'yes', ''], level=60); check('two answers' in t, 'one answer is not enough')
t = run(A, 'ADD', ['Second?', 'a', 'b', '', 'y', 'n', 'y'], level=255); check('question 2' in t, 'a second one')
t = run(A, 'CHECK', []); check('2 new questions' in t, 'check: %r' % t)
t = run(A, 'NEW', ['1', '3', '2', '', ''], cols=40); check(t.count('your vote counts') == 2 and "isn't there" in t, 'votes on both: %r' % t)
check('Atari !12ST' in t, 'codes in an answer do nothing')
long = [l for l in re.sub(r'\x1b\[[0-9;]*m', '', t).replace('\r', '\n').split('\n') if len(l) > 40]; check(not long, '40 columns: %r' % long)
t = run(A, 'NEW', []); check('voted on everything' in t, 'nothing left')
t = run(A, '1', ['2', ''], name='Bob', cols=80); check(re.search(r'Amiga +1 +50%', t) and re.search(r'Atari !12ST +1 +50% ', t), 'two callers: %r' % t)
t = run(A, '1', ['1', '']); check(re.search(r'Amiga +2 100%', t) is not None, 'Bob changes his vote: %r' % t[-300:])
t = run(A, '2', ['a', 'c of my own', ''], name='Bob'); check('c of my own' in t and 'your vote counts' in t, 'an answer of his own')
t = run(A, 'RESULTS 2', []); check(re.search(r'> c of my own +1 +50%', t) is not None, 'results: %r' % t)
q = work + '/DATA/VOTE.DAT'; s = open(q, encoding='cp437', newline='').read()
s = s.replace('[Question 1]', '[Question 1]\r\nUntil = 2020-01-01').replace('[Question 2]', '[Question 2]\r\nLevel = 100')
i = s.index('[Question 2]'); s = s[:i] + s[i:].replace('Forced = No', 'Forced = Yes', 1)
open(q, 'w', encoding='cp437', newline='').write(s)
t = run(A, '', [''], name='Cid', level=60); check('no questions' in t, 'one is over, one is for level 100')
t = run(A, 'RESULTS', ['1', '', '']); check('Amiga' in t, 'results of one that is over')
t = run(A, 'NEW', ['', '', '1'], name='Eve', level=100); check(t.count('Your vote') == 3 and 'your vote counts' in t, 'a forced question')
t = run(A, 'NEW', [''], name='Dee'); check(T.gone and '<6>' not in t, 'the caller hangs up at a forced question')
t = run(A, 'DELETE', ['2', 'y'], level=254); check('no access' in t, 'level 254 may not delete')
t = run(A, 'DELETE', ['2', 'y'], level=255); s = open(q, encoding='cp437').read(); v = open(work + '/DATA/VOTES.DAT').read()
check('Deleted' in t and 'Second?' not in s and 'Until' in s and '\n2|' not in v and v.startswith('1|'), 'deleted, with its votes')
t = run(A, '', [], theme='DEUTSCH'); check('Umfragen' in t, 'German')
check(not os.path.exists(work + '/DATA/VOTE.LCK') and not os.path.exists(q + '.new'), 'nothing left behind')
for l in ('ENGLISH', 'DEUTSCH', 'SPANISH'):
    for n in ('VOTE', 'TIMEBANK'):
        def words(l): return dict(re.findall(r'(?m)^(\w+) = (.*?)\s*$', open('%s/ADDONS/%s/%s.LNG' % (work, n, l), encoding='cp437').read()))
        e, x = words('ENGLISH'), words(l)
        bad = [k for k in x if k not in e or set(re.findall(r'\|&\d', x[k])) - set(re.findall(r'\|&\d', e[k]))]; check(not bad, '%s %s: %s' % (n, l, bad))
# ---- the bank
D = int(datetime.date.today().strftime('%Y%m%d'))
t = run(B, '', ['d', '20', 'q'], theme='OZ', level=60); check(T.n == dict(timeleft=40, banktime=20, banktimein=20, banktimeout=0, bankdate=D), 'deposit: %s' % T.n)
t = run(B, 'DEPOSIT 50', []); check('most you can do now is 35' in t and T.n['banktime'] == 20, 'five minutes stay: %r' % t)
T.n['timeleft'] = 200
t = run(B, 'DEPOSIT 41', []); check('is 40' in t, '60 a day'); t = run(B, 'DEPOSIT', ['40']); check(T.n['banktime'] == 60 and T.n['timeleft'] == 160, 'the rest of the day')
t = run(B, 'DEPOSIT', ['1']); check("can't put in more today" in t, 'no more today')
T.n['bankdate'] = D - 1
t = run(B, 'WITHDRAW 60', []); check(T.n == dict(timeleft=220, banktime=0, banktimein=0, banktimeout=60, bankdate=D), 'next day, all out: %s' % T.n)
t = run(B, 'WITHDRAW', []); check('is empty' in t, 'empty'); T.n['banktime'] = 100
t = run(B, 'WITHDRAW', []); check("can't take out more today" in t, 'no more out today')
t = run(B, 'WITHDRAW -5', []); check(T.n['banktime'] == 100, 'no negative numbers')
T.n.update(bankdate=0, timeleft=100); t = run(B, 'DEPOSIT -5', []); check(T.n['banktime'] == 100 and 'Nothing changed' in t, 'nor here')
open(work + '/ADDONS/TIMEBANK/TIMEBANK.INI', 'a').write('\n[Level 100]\nMaxBalance = 600\n[Level 200]\nMaxDeposit = 90\n')
t = run(B, '', ['q'], level=150); check('of 600' in t and 'put in 60' in t, 'level 150: %r' % t); t = run(B, '', ['q'], level=200); check('of 600' in t and 'put in 90' in t, 'level 200')
T.n['timeleft'] = 3; t = run(B, 'DEPOSIT', []); check('last 5 minutes' in t, 'too little time')
T.n['timeleft'] = 100; t = run(B, 'DEPOSIT', []); check(T.gone and T.n['banktime'] == 100 and '<6>' not in t, 'hangs up at the question')
sys.exit(1 if fails else 0)
