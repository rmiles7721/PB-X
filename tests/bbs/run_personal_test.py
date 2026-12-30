#!/usr/bin/env python3
"""New personal messages at login (function 82 "personal", then its Yes) in the real pbx: every one found, and the time it takes.
run_personal_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch [messages-in-the-big-areas [big-areas]]
Everybody in here is made up."""
import os, re, shutil, socket, struct, subprocess, sys, time, zlib
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
BIG = int(sys.argv[7]) if len(sys.argv) > 7 else 400
NBIG = int(sys.argv[8]) if len(sys.argv) > 8 else 3
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 82 7 "personal" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '25'], stdout=subprocess.DEVNULL)
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
low = lambda t: bytes(c + 32 if 65 <= c <= 90 else c for c in t.encode())
crc = lambda t: zlib.crc32(low(t)) ^ 0xFFFFFFFF
def base(path, msgs, lastread=None, first=1):
    """a JAM area; msgs: (to, private, deleted)"""
    hr = bytearray(struct.pack('<4sIIIII1000x', b'JAM\0', 1, 1, len(msgs), 0xFFFFFFFF, first)); dx = bytearray(); dt = bytearray()
    for i, (to, pvt, gone) in enumerate(msgs):
        sf = b''.join(struct.pack('<HHI', k, 0, len(v)) + v for k, v in ((2, b'Pat Poster'), (3, to.encode()), (6, b'Subject %d' % i), (4, b'1:2/3 %08x' % i), (2001, b'1/2 3 4 ' * 20)))
        dx += struct.pack('<II', 0xFFFFFFFF if gone else crc(to), len(hr))
        hr += struct.pack('<4sHHIIIIIIIIIIIIIIIII', b'JAM\0', 1, 0, len(sf), 0, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0, 0, 1750000000, 0, 1750000000, first + i,
                          0x00800000 | (4 if pvt else 0) | (0x80000000 if gone else 0), 0, len(dt), 6, 0xFFFFFFFF, 0) + sf
        dt += b'Hello\r'
    for e, b in (('.JHR', hr), ('.JDX', dx), ('.JDT', dt)): open(path + e, 'wb').write(b)
    open(path + '.JLR', 'wb').write(struct.pack('<IIII', crc('Someone Else'), 5, 9999999, 9999999) + (b'' if lastread is None else struct.pack('<IIII', crc('Mia Mixed'), crc('Mia Mixed'), lastread, lastread)))
rec = open(B + '/MESSAGES.PB', 'rb').read(); rec = rec[:len(rec) // 2]
areas = []
def area(name, msgs, level=0, **k):
    n = len(areas) + 1; r = bytearray(rec); struct.pack_into('<HH', r, 0, n, n)
    r[4:85] = name.encode().ljust(81, b'\0'); p = ('C:\\PB\\JAM\\A%d' % n).encode(); r[88:169] = p.ljust(81, b'\0')
    struct.pack_into('<H', r, 170, level); struct.pack_into('<H', r, 190, 255); areas.append(bytes(r)); base(B + '/JAM/A%d' % n, msgs, **k)
other = ('Not Her', 0, 0); me = ('Mia Mixed', 0, 0)
want = 0
for i in range(NBIG):          # big, nearly all of it read; one new to her, in another case
    m = [other] * BIG; m[5] = m[BIG // 2] = me; m[-2] = ('MIA mixed', 0, 0); area('Big %d' % i, m, lastread=BIG - 10); want += 1
area('Never opened', [me, other, ('Mia Mixed', 1, 0), ('Mia Mixed', 0, 1), other]); want += 2       # no last-read mark; one deleted
area('Packed', [other, me, me], lastread=5001, first=5000); want += 1                             # numbers 5000-5002, the mark on 5001
area('Mark below the base', [me, other], lastread=3, first=5000); want += 1
area('All read', [me, me], lastread=2)
area('Mark past the end', [me], lastread=77)
area('Empty', [])
area('Not for her', [me], level=200)
area("Someone else's private mail", [('Lou Longpass', 1, 0)])
area('Nothing to her', [other] * 5, lastread=1)
open(B + '/MESSAGES.PB', 'wb').write(b''.join(areas))
MENU = b'PICK-ONE:'
a, b = socket.socketpair(); a.settimeout(.2); got = b''
p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
def until(t, enter=False, secs=600):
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
try:
    until(b'last name', secs=20); a.sendall(b'Mia Mixed\r'); until(b'our password', secs=20); a.sendall(b'secret99\r')
    check(until(re.escape(MENU), True, 30) != b'', 'logged in')
    t0 = time.time(); a.sendall(b'1\r'); t = until(rb'You have.*?new personal|no new personal|PICK-ONE:'); t1 = time.time() - t0
    n = re.findall(rb'(\d+)(?:\x1b\[[\d;]*m)* *new personal', re.sub(rb'\x1b\[[\d;]*m', b'', t))
    check(n == [b'%d' % want], 'all %d new ones counted: %r' % (want, n))
    print('     counted in %.2f s' % t1)
    until(rb'\?', secs=3); t0 = time.time(); a.sendall(b'Y')
    t = until(rb'Subject %d' % (BIG - 2)); check(t != b'', 'Yes: the first one is shown'); print('     shown in %.2f s' % (time.time() - t0))
finally:
    a.close()
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
print('%d failures' % fails); sys.exit(fails != 0)
