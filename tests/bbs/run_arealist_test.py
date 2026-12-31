#!/usr/bin/env python3
"""The numbers callers see in the area and group lists (functions 28, 49, 54, 75, 76, 82 "groups") in the real pbx: 1, 2, 3 ... down
the list, by name, and a number typed is the one on the screen; and the More prompt goes away completely.
run_arealist_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch
Everybody in here is made up."""
import os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
t = open(L + '/ENGLISH.TXT', encoding='latin-1', newline='').read()                  # the More prompt in a file of its own, as in Shadow Moon
t, n = re.subn(r'(?m)^(003 MORE .*?"YNC" ")[^"]*"', r'\1|DFp132|"', t); assert n == 1
open(L + '/ENGLISH.TXT', 'w', encoding='latin-1', newline='').write(t)
PROMPT = 'More: [Y]es, [N]o, [C]ontinuous?'
open(L + '/TXTFILES/P132.ANS', 'w').write('|DI55' + ''.join('\x1b[1;37m%s\x1b[0;37m\x1b[D%s' % (c, c) for c in PROMPT) + '|DI00')
open(L + '/TXTFILES/P132.ASC', 'w').write(PROMPT)
open(L + '/TXTFILES/WHERE.ASC', 'w').write('\r\n<|MB/|FB/|MG/|FG>\r\n')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
ITEMS = ((1, 28, '/M'), (2, 49, ''), (3, 54, '*'), (4, 75, ''), (5, 76, ''), (6, 82, 'groups'), (7, 5, 'WHERE'), (8, 49, '/MG'), (9, 54, '* /FG'), ('A', 21, 'ON /Q'), ('B', 82, 'areas list'))
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' + ''.join('%s %d 7 "%s" "" terminals=255\r\n' % i for i in ITEMS))
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '25'], stdout=subprocess.DEVNULL)
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
N = 60
name = lambda kind, i: '%s %02d' % (kind, N + 1 - i)                  # area 1 is the last one by name; 10 is not for her
G = 382      # where MESSAGES.PB has the area's groups
rec = open(B + '/MESSAGES.PB', 'rb').read(); rec = rec[:len(rec) // 2]; ma = b''; fa = b''
for i in range(1, N + 1):
    r = bytearray(rec); struct.pack_into('<HH', r, 0, i, i); r[4:85] = name('Echo', i).encode().ljust(81, b'\0')
    r[88:169] = ('C:\\PB\\JAM\\A%d' % i).encode().ljust(81, b'\0'); struct.pack_into('<H', r, 170, 200 if i == 10 else 0); struct.pack_into('<H', r, 190, 255); r[G:G + 5] = bytes([1 if i % 2 else 2, 4, 0, 0, 0]); ma += bytes(r)
    g = bytes([2 if i % 2 else 1, 0, 0, 0])
    fa += struct.pack('<80s80s80sHIBhhBB4sBBIB2x', name('Dir', i).encode(), b'', b'', 200 if i == 10 else 0, 0, 0, 0, 0, 0, 0, g, 0, 0, 0, 0)
open(B + '/MESSAGES.PB', 'wb').write(ma); open(B + '/FILECFG.PRO', 'wb').write(fa)
for f, k in (('MGROUPS.PB', 'Net'), ('FGROUPS.PB', 'Shelf')):        # 1 = the last by name, 2 = the first, 3 not for her
    open(B + '/' + f, 'wb').write(b''.join(struct.pack('<80sHII10x', ('%s %s' % (k, x)).encode(), l, 0, 0) for x, l in (('Zulu', 0), ('Alpha', 0), ('Beta', 200), ('Mike', 0))))
all_groups = lambda: [open(B + '/' + f, 'ab').write(struct.pack('<80sHII10x', n, 0, 0, 0)) for f, n in (('MGROUPS.PB', b'All Net Bases'), ('FGROUPS.PB', b'all Shelf Bases'))]
MENU = b'PICK-ONE:'
a, b = socket.socketpair(); a.settimeout(.2); got = b''
p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
def until(t, enter=False, secs=15):
    global got
    quiet, end = 0, time.time() + secs
    while not re.search(t, got) and time.time() < end:
        try: x = a.recv(65536); quiet = 0
        except socket.timeout:
            quiet += 1
            if enter and quiet % 5 == 0: a.sendall(b'\r')
            continue
        except OSError: break
        if not x: break
        got += x
        if b'\x1b[6n' in x: a.sendall(b'\x1b[24;80R')
    m = re.search(t, got)
    if not m: print('no %r in %r' % (t, got[-600:])); got = b''; return b''
    r, got = got[:m.end()], got[m.end():]; return r
ANSI = re.compile(rb'\x1b\[[\d;]*[A-Za-z]')
rows = lambda t: [(int(n), k.decode()) for n, k in re.findall(rb'(\d+)\. *(?:[^\w\s]+ +)?((?:Echo|Dir|Net|Shelf) \w+)', ANSI.sub(b'', t))]
def ask(k, prompt):
    """a list with its More prompts (Yes each time), up to the question under it"""
    if k: a.sendall(b'%d\r' % k)
    r = b''
    while True:
        t = until(rb'ontinuous\? ?$|\x1b\[D\?|' + prompt); r += t
        if b'ontinuous' not in ANSI.sub(b'', t)[-12:] and not t.endswith(b'\x1b[D?'): return r
        a.sendall(b'Y'); w = until(b'\r +\r'); m = re.search(b'\r( +)\r', w)
        check(m and len(m[1]) in (len(PROMPT), len(PROMPT) + 1), 'More: all of it is wiped (%d of %d)' % (len(m[1]) if m else 0, len(PROMPT))); r += w
def where():
    until(MENU, True); a.sendall(b'7\r'); t = ANSI.sub(b'', until(rb'<[^>]*/[^>]*>')); until(MENU, True); return re.search(rb'<(.*)>', t)[1].decode().split('/') if t else []
def want(kind, skip=(10,), only=None): return [(n + 1, x) for n, x in enumerate(sorted(name(kind, i) for i in range(1, N + 1) if i not in skip and (only is None or i % 2 == only)))]
try:
    until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(b'secret99\r')
    check(until(re.escape(MENU), True, 30) != b'', 'logged in')
    TOG = rb'toggle: ?'
    r = ask(1, TOG); check(rows(r) == want('Echo'), 'mail scan areas: 1, 2, 3 ... by name, without the one not for her')
    a.sendall(b'2,59 60 0\r')
    r = ask(None, TOG); off = [int(n) for n in re.findall(rb'(\d+)\. +Echo', ANSI.sub(b'', r))]; check(off == [2, 59], 'the 2nd and the last one toggled, nothing for 60 and 0: %r' % off); a.sendall(b'\r')
    until(MENU, True); a.sendall(b'A\r'); until(MENU, True)
    r = ask(1, TOG); check(rows(r) == want('Echo'), 'the same with colours'); a.sendall(b'\r'); until(MENU, True)
    a.sendall(b'2\r'); until(b'List'); a.sendall(b'3\r'); w = where(); check(w[0] == 'Echo 03', 'message area 3, without looking: %r' % w)
    a.sendall(b'2\r'); until(b'List'); a.sendall(b'60\r'); w = where(); check(w[0] == 'Echo 03', 'no number 60: nothing changes: %r' % w)
    a.sendall(b'3\r'); until(b'List'); a.sendall(b'59\r'); w = where(); check(w[1] == 'Dir 60', 'file area 59: the last one: %r' % w)
    r = ask(4, rb'Group: ?'); check(rows(r) == [(1, 'Net Alpha'), (2, 'Net Mike'), (3, 'Net Zulu')], 'message groups'); a.sendall(b'3\r'); w = where(); check(w[2] == 'Net Zulu', 'group 3: %r' % w)
    a.sendall(b'8\r'); until(b'List'); a.sendall(b'\r'); r = ask(None, rb'Message Area[^\n]*: ?'); check(rows(r) == want('Echo', only=1), 'the areas of the group'); a.sendall(b'2\r'); w = where(); check(w[0] == want('Echo', only=1)[1][1], 'its 2nd area: %r' % w)
    r = ask(4, rb'Group: ?'); a.sendall(b'2\r'); where()
    a.sendall(b'8\r'); until(b'List'); a.sendall(b'\r'); r = ask(None, rb'Message Area[^\n]*: ?'); check(rows(r) == want('Echo'), 'the group every area is in as well: each area once'); a.sendall(b'59\r'); w = where(); check(w[0] == 'Echo 60', 'its last area: %r' % w)
    r = ask(6, rb'umber.*: ?'); check(re.findall(rb'(\d)\) +(Net \w+)', ANSI.sub(b'', r)) == [(b'1', b'Net Alpha'), (b'2', b'Net Mike'), (b'3', b'Net Zulu')], 'groups in the message center'); a.sendall(b'1\r'); w = where(); check(w[2] == 'Net Alpha', 'group 1: %r' % w)
    # the theme's heading over the groups, and the group's own screen when it is joined
    open(L + '/TXTFILES/MG_HEAD.ANS', 'w').write('\x05\x0c Msg Groups\r\n ' + '-' * 78)
    open(L + '/TXTFILES/NETMIKE.ANS', 'w').write('Welcome to Mike\r\n')
    r = ask(6, rb'umber.*: ?'); t = ANSI.sub(b'', r); check(re.search(rb'Msg Groups\r+\n -{78}\r+\n +1\) +Net Alpha', t) is not None, 'groups: the heading MG_HEAD, and the first row on a line of its own: %r' % t[-200:])
    a.sendall(b'2\r'); r = until(b'Welcome to Mike'); check(b'\x1b[2J' in r, 'group 2: its own screen NETMIKE, on an empty screen'); w = where(); check(w[2] == 'Net Mike', 'group 2: %r' % w)
    ask(6, rb'umber.*: ?'); a.sendall(b'1\r'); w = where(); check(w[2] == 'Net Alpha', 'group 1 has no screen: %r' % w)
    r = ask(5, rb'Group: ?'); check(rows(r) == [(1, 'Shelf Alpha'), (2, 'Shelf Mike'), (3, 'Shelf Zulu')], 'file groups'); a.sendall(b'1\r'); w = where(); check(w[3] == 'Shelf Alpha', 'file group 1: %r' % w)
    a.sendall(b'9\r'); until(b'List'); a.sendall(b'\r'); r = ask(None, rb'File Area[^\n]*: ?')
    check(rows(r) == want('Dir', only=1), 'file areas of the group'); a.sendall(b'2\r'); w = where(); check(w[1] == want('Dir', only=1)[1][1], 'the 2nd of the group: %r' % w)
    # a number typed at the More prompt is the area
    a.sendall(b'2\r'); until(b'List'); a.sendall(b'\r'); until(rb'ontinuous\? ?$|\x1b\[D\?'); a.sendall(b'1'); until(rb'Message Area[^\n]*: ?'); a.sendall(b'2\r'); w = where(); check(w[0] == want('Echo')[11][1], '12 typed at the More prompt: %r' % w)
    a.sendall(b'3\r'); until(b'List'); a.sendall(b'\r'); until(rb'ontinuous\? ?$|\x1b\[D\?'); a.sendall(b'7'); until(rb'File Area[^\n]*: ?'); a.sendall(b'\r'); w = where(); check(w[1] == want('Dir')[6][1], '7 typed at the More prompt: %r' % w)
    ask(4, rb'Group: ?'); a.sendall(b'2\r'); where(); a.sendall(b'2\r'); until(b'List'); a.sendall(b'3\r'); where()
    a.sendall(b'B\r'); until(rb'ontinuous\? ?$|\x1b\[D\?'); a.sendall(b'1'); time.sleep(.6); a.sendall(b'2\r'); w = where(); check(w[0] == want('Echo')[11][1], '12 typed at the More prompt of "areas list": %r' % w)
    # the whole number at once (pasted, or a slow line) or key by key, in the lists that ask it: nothing of it is lost
    MORE = rb'ontinuous\? ?$|\x1b\[D\?'
    def typed(k, enter, keys, burst):
        a.sendall(k + b'\r')
        if enter: until(b'List'); a.sendall(b'\r')
        until(MORE)
        if burst: a.sendall(keys)
        else:
            for c in keys: a.sendall(bytes([c])); time.sleep(.3)
        return where()
    open(L + '/TXTFILES/SA_ASK.ANS', 'w').write('\x1b[1;30m' + '-' * 79 + '\r\n\x1b[0mWhich area: ')        # the question as a screen, as the themes have it
    for keys in (b'30\r', b'12\r', b'7\r'):
        i = int(keys) - 1
        for burst in (True, False):
            how = '%s typed at the More prompt %s' % (keys[:-1].decode(), 'in one burst' if burst else 'key by key')
            for k, enter, what, at, x in ((b'B', False, '"areas list"', 0, 'Echo'), (b'2', True, 'message areas', 0, 'Echo'), (b'3', True, 'file areas', 1, 'Dir')):
                ask(4, rb'Group: ?'); a.sendall(b'2\r'); where()
                w = typed(k, enter, keys, burst); check(w[at] == want(x)[i][1], '%s, %s: %r' % (how, what, w))
    # a group "All ..." comes first, though Alpha is before it by name; the rest stays by name
    all_groups(); names = lambda r, k: re.findall(rb'(\d)[.)] +((?:' + k + rb' \w+)|(?i:all) \w+ Bases)', ANSI.sub(b'', r))
    for k, prompt, what, i in ((6, rb'umber.*: ?', 'groups in the message center', 2), (4, rb'Group: ?', 'message groups', 2), (5, rb'Group: ?', 'file groups', 3)):
        x, first = (b'Net', b'All Net Bases') if i == 2 else (b'Shelf', b'all Shelf Bases')
        r = ask(k, prompt); t = names(r, x); check(t == [(b'1', first), (b'2', x + b' Alpha'), (b'3', x + b' Mike'), (b'4', x + b' Zulu')], '%s: the one with everything first: %r' % (what, t))
        a.sendall(b'1\r'); w = where(); check(w[i] == first.decode(), '%s, 1: %r' % (what, w))
    ask(4, rb'Group: ?'); a.sendall(b'3\r'); w = where(); check(w[2] == 'Net Mike', 'message group 3 with it: %r' % w)
    # a heading that ends behind its line: the first row still starts at the left
    open(L + '/TXTFILES/SA_HEAD.ANS', 'w').write('\x1b[2J\x1b[H Areas\r\n ' + '-' * 78 + '|DI00')
    a.sendall(b'B\r'); t = ANSI.sub(b'', until(MORE)); check(re.search(rb'-\r+\n {4}1 +Echo', t) is not None, 'the first row under a heading without a line end: %r' % t[:120])
    a.sendall(b'1\r'); where()
finally:
    a.close()
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
print('%d failures' % fails); sys.exit(fails != 0)
