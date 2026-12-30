#!/usr/bin/env python3
"""MQTT and MSP show handles, never real names: run_public_names_test.py pbxd pbxtext smoke_import smoke_news theme-folder scratch
A real pbxd with a pretend MQTT broker; two callers over telnet, one of them without a handle.  Everybody in here is made up."""
import os, shutil, socket, struct, subprocess, sys, threading, time
PBXD, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D); subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True)
for a in (('Mia Mixed', 'secret1', '50', 'Mixer'), ('Lou Longpass', 'secret2', '50')): subprocess.check_call([SN, 'adduser', B, *a], stdout=subprocess.DEVNULL)
os.makedirs(L, exist_ok=True); shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS', dirs_exist_ok=True); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES', dirs_exist_ok=True)
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 50, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
def port():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); n = s.getsockname()[1]; s.close(); return n
TEL, MSP, SYS = port(), port(), port()
broker = socket.socket(); broker.bind(('127.0.0.1', 0)); broker.listen(2); seen = bytearray()
def serve():
    while True:
        try: s, _ = broker.accept()
        except OSError: return
        buf = b''
        while True:
            try: x = s.recv(65536)
            except OSError: break
            if not x: break
            seen.extend(x); buf += x
            while len(buf) > 1:                                     # packets: type, length, rest
                n = i = 0
                while True:
                    if 1 + i >= len(buf): n = None; break
                    n |= (buf[1 + i] & 127) << (7 * i); i += 1
                    if not buf[i] & 128: break
                if n is None or len(buf) < 1 + i + n: break
                t, body = buf[0], buf[1 + i:1 + i + n]; buf = buf[1 + i + n:]
                if t >> 4 == 1: s.sendall(b'\x20\x02\0\0')
                elif t >> 4 == 3 and t & 6: k = struct.unpack('>H', body[:2])[0]; s.sendall(b'\x40\x02' + body[2 + k:4 + k])
                elif t >> 4 == 8: s.sendall(b'\x90\x03' + body[:2] + b'\0')
                elif t >> 4 == 12: s.sendall(b'\xd0\0')
threading.Thread(target=serve, daemon=True).start()
open(B + '/DATA/PBX.INI', 'a').write('\n[Services]\nTelnet = 127.0.0.1\n[Telnet]\nEnabled = Yes\nPort = %d\n[MQTT]\nEnabled = Yes\nBroker = 127.0.0.1\nPort = %d\nPublishQoS = 0\n[MSP]\nEnabled = Yes\nPort = %d\nActiveUsersPort = %d\n' % (TEL, broker.getsockname()[1], MSP, SYS))
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
log = open(D + '/pbxd.out', 'wb')
p = subprocess.Popen([PBXD, '-D' + B, '-p%d' % TEL, '-n2', '-q'], cwd=B, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
def ask(prt, data=b''):
    s = socket.create_connection(('127.0.0.1', prt), 5)
    if data: s.sendall(data)
    r = b''
    s.settimeout(5)
    try:
        while True:
            x = s.recv(4096)
            if not x: break
            r += x
    except OSError: pass
    s.close(); return r
def login(name, pw):
    s = socket.create_connection(('127.0.0.1', TEL), 5); s.settimeout(.2); got = b''
    for wait, say in ((b'last name', name), (b'our password', pw)):
        end = time.time() + 15
        while wait not in got and time.time() < end:
            try: x = s.recv(65536)
            except socket.timeout: continue
            got += x
            if b'\x1b[6n' in x: s.sendall(b'\x1b[24;80R')
        got = got.split(wait, 1)[-1]; s.sendall(say + b'\r')
    return s
def until(f):
    end = time.time() + 15
    while not f() and time.time() < end: time.sleep(.2)
    return f()
try:
    def up():
        try: return bool(ask(SYS))
        except OSError: return False
    check(until(up), 'pbxd is up')
    a = login(b'Mia Mixed', b'secret1'); b = login(b'Lou Longpass', b'secret2')
    check(until(lambda: b'Mixer' in ask(SYS) and b'A caller' in ask(SYS)), 'MSP active users: the handle, and "A caller"')
    t = ask(SYS); check(b'Mia' not in t and b'Lou' not in t, 'MSP: no real name')
    msg = lambda to: b'B' + to + b'\0\0Hi there\0Someone\0\0cookie\0Someone@test\0'
    check(ask(MSP, msg(b'Mixer'))[:1] == b'+', 'MSP: a message to the handle'); check(ask(MSP, msg(b'Mia Mixed'))[:1] == b'-', 'MSP: none to the real name')
    check(ask(MSP, msg(b'A caller'))[:1] == b'-', 'MSP: none to "A caller"')
    check(until(lambda: b'"user":"Mixer"' in seen and b'"user":"A caller"' in seen), 'MQTT: the handle, and "A caller"')
    a.close(); b.close(); check(until(lambda: b'last_logoff{"user":"Mixer"' in seen), 'MQTT: last logoff')
    check(b'Mia Mixed' not in seen and b'Lou Longpass' not in seen, 'MQTT: no real name')
finally:
    p.terminate()
    try: p.wait(10)
    except subprocess.TimeoutExpired: p.kill()
    broker.close()
if fails: print(open(D + '/pbxd.out', 'rb').read()[-1500:].decode('latin1')); print(bytes(seen[-800:]))
print('%d failures' % fails); sys.exit(fails != 0)
