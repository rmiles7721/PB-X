#!/usr/bin/env python3
"""The DIALUP add-on with a pretend modem (a pty) and a pretend BBS.  run_dialup_test.py <dialup.so> <src/addons/dialup> <work folder>"""
import ctypes as C, os, pty, re, select, shutil, socket, sys, threading, time, tty
so, src, work = sys.argv[1:4]
shutil.rmtree(work, ignore_errors=True); os.makedirs(work + '/ADDONS/DIALUP')
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what[:300]); fails += not ok
logs = []
LOG = C.CFUNCTYPE(None, C.c_char_p); SET = C.CFUNCTYPE(C.c_int, C.c_char_p, C.c_char_p, C.c_void_p, C.c_int)
class Host(C.Structure):
    _fields_ = [('api', C.c_uint), ('size', C.c_uint), ('sys', C.c_char_p), ('data', C.c_char_p), ('addon', C.c_char_p), ('node', C.c_int), ('program', C.c_char_p), ('log', LOG), ('setting', SET)] + [('x%d' % i, C.c_void_p) for i in range(12)]
class Addon(C.Structure):
    _fields_ = [('api', C.c_uint), ('size', C.c_uint), ('name', C.c_char_p), ('version', C.c_char_p), ('desc', C.c_char_p), ('load', C.CFUNCTYPE(C.c_int, C.POINTER(Host))),
                ('unload', C.CFUNCTYPE(None)), ('start', C.CFUNCTYPE(C.c_int)), ('stop', C.CFUNCTYPE(None)), ('event', C.c_void_p), ('run', C.c_void_p)]
srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); srv.bind(('127.0.0.1', 0)); srv.listen(5); srv.settimeout(15)
@SET
def setting(sec, key, out, n):
    if (sec, key) != (b'Telnet', b'Port'): return -1
    v = str(srv.getsockname()[1]).encode(); C.memmove(out, v + b'\0', len(v) + 1); return len(v)
log = LOG(lambda t: logs.append(t.decode('latin-1')))
host = Host(1, C.sizeof(Host), (work + '/').encode(), (work + '/').encode(), (work + '/ADDONS/').encode(), 0, b'pbxd', log, setting)
lib = C.CDLL(so); lib.pbx_addon_entry.restype = C.POINTER(Addon); A = lib.pbx_addon_entry().contents
check(A.name == b'DIALUP' and A.load(C.byref(host)) == 0, 'loads')

def settings(**k):
    t = open(src + '/DIALUP.INI').read()
    for a, b in k.items(): t, n = re.subn(r'(?m)^%s =.*$' % a, lambda m: '%s = %s' % (a, b), t); assert n >= 1, a
    open(work + '/ADDONS/DIALUP/DIALUP.INI', 'w').write(t)
class Modem:
    """answers AT commands; data mode after connect()"""
    def __init__(s, bad=None):
        s.m, s.s = pty.openpty(); tty.setraw(s.s); s.dev = os.ttyname(s.s); s.got = b''; s.cmds = []; s.bad = bad; s.data = False; s.end = False
        threading.Thread(target=s.loop, daemon=True).start()
    def say(s, t): os.write(s.m, b'\r\n' + t.encode() + b'\r\n')
    def loop(s):
        while not s.end:
            if not select.select([s.m], [], [], .05)[0]: continue
            try: s.got += os.read(s.m, 4096)
            except OSError: return
            while not s.data and b'\r' in s.got:
                c, s.got = s.got.split(b'\r', 1); c = c.decode('latin-1'); s.cmds.append(c)
                if c.startswith('ATA'): s.data = True; s.say(s.answer)
                elif c: s.say('ERROR' if c == s.bad else 'OK')
    def read(s, n, t=8):
        end = time.time() + t
        while len(s.got) < n and time.time() < end: time.sleep(.01)
        d, s.got = s.got[:n], s.got[n:]; return d
def wait(f, t=12):
    end = time.time() + t
    while time.time() < end:
        if f(): return True
        time.sleep(.02)
    return False
def recv(c, n, t=8):
    c.settimeout(t); d = b''
    try:
        while len(d) < n:
            x = c.recv(n - len(d))
            if not x: break
            d += x
    except OSError: pass
    return d
def until(c, what, t=6):
    c.settimeout(t); d = b''
    try:
        while what not in d:
            x = c.recv(500)
            if not x: break
            d += x
    except OSError: pass
    return d

# off
settings(); A.start(); A.stop(); check('off' in logs[-1], 'off at first: ' + logs[-1])
# a modem that says caller ID, speed, and rings twice
mo = Modem(); mo.answer = 'CONNECT 33600/ARQ/V34/LAPM/V42BIS'
settings(Enabled='Yes', Device=mo.dev, CallerID='Yes', Settle='100', RTSCTS='No')
A.start(); check(wait(lambda: any('ready on' in l for l in logs)), 'ready')
check(mo.cmds[:3] == ['AT&F', 'ATE0V1Q0S0=0&C1&D2', 'AT+VCID=1'], 'set up: %s' % mo.cmds)
mo.say('RING'); time.sleep(.2); mo.say('DATE = 1226'); mo.say('NMBR = 7705551212'); mo.say('NAME = DOE JANE'); time.sleep(.3); check('ATA' not in mo.cmds, 'not at the first ring'); mo.say('RING')
c, _ = srv.accept()
IAC = b'\xff'
h = recv(c, 6); check(h == IAC + b'\xfb\x20' + IAC + b'\xfb\x17', 'offers speed and location: %r' % h)
c.sendall(IAC + b'\xfd\x20' + IAC + b'\xfa\x20\x01' + IAC + b'\xf0' + IAC + b'\xfd\x17')
a = until(c, b'JANE' + IAC + b'\xf0'); check(a[:1] == IAC and IAC + b'\xfa\x20\x0033600,33600' + IAC + b'\xf0' in a and IAC + b'\xfa\x177705551212 DOE JANE' + IAC + b'\xf0' in a, 'speed and caller ID: %r' % a)
c.sendall(IAC + b'\xfb\x01' + IAC + b'\xfb\x03' + IAC + b'\xfb\x00' + IAC + b'\xfd\x00' + IAC + b'\xfd\x1f' + b'Welcome')
a = until(c, IAC + b'\xfc\x1f'); check(a == IAC + b'\xfd\x01' + IAC + b'\xfd\x03' + IAC + b'\xfd\x00' + IAC + b'\xfb\x00' + IAC + b'\xfc\x1f', 'answers options: %r' % a)
check(b'Welcome' == mo.read(7), 'text to the caller, no telnet codes')
raw = bytes(range(256)) * 200                                   # 50 KB each way, every byte value
threading.Thread(target=c.sendall, args=(raw.replace(IAC, IAC + IAC),), daemon=True).start()
check(mo.read(len(raw), 20) == raw, 'every byte to the caller')
def slow():
    for i in range(0, len(raw), 1000): os.write(mo.m, raw[i:i + 1000]); time.sleep(.005)
threading.Thread(target=slow, daemon=True).start()
want = raw.replace(IAC, IAC + IAC); check(recv(c, len(want), 20) == want, 'every byte to the BBS')
c.sendall(b'\r\nGoodbye'); c.close(); mo.cmds.clear()
check(wait(lambda: any('the BBS ended the call' in l for l in logs)) and b'Goodbye' in mo.got, 'the BBS hangs up, after its last text')
check(any('33600 bps from 7705551212 (DOE JANE)' in l for l in logs), 'the log: %s' % logs[-3:])
mo.got = b''; mo.data = False
check(wait(lambda: 'AT+VCID=1' in mo.cmds), 'set up again')
# the caller hangs up
mo.answer = 'CONNECT 2400'; time.sleep(.3); mo.say('RING'); mo.say('RING'); c, _ = srv.accept(); recv(c, 3); time.sleep(.3)
mo.data = False; mo.cmds.clear(); mo.say('NO CARRIER'); d = b''
c.settimeout(8)
try:
    while True:
        x = c.recv(100)
        if not x: break
except OSError: fails += 1
check(wait(lambda: any('the caller hung up' in l for l in logs)), 'the caller hangs up'); c.close()
check(wait(lambda: 'AT+VCID=1' in mo.cmds), 'and the next one can call')
t = time.time(); A.stop(); check(time.time() - t < 3, 'stops at once'); mo.end = True
# too slow, BBS down, a wrong command
mo = Modem(); mo.answer = 'CONNECT 300'; logs.clear()
settings(Enabled='Yes', Device=mo.dev, Settle='0', MinSpeed='1200', RTSCTS='No', Port='1')
A.start(); wait(lambda: any('ready' in l for l in logs)); mo.say('RING')
check(wait(lambda: any('slower than MinSpeed' in l for l in logs)), 'too slow'); mo.data = False; mo.cmds.clear(); wait(lambda: len(mo.cmds) > 2, 15); time.sleep(.3)
mo.answer = 'CONNECT 14400'; mo.say('RING'); check(wait(lambda: b'call again later' in mo.got), 'the BBS is down: %r' % mo.got[-80:]); A.stop(); mo.end = True
mo = Modem(bad='AT&F'); logs.clear(); settings(Enabled='Yes', Device=mo.dev, RTSCTS='No'); A.start()
check(wait(lambda: any("doesn't know the command AT&F" in l for l in logs)), 'a command the modem refuses'); A.stop(); mo.end = True
# a cable: the first key is the call; a second line that doesn't exist
mo = Modem(); mo.data = True; logs.clear(); settings(Enabled='Yes', Device=mo.dev, Type='Cable', Carrier='No', RTSCTS='No')
open(work + '/ADDONS/DIALUP/DIALUP.INI', 'a').write('\n[Line 2]\nDevice = /dev/nothere\n[Line 3]\nDevice =\n')
A.start(); check(wait(lambda: any('cable' in l for l in logs)) and wait(lambda: any(l.startswith('dial-up: line 2: can') for l in logs)), 'cable, and a port that is not there')
os.write(mo.m, b'\r'); c, _ = srv.accept(); recv(c, 3); c.sendall(b'Hi'); check(mo.read(2) == b'Hi', 'cable caller'); c.close(); wait(lambda: any('ended the call' in l for l in logs))
time.sleep(.8); os.write(mo.m, b'\r'); c, _ = srv.accept(); check(True, 'calls again'); A.stop(); A.unload()
sys.exit(1 if fails else 0)
