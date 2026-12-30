#!/usr/bin/env python3
"""The user list (function 13) and the Telegram posts in the real pbx:
run_userlist_test.py pbx pbxtext pbximport smoke_import smoke_news tgrelay.so mock_telegram.py theme-folder scratch
Everybody in here is made up."""
import hashlib, os, shutil, socket, struct, subprocess, sys, time
PBX, TXT, PI, SI, SN, TG, MOCK, TH, D = [os.path.abspath(a) for a in sys.argv[1:10]]
shutil.rmtree(D, ignore_errors=True); B = D + '/pb'; M = D + '/mystic'; L = B + '/LANG/ENGLISH'
os.makedirs(M + '/data'); os.makedirs(D + '/mock')
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(B + '/ADDONS', exist_ok=True); shutil.copy(TG, B + '/ADDONS')
os.makedirs(L); shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' + ''.join(
    '%s 13 7 "%s" "" terminals=255\r\n' % x for x in (('1', ''), ('2', '/H'), ('3', '/S'), ('4', '/h /s'))))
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
a, b = socket.socketpair()
p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
got = b''; a.settimeout(.2); end = time.time() + 40
def until(t, enter=False):
    """everything up to t; enter: Enter for what waits on the way"""
    global got
    quiet = 0
    while t not in got and time.time() < end:
        try: x = a.recv(65536); quiet = 0
        except socket.timeout:
            quiet += 1
            if enter and quiet % 5 == 0: a.sendall(b'\r')
            continue
        except OSError: break
        if not x: break
        got += x
        if b'\x1b[6n' in x: a.sendall(b'\x1b[24;80R')
    if t not in got: print('no %r in %r' % (t, got[-600:])); got = b''; return b''
    r, got = got.split(t, 1); return r
ASK, MENU = b'Enter name to search for', b'PICK-ONE:'
try:
    until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(b'MiXedCase9\r')
    check(until(MENU, True) != b'', 'logged in')
    a.sendall(b'1\r'); t = until(MENU, True); check(ASK not in t and b'Mia Mixed' in t and b'Lou Longpass' in t, 'no option: everyone, no question')
    a.sendall(b'2\r'); t = until(MENU, True); check(ASK not in t and b'Mixer' in t and b'Long One' in t and b'Lou Longpass' not in t, '/H: handles, no question')
    a.sendall(b'3\r'); check(until(ASK) != b'', '/S asks'); a.sendall(b'longpass\r'); t = until(MENU, True); check(b'Lou Longpass' in t and b'Mia Mixed' not in t, '/S finds')
    a.sendall(b'4\r'); check(until(ASK) != b'', '/h /s asks'); a.sendall(b'mixer\r'); t = until(MENU, True); check(b'Mixer' in t and b'Long One' not in t and b'Mia Mixed' not in t, '/h /s finds a handle')
finally:
    a.close()
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
    mock.terminate()
sent = open(D + '/mock/sent.txt', encoding='utf-8').read() if os.path.exists(D + '/mock/sent.txt') else ''
check(sent.split('\n')[:2] == ['-1|Mixer on', '-1|Mixer off'], 'Telegram: the handle at logon and logoff'); check('Mia' not in sent, 'Telegram: no real name')
print('%d failures' % fails); sys.exit(fails != 0)
