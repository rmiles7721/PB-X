#!/usr/bin/env python3
"""The list of protocols in the real pbx, before a download and an upload and in the settings (menu function 74): Q, Esc and - go back,
arrow keys do nothing, a protocol with the key Q keeps it, and the setting changes only when the caller picks something.
run_protocol_test.py pbx pbxtext smoke_import smoke_news sexyz theme-folder scratch"""
import os, re, struct, sys
s = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'run_sounds_test.py')).read(); exec(s[s.index('import base64'):s.index('DN = b')])   # the same board and caller
LIST = 'rotocols:'; REC = 670
def fresh(name, own_q=False):
    B = board(D + '/' + name); m = B + '/LANG/ENGLISH/MENUS/TOP.MNU'; f = B + '/HELLO.TXT'; open(f, 'w').write('hello\r\n'); os.makedirs(B + '/UP', exist_ok=True)
    x = open(m, newline='').read(); x = x[:x.index('[Items]')] + '[Items]\r\n' + ''.join(i + ' terminals=255\r\n' for i in (r'1 32 7 "/F=C:\PB\HELLO.TXT /I /T" ";"', r'2 33 7 "C:\PB\UP\" ";"', '3 74 7 "" ";"', 'G 9 7 "/F" ";"')); open(m, 'w', newline='').write(x)
    if own_q:
        p = bytearray(open(B + '/PROTOCOL.PRO', 'rb').read()); n = len(p) // REC; assert n and len(p) % REC == 0, len(p)
        for i in range(n):
            if p[i * REC + 50:i * REC + 51] == b'X': p[i * REC + 50] = ord('Q')
        open(B + '/PROTOCOL.PRO', 'wb').write(p)
    return B
fails = 0
def check(ok, what):
    global fails; fails += not ok; print('ok   ' + what.split('\n')[0] if ok else 'FAIL ' + what)
def default(c): t = c.key(b'3', .6); m = re.findall(r'current = (.*?)\)', t); return m[-1] if m else t
def back(c): return PROMPT.encode() in c.got
B = fresh('plain'); c = Call(B); check(default(c).startswith('Zmodem'), 'the default of a new caller'); c.key(b'-', .6)
for key, what in ((b'1', 'download'), (b'2', 'upload')):
    for k, n in ((b'q', 'q'), (b'Q', 'Q'), (b'\x1b', 'Esc'), (b'-', '-')):
        t = c.key(key, .6); check(LIST.encode() in c.got and not back(c), '%s: the list: ' % what + t); t = c.key(k, .8); check(back(c), '%s: %s goes back: ' % (what, n) + t)
    c.key(key, .6); t = c.key(b'\x1b[A\x1b[C\x1bOB\x1b[5~', .8); check(not back(c) and b'ZedZap' not in c.got, '%s: arrow keys do nothing: ' % what + t); t = c.key(b'q', .8); check(back(c), '%s: and then Q: ' % what + t)
check(default(c) == 'No default protocol', 'no default yet'); c.key(b'z', .6); check(default(c).startswith('Zmodem'), 'Z is the default now')
for k, n in ((b'q', 'Q'), (b'\x1b', 'Esc')): t = c.key(k, .8); check(back(c), 'setting: %s goes back: ' % n + t); d = default(c); check(d.startswith('Zmodem'), 'setting: %s keeps the default: ' % n + d)
c.key(b'-', .6); d = default(c); check(d == 'No default protocol', 'setting: - is no default: ' + d); c.key(b'q'); c.end()
B = fresh('own', True); c = Call(B); t = c.key(b'3', .6); check('Q' in t, 'a protocol with the key Q'); c.key(b'q', .6); d = default(c); check(d.startswith('Xmodem'), 'Q picks it: ' + d)
t = c.key(b'\x1b', .8); check(back(c), 'Esc still goes back: ' + t); c.end()
print('%d failures' % fails); sys.exit(fails != 0)
