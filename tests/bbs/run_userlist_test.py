#!/usr/bin/env python3
"""Names others see - user list (function 13), who's online (50), node messages (83), Telegram posts - in the real pbx, two callers:
run_userlist_test.py pbx pbxtext pbximport smoke_import smoke_news tgrelay.so mock_telegram.py theme-folder scratch
Everybody in here is made up."""
import hashlib, os, shutil, socket, struct, subprocess, sys, time
PBX, TXT, PI, SI, SN, TG, MOCK, TH, D = [os.path.abspath(a) for a in sys.argv[1:10]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; M = D + '/mystic'; L = B + '/LANG/ENGLISH'
os.makedirs(M + '/data'); os.makedirs(D + '/mock')
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(B + '/ADDONS', exist_ok=True); shutil.copy(TG, B + '/ADDONS')
os.makedirs(L); shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' + ''.join(
    '%s 13 7 "%s" "" terminals=255\r\n' % x for x in (('1', ''), ('2', '/H'), ('3', '/S'), ('4', '/h /s'))) + '5 83 7 "2;Hello from &1." "" terminals=255\r\n6 50 7 "/H" "" terminals=255\r\n7 50 7 "" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))   # struct limits: the level of the callers
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def user(id, handle, real, pw):
    r = bytearray(1536)
    def s(o, t): r[o] = len(t); r[o + 1:o + 1 + len(t)] = t.encode()
    struct.pack_into('<i', r, 0, id); s(109, handle); s(140, real); s(202, 'Sampleton'); struct.pack_into('<h', r, 1006, 25)
    salt = hashlib.sha256(handle.encode()).digest(); r[8] = 2; struct.pack_into('<I', r, 9, 1000); r[13:45] = salt
    r[45:109] = hashlib.pbkdf2_hmac('sha512', hashlib.sha512(pw.encode()[:25]).digest(), salt, 1000, 64)
    return bytes(r)
open(M + '/data/users.dat', 'wb').write(user(1, 'Head Honcho', 'Sam Sysop', 'SysopPass1') + user(3, 'Mixer', 'Mia Mixed', 'MiXedCase9') + user(4, 'Long One', 'Lou Longpass', 'Another1'))
p = subprocess.run([PI, '-D' + B, 'users', M], stdout=subprocess.PIPE, stderr=subprocess.STDOUT); check(p.returncode == 0, 'import')
s = socket.socket(); s.bind(('127.0.0.1', 0)); port = s.getsockname()[1]; s.close()
for d in (B, B + '/DATA'):
    ini = d + '/PBX.INI'; old = open(ini).read() if os.path.exists(ini) else ''
    if old or d.endswith('DATA'): open(ini, 'w').write(old + '\n[Addons]\nLoad = TGRELAY\n[Telegram]\nConfig = %s/tg.cfg\nApiBase = http://127.0.0.1:%d\n' % (D, port))
open(D + '/tg.cfg', 'w').write('telegram_enabled = yes\ntelegram_token = T\ntelegram_chat = -1\nlogon_text = {user} on\nlogoff_text = {user} off\n')
mock = subprocess.Popen([sys.executable, MOCK, str(port), D + '/mock'])
ASK, MENU = b'Enter name to search for', b'PICK-ONE:'
class Caller:
    def __init__(s, node, name, pw):
        s.a, b = socket.socketpair(); s.got = b''; s.a.settimeout(.2)
        s.p = subprocess.Popen([PBX, '-D' + B, '-N%d' % node, '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
        s.until(b'last name'); s.a.sendall(name + b'\r'); s.until(b'our password'); s.a.sendall(pw + b'\r')
        check(s.until(MENU, True) != b'', '%s logged in' % name.decode())
    def until(s, t, enter=False):
        """everything up to t; enter: Enter for what waits on the way"""
        quiet, end = 0, time.time() + 15
        while t not in s.got and time.time() < end:
            try: x = s.a.recv(65536); quiet = 0
            except socket.timeout:
                quiet += 1
                if enter and quiet % 5 == 0: s.a.sendall(b'\r')
                continue
            except OSError: break
            if not x: break
            s.got += x
            if b'\x1b[6n' in x: s.a.sendall(b'\x1b[24;80R')
        if t not in s.got: print('no %r in %r' % (t, s.got[-600:])); s.got = b''; return b''
        r, s.got = s.got.split(t, 1); return r
    def key(s, k, then=MENU): s.a.sendall(k + b'\r'); return s.until(then, then == MENU)
    def bye(s):
        s.a.close()
        try: s.p.wait(20)
        except subprocess.TimeoutExpired: s.p.kill(); s.p.wait()
SYSOP = lambda t: b'Sam Sysop' in t or b'Head Honcho' in t      # cfg.discrete: in no list
mia = lou = None
try:
    mia = Caller(1, b'Mia Mixed', b'MiXedCase9')
    t = mia.key(b'1'); check(ASK not in t and b'Mia Mixed' in t and b'Lou Longpass' in t and not SYSOP(t), 'no option: everyone, no question')
    t = mia.key(b'2'); check(ASK not in t and b'Mixer' in t and b'Long One' in t and b'Lou Longpass' not in t and not SYSOP(t), '/H: handles, no question, no hidden sysop')
    mia.key(b'3', ASK); t = mia.key(b'longpass'); check(b'Lou Longpass' in t and b'Mia Mixed' not in t, '/S asks and finds')
    mia.key(b'4', ASK); t = mia.key(b'mixer'); check(b'Mixer' in t and b'Long One' not in t and b'Mia Mixed' not in t, '/h /s finds a handle')
    lou = Caller(2, b'Lou Longpass', b'Another1')
    t = mia.key(b'6'); check(b'Long One' in t and b'Lou Longpass' not in t, "who's online /H")
    t = mia.key(b'7'); check(b'Lou Longpass' in t, "who's online")
    mia.key(b'5'); lou.a.sendall(b'\r'); t = lou.until(b'Hello from Mixer.'); check(b'Mixer' in t and b'Mia' not in t, 'node message: from the handle')
    lou.until(b'eply'); lou.a.sendall(b'R'); time.sleep(1); lou.a.sendall(b'Back to you\r'); lou.until(MENU, True)
    mia.a.sendall(b'\r'); t = mia.until(b'Back to you'); check(b'Long One' in t and b'Lou' not in t, 'the reply arrives, from the handle'); mia.until(MENU, True)
    mia.bye(); lou.a.sendall(b'\r'); t = lou.until(MENU, True) + lou.key(b''); check(b'Mixer' in t and b'Mia' not in t, 'logout alert: the handle')
finally:
    for c in (mia, lou):
        if c: c.bye()
    mock.terminate()
sent = open(D + '/mock/sent.txt', encoding='utf-8').read() if os.path.exists(D + '/mock/sent.txt') else ''
check(sent.split() == '-1|Mixer on -1|Long One on -1|Mixer off -1|Long One off'.split(), 'Telegram: the handle at logon and logoff'); check('Mia' not in sent and 'Lou' not in sent, 'Telegram: no real name')
print('%d failures' % fails); sys.exit(fails != 0)
