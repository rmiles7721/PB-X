#!/usr/bin/env python3
"""A caller from Mystic logs in to the real pbx: run_import_login_test.py pbx pbxtext pbximport smoke_import smoke_news theme-folder scratch
Everybody in here is made up."""
import hashlib, os, shutil, socket, struct, subprocess, sys, time
PBX, TXT, PI, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:8]]
shutil.rmtree(D, ignore_errors=True); B = D + '/pb'; M = D + '/mystic'; L = B + '/LANG/ENGLISH'
os.makedirs(M + '/data')
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True)
os.makedirs(L); shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
for e in ('ANS', 'ASC'): open(L + '/TXTFILES/AFTERPW.' + e, 'w').write('THIS-CALLER-IS-IN\r\n')      # shown after the right password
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
LONG = 'Abcdefghijklmnopqrstuvwxyz1234'          # typed whole; Mystic used the first 25
open(M + '/data/users.dat', 'wb').write(user(1, 'Head Honcho', 'Sam Sysop', 'SysopPass1') + user(3, 'Mixer', 'Mia Mixed', 'MiXedCase9') + user(4, 'Long One', 'Lou Longpass', LONG))
p = subprocess.run([PI, '-D' + B, 'users', M], stdout=subprocess.PIPE, stderr=subprocess.STDOUT); check(p.returncode == 0, 'import')
UD = next(d for d in (B + '/DATA', B) if os.path.exists(d + '/USERS.BBS'))
forms = lambda n: subprocess.check_output([SI, 'dump', UD]).decode('cp437').splitlines()[n - 1].split('|')[20:22]
def call(name, *passwords):
    """-> did the caller get in"""
    a, b = socket.socketpair()
    p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
    got = b''; a.settimeout(.2); end = time.time() + 15
    def until(t, or_else=b'\0none'):
        nonlocal got
        while t not in got and or_else not in got and time.time() < end:
            try: x = a.recv(65536)
            except socket.timeout: continue
            except OSError: break
            if not x: break
            got += x
            if b'\x1b[6n' in x: a.sendall(b'\x1b[24;80R')
        ok = t in got; got = got.split(t, 1)[-1] if ok else b''; return ok
    inside = False
    try:
        check(until(b'last name'), 'asks for the name'); a.sendall(name.encode() + b'\r')
        for w in passwords:
            check(until(b'our password'), 'asks for the password'); a.sendall(w.encode() + b'\r')
        inside = until(b'THIS-CALLER-IS-IN', b'our password')
    except OSError: pass
    a.close()
    try: p.wait(10)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
    return inside
check(forms(3) == ['0', '1000'], "Mystic's form after the import")
check(not call('Mia Mixed', 'MiXedCase8', 'mixedcase9') and forms(3) == ['0', '1000'], 'a wrong password: not in, nothing changed')
check(call('Mia Mixed', 'MiXedCase9') and int(forms(3)[0]) > 0 and forms(3)[1] == '0', "the password from Mystic: in, and kept in PB-X's own form")
check(call('Mia Mixed', 'mixedcase9'), 'the next call')
check(call('Lou Longpass', LONG) and int(forms(4)[0]) > 0, 'a long password')
check(call('Lou Longpass', LONG), 'a long password, the next call')
print('%d failures' % fails); sys.exit(fails != 0)
