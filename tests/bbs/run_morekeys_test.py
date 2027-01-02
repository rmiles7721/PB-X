#!/usr/bin/env python3
"""Arrow keys at the More prompts, in the real pbx: a new file scan of several areas stops at every screen, whatever key with a
name is pressed (Right is ESC [ C, and the C was taken for Continuous).
run_morekeys_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch"""
import os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
ITEMS = ((1, 37, '*'), (2, 5, 'LONG'), (3, 5, 'NOPAUSE'))
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' + ''.join('%s %d 7 "%s" "" terminals=255\r\n' % i for i in ITEMS))
open(L + '/TXTFILES/LONG.ASC', 'w').write('\x04' + ''.join('ROW%03d\r\n' % i for i in range(90)))
open(L + '/TXTFILES/NOPAUSE.ASC', 'w').write('\x04|PO' + ''.join('ROW%03d\r\n' % i for i in range(90)))
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 100, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '100', 'Night Owl', 'ansi'], stdout=subprocess.DEVNULL)
AREAS, EACH = 3, 40
with open(B + '/FILECFG.PRO', 'wb') as f:
    for n in range(1, AREAS + 1):
        d = '%s/FILES/A%d' % (B, n); os.makedirs(d)
        names = ['F%d%03d.ZIP' % (n, i) for i in range(EACH)]
        for x in names: open(d + '/' + x, 'w').write('x')
        open(d + '.BBS', 'w', newline='').write(''.join(x + ' A file\r\n' for x in names))
        f.write(struct.pack('<80s80s80sHIBhhBB4sBBIB2x', b'Dir %d' % n, b'C:\\PB\\FILES\\A%d.BBS' % n, b'C:\\PB\\FILES\\A%d\\' % n, 0, 0, 0, 0, 0, 0, 0, bytes(4), 0, 0, 0, 0))
MENU, MORE, END = b'PICK-ONE:', b'ontinue', b'End of list'
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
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
def quiet(secs=.5):                                         # all that comes until nothing does
    global got
    r, got = got, b''
    end = time.time() + secs
    while time.time() < end:
        try: x = a.recv(65536)
        except socket.timeout: continue
        if not x: break
        r += x; end = time.time() + secs
    return r
files = lambda d: re.findall(rb'F\d{4}\.ZIP', d)
def scan():
    a.sendall(b"1\r"); quiet(); a.sendall(b"01012000\r"); return quiet()
try:
    until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(b'secret99\r')
    check(until(re.escape(MENU), True, 30) != b'', 'logged in')
    s = scan(); seen = files(s); one = list(seen)
    check(MORE in s and 5 < len(seen) < 25, 'the scan stops after one screen (%d files)' % len(seen))
    for name, key, turns in (('Right', b'\x1b[C', 1), ('Left', b'\x1b[D', 'back'), ('Down', b'\x1b[B', 'again'), ('Right, other way', b'\x1bOC', 1), ('Up, no screen before in this area', b'\x1b[A', 0),
                             ('End', b'\x1b[F', 0), ('F1', b'\x1bOP', 0), ('F12', b'\x1b[24~', 0), ('Page Down', b'\x1b[6~', 1), ('Escape', b'\x1b', 0)):
        a.sendall(key); n = files(quiet())
        if turns in ('back', 'again'):                                # the scan keeps the area's screens
            check(n == (one if turns == 'back' else seen[len(one):]), '%s: %s (%d files)' % (name, 'the screen before' if turns == 'back' else 'the same screen again', len(n))); continue
        seen += n
        check((5 < len(n) < 25) if turns else not n, '%s: %s (%d files)' % (name, 'one screen more' if turns else 'nothing happens', len(n)))
    a.sendall(b'\x1b'); time.sleep(.03); a.sendall(b'[C'); n = files(quiet()); seen += n
    check(5 < len(n) < 25, 'an arrow that comes in two parts: one screen more (%d files)' % len(n))
    for i in range(20):
        a.sendall(b'\x1b[C'); d = quiet(); seen += files(d)
        if END in d: break
    check(seen == [b'F%d%03d.ZIP' % (n, i) for n in range(1, AREAS + 1) for i in range(EACH)], 'every file of every area was shown once')
    a.sendall(b'\x1b[C'); check(MENU not in quiet(), 'Right does not leave the end of the list')
    a.sendall(b'\r'); until(re.escape(MENU), True)
    scan(); a.sendall(b'\x1b[C' * 4); n = files(quiet())
    check(len(n) < 90, 'arrows typed while the list comes do not make it run on (%d files)' % len(n))
    a.sendall(b'N'); until(re.escape(MENU), True)
    scan(); a.sendall(b'C'); d = quiet(); check(len(files(d)) > 90 and END in d, 'C is still Continuous')
    a.sendall(b'\r'); until(re.escape(MENU), True)
    a.sendall(b'2\r'); d = quiet(); a.sendall(b'\x1b[C'); e = quiet()
    check(0 < len(re.findall(rb'ROW', d)) < 30 and 5 < len(re.findall(rb'ROW', e)) < 30, 'the plain More prompt: Right is one screen more')
    a.sendall(b'N'); until(re.escape(MENU), True)
    a.sendall(b'3\r'); d = quiet(); check(len(re.findall(rb'ROW', d)) == 90 and b'|PO' not in d, '|PO: a screen without a More prompt')
    a.sendall(b'\r'); until(re.escape(MENU), True)
    a.sendall(b'2\r'); check(len(re.findall(rb'ROW', quiet())) < 30, 'the next screen has it again')
finally:
    p.kill(); p.wait()
print('%d failed' % fails); sys.exit(1 if fails else 0)
