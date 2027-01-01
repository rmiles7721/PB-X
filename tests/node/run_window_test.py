#!/usr/bin/env python3
"""Telnet, SSH and rlogin callers get the screens for their window, also after it changes: run_window_test.py pbxd pbx pbxtext smoke_import smoke_news ssh_caller theme-folder scratch
A screen SIZE.ANS with a .C40 version says which one came. Everybody in here is made up."""
import os, re, shutil, socket, struct, subprocess, sys, time
PBXD, PBX, TXT, SI, SN, SSH, TH, D = [os.path.abspath(a) for a in sys.argv[1:9]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'; BIN = D + '/bin'
os.makedirs(BIN); subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True)
shutil.copy(PBXD, BIN); os.symlink(PBX, BIN + '/pbx')
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret1', '50', 'Mixer'], stdout=subprocess.DEVNULL)
os.makedirs(L, exist_ok=True); shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 5 7 "SIZE" "" terminals=255\r\n')
for e in ('ANS', 'ASC'):
    for n, t in (('SIZE', 'WIDE'), ('SIZE.C40', 'NARROW'), ('SIZE.C132', 'HUGE')): open('%s/TXTFILES/%s.%s' % (L, n, e), 'w').write('\r\n<%s>\r\n' % t)
for n in ('FILECFG.PRO', 'PROTOCOL.PRO'): open(B + '/' + n, 'wb').close()
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 50, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
def port():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); n = s.getsockname()[1]; s.close(); return n
TEL, RLO, SEC = port(), port(), port()
open(B + '/DATA/PBX.INI', 'a').write('\n[Telnet]\nPort = %d\nCharset = CP437\n[RLogin]\nEnabled = Yes\nPort = %d\n[SSH]\nEnabled = Yes\nPort = %d\n' % (TEL, RLO, SEC))
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what, flush=True); fails += not ok
class Call:
    def until(s, t, enter=False, secs=20):
        quiet, end = 0, time.time() + secs
        while not (m := re.search(t, s.got)) and time.time() < end:
            x = s.read()
            if x == b'':
                quiet += 1
                if enter and quiet % 8 == 0: s.type('~')
            elif x is None: break
            else: s.got += x
        if not m: print('no %r in %r' % (t, s.got[-300:])); s.got = b''; return b''
        r, s.got = s.got[:m.end()], s.got[m.end():]; return r
    def login(s):
        s.until(b'last name'); s.type('Mia Mixed~'); s.until(b'our password'); s.type('secret1~'); return s.until(b'PICK-ONE:', True, 30) != b''
    def screen(s): s.type('1~'); m = re.search(rb'<(\w+)>', s.until(rb'<\w+>')); s.until(b'PICK-ONE:', True); return m[1].decode() if m else ''
class Tcp(Call):
    def __init__(s, p): s.got = b''; s.s = socket.create_connection(('127.0.0.1', p), 5); s.s.settimeout(.1)
    def read(s):
        try: return s.s.recv(65536) or None
        except socket.timeout: return b''
        except OSError: return None
    def type(s, t): s.s.sendall(t.replace('~', '\r').encode())
    def close(s): s.s.close()
class Telnet(Tcp):
    def __init__(s, c, r): super().__init__(TEL); s.size(c, r)
    def size(s, c, r): s.s.sendall(b'\xff\xfb\x1f\xff\xfa\x1f' + struct.pack('>HH', c, r) + b'\xff\xf0')
class Rlogin(Tcp):
    """asks: the urgent 0x80 that asks for the size; a client that isn't asked says nothing (answer=False: one that doesn't know it)"""
    def __init__(s, c, r, answer=True):
        super().__init__(RLO); s.s.sendall(b'\0me\0\0xtrn=TOP/38400\0'); s.asked = False
        end = time.time() + 3
        while time.time() < end and not s.asked:
            try: s.asked = s.s.recv(1, socket.MSG_OOB) == b'\x80'
            except OSError: time.sleep(.02)
        if answer: s.size(c, r)
    def size(s, c, r): s.s.sendall(b'\xff\xffss' + struct.pack('>HHHH', r, c, 0, 0))
class Ssh(Call):
    def __init__(s, c, r):
        s.got = b''; s.p = subprocess.Popen([SSH, str(SEC), str(c), str(r)], stdin=subprocess.PIPE, stdout=subprocess.PIPE); os.set_blocking(s.p.stdout.fileno(), False)
    def read(s):
        time.sleep(.05); x = s.p.stdout.read()
        return b'' if x is None else x or None
    def say(s, t): s.p.stdin.write(t.encode() + b'\n'); s.p.stdin.flush()
    def type(s, t): s.say('key ' + t)
    def size(s, c, r): s.say('size %d %d' % (c, r))
    def close(s): s.p.stdin.close(); s.p.wait(10)
out = open(D + '/pbxd.out', 'wb'); d = subprocess.Popen([BIN + '/pbxd', '-D' + B, '-n4'], stdin=subprocess.DEVNULL, stdout=out, stderr=out, cwd=B)
try:
    for p in (TEL, RLO, SEC):
        end = time.time() + 20
        while time.time() < end:
            try: socket.create_connection(('127.0.0.1', p), 1).close(); break
            except OSError: time.sleep(.2)
    for kind in (Telnet, Ssh, Rlogin):
        n = kind.__name__
        c = kind(40, 45); ok = c.login(); check(ok, n + ': logged in with 40 columns')
        if not ok: c.close(); continue
        if kind is Rlogin: check(c.asked, 'Rlogin: the board asks for the window size')
        w = c.screen(); check(w == 'NARROW', '%s: the 40 column screen (%s)' % (n, w))
        for cols, want in ((80, 'WIDE'), (132, 'HUGE'), (40, 'NARROW')):
            c.size(cols, 45); time.sleep(1.2); w = c.screen(); check(w == want, '%s: the window is now %d columns (%s)' % (n, cols, w))
        c.size(0, 0); time.sleep(1.2); w = c.screen(); check(w == 'NARROW', '%s: a size of 0 changes nothing (%s)' % (n, w)) if kind is not Telnet else None
        c.close(); time.sleep(1)
    c = Ssh(0, 0); check(c.login(), 'Ssh: logged in without a terminal'); w = c.screen(); check(w == 'WIDE', 'Ssh without a terminal: 80 columns, not the size of the caller before (%s)' % w); c.close()
    c = Rlogin(40, 45, False); check(c.login(), 'Rlogin: a client that says no size gets in'); w = c.screen(); check(w == 'WIDE', 'and has 80 columns (%s)' % w); c.close()
finally:
    d.terminate()
    try: d.wait(20)
    except subprocess.TimeoutExpired: d.kill(); d.wait()
print('%d failures' % fails); sys.exit(fails != 0)
