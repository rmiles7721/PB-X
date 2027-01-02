#!/usr/bin/env python3
"""Badges (docs/BADGES.md) in the real pbx, and web hooks (docs/WEBHOOKS.md): what pbx saw is sent by the real pbxd to a mock service.
run_badges_test.py pbx pbxd pbxtext smoke_import smoke_news theme-folder scratch"""
import glob, http.server, json, os, re, shutil, socket, struct, subprocess, sys, threading, time, zipfile
PBX, PBXD, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:8]]
q = dict(stdout=subprocess.DEVNULL); fails = 0
for k in list(os.environ):
    if k.lower().endswith('_proxy'): del os.environ[k]
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what, flush=True); fails += not ok
got = []; answers = {}
class Mock(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        b = json.loads(self.rfile.read(int(self.headers['Content-Length']))); a = answers.get(self.path, [200]); c = a.pop(0) if len(a) > 1 else a[0]
        got.append((self.path, self.headers['Content-Type'], b, c)); self.send_response(c); r = b'{"retry_after": 1}' if c == 429 else b'ok'
        self.send_header('Content-Length', str(len(r))); self.end_headers(); self.wfile.write(r)
    def log_message(self, *a): pass
srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Mock); threading.Thread(target=srv.serve_forever, daemon=True).start()
at = 'http://127.0.0.1:%d/' % srv.server_address[1]
B = D + '/PB'; L = B + '/LANG/ENGLISH'; shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES'); os.makedirs(L + '/MENUS'); shutil.copy(TH + '/ENGLISH.TXT', L); subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 102 7 "" "mine" terminals=255\r\n2 102 7 "newest" "" terminals=255\r\n3 102 7 "leaders" "" terminals=255\r\n4 13 7 "/H" "" terminals=255\r\n5 50 7 "/H" "" terminals=255\r\n6 102 7 "counts" "" terminals=255\r\n7 60 7 "NODES 0" "" terminals=255\r\n8 51 7 "10 /H" "" terminals=255\r\n9 9 7 "bye" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 20, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '20', 'Night_Owl'], **q)
base = open(B + '/PBX.INI').read() if os.path.exists(B + '/PBX.INI') else ''
s = socket.socket(); s.bind(('127.0.0.1', 0)); tel = s.getsockname()[1]; s.close()
def ini(t): open(B + '/PBX.INI', 'w').write(base + '\n[Telnet]\nEnabled = Yes\nPort = %d\n' % tel + t)
def hook(n, p, more=''): return '[Webhook %d]\nEnabled = Yes\nName = %s\nUrl = %s%s\n%s\n' % (n, p, at, p + '-SECRET', more)
def call(name, keys=b'', secs=20, cols=80):
    a, b = socket.socketpair(); a.settimeout(.2)
    p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw:%d:45' % cols], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **q); b.close()
    def until(t, enter=False):
        g, n, end = b'', 0, time.time() + secs
        while not re.search(t, g) and time.time() < end:
            try: x = a.recv(65536); n = 0
            except socket.timeout:
                n += 1
                if enter and n % 5 == 0: a.sendall(b'\r')
                continue
            except OSError: break
            if not x: break
            g += x
            if b'\x1b[6n' in x: a.sendall(b'\x1b[45;%dR' % cols)
        return re.sub(rb'\x1b\[[0-9;?]*[A-Za-z]', b'', g).decode('cp437')
    try:
        until(b'last name:'); time.sleep(.3); a.sendall(name.encode() + b'\r'); until(b'assword'); time.sleep(.3); a.sendall(b'secret99\r')
        first = until(b'PICK-ONE:', True); shown = ''
        if keys: time.sleep(.3); a.sendall(keys); shown = until(b'PICK-ONE:', True)
        time.sleep(.3); a.sendall(b'9'); until(b'NEVER', True)
        try: p.wait(15)
        except subprocess.TimeoutExpired: pass
        return first, shown
    finally: a.close(); p.kill(); p.wait()
def userx(n):
    f = B + '/DATA/USERX/%d.INI' % n
    return open(f).read() if os.path.exists(f) else ''
ini('')
one, two = call('Mia Mixed', b'1')
check('badge' not in one.lower() and 'gives no badges' in two and 'Badge' not in userx(1), 'off unless switched on'); check(not os.path.exists(B + '/DATA/HOOKS'), 'nothing written for web hooks')
answers['/slack-SECRET'] = [500, 200]; answers['/json-SECRET'] = [429, 200]; answers['/gone-SECRET'] = [404]
ini('[Badges]\nEnabled = Yes\nBadge = calls 2;Second *Call*;You came back.\nBadge = calls 5;Fifth;Five calls.\nBadge = posts 1;First Post;Wrote.\nBadge = nonsense\n' +
    hook(1, 'discord', 'Format = Discord\nLogoff = Yes') + hook(2, 'slack', 'Format = Slack') + hook(3, 'json') + hook(4, 'gone', 'Format = Discord') + '[Webhook 5]\nUrl = ' + at + 'off-SECRET\n[Webhook Texts]\nLogon = {who} is on node {node} {nothing}\n')
log = open(D + '/pbxd.out', 'wb'); d = subprocess.Popen([PBXD, '-D' + B, '-p%d' % tel, '-n1', '-q'], cwd=B, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
try:
    one, two = call('Mia Mixed', b'1')
    check('You earned a badge: Second *Call*' in one and 'You came back.' in one, 'the badge is shown at the menu')
    check(re.search(r'Your badges \(1 of 3\)', two) and re.search(r'Second \*Call\* +\S*\d\d', two) and re.search(r'Fifth +2 of 5 +calls', two) and re.search(r'First Post +0 of 1 +messages', two), 'function 102: the badge and the next ones')
    check('Badge calls2 = 20' in userx(1), 'kept for the user')
    one = call('Mia Mixed')[0]; check('earned' not in one, 'only once')
    end = time.time() + 40
    def of(p): return [x for x in got if x[0] == '/%s-SECRET' % p and x[3] == 200]
    while time.time() < end and not (any('Second' in str(x[2]) for x in of('slack')) and len(of('json')) > 1): time.sleep(.3)
    disc = '\n'.join(x[2]['content'] for x in of('discord'))
    check('Night\\_Owl is on node 1 {nothing}' in disc and 'Night\\_Owl earned the badge Second \\*Call\\*' in disc and 'Night\\_Owl logged off' in disc, 'Discord: logon with own words, badge, logoff; no formatting from callers')
    check(all(x[1] == 'application/json' and x[2]['allowed_mentions'] == {'parse': []} for x in of('discord')), 'Discord: nobody can be called')
    sl = '\n'.join(x[2]['text'] for x in of('slack')); check('earned the badge Second' in sl and 'logged off' not in sl, 'Slack: tried again after an error, no logoffs')
    js = [x[2] for x in of('json')]; check(js and js[0]['kind'] == 'Logon' and js[0]['who'] == 'Night_Owl' and js[0]['text'].startswith('Night_Owl is on node 1'), 'plain JSON: after "too fast" the same one again')
    check(not any('off-SECRET' in x[0] for x in got) and 'Mia' not in str(got), 'nothing to one that is off; no real names')
    # posts and files: only what everybody may read
    def event(n, **k): p = B + '/DATA/HOOKS/%010d-1-%s' % (int(k.pop('t', time.time())), n); open(p + '.tmp', 'w').write(''.join('%s=%s\n' % i for i in k.items())); os.rename(p + '.tmp', p + '.evt')
    n = len(of('discord')); time.sleep(2)
    event('1', kind='Post', who='Al', subject='Secret things', area='Sysops', level='100', newlevel='20'); event('2', kind='Post', who='Al', subject='Flagged', area='Club', level='flags', newlevel='20')
    event('3', kind='Post', who='Al', subject='Yesterday', area='General', level='0', newlevel='20', t=time.time() - 90000); event('4', kind='Upload', who='Al', file='A_B.ZIP', about='', area='Games', level='20', newlevel='20')
    event('5', kind='Post', who='Al', subject='<!channel> @everyone [x](http://e.test)', area='General', level='10', newlevel='20')
    end = time.time() + 15
    while time.time() < end and 'everyone' not in str(got[-3:]): time.sleep(.2)
    time.sleep(3); disc = '\n'.join(x[2]['content'] for x in of('discord')[n:]); sl = '\n'.join(x[2]['text'] for x in of('slack'))
    check('Secret' not in str(got) and 'Flagged' not in str(got) and 'Yesterday' not in str(got), 'closed areas and old news stay out')
    check('Al uploaded A\\_B.ZIP to Games\n' in disc + '\n' and '\\[x\\]\\(http' in disc and '\\@everyone' in disc and '&lt;!channel&gt;' in sl, 'marks are made harmless: ' + disc)
finally: d.terminate(); d.wait(15)
text = open(D + '/pbxd.out', 'rb').read() + b''.join(open(os.path.join(r, f), 'rb').read() for r, _, fs in os.walk(B) for f in fs if f.upper().endswith('.LOG') or f.upper().endswith('.JSON'))
check(b'Web hook 4 (gone): refused (answer 404)' in text and b'Web hook 1 (discord): works' in text, 'the log says what works and what does not'); check(b'SECRET' not in text, 'no address in a log'); check(not os.listdir(B + '/DATA/HOOKS'), 'nothing left behind')
ini('[Badges]\nEnabled = Yes\nBadge = calls 1;A;a\nBadge = calls 3;B;b\nBadge = calls 4;C;c\n' + hook(3, 'json')); n = open(B + '/DATA/BADGES.TXT').read()
one = call('Mia Mixed')[0]; check('You have 3 of them already' in one and 'earned a badge' not in one, 'many at once: one line for all')
check(n == open(B + '/DATA/BADGES.TXT').read() and not any('kind=Badge' in open(B + '/DATA/HOOKS/' + x).read() for x in os.listdir(B + '/DATA/HOOKS')), '... and no news for the others')
ini('[Badges]\nEnabled = Yes\n'); two = call('Mia Mixed', b'1', cols=40)[1].split('Your badges')[-1]; lines = re.split(r'[\r\n]+', two)
check(re.search(r'Regular +5 of 10', two) and max(map(len, lines)) <= 40, '40 columns: ' + ' / '.join(lines))
# the lists for everybody
def add(name, level, alias, badges, *flags):
    subprocess.check_call([SN, 'adduser', B, name, 'secret99', str(level), alias, *flags], **q); n = add.n = add.n + 1
    open(B + '/DATA/USERX/%d.INI' % n, 'w').write(''.join('Badge %s = 20261230\n' % b for b in badges) + 'Other = x\n')
add.n = 1
os.makedirs(B + '/PEX', exist_ok=True)
for z, p in (('SSLCPB', '_LC.PEX'), ('SSNDPB', 'NODES.PEX')):
    with zipfile.ZipFile(glob.glob(os.path.dirname(os.path.abspath(__file__)) + '/../../addons/' + z + '*.ZIP')[0]) as x: open(B + '/PEX/' + p, 'wb').write(x.read(p))
p = (B + '/DATA' if os.path.exists(B + '/DATA/CONFIG.PRO') else B) + '/CONFIG.PRO'; d = bytearray(open(p, 'rb').read()); d[1287:1348] = b'C:\\PB\\PEX\\'.ljust(61, b'\0'); open(p, 'wb').write(d)
add('Al Archer', 20, 'Arrow', ['calls10', 'posts1', 'years1', 'gone77']); add('Bo Boss', 200, 'Cosysop', ['calls10', 'posts1', 'hours10', 'uploads1']); add('Cy Clone', 20, 'A Very Long Handle For A User X', ['calls10']); add('Di Dull', 20, 'Dull', [])
for i, x in enumerate(('guest', 'hidden', 'notops')): add('Un Seen%d' % i, 20, 'Unseen_' + x, ['calls10', 'posts1', 'years1', 'hours10'], x)
open(B + '/DATA/DOORSTAT.CSV', 'w').write('Key,Name,Menu,Plays,First,Last\noz,"Oz, the Land",M,12,2026-01-01,2027-01-01\ntw,Trade Wars,M,40,2026-01-01,2027-01-02\nno,Never,M,0,,\n')
open(B + '/DATA/BADGES.TXT', 'a').write('20261229\tCy Clone\tOlder\r\n20261230\tAl Archer\tFirst Post\r\n20261230\tGone User\tGhost\r\n20270101\tUn Seen0\tGhost\r\n20270101\tUn Seen1\tGhost\r\n20270101\tBo Boss\tGrand Upload of Things\r\n')
for cols in (80, 40, 132):
    new, top, users = [call('Mia Mixed', k, cols=cols)[1] for k in (b'2', b'3', b'4')]
    if '-v' in sys.argv: print(new, top, users, sep='\n=====\n')
    for what, t in (('newest', new), ('leaders', top), ('user list', users)): check(max(map(len, re.split(r'[\r\n]+', t))) < cols + 1, '%s fits %d columns' % (what, cols))
    check(re.search(r'Cosysop +Grand Upload of Thi?.*Arrow +First Post.*A Very Long.* Older', new, re.S) and 'Ghost' not in new and 'Archer' not in new, 'newest badges, %d columns' % cols)
    check(re.search(r'Most badges', top) and re.search(r'1 Arrow +3\b', top) and 'Cosysop' not in top and 'Unseen' not in top and re.search(r'1 Trade Wars +40', top) and 'Never' not in top and 'Most uploads' not in top, 'leaderboard, %d columns' % cols)
    check(re.search(r'Arrow +3 ', users) and re.search(r'Cosysop +4 ', users) and re.search(r'Dull {6,}\D', users), 'user list with badges, %d columns' % cols)
    if cols == 132: continue
    who, last = [call('Mia Mixed', k, cols=cols)[1] for k in (b'7', b'8')]
    if '-v' in sys.argv: print(who, last, sep='\n=====\n')
    for what, t in (('who is online', who), ('last callers', last)): check(re.search(r'Night_Owl \*[1-9]\b', t) and max(map(len, re.split(r'[\r\n]+', t))) < cols + 1, '%s with badges, %d columns' % (what, cols))
call('Mia Mixed', b'6'); t = open(B + '/DATA/BADGECNT.1').read().split('\n'); check('3 Al Archer' in t and '4 Bo Boss' in t and re.search(r'^[1-9] Mia Mixed$', '\n'.join(t), re.M) and not re.search('Dull|Seen[01]', ' '.join(t)), 'counts for other programs: ' + ', '.join(t))
ini(''); who, last, users, new = [call('Mia Mixed', k)[1] for k in (b'7', b'8', b'4', b'2')]; check('Night_Owl' in who + last and not re.search(r'Owl \*', who + last) and not re.search(r'Arrow +3 ', users) and 'Newest' not in new, 'badges off: nothing shows')
print('%d failed' % fails); sys.exit(fails != 0)
