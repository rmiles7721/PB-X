#!/usr/bin/env python3
"""Multi Relay Chat against a pretend hub: run_mrc_test.py pbxd pbxtext smoke_import smoke_news theme-folder scratch [refused|chat]
A real pbxd and two callers over telnet, one of them without a handle.  Nothing here goes to a real hub; everybody is made up."""
import os, re, shutil, socket, struct, subprocess, sys, threading, time
PBXD, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]; PART = sys.argv[7] if len(sys.argv) > 7 else ''
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D); subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True)
for a in (('Mia Mixed', 'secret1', '50', 'Mixer', 'ansi'), ('Lou Longpass', 'secret2', '50', '', 'ansi')): subprocess.check_call([SN, 'adduser', B, *a], stdout=subprocess.DEVNULL)
os.makedirs(L, exist_ok=True); shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS', dirs_exist_ok=True); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES', dirs_exist_ok=True)
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 92 7 "" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 50, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
for n in ('FILECFG.PRO', 'PROTOCOL.PRO'): open(B + '/' + n, 'wb').close()
def port():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); n = s.getsockname()[1]; s.close(); return n
TEL, LOCAL = port(), port()
class Hub:
    """mode: 'old' = refuses every version, 'short' = drops everybody after a moment, 'ok' = what the real one does"""
    def __init__(s, mode):
        s.mode, s.at, s.got, s.conn, s.early, s.hello = mode, [], [], None, 0, 0
        s.l = socket.socket(); s.l.bind(('127.0.0.1', 0)); s.l.listen(5); s.port = s.l.getsockname()[1]
        threading.Thread(target=s.run, daemon=True).start()
    def run(s):
        while True:
            try: c, _ = s.l.accept()
            except OSError: return
            s.at.append(time.time()); s.conn = c; f = c.makefile('rb'); hello = f.readline().decode('cp437').rstrip('\n'); s.got.append(hello)
            ver = tuple(int(x) for x in re.findall(r'\d+', hello.rsplit('/', 1)[-1]))
            if s.mode == 'old' or ver < (1, 2, 9): c.sendall(b'SERVER~~~CLIENT~~~OLDVERSION:9.9.9~\n'); time.sleep(.5); c.shutdown(2); c.close(); continue
            if s.mode == 'short': time.sleep(.3); c.shutdown(2); c.close(); continue
            if s.mode != 'mute': time.sleep(.5); s.early = len(s.got); c.sendall(b'SERVER~~~CLIENT~~~HELLO~\n')
            s.hello = time.time()
            for l in f:
                l = l.decode('cp437').rstrip('\n'); s.got.append(l); p = l.split('~')
                if len(p) < 7: continue
                if p[3] == 'SERVER' and p[6] == 'USERLIST': c.sendall(('SERVER~~~%s~~%s~USERLIST:Far,Near~\n' % (p[0], p[2])).encode())
                if p[6] == 'STATS': c.sendall(b'SERVER~~~CLIENT~~~STATS:5 6 7 2~\n')
                elif p[3] != 'SERVER': c.sendall((l + '\n').encode('cp437'))             # everybody gets it, the sender too
    def say(s, t): s.conn.sendall(t.encode('cp437') + b'\n')
    def close(s):
        s.l.close()
        if s.conn: s.conn.close()
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok; return ok
def until(f, sec=15):
    end = time.time() + sec
    while not f() and time.time() < end: time.sleep(.1)
    return f()
base = open(B + '/DATA/PBX.INI').read() if os.path.exists(B + '/DATA/PBX.INI') else ''
class Board:
    def __init__(s, hub):
        open(B + '/DATA/PBX.INI', 'w').write(base + '\n[Services]\nTelnet = 127.0.0.1\n[Telnet]\nEnabled = Yes\nPort = %d\n[MRC]\nEnabled = Yes\nBBSName = Test Board\nHost = 127.0.0.1\nTLS = No\nPort = %d\nLocalPort = %d\nTheme = none\nInfoSysop = Sam\n[Debug]\nLog = MRCDEBUG.LOG\n' % (TEL, hub.port, LOCAL))
        s.log = open(D + '/pbxd.out', 'wb'); s.p = subprocess.Popen([PBXD, '-D' + B, '-p%d' % TEL, '-n2', '-q'], cwd=B, stdin=subprocess.DEVNULL, stdout=s.log, stderr=s.log)
    def text(s):
        t = open(D + '/pbxd.out', 'rb').read()
        for r, _, fs in os.walk(B):
            for f in fs:
                if '.LOG' in f.upper(): t += open(os.path.join(r, f), 'rb').read()
        return t
    def stop(s):
        s.p.terminate()
        try: s.p.wait(10)
        except subprocess.TimeoutExpired: s.p.kill()
class Caller:
    def __init__(s, name, pw, size=b'24;80'):
        s.size, s.all = size, b''
        s.s = socket.create_connection(('127.0.0.1', TEL), 5); s.s.settimeout(.2); s.got = b''
        r, w = (int(x) for x in size.split(b';')); s.s.sendall(b'\xff\xfb\x1f\xff\xfa\x1f' + struct.pack('>HH', w, r) + b'\xff\xf0')          # NAWS: how big the screen is
        s.until(b'last name'); s.s.sendall(name + b'\r'); s.until(b'our password'); s.s.sendall(pw + b'\r'); check(s.until(b'PICK-ONE:', True), name.decode() + ' logged in')
    def until(s, t, enter=False):
        n, end = 0, time.time() + 15
        while t not in s.got and time.time() < end:
            try: x = s.s.recv(65536); n = 0
            except socket.timeout:
                n += 1
                if enter and n % 5 == 0: s.s.sendall(b'\r')
                continue
            if not x: break
            s.got += x; s.all += x
            if b'\x1b[6n' in x: s.s.sendall(b'\x1b[' + s.size + b'R')
        ok = t in s.got
        if not ok: print('no %r in %r' % (t, s.got[-500:]))
        s.got = s.got.split(t, 1)[-1]; return ok
    def key(s, k): s.s.sendall(k + b'\r')
def local():
    try: socket.create_connection(('127.0.0.1', LOCAL), 2).close(); return True
    except OSError: return False
b = None
try:
    if PART != 'chat':
        # too old: one call, then nothing more
        hub = Hub('old'); b = Board(hub)
        check(until(lambda: b'STOPPED' in b.text()), 'too old: the log says so'); check(b'9.9.9' in b.text(), 'too old: and which version the hub wants')
        time.sleep(8); check(len(hub.at) == 1, 'too old: no second try'); check(not local(), 'too old: the chat is closed to callers')
        b.stop(); hub.close()
        # dropped at once: longer and longer waits
        hub = Hub('short'); b = Board(hub)
        until(lambda: len(hub.at) >= 3, 30); gaps = [y - x for x, y in zip(hub.at, hub.at[1:])]
        check(len(gaps) == 2 and 4 <= gaps[0] <= 8 and 9 <= gaps[1] <= 13, 'dropped early: waits of 5, then 10 seconds (%s)' % ', '.join('%.1f' % g for g in gaps))
        b.stop(); hub.close()
        # no HELLO: PB-X says who it is anyway
        hub = Hub('mute'); b = Board(hub)
        check(until(lambda: any('IMALIVE' in x for x in hub.got), 20) and 9 <= time.time() - hub.hello <= 13, 'no HELLO: announced after 10 seconds'); b.stop(); hub.close()
    if PART == 'refused': print('%d failures' % fails); sys.exit(fails != 0)
    # a normal evening
    hub = Hub('ok'); b = Board(hub)
    check(until(lambda: hub.got), 'connected'); check(re.fullmatch(r'Test_Board~PB-X/[^/~]+/1\.3\.\d+', hub.got[0]) is not None, 'handshake: our board name and the protocol version: ' + hub.got[0])
    check(until(lambda: any('IMALIVE:Test_Board' in x for x in hub.got) and any('CAPABILITIES:' in x for x in hub.got) and any('INFOSYS:Sam' in x for x in hub.got)), 'what a client says first')
    check(hub.early == 1 and any('GOODBYE' in x for x in hub.got), 'nothing before HELLO but the handshake')
    n = len(hub.got); hub.say('SERVER~~~CLIENT~Test_Board~~PING~'); check(until(lambda: any('IMALIVE' in x for x in hub.got[n:])), 'PING is answered')
    mia, lou = Caller(b'Mia Mixed', b'secret1'), Caller(b'Lou Longpass', b'secret2', b'36;132')
    for c in (mia, lou): c.key(b'1'); assert check(c.until(b'Welcome to Multi Relay Chat'), 'in the chat')
    check(until(lambda: any(x.startswith('Mixer~Test_Board~') and 'IAMHERE' in x for x in hub.got)), 'the hub knows Mixer')
    check(until(lambda: any(re.match(r'Caller_\d+~Test_Board~', x) for x in hub.got)), 'without a handle: Caller_<node>')
    mia.key(b'Hello from the test'); check(lou.until(b'Hello from the test'), 'one caller reads the other')
    hub.say('Far~Away_BBS~lobby~~~lobby~|08<|11Far|08> |07Hi from far away~'); check(mia.until(b'Hi from far away'), 'and another board')
    check(any(x.startswith('Mixer~') and 'BBSMETA: SecLevel(50) SysOp(Sam)' in x for x in hub.got) and any(x.startswith('Mixer~') and x.split('~')[6] == 'USERLIST' for x in hub.got), 'BBSMETA and USERLIST, as Mystic sends')
    mia.key(b'Gr\x81\xe1e'); check(until(lambda: any('Gruse~' in x for x in hub.got)), 'letters with accents go out as plain ASCII')
    mia.key(b'/ctcp Far version'); check(until(lambda: any(x.startswith('Mixer~Test_Board~ctcp_echo_channel~Far~~ctcp_echo_channel~[CTCP] Mixer Far VERSION') for x in hub.got)), 'CTCP goes from and to the CTCP room')
    hub.say('Far~Away_BBS~ctcp_echo_channel~Mixer~~ctcp_echo_channel~[CTCP] Far Mixer VERSION~'); check(until(lambda: any('[CTCP-REPLY] Mixer VERSION PB-X' in x for x in hub.got)), 'a CTCP question is answered')
    mia.s.sendall(b'/identify hunter2'); time.sleep(1); mia.key(b''); check(until(lambda: any('SERVER~~lobby~IDENTIFY hunter2' in x for x in hub.got)), 'a password command goes to the hub'); check(mia.until(b'/identify *******'), '... and shows as stars')
    hub.say('Far~Away_BBS~lobby~~~lobby~|08<|11Far|08> |07Where is Mixer?~'); check(mia.until(b'Where is'), 'a mention'); mia.key(b'/mentions'); check(mia.until(b'mentioned') and mia.until(b'Where is'), '/mentions lists it')
    mia.key(b'/mentions'); check(mia.until(b'Nobody has mentioned'), '... once')
    check(b'Names' in lou.all and b'Near' in lou.all and b'Near' not in mia.all, 'names beside the chat at 132 columns, not at 80')
    for no in ('Cannot join lobby, please IDENTIFY to use this handle', '* (Notice) Invalid trust for this connection'):
        hub.say('SERVER~~~Mixer~~~' + no + '~'); mia.until(no[-12:].encode()); n = len(hub.got); hub.say('SERVER~~~Mixer~~~* (Notice) Successfully identified, welcome back |10Mixer|07~')
        check(until(lambda: any(x.startswith('Mixer~') and 'NEWROOM::lobby' in x for x in hub.got[n:])), 'after /identify the join goes again (%s)' % no[:14])
    hub.say('SERVER~~~Mixer~~lobby~ROOMTOPIC:lobby:Tonight: old modems~'); check(mia.until(b'old modems'), '... and the topic that comes then is shown')
    # what follows a password command, however it is typed: stars, and in no log
    for i, w in enumerate(('/register', '/roompass', '/update  password', '/roomconfig password', '/quote identify', ' /identify', '/IDENTIFY')):
        p = 'hunter3%d' % i; mia.s.sendall(('%s %s' % (w, p)).encode()); time.sleep(.6); mia.key(b''); check(until(lambda: any(p in x for x in hub.got)), w.strip() + ' reaches the hub')
    mia.key(b'/idnetify hunter4'); until(lambda: any('hunter4' in x for x in hub.got)); mia.key(b'/dlchatlog'); check(mia.until(b'rotocol'), '/dlchatlog asks for a protocol')
    f = B + '/NODE1/MRCCHAT.TXT'; t = open(f, 'rb').read() if os.path.exists(f) else b''
    check(b'  <Far> Hi from far away\r\n' in t and b'|' not in t and b'hunter' not in t, 'the chat log: what was said, without colours and passwords')
    mia.s.sendall(b'-'); check(mia.until(b'here  Lag') and until(lambda: not os.path.exists(f)), '... then back in the chat, and the file is gone')
    check(b'hunter3' not in mia.all + mia.got, 'no password on the screen')
    mia.key(b'/join #MyRoom'); check(until(lambda: any('NEWROOM:lobby:MyRoom~' in x for x in hub.got)), 'a room keeps its capitals'); mia.key(b'/join Lobby'); check(until(lambda: any('NEWROOM:MyRoom:lobby~' in x for x in hub.got)), '... but the lobby is lobby')
    hub.say('SERVER~~~Mixer~~~USERNICK:Mixer2~'); check(mia.until(b'Mixer2'), 'the hub gives a new name'); mia.key(b'After the new name'); check(until(lambda: any(x.startswith('Mixer2~') and 'After the new name' in x for x in hub.got)), '... and the caller can still talk')
    n = len(hub.got); check(until(lambda: sum(x.startswith('Mixer2~') and x.split('~')[6] == 'IAMHERE:ACTIVE' for x in hub.got[n:]) > 0, 75), 'IAMHERE again within a minute, so the hub keeps the caller')
    # [MRC] saved in pbxcfg while two callers chat: pbxd calls the hub again, and both are still in the chat
    ini = open(B + '/DATA/PBX.INI').read(); n, calls = len(hub.got), len(hub.at); open(B + '/DATA/PBX.INI', 'w').write(ini.replace('InfoSysop = Sam', 'InfoSysop = Samantha'))
    check(until(lambda: len(hub.at) == calls + 1 and any('INFOSYS:Samantha' in x for x in hub.got[n:]), 40), 'new [MRC] settings: a new call to the hub with them')
    check(until(lambda: any(re.match(r'Mixer2?~', x) and 'IAMHERE' in x for x in hub.got[n:]), 20), '... the callers are back at the hub by themselves')
    mia.key(b'Still here after that'); check(lou.until(b'Still here after that'), '... and still read each other')
    lou.key(b'/q'); check(until(lambda: any(x.startswith('Caller_') and 'LOGOFF' in x for x in hub.got)), 'leaving: LOGOFF')
    check(any(re.fullmatch(r'Caller_\d+~Test_Board~lobby~SERVER~~~LOGOFF~', x) for x in hub.got), '... in the form the hub wants')
    open(D + '/mia.ans', 'wb').write(mia.all); open(D + '/lou.ans', 'wb').write(lou.all)
    mia.s.close(); check(until(lambda: any(re.match('Mixer2?~', x) and 'LOGOFF' in x for x in hub.got), 30), 'hanging up: LOGOFF')
    b.stop(); check(until(lambda: any('SHUTDOWN' in x for x in hub.got)), 'pbxd ends: SHUTDOWN')
    check(all(ord(c) < 127 for x in hub.got for c in x), 'ASCII only'); check(b'mrc >' in b.text() and not re.search(rb'hunter\d', b.text()), 'the debug log is on, and no password in any log')
    all_ = '\n'.join(hub.got); check('Mia' not in all_ and 'Mixed' not in all_ and 'Lou' not in all_ and 'Longpass' not in all_, 'no real name goes to the hub'); check(len(hub.at) == 2, 'one connection for everybody (and one after the new settings)')
finally:
    if b: b.stop()
if fails: print(b.text()[-1500:].decode('latin1')); print('\n'.join(hub.got[-40:]))
print('%d failures' % fails); sys.exit(fails != 0)
