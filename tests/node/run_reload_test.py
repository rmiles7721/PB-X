#!/usr/bin/env python3
"""Settings saved in pbxcfg count at once: run_reload_test.py pbxd pbx pbxweb pbxftp pbxmail pbxtext smoke_import smoke_news theme-folder web-folder dialup-add-on scratch
A real pbxd with a caller who stays on while PBX.INI, CONFIG.PRO and LIMITS.PRO change (docs/SETTINGS.md)."""
import os, re, shutil, socket, struct, subprocess, sys, threading, time
A = [os.path.abspath(a) for a in sys.argv[1:]]
PROGRAMS, (TXT, SI, SN, TH, WEB, DIALUP, D) = A[:5], A[5:12]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'; BIN = D + '/bin'
os.makedirs(BIN); subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True)
for f in PROGRAMS: os.symlink(f, BIN + '/' + os.path.basename(f)) if os.path.basename(f) != 'pbxd' else shutil.copy(f, BIN)      # they are started from pbxd's own folder
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret1', '50', 'Mixer'], stdout=subprocess.DEVNULL)
os.makedirs(L, exist_ok=True); shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS', dirs_exist_ok=True); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES', dirs_exist_ok=True)
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 92 7 "" "" terminals=255\r\n')
for n in ('FILECFG.PRO', 'PROTOCOL.PRO'): open(B + '/' + n, 'wb').close()
shutil.copytree(WEB, B + '/WEB')
os.makedirs(B + '/ADDONS/DIALUP'); shutil.copy(DIALUP, B + '/ADDONS/')
def limits(minutes): open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 50, minutes, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
limits(60)
used = set()
def port():
    while True:
        s = socket.socket(); s.bind(('127.0.0.1', 0)); n = s.getsockname()[1]; s.close()
        if n not in used: used.add(n); return n
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what, flush=True); fails += not ok; return ok
def until(f, sec=20):
    end = time.time() + sec
    while not (r := f()) and time.time() < end: time.sleep(.1)
    return r
INI = B + '/DATA/PBX.INI'; base = open(INI).read() if os.path.exists(INI) else ''
S = {}
def save(**k):                                          # as pbxcfg: the whole file again; None takes a section out
    for n, v in k.items():
        if v is None: S.pop(n, None)
        else: S.setdefault(n, {}).update(v)
    t = base + ''.join('\n[%s]\n%s' % (n, ''.join('%s = %s\n' % x for x in v.items())) for n, v in S.items())
    open(INI, 'w').write(t + '; (end of file)\n')                       # its mark: the file is whole
def logs():
    t = open(D + '/pbxd.out', 'rb').read()
    for r, _, fs in os.walk(B):
        for f in fs:
            if '.LOG' in f.upper(): t += open(os.path.join(r, f), 'rb').read()
    return t
def answers(p, hello=None):
    try:
        with socket.create_connection(('127.0.0.1', p), 2) as s:
            if hello is None: return True
            s.settimeout(3); return hello in s.recv(400)
    except OSError: return False
def page(p, path='/'):
    try:
        with socket.create_connection(('127.0.0.1', p), 2) as s:
            s.settimeout(10); s.sendall(('GET %s HTTP/1.0\r\nHost: localhost\r\n\r\n' % path).encode()); r = b''
            while x := s.recv(65536): r += x
            return r
    except OSError: return b''
class Broker:                                           # an MQTT broker that says yes to everything
    def __init__(s): s.l = socket.create_server(('127.0.0.1', 0)); s.port = s.l.getsockname()[1]; s.calls = 0; s.open = 0; threading.Thread(target=s.serve, daemon=True).start()
    def serve(s):
        while True:
            try: c, _ = s.l.accept()
            except OSError: return
            s.calls += 1; s.open += 1; threading.Thread(target=s.one, args=(c,), daemon=True).start()
    def one(s, c):
        try:
            c.recv(4096); c.sendall(b'\x20\x02\0\0')
            while c.recv(65536): pass
        except OSError: pass
        s.open -= 1
class Caller:
    def __init__(s, p):
        s.got = b''; s.s = socket.create_connection(('127.0.0.1', p), 5); s.s.settimeout(.2); s.s.sendall(b'\xff\xfb\x1f\xff\xfa\x1f\0\x50\0\x18\xff\xf0')          # NAWS: 80x24
        s.until(b'last name'); s.s.sendall(b'Mia Mixed\r'); s.until(b'our password'); s.s.sendall(b'secret1\r'); assert check(s.until(b'PICK-ONE:', True), 'the caller is in the menu')
    def until(s, t, enter=False):
        n, end = 0, time.time() + 15
        while t not in s.got and time.time() < end:
            try: x = s.s.recv(65536)
            except socket.timeout:
                n += 1
                if enter and n % 5 == 0: s.s.sendall(b'\r')
                continue
            except OSError: break
            if not x: break
            s.got += x
            if b'\x1b[6n' in x: s.s.sendall(b'\x1b[24;80R')
        ok = t in s.got
        if not ok: print('no %r in %r' % (t, s.got[-600:]))
        s.got = s.got.split(t, 1)[-1]; return ok
    def on(s, what): s.got = b''; s.s.sendall(b'\r'); check(s.until(b'PICK-ONE:'), 'the caller is still on: ' + what)
def children():
    r = {}
    for d in os.listdir('/proc'):
        if d.isdigit():
            try: t = open('/proc/%s/stat' % d).read()
            except OSError: continue
            x = t.rsplit(')', 1)[1].split()
            if int(x[1]) == p.pid: r.setdefault(t.split('(', 1)[1].rsplit(')', 1)[0], []).append(x[0])
    return r
T1, T2, P40, WEBP, WEB2, F1, F2, M1, M2 = [port() for _ in range(9)]
save(Telnet=dict(Enabled='Yes', Port=T1), Nodes=dict(Count=2), Network=dict(Lookup='No'))
log = open(D + '/pbxd.out', 'wb')
p = subprocess.Popen([BIN + '/pbxd', '-D' + B, '-q'], cwd=B, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
try:
    assert check(until(lambda: answers(T1)), 'pbxd is up')
    quiet = lambda n: time.sleep(1) or until(lambda: len(children().get('pbx', [])) == n)      # those who only looked have left
    quiet(0); c = Caller(T1)
    # ports
    save(Telnet=dict(Port=T2)); check(until(lambda: answers(T2)), 'telnet: the new port answers'); check(not answers(T1), '... the old one no longer'); c.on('another telnet port')
    x = socket.socket(); x.bind(('0.0.0.0', P40)); x.listen(1)
    save(PETSCII=dict(Enabled40='Yes', Port40=P40)); check(until(lambda: b"can't use port %d" % P40 in logs()), 'a port that is in use: the log says so'); busy = time.time()
    # nodes
    save(Nodes=dict(Count=4)); quiet(1); time.sleep(3); extra = []
    for i in range(3): e = socket.create_connection(('127.0.0.1', T2), 5); e.settimeout(10); extra.append(e)
    check(until(lambda: len(children().get('pbx', [])) == 4), 'four nodes instead of two')
    for e in extra: e.close()
    check(quiet(1), '... and they hang up')
    save(Nodes=dict(First=5, Count=1)); time.sleep(3); c.on('his node is no longer in the settings')
    # the web server
    save(Web=dict(Enabled='Yes', Port=WEBP, TLSPort=0, LoginNeedsTLS='No', Title='First Title')); check(until(lambda: b'First Title' in page(WEBP)), 'web: switched on')
    one = children().get('pbxweb'); save(Web=dict(Title='Second Title')); check(until(lambda: b'Second Title' in page(WEBP)), 'web: another title')
    save(Web=dict(Port=WEB2, Watch='Yes')); check(until(lambda: b'Second Title' in page(WEB2)) and not answers(WEBP), 'web: another port'); check(until(lambda: b' 200 ' in page(WEB2, '/watch').split(b'\r\n')[0]), 'web: the watch page switched on')
    save(Web=dict(Enabled='No')); check(until(lambda: not answers(WEB2) and 'pbxweb' not in children()), 'web: switched off')
    # FTP
    save(FTP=dict(Enabled='Yes', Port=F1)); check(until(lambda: answers(F1, b'220')), 'ftp: switched on')
    f = socket.create_connection(('127.0.0.1', F1), 5); f.settimeout(5); f.recv(400)
    save(FTP=dict(Port=F2)); check(until(lambda: answers(F2, b'220')) and not answers(F1), 'ftp: another port'); f.sendall(b'NOOP\r\n'); check(len(f.recv(400)) > 4, '... and a call on the old one goes on'); f.close()
    save(FTP=dict(Enabled='No')); check(until(lambda: not answers(F2) and 'pbxftp' not in children()), 'ftp: switched off')
    # programs that run along, the mail server
    save(Services=dict(Run='exec sleep 987')); check(until(lambda: 'sleep' in children()), 'a program in [Services] starts')
    save(Services=dict(Run='"%s/pbxmail" -D"%s" server' % (BIN, B)), Email=dict(Domain='test.bbs', MailArea=1, SmtpPort=M1)); check(until(lambda: answers(M1, b'220')), 'the mail server instead'); check(until(lambda: 'sleep' not in children()), '... and the first one is gone')
    save(Email=dict(SmtpPort=M2, Domain='other.bbs')); check(until(lambda: answers(M2, b'other.bbs')) and not answers(M1), 'mail: another port and domain')
    save(Email=dict(Domain='')); check(until(lambda: b"new settings can't be used" in logs()) and answers(M2, b'other.bbs'), 'mail: settings that make no sense: the ones from before stay')
    save(Services=None, Email=dict(Domain='other.bbs')); check(until(lambda: not answers(M2)), 'mail: stopped')
    # MQTT
    b1, b2 = Broker(), Broker()
    save(MQTT=dict(Enabled='Yes', Broker='127.0.0.1', Port=b1.port)); check(until(lambda: b1.calls == 1), 'mqtt: switched on')
    save(MQTT=dict(Port=b2.port)); check(until(lambda: b2.calls == 1 and b1.open == 0), 'mqtt: another broker'); save(MQTT=dict(Enabled='No')); check(until(lambda: b2.open == 0), 'mqtt: switched off')
    # MRC: the port callers' chat uses
    hub, loc = Broker(), port(); save(MRC=dict(Enabled='Yes', BBSName='Test Board', Host='127.0.0.1', TLS='No', Port=hub.port, LocalPort=loc)); check(until(lambda: hub.calls > 0 and answers(loc)), 'mrc: switched on')
    save(MRC=dict(Enabled='No')); check(until(lambda: not answers(loc)), 'mrc: switched off')
    # the schedule
    save(Schedule={'Every': '30 echo hello'}); check(until(lambda: b'every 30 minutes: echo hello' in logs()), 'a program in the schedule')
    # CONFIG.PRO and LIMITS.PRO, for the caller who is on
    r = open(B + '/CONFIG.PRO', 'rb').read(); assert b'Test BBS' in r; open(B + '/CONFIG.PRO', 'wb').write(r.replace(b'Test BBS', b'Best BBS')); time.sleep(4); c.on('CONFIG.PRO'); check(until(lambda: b'New settings (CONFIG.PRO)' in logs()), "CONFIG.PRO: the caller's node has it")
    open(B + '/CONFIG.PRO', 'wb').write(b'half'); time.sleep(4); c.on('half a CONFIG.PRO'); open(B + '/CONFIG.PRO', 'wb').write(r); time.sleep(3)
    limits(200); time.sleep(4); c.on('LIMITS.PRO'); left = lambda: [int(x) for x in re.findall(rb'New limits \(LIMITS.PRO\): (-?\d+)', logs())]
    check(until(lambda: left() and 190 <= left()[-1] <= 200), 'LIMITS.PRO: more time at once (%s)' % left())
    n = len(left()); limits(1); time.sleep(4); c.on('less time than he has used'); check(until(lambda: len(left()) > n and 4 <= left()[-1] <= 5), '... and never less than five minutes (%s)' % left())
    x.close(); check(until(lambda: answers(P40), 40), 'the port that was in use: taken as soon as it is free')
    # an add-on, and its own settings file; this one waits while a caller from this computer may be on its modem
    dial = lambda on: open(B + '/ADDONS/DIALUP/DIALUP.INI', 'w').write('[Dialup]\nEnabled = %s\n' % on); dial('No')
    n = logs().count(b'off (Enabled'); save(Addons=dict(Load='DIALUP')); time.sleep(3); c.on('an add-on'); c.s.close()
    check(until(lambda: logs().count(b'off (Enabled') > n), 'an add-on is loaded and started'); time.sleep(3); dial('Yes'); check(until(lambda: b'no Device in DIALUP.INI' in logs()), '... started again with its new settings file')
    save(Addons=None); time.sleep(4); check(b'DIALUP stopped' in logs(), '... and stopped')
    check(p.poll() is None and 'Z' not in sum(children().values(), []), 'pbxd still runs, and nothing dead is left over %s' % children())
    t = logs(); check(b'cut off' not in t and b'MQTT: switched off' in t, 'a whole file is never taken for half of one'); check(b'PBX.INI is new: [Telnet]' in t and b'other.bbs' not in b''.join(x for x in t.splitlines() if b'PBX.INI is new' in x), 'the log names the sections, not what is in them')
finally:
    p.terminate()
    try: p.wait(15)
    except subprocess.TimeoutExpired: p.kill()
print('%d failures' % fails); sys.exit(fails != 0)
