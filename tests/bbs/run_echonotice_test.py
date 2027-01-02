#!/usr/bin/env python3
"""Email to callers about echomail for them (pbxmail), how they switch it on (pbx function 94 "echomail", the web site), and the line that
says which domain to whitelist.   run_echonotice_test.py pbx pbxmail pbxweb pbxtext smoke_import smoke_news source-folder scratch part
part: rules (who is told what, once) or server (at once and once a day by the clock; waits a minute or two), callers (the settings, the web site)"""
import email, fcntl, glob, http.cookiejar, os, re, shutil, socket, struct, subprocess, sys, time, urllib.error, urllib.parse, urllib.request
from email import policy
if len(sys.argv) != 10 or os.path.exists(sys.argv[8] + '/CMakeLists.txt') or not os.path.exists(sys.argv[7] + '/CMakeLists.txt'): sys.exit(__doc__)      # the scratch folder is emptied
PBX, MAIL, WEB, TXT, SI, SN, SRC, D = [os.path.abspath(a) for a in sys.argv[1:9]]; PART = sys.argv[9]; TH = SRC + '/themes/ENGLISH'
q = dict(stdout=subprocess.DEVNULL); fails = 0
for k in list(os.environ):
    if k.lower().endswith('_proxy'): del os.environ[k]
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what, flush=True); fails += not ok
def port():
    with socket.socket() as s: s.bind(('127.0.0.1', 0)); return s.getsockname()[1]
B = D + '/PB'; L = B + '/LANG/ENGLISH'; R = D + '/relay'; ST = B + '/DATA/MAIL/NOTICES.TXT'
shutil.rmtree(D, ignore_errors=True); os.makedirs(R)
subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA/MAIL', exist_ok=True); os.makedirs(B + '/DATA/USERX', exist_ok=True); os.makedirs(L)
shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES'); os.makedirs(L + '/MENUS'); shutil.copy(TH + '/ENGLISH.TXT', L); subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 94 7 "echomail" "" terminals=255\r\n2 84 7 "" "" terminals=255\r\n9 9 7 "bye" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(b''.join(struct.pack('<Hhhh6sHBHHhh3x', l, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60) for l in (20, 30, 255)))
NAMES = []
def user(n, h, level='30'):
    subprocess.check_call([SN, 'adduser', B, n, 'secret99', level, h], **q); NAMES.append(n)
def verify(n, a): subprocess.check_call([SN, 'verify', B, n, a], **q)
for n, h in (('Joe Sysop', ''), ('Mia Mixed', 'Night Owl'), ('Dan Daily', 'Dayfly'), ('Una New', 'Newbie'), ('Low Level', 'Lowly'), ('Otto Off', 'Offline')): user(n, h, '20' if h == 'Lowly' else '30')
def userx(n, **k):
    f = B + '/DATA/USERX/%d.INI' % (ub.index(n) + 1); open(f, 'w').write(''.join('%s = %s\n' % x for x in k.items()))
u = open(glob.glob(B + '/**/USERS.BBS', recursive=True)[0], 'rb').read()
ub = [next((n for n in NAMES if n.encode() in u[i:i + 40]), '?') for i in range(0, len(u), 1016)]
for n, a in (('Mia Mixed', 'mia@home.example'), ('Dan Daily', 'dan@home.example'), ('Low Level', 'low@home.example'), ('Otto Off', 'otto@home.example')): verify(n, a)
c = bytearray(open(B + '/CONFIG.PRO', 'rb').read()); struct.pack_into('<H', c, 422, 20); open(B + '/CONFIG.PRO', 'wb').write(c)      # new callers are let in
m = open(B + '/MESSAGES.PB', 'rb').read()
rp, wp = port(), port(); base = open(B + '/PBX.INI').read() if os.path.exists(B + '/PBX.INI') else ''
def ini(**k):
    o = dict(EchoNotices='Yes', EchoNoticeMax='3'); o.update(k)
    open(B + '/PBX.INI', 'w').write(base + '\n[Email]\nDomain = mail.shadowscope.com\nMailArea = 1\nMinLevel = 20\nRelay = 127.0.0.1:%d\nRelayTLS = No\nRelayUser = relay\nRelayPassword = rp\n' % rp
        + ''.join('%s = %s\n' % x for x in o.items()) + '[Web]\nEnabled = Yes\nPages = %s/WEB/pages\nSignUp = Yes\nLoginNeedsTLS = No\n[NewUsers]\nAskEmail = Yes\n' % B)
relay = None
def relay_on():
    global relay, R
    R = '%s/relay%d' % (D, time.time() * 1000); os.makedirs(R)      # the relay counts from 1 each time
    relay = subprocess.Popen([sys.executable, SRC + '/tests/mail/mock_relay.py', str(rp), R])
    for _ in range(50):
        try: socket.create_connection(('127.0.0.1', rp)).close(); return
        except OSError: time.sleep(.1)
def notices():
    """one run: [(to, subject, text)]"""
    was = set(os.listdir(R)); p = subprocess.run([MAIL, '-D' + B, 'notices'], capture_output=True, text=True, timeout=60); global log; log = p.stdout + p.stderr
    out = []
    for f in sorted(set(os.listdir(R)) - was):
        env, to, rest = open(R + '/' + f).read().split('\n', 2); x = email.message_from_string(rest, policy=policy.default)
        out.append((re.search('<(.*)>', to)[1], str(x['Subject']), x.get_content(), x)); os.rename(R + '/' + f, D + '/seen-' + f + str(time.time()))
        os.close(os.open(R + '/' + f, os.O_CREAT))
    return out
ids = [0]
def echo(to, subj, frm='Far Away', mid=None, *days, area='2'):
    ids[0] += 1; subprocess.check_call([SN, 'echo', B, area, frm, to, subj, mid or '1:2/3 %08x' % ids[0], *map(str, days)], **q)
net = lambda: {f: open(f, 'rb').read() for f in glob.glob(B + '/JAM/*') if not f.endswith('.JLR')}
NOW = dict(EchoNotice='Now', EchoNoticeSince='1'); relay_on()
try:
    # ---- off: nothing, also later
    if PART == 'rules':
        ini(EchoNotices='No'); userx('Mia Mixed', **NOW); userx('Dan Daily', EchoNotice='Daily', EchoNoticeSince='1'); userx('Una New', **NOW); userx('Low Level', **NOW)
        echo('Night Owl', 'Before'); check(notices() == [] and not os.path.exists(ST), 'the board has it off: nothing')
        ini(); check(notices() == [], 'switched on: nothing about what was there')
        # ---- one, several, whose
        echo('Mia Mixed', 'By name'); before = net(); r = notices()
        check(len(r) == 1 and r[0][0] == 'mia@home.example' and 'By name' in r[0][2] and 'Far Away' in r[0][2] and 'Echo news area' in r[0][2], 'one message, one email: %s %s' % (r, log))
        check(bool(r) and r[0][3]['From'].addresses[0].addr_spec == 'postmaster@mail.shadowscope.com' and r[0][3]['Auto-Submitted'] == 'auto-generated' and 'Mia' not in r[0][2] and 'Night Owl' in r[0][2], 'from the board, to the handle, marked as automatic')
        check(net() == before, 'the message bases were only read'); check(notices() == [], 'told once')
        for i in range(5): echo('night owl', 'Several%d' % i)
        echo('Otto Off', 'Not wanted'); echo('Newbie', 'Not verified'); echo('All', 'To all'); echo('Mia Mixed', 'From herself', 'Night Owl'); r = notices()
        check(len(r) == 1 and r[0][1].startswith('5 messages') and all('Several%d' % i in r[0][2] for i in range(5)) and 'herself' not in r[0][2], 'five messages, one email; not for Off, unverified, all, or her own: %s' % r)
        # ---- a rescan, an import
        for i in range(5): echo('Night Owl', 'Several%d' % i, mid='1:2/3 %08x' % (3 + i))
        check(notices() == [], 'the same messages again (a rescan): nothing')
        echo('Night Owl', 'Old one', 'Far Away', None, 9); check(notices() == [], 'an old message that comes now: nothing'); echo('Night Owl', 'Late one', 'Far Away', None, 3); check(len(notices()) == 1, 'three days old: told')
        # ---- at most EchoNoticeMax a day (3 went out); the rest waits
        echo('Night Owl', 'Over1'); echo('Night Owl', 'Over2'); check(notices() == [], 'the limit'); ini(EchoNoticeMax='4'); r = notices(); check(len(r) == 1 and 'Over1' in r[0][2] and 'Over2' in r[0][2], 'what waited comes in one'); ini(EchoNoticeMax='0')
        # ---- read before the email goes: the relay is down meanwhile
        relay.kill(); relay.wait(); echo('Night Owl', 'Read now'); echo('Night Owl', 'Not read'); check(notices() == [] and 'will retry' in log, 'no relay: kept ' + log)
        n = subprocess.run([SN, 'dump', B, '2'], capture_output=True, text=True, encoding='latin-1').stdout; num = re.search(r'#(\d+) .*subj=\[Read now\]', n)[1]; subprocess.check_call([SN, 'readflag', B, '2', num], **q)
        relay_on(); r = notices(); check(len(r) == 1 and 'Not read' in r[0][2] and 'Read now' not in r[0][2], 'then sent, without the one that was read: %s' % r)
        # ---- the file that can't be written: nothing is sent, and nothing lost
        echo('Night Owl', 'Full disk'); os.mkdir(ST + '.new'); check(notices() == [] and "can't write" in log, 'state not written: not sent'); os.rmdir(ST + '.new'); check(len(notices()) == 1, 'and sent after that')
        # ---- a base packed: other numbers
        a = open(ST, encoding='latin-1').read(); open(ST, 'w', encoding='latin-1').write(re.sub(r'(A\t[^\t]*ECHO\t)\d+', r'\g<1>9999', a)); echo('Night Owl', 'After packing'); r = notices(); check(len(r) == 1 and 'After packing' in r[0][2] and r[0][1].startswith('A message'), 'numbers changed: only the new one %s' % r)
        # ---- not verified any more
        echo('Night Owl', 'Gone address'); verify('Mia Mixed', '-'); check(notices() == [], 'not verified any more: nothing'); verify('Mia Mixed', 'mia2@home.example'); check(notices() == [], 'nor later'); echo('Night Owl', 'New address'); r = notices(); check([x[0] for x in r] == ['mia2@home.example'], 'the new address: %s' % r)
        # ---- the relay takes it, and its answer is lost: never a second one
        verify('Mia Mixed', 'silent@home.example'); echo('Night Owl', 'No answer'); r = notices(); check(len(r) == 1 and 'not sent again' in log, 'no answer after the email: ' + log); check(notices() == [], 'not sent again'); verify('Mia Mixed', 'mia2@home.example')
        # ---- a second pbxmail at the same moment
        echo('Night Owl', 'Two at once'); lk = open(ST + '.lck'); fcntl.flock(lk, fcntl.LOCK_EX); check(notices() == [] and 'another pbxmail' in log, 'another one is busy: ' + log); lk.close(); check(len(notices()) == 1, 'then sent')
        # ---- switched on after a message came
        userx('Mia Mixed', EchoNotice='Now', EchoNoticeSince='4000000000'); echo('Night Owl', 'Too early'); check(notices() == [], 'not what came before it was switched on'); userx('Mia Mixed', **NOW)
        # ---- the area's level
        o = bytearray(m); z = len(m) // 2; i = z + o[z:].index(b'JAM\\ECHO') + 76; struct.pack_into('<H', o, i, 25); struct.pack_into('<H', o, i + 20, 255); open(B + '/MESSAGES.PB', 'wb').write(o)
        echo('Lowly', 'Secret'); echo('Night Owl', 'May read'); r = notices(); check([x[0] for x in r] == ['mia2@home.example'], 'only who may read the area: %s' % r)
    if PART == 'server':
        userx('Mia Mixed', **NOW); userx('Dan Daily', EchoNotice='Daily', EchoNoticeSince='1')
        # ---- once a day, in the server
        lt = lambda s: time.strftime('%H:%M', time.localtime(time.time() + s))
        ini(EchoNoticeTime=lt(7200), EchoNoticeMax='0'); echo('All', 'First'); notices()
        srv = subprocess.Popen([MAIL, '-D' + B, 'server'], stdout=open(D + '/server.txt', 'w'))
        def mails(): return [x for x in (open(f).read() for f in glob.glob(R + '/*.eml')) if x]
        time.sleep(3); echo('Dayfly', 'Daily one'); echo('Night Owl', 'Server one')
        end = time.time() + 150
        while not mails() and time.time() < end: time.sleep(2)
        t = mails(); check(len(t) == 1 and 'mia@' in t[0], 'server: at once for who wants it, the daily one waits: %s' % t)
        srv.terminate(); srv.wait(); check('\tDaily one\t' in open(ST, encoding='latin-1').read(), 'it is in the list')
        s = open(ST, encoding='latin-1').read(); open(ST, 'w', encoding='latin-1').write(re.sub(r'(P\tDan Daily\t)\d+', lambda g: g[1] + str(int(time.time()) - 7200), s)); ini(EchoNoticeTime=lt(-3600), EchoNoticeMax='0')
        srv = subprocess.Popen([MAIL, '-D' + B, 'server'], stdout=open(D + '/server.txt', 'a')); end = time.time() + 20
        while len(mails()) < 2 and time.time() < end: time.sleep(.5)
        check(len(mails()) == 2 and any('dan@home' in x for x in mails()), 'its time has come: sent'); srv.terminate(); srv.wait()
    if PART == 'callers':
        ini()
        # ---- the caller's side, at 80 and 40 columns
        class Call:
            def __init__(s, name, cols):
                s.a, b = socket.socketpair(); s.a.settimeout(.1); s.cols = cols
                s.p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw:%d:25' % cols], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **q); b.close()
                s.until('last name:'); s.say(name.encode() + b'\r'); s.until('assword'); s.say(b'secret99\r'); s.until('PICK-ONE:', True)
            def say(s, k): time.sleep(.2); s.a.sendall(k)
            def until(s, t, enter=False, secs=10):
                g, n, end, plain = b'', 0, time.time() + secs, ''
                while not re.search(t, plain) and time.time() < end:
                    try: x = s.a.recv(65536); n = 0
                    except socket.timeout:
                        n += 1
                        if enter and n % 8 == 0: s.a.sendall(b'\r')
                        continue
                    except OSError: break
                    if not x: break
                    g += x; plain = re.sub(rb'\x1b\[[0-9;?]*[A-Za-z]', b'', g).decode('cp437')
                    if b'\x1b[6n' in x: s.a.sendall(b'\x1b[25;%dR' % s.cols)
                if not re.search(t, plain): print('   (waited in vain for %r: %r)' % (t, plain[-400:]))
                return plain
            def hang(s): s.a.close(); time.sleep(.3); s.p.kill(); s.p.wait()
        now = lambda n: re.search('EchoNotice = (.*)', open(B + '/DATA/USERX/%d.INI' % (ub.index(n) + 1)).read())[1]
        wide = lambda t: max(len(x.strip()) for x in re.split('[\r\n]+', t))
        for cols in (80, 40):
            userx('Otto Off', X='1'); c = Call('Otto Off', cols); c.say(b'1\r'); t = c.until('once a Day: '); check(re.search('Now: .{0,2}Off', t) and wide(t) < 40, '%d columns: the question: %r' % (cols, t))
            c.say(b'i'); t = c.until('PICK-ONE:', True); check('Email about echomail: Immediately' in t and now('Otto Off') == 'Now', 'immediately: %r' % t)
            c.say(b'1\r'); t = c.until('once a Day: '); check(re.search('Now: .{0,2}Immediately', t), 'it says so'); c.say(b'\r'); c.until('PICK-ONE:'); check(now('Otto Off') == 'Now', 'Enter leaves it')
            c.say(b'1\r'); c.until('once a Day: '); c.say(b'd'); c.until('PICK-ONE:', True); check(now('Otto Off') == 'Daily', 'once a day'); c.hang()
            c = Call('Una New', cols); c.say(b'1\r'); c.until('once a Day: '); c.say(b'i'); t = c.until('address now\\?'); check('needs a verified' in t, 'not verified'); c.say(b'y'); t = c.until('address: '); check('Whitelist mail.shadowscope.com in your' in t and wide(t) < 40, 'the whitelist line: %r' % t); c.hang()
        ini(EchoNotices='No'); c = Call('Otto Off', 80); c.say(b'1\r'); check('Not available' in c.until('PICK-ONE:', True), 'the board has it off'); c.hang(); ini()
        # ---- the web site
        shutil.copytree(SRC + '/web', B + '/WEB')
        w = subprocess.Popen([WEB, '-D' + B, '-P%d' % wp], env=dict(os.environ, PBXWEB_KEY='k'), stderr=subprocess.DEVNULL, **q); o = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar()))
        def req(path, **f):
            try: return o.open(urllib.request.Request('http://127.0.0.1:%d%s' % (wp, path), urllib.parse.urlencode(f).encode() if f else None, {'X-Pbx-Key': 'k', 'X-Pbx-Peer': '10.0.0.1'}), timeout=5).read().decode()
            except urllib.error.HTTPError as e: return e.read().decode()
        try:
            for _ in range(50):
                try: req('/'); break
                except OSError: time.sleep(.1)
            check('Whitelist <b>mail.shadowscope.com</b>' in req('/signup'), 'sign-up page: whitelist')
            req('/login', name='Otto Off', password='secret99'); t = req('/account'); c = re.search(r'name="csrf" value="(\w+)"', t); c = c[1] if c else ''
            check('Whitelist <b>mail.shadowscope.com</b>' in t and '<option value="daily" selected>' in t, 'account page')
            req('/account', what='settings', csrf=c); check(now('Otto Off') == 'Daily', 'a page without the field leaves it'); req('/account', what='settings', csrf=c, echo_notice='now'); check(now('Otto Off') == 'Now', 'set on the page'); req('/account', what='settings', csrf=c, echo_notice='off'); check(now('Otto Off') == 'Off', 'and off')
            req('/login', name='Una New', password='secret99'); check('name="echo_notice"' not in req('/account'), 'not verified: not on the page')
        finally: w.terminate(); w.wait()
finally: relay.kill()
print('%d failures' % fails); sys.exit(fails != 0)
