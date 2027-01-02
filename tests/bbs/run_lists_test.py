#!/usr/bin/env python3
"""Long values in the lists callers see, in the real pbx: the mail list keeps its columns, a wrapped file description keeps its line
break, the settings codes show the caller's choices.
run_lists_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch"""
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
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
ITEMS = ((1, 82, 'mailbox'), (2, 31, '1'), (3, 5, 'CODES'), (4, 31, '2'))
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' + ''.join('%s %d 7 "%s" "" terminals=255\r\n' % i for i in ITEMS))
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 100, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '100', 'Night Owl', 'ansi'], stdout=subprocess.DEVNULL)
open(L + '/TXTFILES/CODES.ASC', 'w').write('\r\n<|UQ/|UJ/|UB/|ML/|EI/|CM/|UK>\r\n')
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
open(B + '/PBX.INI', 'a').write('\n[Email]\nDomain = test.bbs\nMailArea = 1\n')
LONG = 'A subject that goes on and on until it is longer than any list has'[:65]
subprocess.check_call([SN, 'verify', B, 'Mia Mixed', 'mia@example.com'], stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'bbsmail', B, '1', 'Pat Poster', 'Mia Mixed', LONG, 'Hello'], stdout=subprocess.DEVNULL)
os.makedirs(B + '/FILES/A1'); words = ' '.join('word%02d' % i for i in range(40))
for n in ('LONG.ZIP', 'NEXT.ZIP'): open(B + '/FILES/A1/' + n, 'w').write('x' * 2000)
open(B + '/FILES/A1.BBS', 'w', newline='').write('LONG.ZIP %s\r\nNEXT.ZIP The next one\r\n' % words)
# what stands before a description in a file list, and descriptions that start with numbers; (line, size or None, description)
os.makedirs(B + '/FILES/A2'); open(B + '/FILES/A2/LAST.ZIP', 'w').write('x')
FL = [('1999 was a good year', '1k', '1999 was a good year'), ('10 games', '1k', '10 games'), ('Pack [1994] of games', '1k', 'Pack [1994] of games'), ('3.11 for Workgroups', '1k', '3.11 for Workgroups'),
      ('1.2.3 fixes', '1k', '1.2.3 fixes'), ('[2b] tagged', '1k', '[2b] tagged'), ('1942', '1k', '1942'), ('01-02-1999 50000 [7] Both counted', '49k', 'Both counted'), ('50000 01-02-1999 Size and date', '49k', 'Size and date'),
      ('01-02-1999 50000 10 more games', '49k', '10 more games'), ('1000 Its size', '1k', 'Its size'), ('50000 [3] Size counted', '49k', 'Size counted'), ('01-02-1999 Date alone', '1k', 'Date alone'), ('[5] Counted [x]', '1k', 'Counted [x]'),
      ('01-02-1999 30094131 A big one', '29M', 'A big one'), ('01-02-1999 1024000 Just a thousand', '0.9M', 'Just a thousand'), ('01-02-1999 2045000000 A huge one', '1.9G', 'A huge one')]
for i, x in enumerate(FL): open(B + '/FILES/A2/T%02d.ZIP' % i, 'w').write('x' * 1000)
open(B + '/FILES/A2.BBS', 'w', newline='').write(''.join('T%02d.ZIP %s\r\n' % (i, x[0]) for i, x in enumerate(FL)) + 'AWAY.ZIP 50000 Not here\r\nLAST.ZIP The last one\r\n')
open(B + '/FILECFG.PRO', 'wb').write(b''.join(struct.pack('<80s80s80sHIBhhBB4sBBIB2x', b'Dir', b'C:\\PB\\FILES\\A%d.BBS' % n, b'C:\\PB\\FILES\\A%d\\' % n, 0, 0, 0, 0, 0, 0, 0, bytes(4), 0, 0, 0, 0) for n in (1, 2)))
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
class Term:                                                # just enough of a screen: text, new lines, cursor moves
    def __init__(s): s.g = {}; s.x = s.y = 0
    def feed(s, d):
        for m in re.finditer(rb'\x1b\[([\d;]*)([A-Za-z])|([^\x1b])', d, re.S):
            v = [int(n or 0) for n in (m[1] or b'').split(b';')]; n = max(1, v[0]); c = (m[2] or b'').decode()
            if c in 'Hf' and c: s.y, s.x = n - 1, max(1, v[1] if len(v) > 1 else 1) - 1
            elif c == 'd': s.y = n - 1
            elif c == 'G': s.x = n - 1
            elif c == 'C': s.x += n
            elif c == 'D': s.x = max(0, s.x - n)
            elif c == 'A': s.y = max(0, s.y - n)
            elif c == 'B': s.y += n
            elif c == 'K': [s.g.pop((s.y, x), 0) for x in range(s.x, 200)]
            elif c == 'J': s.g = {}
            elif m[3] == b'\r': s.x = 0
            elif m[3] == b'\n': s.y += 1
            elif m[3] == b'\b': s.x = max(0, s.x - 1)
            elif m[3] == b'\x0c': s.g = {}; s.x = s.y = 0
            elif m[3] and m[3] >= b' ': s.g[s.y, s.x] = m[3].decode('cp437'); s.x += 1
    def rows(s): return [''.join(s.g.get((y, x), ' ') for x in range(200)).rstrip() for y in range(max([k[0] for k in s.g] or [0]) + 1)]
def show(key, end, enter=False):
    global got
    got = b''; a.sendall(key + b'\r'); t = Term(); t.feed(until(end, enter)); time.sleep(.6); t.feed(got)
    try: t.feed(a.recv(65536))
    except socket.timeout: pass
    return t.rows()
try:
    until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(b'secret99\r')
    check(until(re.escape(MENU), True, 30) != b'', 'logged in')
    r = [l for l in show(b'3', rb'<[^>]*/[^>]*>') if '<' in l]; print('    ', r)
    check(r and re.search(r'<(Standard|Lightbar)/(Normal|Lightbar)/(Normal|Lightbar)/(On|Off)/(On|Off)/(On|Off)/mia@example.com>', r[0]) is not None, 'the settings codes show the choices')
    r = show(b'2', b'next one'); print('\n'.join('     ' + l for l in r if 'word' in l or 'NEXT' in l))
    check(re.findall(r'word\d\d', ' '.join(r)) == ['word%02d' % i for i in range(40)], 'the whole description is there')
    check(all(len(l) < 80 for l in r), 'no line is over 79 characters')
    check(sum('word' in l for l in r) > 3 and not any('word' in l and 'NEXT' in l for l in r), 'each part of the description has its own line')
    a.sendall(b'Q'); got = b''; until(re.escape(MENU), True)
    r = show(b'4', b'last one', True); print('\n'.join('     ' + l for l in r if '.ZIP' in l))
    for i, (x, size, text) in enumerate(FL):
        l = ([l for l in r if 'T%02d.ZIP' % i in l] or [''])[0]; check(l.endswith(' ' + text) and re.search(r'ZIP +\d\d\S+ +%s +\[%02d\] %s$' % (size, {7: 7, 11: 3, 13: 5}.get(i, 0), re.escape(text)), l) and ('01/02/1999' in l) == ('01-02-1999' in x), '%r: %r' % (x, l))
    check(any(re.search(r'AWAY.ZIP +<MISSING> +\[00\] 50000 Not here$', l) for l in r), 'a file that is not there: all its text')
    a.sendall(b'Q'); got = b''; until(re.escape(MENU), True)
    r = [l for l in show(b'1', b'A subject that', True) if 'A subject that' in l]; print('\n'.join('     ' + l for l in r))
    check(bool(r) and all(re.search(r'Pat Poster +A subject that .* \d+ \w{3} \d+$', l) and len(l) < 80 for l in r), 'a long subject is cut to its column')
finally:
    p.kill(); p.wait()
print('%d failed' % fails); sys.exit(1 if fails else 0)
