#!/usr/bin/env python3
"""The board's Bluesky account (docs/BLUESKY.md): menu function 103 in the real pbx, and pbxsky against a mock server.
run_bluesky_test.py pbx pbxsky pbxtext smoke_import smoke_news pbxweb source-folder scratch"""
import glob, http.server, json, os, re, shutil, socket, struct, subprocess, sys, threading, time, urllib.request
PBX, SKY, TXT, SI, SN, WEB, SRC, D = [os.path.abspath(a) for a in sys.argv[1:9]]; TH = SRC + '/themes/ENGLISH'
q = dict(stdout=subprocess.DEVNULL); fails = 0
for k in list(os.environ):
    if k.lower().endswith('_proxy'): del os.environ[k]
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL ' + what, flush=True)
PW = 'abcd-efgh-SECRET'; DID = 'did:plc:abc123'; posts = {}; calls = []; mode = {'put': 200, 'lost': False, 'feed': 200}; feeds = []; records = []
profile = {'cid': 'cid1', 'value': {'$type': 'app.bsky.actor.profile', 'displayName': 'Mine', 'avatar': {'$type': 'blob', 'size': 12345678}}}
class Mock(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def say(self, c, v): b = json.dumps(v).encode(); self.send_response(c); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        if 'listRecords' in self.path: feeds.append((self.path, self.headers.get('Authorization'))); return self.say(mode['feed'], {'records': records, 'cursor': 'x'} if mode['feed'] == 200 else {'error': 'Down'})
        calls.append(('GET', self.path)); ok = self.headers.get('Authorization') == 'Bearer tok'
        self.say(200 if ok else 401, dict(profile, uri='x') if ok else {'error': 'AuthMissing'})
    def do_POST(self):
        b = json.loads(self.rfile.read(int(self.headers['Content-Length']))); w = self.path.split('.')[-1]; calls.append((w, b))
        if w == 'createSession': return self.say(200, {'did': DID, 'handle': b['identifier'], 'accessJwt': 'tok'}) if b == {'identifier': 'bbs.bsky.social', 'password': PW} else self.say(401, {'error': 'AuthenticationRequired'})
        if self.headers.get('Authorization') != 'Bearer tok': return self.say(401, {'error': 'x'})
        if b['collection'] == 'app.bsky.actor.profile':
            if b['swapRecord'] != profile['cid']: return self.say(400, {'error': 'InvalidSwap'})
            profile['value'] = b['record']; return self.say(200, {})
        if mode['put'] != 200: return self.say(mode['put'], {'error': 'Oops'})
        posts[b['rkey']] = b['record']
        if mode['lost']: self.close_connection = True; return         # it arrived, but no answer
        self.say(200, {'uri': 'at://x'})
srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Mock); threading.Thread(target=srv.serve_forever, daemon=True).start()
B = D + '/PB'; L = B + '/LANG/ENGLISH'; shutil.rmtree(D, ignore_errors=True); os.makedirs(D); SO = B + '/DATA/SOCIAL/'
subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES'); os.makedirs(L + '/MENUS'); shutil.copy(TH + '/ENGLISH.TXT', L); subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 103 7 "sky" "" terminals=255\r\n2 103 7 "check" "check" terminals=255\r\n4 103 7 "read" "feed" terminals=255\r\n5 103 7 "write" "write" terminals=255\r\n3 94 7 "bluesky on" "mine" terminals=255\r\n9 9 7 "bye" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(b''.join(struct.pack('<Hhhh6sHBHHhh3x', l, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60) for l in (20, 255)))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '20', 'Night_Owl'], **q); subprocess.check_call([SN, 'adduser', B, 'Real Sysop', 'secret99', '255', 'Boss'], **q); subprocess.check_call([SN, 'adduser', B, 'Ann Ansi', 'secret99', '20', 'Annie', 'ansi'], **q)
base = open(B + '/PBX.INI').read() if os.path.exists(B + '/PBX.INI') else ''
def ini(t='', on='Yes', pw=PW): open(B + '/PBX.INI', 'w').write(base + '\n[Bluesky]\nEnabled = %s\nHandle = @bbs.bsky.social\nAppPassword = %s\nServer = http://127.0.0.1:%d\nTime = 00:00\nLink = https://bbs.test/\nLinkText = Telnet too\n%s' % (on, pw, srv.server_port, t))
def sky(*a): calls.clear(); posts.clear(); r = subprocess.run([SKY, '-D' + B, *a], capture_output=True, text=True, encoding='cp437', env=dict(os.environ, PBXSKY_TEST='1'), timeout=60); check(r.returncode in (0, 1), 'pbxsky ended with %d %s' % (r.returncode, r.stderr)); return r.stdout
waiting = lambda: glob.glob(SO + 'Q/*')
def call(name, steps, secs=8, pw=b'secret99', unseen=False, size='80:25'):
    """steps: (what to wait for, keys)"""
    a, b = socket.socketpair(); a.settimeout(.1)
    p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw:' + size], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **q); b.close(); out = ''
    def until(t, enter=False):
        g, n, end = b'', 0, time.time() + secs; plain = ''
        while not re.search(t, plain) and time.time() < end:
            try: x = a.recv(65536); n = 0
            except socket.timeout:
                n += 1
                if enter and n % 8 == 0: a.sendall(b'\r')
                continue
            except OSError: break
            if not x: break
            g += x; plain = re.sub(rb'\x1b\[[0-9;?]*[A-Za-z]', b'', g).decode('cp437')
            if b'\x1b[6n' in x: a.sendall(b'\x1b[25;80R')
        return plain
    try:
        until('last name:'); time.sleep(.2); a.sendall(name.encode() + b'\r'); until('assword'); time.sleep(.2); a.sendall(pw + b'\r')
        if pw != b'secret99': until('assword'); return ''
        if unseen: until('nvisibl'); time.sleep(.2); a.sendall(b'y')
        until('PICK-ONE:', True)
        for w, k in steps:
            time.sleep(.2); a.sendall(k); g = until(w); out += g
            if not re.search(w, g): print('   (waited in vain for %r: %r)' % (w, g[-300:])); break
        a.sendall(b'\r'); out += until('PICK-ONE:', True) if not out.rstrip().endswith('PICK-ONE:') else ''; a.sendall(b'9\r')
        try: p.wait(5)
        except subprocess.TimeoutExpired: pass
        return out
    finally: a.close(); p.kill(); p.wait()
try:
    # ---- off; a wrong password
    ini(on='No'); check('switched off' in sky() and not calls, 'off: nothing happens'); check('no Bluesky account' in call('Mia Mixed', [('no Bluesky', b'1\r')]), 'function 103 while it is off')
    ini(pw='wrong'); check("Can't log in" in sky('check'), 'check: a wrong password'); ini(); check('Logged in as bbs.bsky.social' in sky('check') and not posts and len(calls) == 1, 'check posts nothing')
    # ---- a caller's post waits for the sysop
    t = call('Mia Mixed', [('done\\.\\s+\\d+ $', b'1\r'), ('x\\.\\s+\\d+ $', b'Hello from <me> \x82 https://a.test/x.\r'), ('second\\s+\\d+ $', b'second\r'), ('sysop\\?', b'\r'), ('Thank', b'y')]); check('Thank you' in t and len(waiting()) == 1, 'a caller writes ' + t)
    check('1 waiting for the sysop' in sky('status') and 'Posted' not in sky() and not calls, 'it waits')
    check('waiting for your OK: 1' in call('Real Sysop', [('waiting for your OK: \\d', b'2\r')]), 'the sysop is told')
    t = call('Real Sysop', [('uit: ', b'1\r'), ('No posts', b'A')]); check('From: Night_Owl' in t and 'Hello from <me>' in t and 'Mia' not in t, 'the sysop sees it ' + t)
    t = sky(); p = list(posts.values()); check(len(p) == 1 and not waiting(), 'approved: it goes out ' + t); p = p[0] if p else {}
    check(p.get('text') == 'Hello from <me> \u00e9 https://a.test/x.\nsecond\n- Night_Owl, Test BBS' and p['$type'] == 'app.bsky.feed.post' and re.fullmatch(r'\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.000Z', p['createdAt']), 'the text %s' % p)
    f = p['facets'][0]; check(p['text'].encode()[f['index']['byteStart']:f['index']['byteEnd']] == b'https://a.test/x' and f['features'][0]['uri'] == 'https://a.test/x', 'an address can be clicked'); check(p['embed']['external'] == {'uri': 'https://bbs.test/', 'title': 'Test BBS', 'description': 'Telnet too'}, 'the card')
    v = profile['value']; check(v['labels']['values'] == [{'val': 'bot'}] and v['displayName'] == 'Mine' and v['avatar']['size'] == 12345678, 'the bot label, the rest stays %s' % v); check(open(SO + 'DID.TXT').read().strip() == DID, 'DID.TXT')
    sky(); check(not calls, 'then nothing any more')
    # ---- the sysop's own; deleting; three at most
    t = call('Real Sysop', [('No posts', b'1\r')]); check('No posts are waiting' in t and 'Up to' not in t, 'nothing waits: the sysop is told, no write screen ' + t)
    t = call('Real Sysop', [('done\\.\\s+300 $', b'5\r'), ('sysop\\s+\\d+ $', b'From the sysop\r'), ('Bluesky\\?', b'\r'), ('few minutes', b'y')]); check('few minutes' in t, "the sysop's own " + t)
    mode['lost'] = True; t = sky(); k1 = list(posts); check(len(waiting()) == 1 and 'again with the next run' in t, 'no answer: it stays ' + t); mode['lost'] = False; t = sky(); check(list(posts) == k1 and not waiting() and list(posts.values())[0]['text'] == 'From the sysop', 'sent again under the same name: no second one')
    check(not [c for c in calls if c[0] == 'GET'], 'the label only once')
    def put(i, text, state='wait', who='Night_Owl', owner='Mia Mixed'): open(SO + 'Q/3lb%s.POST' % (str(i) * 10), 'w').write('State=%s\nKind=caller\nWho=%s\nOwner=%s\nDate=2027-01-01 10:00\nText=%s\nEnd=\n' % (state, who, owner, text))
    for i in (2, 3, 4): put(i, 'n%d' % i)
    check('waiting already' in call('Mia Mixed', [('waiting already', b'1\r')]), 'not more than three')
    t = call('Real Sysop', [('uit: ', b'1\r'), ('uit: ', b'N'), ('Delete it', b'D'), ('uit: ', b'y'), ('uit: ', b'P')]); check([os.path.basename(x)[3] for x in sorted(waiting())] == ['2', '4'] and 'Post 2 of 3' in t, 'next, delete ' + t)
    # ---- a slip in the level that approves: callers still can't approve, and their posts wait
    for x in waiting(): os.remove(x)
    for bad in ('', 'abc', '0'):
        ini('ApproveLevel = %s\n' % bad); t = call('Mia Mixed', [('done\\.\\s+\\d+ $', b'1\r'), ('slip\\s+\\d+ $', b'slip\r'), ('sysop\\?', b'\r'), ('Thank', b'y')]); check('Thank you' in t and len(waiting()) == 1 and 'State=wait' in open(waiting()[0]).read(), 'ApproveLevel = "%s": %s' % (bad, t))
        t = call('Mia Mixed', [('done\\.\\s+\\d+ $', b'1\r')]); check('Approve' not in t, 'no list for a caller'); os.remove(waiting()[0])
    # ---- refused and errors
    for x in waiting(): os.remove(x)
    put(5, 'x', 'ok'); ini(pw='wrong'); sky(); n = len(calls); t = sky(); check(n == 1 and not calls and '1 posts wait' in t, 'a wrong password is tried once'); ini(); mode['put'] = 502; sky(); check(len(waiting()) == 1, 'their server is down'); mode['put'] = 400; check('Thrown away' in sky() and not waiting(), 'a post they refuse'); mode['put'] = 200
    open(SO + 'Q/3lb6666666666.POST', 'w').write('State=ok\nText=half'); sky(); check(not posts, 'a file that is being written'); os.remove(SO + 'Q/3lb6666666666.POST')
    for i in range(2, 8): put(i, 'm%d' % i, 'ok')
    sky(); check([p['text'] for p in posts.values()] == ['m2', 'm3', 'm4', 'm5', 'm6'], 'five a run, in order'); sky(); check(len(posts) == 1, 'the rest')
    # ---- announcements: nothing that is there already
    os.makedirs(B + '/F1'); os.makedirs(B + '/F2'); os.makedirs(B + '/F3'); os.makedirs(B + '/F4')
    rec = lambda name, path, lv, quiet=0: struct.pack('<80s80s80sH23xB', name, b'', path, lv, quiet)
    return_ = os.path.getsize(B + '/FILECFG.PRO') if os.path.exists(B + '/FILECFG.PRO') else 0
    open(B + '/FILECFG.PRO', 'wb').write(rec(b'Utilities', b'C:\\PB\\F1\\', 10) + rec(b'BBS - Cracks', b'C:\\PB\\F2\\', 10) + rec(b'Sysops', b'C:\\PB\\F3\\', 200) + rec(b'Simtel', b'C:\\PB\\F4\\', 10, 1))
    def files(d, *l):
        with open(B + '/%s/FILES.BBS' % d, 'a') as f: f.write(''.join(x + '\n' for x in l))
        for x in l:
            if x[0] not in ' +': open(B + '/%s/%s' % (d, x.split()[0]), 'w').write('x')
    files('F1', 'OLD.ZIP      [3] Old one', '+more'); all_ = 'AreaLevel = 20\nNewFiles = Yes\nBadges = Yes\nNewDoors = Yes\n'
    open(B + '/DATA/BADGES.TXT', 'w').write('20270101\tMia Mixed\tOld badge\n'); dl = B + '/DATA/DOORLIST.DAT'; open(dl, 'w').write('C\tRPG\t-\t1\t-\nG\tOld Game\tRPG\tAl\t-\t-\t-\t-\n')
    ini(all_); t = sky(); check('1 files are known' in t and not posts, 'what is there is not new ' + t)
    day = lambda: os.path.exists(SO + 'DAILY.TXT') and os.remove(SO + 'DAILY.TXT')
    files('F1', 'NEW.ZIP      [0] |12A new \x1b[1mtool', '+second line'); files('F2', 'CRK.ZIP      crack'); files('F3', 'SECRET.ZIP   x'); files('F4', 'QUIET.ZIP    New files = No'); open(B + '/F1/FILES.BBS', 'a').write('GONE.ZIP  not there\n')
    open(B + '/DATA/BADGES.TXT', 'a').write('20270101\tMia Mixed\tRegular\n'); open(dl, 'a').write('G\tNew Game\tRPG\tBo\t-\t-\t-\t-\nG\tHigh\tRPG\tBo\ts200\t-\t-\t-\nC\tHid\t-\t1\tH\nG\tHidden\tRPG\tBo\t-\t-\t-\t-\n')
    check(not sky() or not posts, 'once a day'); t = sky('preview'); check('NEW.ZIP: A new tool' in t and not posts and not waiting(), 'preview ' + t)
    # a write error: nothing is lost, nothing comes twice
    day(); os.rename(SO + 'Q', D + '/aside'); open(SO + 'Q', 'w').close(); t = sky(); check(t.count('again with the next run') == 3 and not posts and not os.path.exists(SO + 'DAILY.TXT'), 'no queue: ' + t); os.remove(SO + 'Q'); os.rename(D + '/aside', SO + 'Q')
    os.makedirs(SO + 'FILES.TXT.new'); t = sky(); got_ = [p['text'] for p in posts.values()]; check("can't write FILES.TXT; again" in t and len(got_) == 2 and not glob.glob(SO + 'Q/*') and not os.path.exists(SO + 'DAILY.TXT'), 'no list of files: ' + t); os.rmdir(SO + 'FILES.TXT.new')
    open(SO + 'Q/3lb7777777777.HOLD', 'w').write('State=ok\nText=half\nEnd=\n'); day(); sky(); check(not glob.glob(SO + 'Q/*'), 'a held one is cleaned up'); posts.update({str(i): {'text': x} for i, x in enumerate(got_)})
    t = sorted(p['text'] for p in posts.values()); check(t == ['1 new file on Test BBS:\nNEW.ZIP: A new tool', 'New badges for callers of Test BBS:\nNight_Owl: Regular', 'New to play on Test BBS:\nNew Game by Bo'], 'the three %s' % t)
    day(); sky(); check(not posts, 'not twice'); os.rename(B + '/F1/NEW.ZIP', B + '/F3/NEW.ZIP'); files('F3', 'NEW.ZIP moved'); day(); sky(); check(not posts, 'moved is not new')
    # the date, size and counter a list can have before the text don't go out; other numbers and brackets are text
    files('F1', 'GEMS.ZIP 01-01-2027  29767196 [0] Gems v1.1.1', 'SIZE.ZIP 2048 [12] With a size', 'TEN.ZIP 10 games', 'DAY.ZIP 12-24-1994 Christmas disk', 'TAG.ZIP [2b] tagged', 'BARE.ZIP 01-01-2027  5 [3]')
    day(); sky(); t = [p['text'] for p in posts.values()]; check(t == ['6 new files on Test BBS:\nGEMS.ZIP: Gems v1.1.1\nSIZE.ZIP: With a size\nTEN.ZIP: 10 games\nDAY.ZIP: 12-24-1994 Christmas disk\nTAG.ZIP: [2b] tagged\nBARE.ZIP'], 'only the description %s' % t)
    files('F1', *['F%03d.ZIP      Number %d %s' % (i, i, 'long ' * 9) for i in range(30)]); day(); sky(); t = [p['text'] for p in posts.values()]; check(len(t) == 1 and t[0].startswith('30 new files') and re.search(r'\n\.\.\. and \d+ more$', t[0]) and len(t[0]) <= 300, 'a lot %s' % t)
    ini(all_ + 'AskFirst = Yes\n'); files('F1', 'ASK.ZIP x'); day(); sky(); check(not posts and len(waiting()) == 1, 'asked first'); os.remove(waiting()[0])
    # ---- logons and logoffs: only of who wants it
    came = lambda: sorted(re.search('Kind=(.*)', open(x).read())[1] + re.search('Who=(.*)', open(x).read())[1] for x in glob.glob(SO + 'Q/*.CALL')); both = 'Logon = Yes\nLogoff = Yes\n'; text = lambda: [p['text'] for p in posts.values()]
    ini(both); call('Mia Mixed', []); check(not came(), 'not asked for: nothing'); t = call('Mia Mixed', [('Bluesky: On', b'3\r')]); check('My logons and logoffs on Bluesky' in t and came() == ['offNight_Owl'], 'switched on %s %s' % (came(), t))
    sky(); check(text() == ['Night_Owl logged off from Test BBS'] and not came(), 'a logoff %s' % text())
    call('Mia Mixed', []); check(came() == ['offNight_Owl', 'onNight_Owl'], 'both %s' % came()); sky('preview'); check(len(came()) == 2, 'preview keeps them'); sky(); check(text() == ['Night_Owl logged on to Test BBS'] and not came(), 'a logon; the second logoff within the hour is left out %s' % text())
    call('Mia Mixed', []); sky(); check(not posts and not came(), 'again within the hour')
    call('Mia Mixed', [], pw=b'wrong'); check(not came(), 'a wrong password'); ini(both + 'CallLevel = 25\n'); call('Mia Mixed', []); check(not came(), 'the level'); ini(both + 'CallLevel = x\n'); call('Mia Mixed', []); check(not came(), 'a level that is none')
    ini('Logon = Yes\n'); call('Mia Mixed', []); check(came() == ['onNight_Owl'], 'logons only'); sky(); ini(both + '[Login]\nInvisibleLevel = 20\n'); call('Mia Mixed', [], unseen=True); check(not came(), 'an invisible caller'); ini(); call('Mia Mixed', []); check(not came(), 'off')
    def tid(t):
        v, o = int(t * 1e6) << 10, ''
        for i in range(13): o = '234567abcdefghijklmnopqrstuvwxyz'[v & 31] + o; v >>= 5
        return o
    def ev(who, kind='on', ago=5): time.sleep(.002); n = SO + 'Q/%s.CALL' % tid(time.time() - ago); open(n, 'w').write('State=ok\nKind=%s\nWho=%s\nText=-\nEnd=\n' % (kind, who)); return n
    ini(both); os.remove(SO + 'CALLS.TXT'); ev('Ann'); ev('Bob', ago=4); ev('Ann', 'off', 3); ev('Ann', ago=2); ev('Old', ago=2400); sky(); check(text() == ['Callers of Test BBS:\nAnn logged on\nBob logged on\nAnn logged off'] and not came(), 'one post for all %s' % text())
    n = ev('Cid'); keep = open(n).read(); sky(); check(text() == ['Cid logged on to Test BBS'], 'Cid'); open(n, 'w').write(keep); ini(both + 'CallGap = 0\n'); sky(); check(not posts and not came(), 'the same one again, after a crash'); ev('Cid'); sky(); check(len(posts) == 1, 'no gap')
    ini(both + 'CallsPerDay = 3\n'); ev('Dan'); t = sky(); check(not posts and not came() and '3 posts today already' in t, 'enough for a day ' + t); ini(both); os.makedirs(SO + 'CALLS.TXT.new'); ev('Eve'); sky(); check(not posts and came() == ['onEve'], 'a write error'); os.rmdir(SO + 'CALLS.TXT.new'); sky(); check(len(posts) == 1, 'then it goes')
    open(SO + 'Q/%s.POST' % tid(time.time() - 4000), 'w').write('State=ok\nKind=calls\nText=late\nEnd=\n'); sky(); check(not posts and not waiting(), 'an hour old: thrown away')
    # ---- what is on the account, for callers to read
    rows = lambda t: [x.rstrip() for x in re.split('[\r\n]+', t)]
    def rec_(i, text, ago, **k): return {'uri': 'at://%s/app.bsky.feed.post/%s' % (DID, tid(time.time() - ago)), 'value': dict(k, text=text)}
    link = lambda t, seen, uri: {'index': {'byteStart': len(t[:t.index(seen)].encode()), 'byteEnd': len(t[:t.index(seen)].encode()) + len(seen.encode())}, 'features': [{'$type': 'app.bsky.richtext.facet#link', 'uri': uri}]}
    ini(); mode['feed'] = 502; os.path.exists(SO + 'FEED.TXT') and os.remove(SO + 'FEED.TXT'); t = sky(); check("Can't read the account's posts" in t and not os.path.exists(SO + 'FEED.TXT'), 'no answer ' + t)
    t = call('Mia Mixed', [('no posts to show', b'4\r')]); check('no posts to show' in t, 'nothing yet ' + t)
    a = 'Party \U0001f389\U0001f3fb now \u2764\ufe0f caf\u00e9 \x1b[2J|12x bbs.test/a/lo... and here'
    mode['feed'] = 200; feeds.clear(); records[:] = [rec_(1, a, 60, facets=[link(a, 'bbs.test/a/lo...', 'https://bbs.test/a/long/one'), link(a, 'here', 'https://b.test/'), {'index': {'byteStart': 5, 'byteEnd': 9999}, 'features': [{'$type': 'app.bsky.richtext.facet#link', 'uri': 'https://bad.test/'}]}]),
        rec_(2, 'Oldest', 7200, embed={'$type': 'app.bsky.embed.external', 'external': {'uri': 'https://bbs.test/'}}), rec_(3, '\U0001f600', 3600, embed={'$type': 'app.bsky.embed.images', 'images': [{'alt': 'A cat'}, {'alt': ''}]}),
        rec_(4, 'to somebody', 30, reply={'parent': {'uri': 'at://did:plc:other/app.bsky.feed.post/3aaaaaaaaaaaa'}}), rec_(5, 'to ourselves', 40, reply={'parent': {'uri': 'at://%s/app.bsky.feed.post/3aaaaaaaaaaaa' % DID}}), {'uri': 'x'}, {}]
    t = sky(); check(len(feeds) == 1 and 'repo=bbs.bsky.social&collection=app.bsky.feed.post' in feeds[0][0] and feeds[0][1] is None and not calls, 'read without a login %s' % feeds)
    t = call('Mia Mixed', [('Oldest[^$]*?nter', b'4\r')]); i = [t.find(x) for x in ('Our posts on Bluesky', 'bbs.bsky.social', 'to ourselves', 'Party now caf\u00e9 [2J|12x https://bbs.test/a/long/one and here', '(https://b.test/)', '[Picture: A cat]', '[Picture]', 'Oldest')]
    check(-1 not in i and i == sorted(i) and time.strftime('%Y-%m-%d %H:', time.localtime(time.time() - 7200)) in t and 'somebody' not in t and '?' not in t[i[0]:i[-1]] and 'bad.test' not in t and 'As of' not in t and t.count('https://bbs.test/') == 1, 'the posts %s %s' % (i, t))
    n = len(feeds); mode['feed'] = 200; records.pop(0); old = records[:]; sky(); check('Party' not in call('Mia Mixed', [('Oldest', b'4\r')]), 'deleted over there'); check(len(feeds) == n + 1, 'callers never ask Bluesky')
    mode['feed'] = 502; sky(); records[:] = []; check('Oldest' in open(SO + 'FEED.TXT').read(), 'no answer: the last known stay'); x = open(SO + 'FEED.TXT').read(); open(SO + 'FEED.TXT', 'w').write(re.sub('Time=\\d+', 'Time=%d' % (time.time() - 9000), x)); t = call('Mia Mixed', [('Oldest', b'4\r')]); check(time.strftime('As of %Y-%m-%d', time.localtime(time.time() - 9000)) in t, 'old ones say so ' + t)
    mode['feed'] = 200; records[:] = [rec_(i, 'P%02d ' % i + 'word ' * 50, 100 + i) for i in range(30)]; check('Callers can see 20 posts' in sky('check') and 'Oldest' in open(SO + 'FEED.TXT').read(), 'check keeps nothing'); sky(); t = open(SO + 'FEED.TXT').read(); check(t.count('Post=') == 20 and 'P19' in t and 'P20' not in t, 'the newest 20')
    for who, size, w in (('Ann Ansi', '80:25', 80), ('Ann Ansi', '40:25', 40), ('Mia Mixed', '80:25', 80)):
        t = call(who, [('More|ore', b'4\r'), ('More|ore', b'\r'), ('PICK-ONE:', b'n')], size=size); r_ = rows(t); check(max(map(len, r_)) <= w and 'P00' in t and 'P19' not in t and 15 <= len(r_[:[i for i, x in enumerate(r_) if 'ore' in x][0]]) <= 25, '%s %s: page by page, %d wide %s' % (who, size, max(map(len, r_)), t[-900:]))
    os.makedirs(L + '/TXTFILES', exist_ok=True); open(L + '/TXTFILES/SKY_FEED.ANS', 'w').write('Our own heading\r\n'); t = call('Ann Ansi', [('P00', b'4\r'), ('PICK-ONE:', b'n')]); check('Our own heading' in t and 'Our posts on' not in t, "the theme's heading " + t); os.remove(L + '/TXTFILES/SKY_FEED.ANS')
    ini(on='No'); check('no Bluesky account' in call('Mia Mixed', [('no Bluesky', b'4\r')]), 'reading while it is off'); ini('[Login]\nAskSocial = Yes\n'); t = call('Mia Mixed', [('off for you', b'4\r')]); check('P00' not in t and 'off for you' in t, 'without the flag ' + t); records[:] = []; ini(); sky()
    # ---- a name of its own: Bluesky asks the web server whose it is
    with socket.socket() as k: k.bind(('127.0.0.1', 0)); port = k.getsockname()[1]
    shutil.copytree(SRC + '/web', B + '/WEB'); open(B + '/PBX.INI', 'a').write('[Web]\nPages = %s/WEB/PAGES\n' % B)
    w = subprocess.Popen([WEB, '-D' + B, '-P%d' % port], env=dict(os.environ, PBXWEB_KEY='k'), stderr=subprocess.DEVNULL, **q); r = ''
    try:
        for i in range(50):
            try: r = urllib.request.urlopen(urllib.request.Request('http://127.0.0.1:%d/.well-known/atproto-did' % port, headers={'X-Pbx-Key': 'k', 'X-Pbx-Peer': '10.0.0.1', 'X-Pbx-Tls': '1'}), timeout=3).read(); break
            except OSError as e: r = e; time.sleep(.1)
    finally: w.terminate(); w.wait()
    check(r == DID.encode(), 'the web server answers %r' % r)
    # ---- texts at set times
    now = time.localtime(time.time() - 60); hm = time.strftime('%H:%M', now); wd = 'Sun Mon Tue Wed Thu Fri Sat'.split()[(now.tm_wday + 1) % 7]; other = 'Sun Mon Tue Wed Thu Fri Sat'.split()[(now.tm_wday + 2) % 7]
    ini('Say = %s,%s %s Come and play!\nSay = %s %s not today\nSay = Daily\n' % (other, wd, hm, other, hm)); t = sky(); check([p['text'] for p in posts.values()] == ['Come and play!'] and 'it is <days>' in t, 'a text %s %s' % (t, posts)); sky(); check(not posts, 'once')
    logs = b''.join(open(f, 'rb').read() for f in glob.glob(B + '/**/*.*', recursive=True) if os.path.isfile(f) and not f.endswith('PBX.INI')); check(b'SECRET\n' not in logs and PW.encode() not in logs and b'tok"' not in logs, 'the app password is in no file but PBX.INI')
finally: srv.shutdown()
print('%d failed' % fails if fails else 'ok'); sys.exit(1 if fails else 0)
