#!/usr/bin/env python3
"""Setting up two-factor login (menu function 85) in the real pbx: with a QR code the text, the code and the question are all on the
screen; where it doesn't fit nothing says "scan"; the key works.
run_twofactor_test.py pbx pbxtext smoke_import smoke_news sexyz theme-folder scratch      SHOTS=folder saves the QR codes as .pbm"""
import base64, hashlib, hmac, os, re, struct, sys, time
s = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'run_sounds_test.py')).read(); exec(s[s.index('import base64'):s.index('DN = b')])   # the same board and caller
fails = 0
def check(ok, what):
    global fails; fails += not ok; print('ok   ' + what.split('\n')[0] if ok else 'FAIL ' + what)
def totp(key):
    h = hmac.new(base64.b32decode(key), struct.pack('>Q', int(time.time()) // 30), hashlib.sha1).digest(); o = h[19] & 15
    return b'%06d' % ((struct.unpack('>I', h[o:o + 4])[0] & 0x7fffffff) % 1000000)
B = board(D + '/tfa'); m = B + '/LANG/ENGLISH/MENUS/TOP.MNU'; x = open(m, newline='').read(); open(m, 'w', newline='').write(x[:x.index('[Items]')] + '[Items]\r\n3 85 7 "" ";" terminals=255\r\n')
os.makedirs(B + '/DATA', exist_ok=True); open(B + '/DATA/PBX.INI', 'a').write('\r\n[Login]\r\nTwoFactor = Optional\r\n')
for cols, rows, qr in ((80, 25, True), (80, 24, True), (132, 37, True), (80, 20, False), (40, 25, False), (40, 45, False)):
    n = '%dx%d: ' % (cols, rows); c = Call(B, cols=cols, rows=rows); t = c.key(b'3', .8); l = t.split('\n'); blocks = [i for i, r in enumerate(l) if r.startswith('  \u2588')]
    key = re.search(r'\b([A-Z2-7]{4}) ([A-Z2-7]{4}) ([A-Z2-7]{4}) ([A-Z2-7]{4})\b', t)
    check(l[0].startswith('Two-factor login'), n + 'the first line is on the screen: ' + t); check('Authenticator code:' in t and key, n + 'the key and the question: ' + t)
    check(all(len(r) <= cols for r in l) and 'Mia Mixed' in t, n + 'the account')
    if qr:
        w = max(len(l[i]) for i in blocks) - 2 if blocks else 0; check(len(blocks) == (w + 1) // 2 and blocks[0] == 2 and 'scan' in t, n + 'the whole QR code under two lines: ' + t)
        if os.environ.get('SHOTS'):
            bit = lambda ch, lower: ch in (' \u2580' if lower else ' \u2584'); px = [[bit(l[i][2:].ljust(w)[x], k) for x in range(w)] for i in blocks for k in (0, 1)]
            open('%s/%dx%d.pbm' % (os.environ['SHOTS'], cols, rows), 'w').write('P1\n%d %d\n' % (w, len(px)) + '\n'.join(' '.join('1' if b else '0' for b in r) for r in px)); print('key', ''.join(key.groups()))
    else: check(not blocks and 'scan' not in t.lower(), n + 'no QR code, and nothing says scan: ' + t)
    c.a.sendall(b'\r'); c.end()
c = Call(B); t = c.key(b'3', .8); k = re.search(r'\b([A-Z2-7]{4} ){3}[A-Z2-7]{4}\b', t)[0].replace(' ', ''); t = c.key(totp(k) + b'\r', .8); check('Two-factor login is on' in t, 'the key gives the right code: ' + t); c.end()
print('%d failures' % fails); sys.exit(fails != 0)
