#!/usr/bin/env python3
"""The flags of a verified email address and of social media (docs/EMAILVAL.md) in the real pbx, pbxsky and pbxweb: who is asked, when, and
what a yes and a no open.   run_socialflag_test.py pbx pbxsky pbxtext smoke_import smoke_news pbxweb source-folder scratch"""
import glob, http.cookiejar, os, re, shutil, socket, struct, subprocess, sys, time, urllib.error, urllib.parse, urllib.request
PBX, SKY, TXT, SI, SN, WEB, SRC, D = [os.path.abspath(a) for a in sys.argv[1:9]]; TH = SRC + '/themes/ENGLISH'
q = dict(stdout=subprocess.DEVNULL); fails = 0
for k in list(os.environ):
    if k.lower().endswith('_proxy'): del os.environ[k]
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL ' + what, flush=True)
B = D + '/PB'; L = B + '/LANG/ENGLISH'; SO = B + '/DATA/SOCIAL/'; shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES'); os.makedirs(L + '/MENUS'); shutil.copy(TH + '/ENGLISH.TXT', L); subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 103 7 "sky" "" terminals=255\r\n2 84 7 "25" "verify" terminals=255\r\n3 94 7 "social" "s" terminals=255\r\n4 94 7 "social off" "n" terminals=255\r\n5 94 7 "bluesky on" "b" terminals=255\r\n6 103 7 "flagged" "" terminals=255 flags=S\r\n9 9 7 "bye" "" terminals=255\r\n')
c = bytearray(open(B + '/CONFIG.PRO', 'rb').read()); struct.pack_into('<H', c, 422, 20); open(B + '/CONFIG.PRO', 'wb').write(c)      # new callers are let in
open(B + '/LIMITS.PRO', 'wb').write(b''.join(struct.pack('<Hhhh6sHBHHhh3x', l, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60) for l in (20, 25, 255)))
for n, h in (('Old Verified', 'Oldie'), ('Mia Mixed', 'Night_Owl'), ('Una New', 'Newbie')): subprocess.check_call([SN, 'adduser', B, n, 'secret99', '20', h], **q)
subprocess.check_call([SN, 'verify', B, 'Old Verified'], **q)
base = open(B + '/PBX.INI').read() if os.path.exists(B + '/PBX.INI') else ''
def ini(login='AskSocial = Yes\n', sky=''): open(B + '/PBX.INI', 'w').write(base + '\n[Email]\nDomain = test.bbs\nMailArea = 1\nMinLevel = 20\n[NewUsers]\nAskEmail = Yes\n[Bluesky]\nEnabled = Yes\nHandle = x.test\nAppPassword = p\nServer = http://127.0.0.1:9\nLogon = Yes\nLogoff = Yes\nTime = 00:00\n%s[Badges]\nEnabled = No\n[Login]\n%s' % (sky, login))
def flags(name):
    u = open(glob.glob(B + '/**/USERS.BBS', recursive=True)[0], 'rb').read()
    for i in range(0, len(u), 1016):
        if u[i:i + 36].rstrip(b'\0').split(b'\0')[0].lstrip(bytes(range(32))).decode('cp437') == name or u[i + 1:i + 1 + u[i]].decode('cp437') == name: v = struct.unpack_from('<I', u, i + 436)[0]; return ''.join(chr(65 + j) for j in range(26) if v >> j & 1)
    return None
def code():
    c = []
    for f in glob.glob(B + '/**/*', recursive=True):
        if os.path.isfile(f) and os.path.getmtime(f) > time.time() - 30: c += [(os.path.getmtime(f), m.start(), m[1]) for m in re.finditer(rb'validation code for[^:]*:\s+(\d{6})', open(f, 'rb').read())]
    return max(c)[2] if c else b'0'
class Call:
    def __init__(s, name, pw=b'secret99'):
        s.a, b = socket.socketpair(); s.a.settimeout(.1)
        s.p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw:80:25'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **q); b.close(); s.all = ''
        s.until('last name:'); s.say(name.encode() + b'\r')
        if pw: s.until('assword'); s.say(pw + b'\r')
    def say(s, k): time.sleep(.2); s.a.sendall(k)
    def until(s, t, enter=False, secs=8, quiet=False):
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
            if b'\x1b[6n' in x: s.a.sendall(b'\x1b[25;80R')
        s.all += plain
        if not quiet and not re.search(t, plain): print('   (waited in vain for %r: %r)' % (t, plain[-300:]))
        return plain
    def menu(s): return s.until('PICK-ONE:', True)
    def do(s, *steps):
        g = ''
        for k, w in steps: s.say(k); g += s.until(w)
        return g
    def bye(s):
        s.say(b'9\r')
        try: s.p.wait(8)
        except subprocess.TimeoutExpired: pass
        s.hang()
    def hang(s): s.a.close(); time.sleep(.3); s.p.kill(); s.p.wait()
came = lambda: sorted(re.search('Kind=(.*)', open(x).read())[1] for x in glob.glob(SO + 'Q/*.CALL'))
ASK = 'access to social media\\? '
# ---- switched off: nobody is asked, nobody needs the flag
ini(''); c = Call('Old Verified'); t = c.menu(); check('social media' not in t and flags('Old Verified') == 'V', 'off: not asked; the verified flag is put right: %s' % flags('Old Verified'))
t = c.do((b'1\r', 'done\\.')); check('off for you' not in t, 'off: function 103 is for all'); c.say(b'\r'); c.menu(); c.bye()
# ---- verified before: asked at the next login, once
ini(); c = Call('Old Verified'); c.until(ASK, True); c.hang(); check(flags('Old Verified') == 'V', 'a hang-up is no answer')
c = Call('Old Verified'); t = c.until(ASK, True); check('for everybody' in t, 'the explanation ' + t[-400:]); c.say(b'\r'); t = c.menu(); check('stays off' in t and flags('Old Verified') == 'V', 'Enter is no: %s' % flags('Old Verified'))
t = c.do((b'1\r', 'off for you')); c.menu(); t = c.do((b'6\r', 'PICK-ONE:')); check('done.' not in t and 'off for you' not in t, 'an item with the flag is not there'); c.do((b'5\r', 'Bluesky: On')); c.menu(); c.bye(); check(not came(), 'no logoff post without the flag')
c = Call('Old Verified'); t = c.menu(); check('social media' not in t, 'asked once'); check(not came(), 'nor a logon post')
# ---- changed in the settings
c.do((b'3\r', ASK)); c.say(b'y'); t = c.menu(); check('is on for you' in t and flags('Old Verified') == 'SV', 'switched on: %s' % flags('Old Verified'))
c.do((b'6\r', 'done\\.')); c.say(b'\r'); c.menu(); c.bye(); check(came() == ['off'], 'now the logoff is posted %s' % came())
c = Call('Old Verified'); c.menu(); t = c.do((b'4\r', 'Social media: Off')); check(flags('Old Verified') == 'V', 'and off'); c.menu(); c.do((b'1\r', 'off for you')); c.menu(); c.bye(); check(came() == ['off', 'on'], 'off in the middle of a call: no logoff %s' % came())
# ---- verifying now: the question follows
c = Call('Mia Mixed'); t = c.menu(); check('social media' not in t and not flags('Mia Mixed'), 'not verified: not asked')
c.do((b'3\r', 'address now\\?')); c.say(b'n'); c.menu(); check(not flags('Mia Mixed'), 'social media needs a verified address')
c.do((b'2\r', 'address: '), (b'mia@a.test\r', 'code: ')); c.say(code() + b'\r'); t = c.until(ASK, True); check('has been verified' in t, 'verified ' + t); check(flags('Mia Mixed') == 'V', 'written at once'); c.say(b'y'); c.menu(); check(flags('Mia Mixed') == 'SV', 'then the question: %s' % flags('Mia Mixed')); c.bye()
c = Call('Mia Mixed'); check('social media' not in c.menu() and flags('Mia Mixed') == 'SV', 'not asked again'); c.bye()
# ---- by way of the setting: asked once, not twice
c = Call('Una New'); c.menu(); c.do((b'3\r', 'address now\\?'), (b'y', 'address: '), (b'una@a.test\r', 'code: ')); c.say(code() + b'\r'); c.until(ASK, True); c.say(b'n'); t = c.menu(); check('access to' not in t and flags('Una New') == 'V', 'asked once by way of the setting'); c.bye()
# ---- two equal letters would be a yes for everybody
ini('AskSocial = Yes\nSocialFlag = v\n'); c = Call('Una New'); check('access to' not in c.menu(), 'equal letters: not asked'); c.do((b'1\r', 'off for you')); c.bye()
ini('AskSocial = Yes\nSocialFlag =\n'); c = Call('Mia Mixed'); c.menu(); c.do((b'1\r', 'done\\.')); c.say(b'\r'); c.menu(); c.bye()
# ---- badges name only who said yes
ini(sky='Badges = Yes\n'); open(B + '/DATA/BADGES.TXT', 'w').write('20270101\tMia Mixed\tOld\n')
sky = lambda *a: subprocess.run([SKY, '-D' + B, *a], capture_output=True, text=True, encoding='cp437', timeout=60).stdout
sky(); open(B + '/DATA/BADGES.TXT', 'a').write('20270101\tMia Mixed\tRegular\n20270101\tUna New\tWriter\n20270101\tGone Away\tOwl\n')
if os.path.exists(SO + 'DAILY.TXT'): os.remove(SO + 'DAILY.TXT')
t = sky('preview'); check('Night_Owl: Regular' in t and 'Writer' not in t and 'Owl\n' not in t.replace('Night_Owl', ''), 'badges ' + t)
# ---- a new caller: why the address is asked for
c = Call('Brand Newcomer', None); g = ''; end = time.time() + 40
while 'PICK-ONE:' not in g and time.time() < end:
    g += c.until('[:?\\])]\\s*$', secs=1, quiet=True)
    last = g.rstrip()[-60:].lower()
    c.say(b'y' if 'new user' in last or 'correct' in last or 'name right' in last else b'secret99\r' if 'password' in last else b'Hometown\r' if re.search('city|state|country|calling|where', last) else b'555-123456\r' if 'phone' in last or 'number' in last else b'new@a.test\r' if 'email' in last else b'01-01-70\r' if 'birth' in last else b'\r')
check('PICK-ONE:' in g, 'signed up: ' + g[-600:]); i, k = g.find('more InterBBS'), g.find('Your email address, Enter'); check(0 < i < k and 'address of your own' in g[i:k], 'the explanation comes before the question: ' + g[-1500:] if i < 0 else 'order'); w = g.find('Whitelist test.bbs in your'); check(i < w < k, 'which domain to whitelist, right before the question'); c.hang()
# ---- the account page
with socket.socket() as s: s.bind(('127.0.0.1', 0)); port = s.getsockname()[1]
shutil.copytree(SRC + '/web', B + '/WEB'); open(B + '/PBX.INI', 'a').write('[Web]\nPages = %s/WEB/pages\nSignUp = Yes\nLoginNeedsTLS = No\n' % B)
w = subprocess.Popen([WEB, '-D' + B, '-P%d' % port], env=dict(os.environ, PBXWEB_KEY='k'), stderr=subprocess.DEVNULL, **q); o = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar()))
def req(path, **f):
    try: return o.open(urllib.request.Request('http://127.0.0.1:%d%s' % (port, path), urllib.parse.urlencode(f).encode() if f else None, {'X-Pbx-Key': 'k', 'X-Pbx-Peer': '10.0.0.1'}), timeout=5).read().decode()
    except urllib.error.HTTPError as e: return e.read().decode()
try:
    for _ in range(50):
        try: req('/'); break
        except OSError: time.sleep(.1)
    check('more InterBBS' in req('/signup'), 'the sign-up page says why')
    req('/login', name='Una New', password='secret99'); t = req('/account'); m = re.search(r'name="csrf" value="(\w+)"', t); check(bool(m) and 'name="set_social" value="1">' in t and 'set_bluesky' not in t, 'account page ' + t[:300]); m = m[1] if m else ''
    req('/account', what='settings', csrf=m); check(flags('Una New') == 'V', 'a page without the box changes nothing'); req('/account', what='settings', csrf=m, has_social='1', set_social='1'); t = req('/account'); check(flags('Una New') == 'SV' and 'name="set_social" value="1" checked' in t and 'set_bluesky' in t, 'on by the web page: %s' % flags('Una New'))
    req('/account', what='settings', csrf=m, has_social='1'); check(flags('Una New') == 'V', 'off by the web page')
    req('/account', what='settings', csrf=m, has_social='1', set_social='1'); req('/account', what='email', csrf=m, email='other@a.test', password='secret99'); check(flags('Una New') == '', 'another address: both flags go: %s' % flags('Una New'))
    req('/account', what='settings', csrf=m, has_social='1', set_social='1'); check(flags('Una New') == '', 'not by the web page without a verified address')
finally: w.terminate(); w.wait()
print('%d failed' % fails if fails else 'ok'); sys.exit(1 if fails else 0)
