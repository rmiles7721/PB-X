#!/usr/bin/env python3
"""Settings that can't work, half a PBX.INI, ports of other programs; certificate, SSH, WebSocket, binkp, maintenance:
run_reload_safe_test.py pbxd pbxftp pbxmail smoke_import smoke_news two_stacks.so scratch
What answers keeps answering (docs/SETTINGS.md).  A real pbxd."""
import os, re, shutil, socket, ssl, subprocess, sys, time
A = [os.path.abspath(a) for a in sys.argv[1:]]
PROGRAMS, (SI, SN, TWO, D) = A[:3], A[3:7]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; BIN = D + '/bin'
os.makedirs(BIN); subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True)
for f in PROGRAMS: shutil.copy(f, BIN)
def script(name, text): open(BIN + '/' + name, 'w').write('#!/bin/sh\n' + text); os.chmod(BIN + '/' + name, 0o755)
script('pbxmaint', 'echo "$@" >> "%s/maint.txt"\n' % D); script('pbxbink', 'exit 0\n')
for n in ('FILECFG.PRO', 'PROTOCOL.PRO'): open(B + '/' + n, 'wb').close()
used = set()
def port():
    while True:
        s = socket.socket(); s.bind(('127.0.0.1', 0)); n = s.getsockname()[1]; s.close()
        if n in used or n + 1 in used or n > 65000: continue
        try: taken(n, True).close()
        except OSError: continue
        used.update((n, n + 1)); return n                 # IPv6 is the port after it (two_stacks.c)
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what, flush=True); fails += not ok; return ok
def until(f, sec=20):
    end = time.time() + sec
    while not (r := f()) and time.time() < end: time.sleep(.1)
    return r
INI, END = B + '/DATA/PBX.INI', '; (end of file)\n'; base = open(INI).read() if os.path.exists(INI) else ''
S = {}
def text(): return base + ''.join('\n[%s]\n%s' % (n, ''.join('%s = %s\n' % x for x in v.items())) for n, v in S.items())
def save(**k):
    for n, v in k.items(): S.setdefault(n, {}).update(v)
    open(INI, 'w').write(text() + END)
def logs():
    t = open(D + '/pbxd.out', 'rb').read()
    for r, _, fs in os.walk(B):
        for f in fs:
            if '.LOG' in f.upper(): t += open(os.path.join(r, f), 'rb').read()
    return t.decode('latin-1')
def said(t, sec=20): return until(lambda: re.search(t, logs()), sec)
def talk(p, send=None, host='127.0.0.1', tls=False):
    """what it says first, b'' when it only answers, None when it doesn't"""
    if host == '::1': host, p = '127.0.0.1', p + 1
    try:
        with socket.create_connection((host, p), 2) as s:
            s.settimeout(4)
            if tls:
                c = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT); c.check_hostname = False; c.verify_mode = ssl.CERT_NONE
                s = c.wrap_socket(s); cert = s.getpeercert(True)
                if send is None: s.close(); return cert
            if send is None: return b''
            if send: s.sendall(send)
            try: return s.recv(400)
            except socket.timeout: return b''
    except OSError: return None
def taken(p, v6=False):                                  # another program has the port
    s = socket.socket(); s.bind(('0.0.0.0', p + v6)); s.listen(5); return s
def cert(name):
    subprocess.check_call(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '90', '-subj', '/CN=' + name, '-keyout', D + '/%s.key' % name, '-out', D + '/%s.pem' % name], stderr=subprocess.DEVNULL)
    return dict(CertFile=D + '/%s.pem' % name, KeyFile=D + '/%s.key' % name)
def der(name): return ssl.PEM_cert_to_DER_cert(open(D + '/%s.pem' % name).read())
T, P40, F, M = [port() for _ in range(4)]
save(Telnet=dict(Enabled='Yes', Port=T), Nodes=dict(Count=2), Network=dict(Lookup='No'), FTP=dict(Enabled='Yes', Port=F), Services=dict(Run='"%s/pbxmail" -D"%s" server' % (BIN, B)), Email=dict(Domain='test.bbs', MailArea=1, SmtpPort=M), PETSCII=dict(Enabled40='Yes', Port40=P40))
log = open(D + '/pbxd.out', 'wb')
p = subprocess.Popen([BIN + '/pbxd', '-D' + B, '-q'], cwd=B, stdin=subprocess.DEVNULL, stdout=log, stderr=log, env=dict(os.environ, PATH=BIN + ':' + os.environ['PATH'], LD_PRELOAD=TWO))
ok = lambda q, v6=False: talk(q, host='::1' if v6 else '127.0.0.1') is not None
everything = lambda: all(ok(q) for q in (T, P40, F, M))
try:
    assert check(until(everything), 'pbxd, FTP and mail are up')
    # the maintenance at the next minute but one, looked at last
    at = time.localtime(time.time() + 75); hm = '%02d:%02d' % at[3:5]
    save(Maintenance=dict(Nightly='Yes', Time=hm, Weekly='Yes', WeeklyDay=time.strftime('%A', at), WeeklyTime=hm))
    check(said('nightly at %s' % hm) and said('every %s at %s' % (time.strftime('%A', at), hm)), 'maintenance: the new times are in the log')
    # numbers that are no ports
    save(Telnet=dict(Port=99999), PETSCII=dict(Port40=-5), FTP=dict(Port=70000), Email=dict(SmtpPort=99999))
    check(said(r'telnet: 99999 is not a port \(1 to 65535\), it stays on port %d' % T) and said(r'petscii40: -5 is not a port') and said(r'70000 is not a port') and said(r"99999 is not a port \(1 to 65535, 0 = off\)"), 'ports out of range: the log says so')
    time.sleep(2); check(everything(), '... and the old ones still answer')
    save(Telnet=dict(Port=T), PETSCII=dict(Port40=P40), FTP=dict(Port=F), Email=dict(SmtpPort=M)); time.sleep(3)
    # half a file
    whole = text() + END; cut = whole.index('[FTP]'); open(INI, 'w').write(whole[:cut + 9])
    check(said(r'PBX.INI looks cut off \(missing:.*\[PETSCII\]'), 'half a PBX.INI: the log says so'); time.sleep(8); check(everything(), '... and it switches nothing off')
    T2 = port(); S['Telnet']['Port'] = T2; whole = text(); open(INI, 'w').write(whole + END); check(until(lambda: ok(T2)) and ok(F) and ok(P40), 'the whole one counts at once')
    S['PETSCII']['Port40'] = 12345; whole = text(); open(INI, 'w').write(whole[:-3]); check(said('no end of the last line') and ok(P40) and not ok(12), 'a number cut in two is not used')
    S['PETSCII']['Port40'] = P40; gone = S.pop('PETSCII'); open(INI, 'w').write(text()); time.sleep(10); check(ok(P40), 'a section taken out in a text editor: not at once'); check(until(lambda: not ok(P40), 40), '... but after half a minute')
    S['PETSCII'] = gone; save(); check(until(lambda: ok(P40)), '... and back at once'); T = T2
    # ports of other programs
    N, N80, NF, NM = [port() for _ in range(4)]; x = [taken(q) for q in (N, N80, NF, NM)]
    save(Telnet=dict(Port=N), PETSCII=dict(Enabled80='Yes', Port80=N80), FTP=dict(Port=NF), Email=dict(SmtpPort=NM))
    check(said("telnet: can't use port %d" % N), "a port another program has for IPv4 only: can't be used"); check(ok(T) and not re.search('telnet: now on port %d' % N, logs()), '... telnet stays where it was')
    check(said('petscii80: port %d is in use by another program for IPv4: only IPv6 calls' % N80) and ok(N80, True), 'a port that is opened for the first time answers on IPv6 meanwhile, and the log says it')
    check(until(lambda: ok(F)) and not re.search('now on port %d' % NF, logs()), 'ftp stays where it was, too')
    check(said('port %d is in use by another program for some' % NM), 'mail: the log says so')
    for s in x: s.close()
    check(until(lambda: ok(N) and ok(N, True) and not ok(T), 45), 'free again: telnet moves'); check(until(lambda: ok(N80) and ok(NF) and ok(NM), 45), '... and the others answer on IPv4')
    T, F, M = N, NF, NM
    N = port(); x = [taken(N), taken(N, True)]; save(Telnet=dict(Port=N)); check(said("telnet: can't use port %d" % N) and ok(T), 'a port that is taken on both: the old one stays')
    for s in x: s.close()
    check(until(lambda: ok(N) and not ok(T), 45), '... until it is free')
    # the certificate, TLS, WebSocket, SSH
    TT, TT2, WS, WSS, SSH, SSH2, BK, BK2 = [port() for _ in range(8)]
    save(TelnetTLS=dict(Enabled='Yes', Port=TT)); check(said('TLS: no certificate') and not ok(TT), 'telnet over TLS without a certificate: the log says so')
    save(Certificate=cert('one')); check(until(lambda: talk(TT, tls=True) == der('one')), 'a certificate: telnet over TLS answers with it')
    save(Certificate=cert('two')); check(until(lambda: talk(TT, tls=True) == der('two')), 'another certificate')
    save(TelnetTLS=dict(Port=TT2)); check(until(lambda: talk(TT2, tls=True) == der('two')) and not ok(TT), 'telnet over TLS: another port')
    hello = b'GET / HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n'
    save(WebSocket=dict(Enabled='Yes', Port=WS, TLSPort=WSS)); check(until(lambda: b' 101 ' in (talk(WS, hello) or b'')) and until(lambda: b' 101 ' in (talk(WSS, hello, tls=True) or b'')), 'WebSocket, with and without TLS')
    save(WebSocket=dict(Enabled='No')); check(until(lambda: not ok(WS) and not ok(WSS)), 'WebSocket: switched off')
    save(SSH=dict(Enabled='Yes', Port=SSH)); check(until(lambda: (talk(SSH, b'') or b'').startswith(b'SSH-2.0'), 40), 'SSH: switched on')
    save(SSH=dict(Port=SSH2)); check(until(lambda: (talk(SSH2, b'') or b'').startswith(b'SSH-2.0')) and not ok(SSH), 'SSH: another port'); save(SSH=dict(Enabled='No')); check(until(lambda: not ok(SSH2)), 'SSH: switched off')
    # binkp, FTN.INI
    FTN = B + ('/DATA' if os.path.exists(B + '/DATA/FTN.INI') or not os.path.exists(B + '/FTN.INI') else '') + '/FTN.INI'
    def ftn(t): open(FTN, 'w').write('[FTN]\nSysopName = Joe\n[Mailer]\n' + t + END)
    ftn('AnswerCalls = No\n'); time.sleep(3)
    ftn('AnswerCalls = Yes\nPort = %d\nAfterReceive =\n' % BK); check(until(lambda: ok(BK)), 'binkp: switched on'); ftn('AnswerCalls = Yes\nPort = %d %d\nAfterReceive =\n' % (BK2, BK)); check(until(lambda: ok(BK2) and ok(BK)), 'binkp: two ports')
    ftn('AnswerCalls = Yes\nPort = 99999\nAfterReceive =\n'); check(said('binkp: 99999 is not a port') and ok(BK2), 'binkp: a port out of range: the old ones stay'); ftn('AnswerCalls = No\n'); check(until(lambda: not ok(BK) and not ok(BK2)), 'binkp: switched off')
    # nothing about MQTT where there is none
    save(Nodes=dict(Count=3)); said(r'PBX.INI is new: \[Nodes\]'); time.sleep(3); check('MQTT: switched off' not in logs(), 'another number of nodes: no word about MQTT, which was never on')
    check(until(lambda: os.path.exists(D + '/maint.txt') and sorted(open(D + '/maint.txt').read().split()) == ['users', 'weekly'], 90), 'maintenance: both ran once, at the new time')
    check(p.poll() is None, 'pbxd still runs')
finally:
    p.terminate()
    try: p.wait(15)
    except subprocess.TimeoutExpired: p.kill()
print('%d failures' % fails); sys.exit(fails != 0)
