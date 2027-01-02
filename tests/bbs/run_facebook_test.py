#!/usr/bin/env python3
"""The board's Facebook Page (docs/FACEBOOK.md): menu function 105 in the real pbx, and pbxface against a mock Graph API.
run_facebook_test.py pbx pbxface pbxtext smoke_import smoke_news source-folder scratch"""
import glob, http.server, json, os, re, shutil, socket, struct, subprocess, sys, threading, time, urllib.parse
PBX, FACE, TXT, SI, SN, SRC, D = [os.path.abspath(a) for a in sys.argv[1:8]]; TH = SRC + '/themes/ENGLISH'
q = dict(stdout=subprocess.DEVNULL); fails = 0
for k in list(os.environ):
    if k.lower().endswith('_proxy'): del os.environ[k]
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL ' + what, flush=True)
PT = 'PAGE-SECRET-TOKEN-123456'; UT = 'USER-SECRET-SHORT-12345'; LT = 'USER-SECRET-LONG-123456'; AS = 'app-secret-SECRET-1'; PAGE = '1000'
iso = lambda ago=0: time.strftime('%Y-%m-%dT%H:%M:%S+0000', time.gmtime(time.time() - ago))
posts = []; comments = []; talks = []; calls = []; hidden = []; number = [0]; m = {}; pages = [{'id': PAGE, 'name': 'Shadow | BBS', 'username': 'shadowbbs', 'access_token': PT}]
def reset(): m.clear(); m.update(fail={}, lost=None)
reset()
err = lambda code, sub=0, msg='Oops': {'error': {'message': msg, 'type': 'OAuthException', 'code': code, 'error_subcode': sub}}
class Mock(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def say(self, v, c=None):
        b = json.dumps(v).encode(); self.send_response(c or (400 if 'error' in v else 200)); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        u = urllib.parse.urlsplit(self.path); self.go('GET', u.path, dict(urllib.parse.parse_qsl(u.query)))
    def do_POST(self):
        if '?' in self.path: return self.say(err(100, 0, 'a token in the address of a POST'))
        self.go('POST', self.path, dict(urllib.parse.parse_qsl(self.rfile.read(int(self.headers['Content-Length'])).decode())))
    def go(self, how, path, a):
        v, _, p = path[1:].partition('/'); tok = a.pop('access_token', ''); calls.append((how, p, a))
        if v != 'v26.0': return self.say(err(2500))
        for k, e in m['fail'].items():
            if re.search(k, how + ' ' + p): return self.say(e) if e else self.say({'x': 1}, 502)
        if p == 'oauth/access_token': return self.say({'access_token': LT} if a == {'grant_type': 'fb_exchange_token', 'client_id': '77', 'client_secret': AS, 'fb_exchange_token': UT} else err(1))
        if p == 'debug_token':
            if tok not in ('77|' + AS, PT): return self.say(err(190))
            t = a['input_token']; return self.say({'data': {'type': 'PAGE' if t == PT else 'USER', 'is_valid': t in (UT, PT), 'expires_at': 0 if t == PT else 1900000000, 'scopes': ['pages_manage_posts', 'pages_read_engagement']}})
        if p == 'me/accounts': return self.say({'data': pages} if tok == LT else err(190))
        if p == 'me' and tok in (UT, LT): return self.say(err(100, 0, 'Tried accessing nonexisting field (category)'))
        if tok != PT: return self.say(err(190, 463, 'Bad token ' + tok))
        if p == 'me': return self.say({'id': PAGE, 'name': 'Shadow | BBS', 'category': 'Games'})
        if how == 'GET' and p == PAGE + '/published_posts':
            if 'comments' in a['fields']: return self.say({'data': [{'id': x['id'], 'message': x['message'], 'comments': {'data': [c for c in comments[::-1] if c['post'] == x['id']]}} for x in posts[::-1]]})
            return self.say({'data': posts[::-1][:int(a['limit'])]})
        if how == 'GET' and p == PAGE + '/conversations': return self.say({'data': [t for t in talks if a.get('user_id') in (None, t['who'])]})
        if how == 'GET' and p.endswith('/comments'): return self.say({'data': [c for c in comments[::-1] if c.get('parent') == p.split('/')[0]]})
        if how != 'POST': return self.say(err(100))
        number[0] += 1; i = str(number[0]); r = {'id': PAGE + '_' + i}
        if p == PAGE + '/feed':
            if 'bad' in a.get('link', ''): return self.say(err(1609005))
            posts.append({'id': PAGE + '_' + i, 'message': a['message'].strip(), 'link': a.get('link'), 'created_time': iso()})
        elif p == PAGE + '/messages':
            to = json.loads(a['recipient'])['id']; t = [t for t in talks if t['who'] == to][0]; r = {'recipient_id': to, 'message_id': 'm_' + i}
            t['messages']['data'].insert(0, {'id': 'm_' + i, 'message': json.loads(a['message'])['text'], 'created_time': iso(), 'from': {'id': PAGE}}); check(a['messaging_type'] == 'RESPONSE', 'messaging_type')
        elif p.endswith('/comments'): c = p.split('/')[0]; comments.append({'id': 'c' + i, 'post': [x for x in comments if x['id'] == c][0]['post'], 'parent': c, 'message': a['message'], 'created_time': iso(), 'from': {'id': PAGE, 'name': 'me'}}); r = {'id': 'c' + i}
        elif a == {'is_hidden': 'true'}: hidden.append(p); r = {'success': True}
        else: return self.say(err(100))
        if m['lost'] and re.search(m['lost'], p): self.close_connection = True; return        # it arrived, but no answer
        self.say(r)
srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Mock); threading.Thread(target=srv.serve_forever, daemon=True).start()
B = D + '/PB'; L = B + '/LANG/ENGLISH'; shutil.rmtree(D, ignore_errors=True); os.makedirs(D); SO = B + '/DATA/FACEBOOK/'
subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES'); os.makedirs(L + '/MENUS'); shutil.copy(TH + '/ENGLISH.TXT', L); subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 105 7 "face" "" terminals=255\r\n2 105 7 "check" "check" terminals=255\r\n4 105 7 "read" "feed" terminals=255\r\n5 105 7 "write" "write" terminals=255\r\n3 105 7 "answers" "in" terminals=255\r\n9 9 7 "bye" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(b''.join(struct.pack('<Hhhh6sHBHHhh3x', l, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60) for l in (20, 255)))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '20', 'Night_Owl'], **q); subprocess.check_call([SN, 'adduser', B, 'Real Sysop', 'secret99', '255', 'Boss'], **q); subprocess.check_call([SN, 'adduser', B, 'Ann Ansi', 'secret99', '20', 'Annie', 'ansi'], **q); subprocess.check_call([SN, 'adduser', B, 'Ed Ansi', 'secret99', '255', 'Eddie', 'ansi'], **q)
base = open(B + '/PBX.INI').read() if os.path.exists(B + '/PBX.INI') else ''
def ini(t='', on='Yes', tok=PT): open(B + '/PBX.INI', 'w', newline='').write(base + '\n[Facebook]\nEnabled = %s\nToken = %s\nServer = http://127.0.0.1:%d\nTime = 00:00\nLink = https://bbs.test/\n%s' % (on, tok, srv.server_port, t))
outs = []
def face(*a, read=False, code=(0, 1)):
    calls.clear()
    if read and os.path.exists(SO + 'FEED.TXT'): os.remove(SO + 'FEED.TXT')
    r = subprocess.run([FACE, '-D' + B, *a], capture_output=True, text=True, encoding='cp437', env=dict(os.environ, PBXFACE_TEST='1'), timeout=60); check(r.returncode in code, 'pbxface ended with %d %s' % (r.returncode, r.stderr)); outs.append(r.stdout + r.stderr); return r.stdout
waiting = lambda ext='POST': sorted(glob.glob(SO + 'Q/*.' + ext)); sent = lambda: [x['message'] for x in posts]
def older(s=300):                                           # as if the file had been tried a while ago
    for f in waiting(): t = open(f, newline='', encoding='cp437').read(); open(f, 'w', newline='', encoding='cp437').write(re.sub('Tried=(\\d+)', lambda x: 'Tried=%d' % (int(x[1]) - s), t))
made = [0]
def put(i, text, state='ok', kind='caller', extra=''): made[0] += 1; open(SO + 'Q/3lb%s%s.POST' % (str(i) * 9, 'abcdefghijklmnopqrstuvwxyz'[made[0]]), 'w').write('State=%s\nKind=%s\nWho=Night_Owl\nOwner=Mia Mixed\nDate=2027-01-01 10:00\n%sText=%s\nEnd=\n' % (state, kind, extra, text))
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
    # ---- off; setup: from the short token to the Page's own
    ini(on='No'); check('switched off' in face() and not calls, 'off: nothing happens'); check('no Facebook Page' in call('Mia Mixed', [('no Facebook', b'1\r')]), 'function 105 while it is off')
    ini(tok=''); check('Fill in App ID' in face('setup') and not calls, 'setup without anything'); check('no token yet' in face('check'), 'check without a token')
    full = 'AppID = 77\nAppSecret = %s\n' % AS; ini(full, tok=UT); check('token of a person' in face('check'), "check with a person's token")
    pages.append({'id': '2', 'name': 'Other', 'access_token': 'x'}); t = face('setup'); check('Which Page' in t and 'shadowbbs' in t and 'Other' in t, 'two Pages ' + t)
    ini(full + 'Page = https://www.facebook.com/ShadowBBS/\n; a note\n[Other]\nToken = mine\n', tok=UT); x = open(B + '/PBX.INI').read(); t = face('setup'); y = open(B + '/PBX.INI').read()
    check('Done.' in t and 'Shadow ! BBS' in t and 'pages_read_user_content    NO' in t and 'no end date' in t, 'setup ' + t); check(y == x.replace('[Facebook]\n', '[Facebook]\nToken = %s\n' % PT).replace('Token = %s\n' % UT, '').replace('AppSecret = %s\n' % AS, ''), 'only the token and the secret change in PBX.INI %r' % y)
    m['fail'] = {'debug_token': err(190)}; ini(full, tok=UT); check("doesn't know this App" in face('setup') and UT in open(B + '/PBX.INI').read(), 'a wrong secret'); reset(); pages.pop()
    ini(); t = face('check'); check('Connected to the Page "Shadow ! BBS"' in t and not posts and not [c for c in calls if c[0] == 'POST'], 'check posts nothing ' + t)
    t = call('Real Sysop', [('No posts', b'1\r')]); check('No posts are waiting' in t and 'Up to' not in t, 'nothing waits: the sysop is told, no write screen ' + t)
    t = call('Real Sysop', [('done\\.\\s+\\d+ $', b'5\r')]); check('Up to' in t, 'write is the write screen for the sysop too ' + t)
    # ---- a caller's post waits for the sysop
    t = call('Mia Mixed', [('done\\.\\s+\\d+ $', b'1\r'), ('x\\.\\s+\\d+ $', b'Hello & <me> 100% \x82 +1.\r'.replace(b'+1.', b'x.')), ('second\\s+\\d+ $', b'second\r'), ('sysop\\?', b'\r'), ('Thank', b'y')]); check('Thank you' in t and 'Facebook Page' in t and len(waiting()) == 1, 'a caller writes ' + t)
    n = re.search(r'Up to\s+(\d+)', t); check(n and int(n[1]) > 999 and re.search(r'done\.\s+%s ' % n[1], t), 'the counter beside the line has all its digits ' + t)
    face(); check(not posts, 'it waits'); check('for Facebook waiting for your OK: 1' in call('Real Sysop', [('waiting for your OK: \\d', b'2\r')]), 'the sysop is told')
    t = call('Real Sysop', [('uit: ', b'1\r'), ('No posts', b'A')]); check('From: Night_Owl' in t and 'Mia' not in t, 'the sysop sees it ' + t); t = face()
    check(sent() == ['Hello & <me> 100% \u00e9 x.\nsecond\n- Night_Owl, Test BBS'] and posts[0]['link'] == 'https://bbs.test/' and not waiting(), 'approved: it goes out %s %s' % (posts, t)); face(); check(len(posts) == 1 and not [c for c in calls if c[0] == 'POST'], 'then nothing')
    check('facebook.com/' + posts[0]['id'] in open(SO + 'SENT.TXT').read(), 'SENT.TXT'); check(not os.path.exists(B + '/DATA/SOCIAL/Q') or not os.listdir(B + '/DATA/SOCIAL/Q'), 'nothing in the folder of Bluesky')
    # ---- the editor of callers with a screen: lines wrap, only Enter ends a paragraph
    posts.clear(); text = lambda: [l[5:-1] for l in open(waiting()[0], encoding='cp437') if l.startswith('Text=')]
    long = ' '.join('word%d' % i for i in range(1, 31)); left = 1500 - len('\n- Annie, Test BBS')
    def n(k): return '(?<!\\d)%d characters left' % k
    def drop(): [os.remove(f) for f in waiting()]
    t = call('Ann Ansi', [(n(left), b'1\r'), (n(left - len(long)), long.encode()), (n(left - len(long) - 1), b'\r'), (n(left - len(long) - 8), b'\x82nd one'), ('sysop\\?', b'\x1a'), ('Thank', b'y')])
    check('\x1a' not in t and '\x07' not in t, 'no codes on the screen'); check(text() == [long, '\u00e9nd one', '- Annie, Test BBS'] and 'Everybody on the internet' in t and 'An empty line' not in t, 'a wrapped paragraph is one %s %s' % (text(), t)); drop()
    # words put in at the start move on through the paragraph; Backspace at the start of a line joins; a word longer than a line; no empty ends
    w = 'x' * 200
    call('Ann Ansi', [(n(left), b'1\r'), (n(left - len(long)), long.encode()), (n(left - len(long) - 7), b'\x1b[A\x1b[A\x1b[A\x1b[HBefore '), (n(left - len(long) - 8), b'\x1b[B\x1b[B\x1b[B\x1b[B\x1b[F\r'), (n(left - len(long) - 8 - len(w)), w.encode()), (n(left - len(long) - 11 - len(w)), b'\r\r\r'), ('sysop\\?', b'\x1a'), ('Thank', b'y')])
    check(text() == ['Before ' + long, w, '- Annie, Test BBS'], 'typed in between %s' % text()); drop()
    call('Ann Ansi', [(n(left), b'1\r'), (n(left - 7), b'one\rtwo'), (n(left - 6), b'\x1b[H\x08'), (n(left - 7), b' '), ('sysop\\?', b'\x1a'), ('Thank', b'y')]); check(text() == ['one two', '- Annie, Test BBS'], 'joined %s' % text()); drop()
    call('Ann Ansi', [(n(left), b'1\r'), (n(left - 400), b'a' * 400), (n(left - 800), b'b' * 400), (n(left - 1200), b'c' * 400), (n(0), b'd' * 400), ('More', b'\x1a'), ('sysop\\?', b'y'), ('Thank', b'y')]); check(sum(map(len, text())) + 1 == 1500, 'not more than fits'); drop()
    t = call('Ann Ansi', [(n(left), b'1\r'), (n(left - 5), b'never'), ('Continue[^$]*Abort', b'\x1b'), ('Yes', b'A'), ('PICK', b'Y')]); check(not waiting() and 'Quote Message' not in t and 'Subject' not in t.split('Continue')[-1], 'aborted ' + t)
    put(2, long + '\nText=second', 'wait'); t = call('Ed Ansi', [('uit: ', b'1\r'), ('characters left', b'E'), ('characters left', b'New '), ('uit: ', b'\x1a')]); check(text() == ['New ' + long, 'second'], "the sysop's other words start with the post %s %s" % (text(), t)); drop()
    # ---- never twice
    posts.clear(); put(2, 'lost one'); m['lost'] = 'feed'; t = face(); check(len(posts) == 1 and len(waiting()) == 1 and 'looks whether it arrived' in t, 'the answer is lost ' + t); reset()
    face(); check(len(posts) == 1 and not [c for c in calls if c[0] == 'POST'], 'not before it can be seen'); older(); m['fail'] = {'GET 1000/pub': err(2)}; t = face(); check(len(posts) == 1 and len(waiting()) == 1 and "can't be read" in t, 'the Page is unreadable: it waits'); reset()
    t = face(); check(len(posts) == 1 and not waiting() and 'had arrived' in t, 'found on the Page: not again ' + t)
    put(3, 'lost one'); m['lost'] = 'feed'; face(); reset(); posts.pop(); older(); face(); check(sent() == ['lost one'] * 2 and not waiting(), 'the older one with the same words is another: sent %s' % sent())
    put(4, 'down'); m['fail'] = {'POST': None}; face(); check(len(waiting()) == 1 and len(posts) == 2, 'their server is down'); reset(); older(); face(); check(sent()[-1] == 'down' and not waiting(), 'sent once it is up')
    put(5, 'kept'); kept = waiting()[0]; keep = open(kept).read(); face(); n = len(posts); open(SO + 'Q/' + os.path.basename(kept), 'w').write(keep); face(); check(len(posts) == n and not waiting(), 'a file that came back')
    os.rename(SO + 'SENT.TXT', D + '/sent'); os.makedirs(SO + 'SENT.TXT'); put(6, 'no list'); t = face(); check(len(posts) == n and len(waiting()) == 1, 'SENT.TXT unreadable: nothing is sent ' + t); os.rmdir(SO + 'SENT.TXT'); os.rename(D + '/sent', SO + 'SENT.TXT')
    tmp = waiting()[0] + '.tmp'; os.makedirs(tmp); t = face(); check(len(posts) == n and 'not sent' in t, "can't note that it is tried: not sent " + t); os.rmdir(tmp); face(); check(len(posts) == n + 1, 'then it goes')
    # ---- refused
    put(2, 'x'); m['fail'] = {'POST': err(506)}; t = face(); check('Thrown away' in t and not waiting(), 'the same again'); m['fail'] = {'POST': err(100, 0, 'No |12good')}; put(2, 'not good'); face(); check('State=wait' in open(waiting()[0], encoding='cp437').read(), 'back to the sysop'); reset()
    t = call('Real Sysop', [('uit: ', b'1\r'), ('No posts', b'A')]); check("didn't take it: No" in t and 'not good' in t, 'the sysop sees why ' + t); n = len(posts); face(); check(len(posts) == n + 1 and not waiting(), 'approved again')
    put(2, 'badlink'); ini('Link = https://bad.test/\n'); open(B + '/PBX.INI', 'a').close(); s = open(B + '/PBX.INI').read().replace('Link = https://bbs.test/\n', ''); open(B + '/PBX.INI', 'w').write(s); face(); check(posts[-1]['message'] == 'badlink' and posts[-1]['link'] is None, 'a link they refuse'); ini()
    put(2, 'throttle'); m['fail'] = {'POST': err(4)}; face(); reset(); face(); check(len(waiting()) == 1 and not calls, 'too many calls: an hour of rest'); os.remove(SO + 'STOP.TXT'); face(); check(not waiting(), 'after that')
    put(2, 'old token'); ini(tok='WRONG-SECRET-9999'); face(); n = len(calls); t = face(); check(n == 1 and not calls, 'a refused token is tried once'); t = call('Real Sysop', [('Facebook: [^$]*?nter', b'2\r')]); check('Bad token ...' in t and 'WRONG-SECRET' not in t, 'the sysop is told, without the token ' + t); check('Bad token' not in call('Mia Mixed', []), 'callers are not'); ini(); face(read=True); check(not waiting() and not os.path.exists(SO + 'TROUBLE.TXT'), 'a new token counts at once')
    # ---- announcements, each with its own switch; the news always waits
    os.makedirs(B + '/F1'); open(B + '/FILECFG.PRO', 'wb').write(struct.pack('<80s80s80sH23xB', b'Utilities', b'', b'C:\\PB\\F1\\', 10, 0)); nf = B + '/DATA/NEWS.TXT'
    def add(*l): open(B + '/F1/FILES.BBS', 'a').write(''.join(x + '\n' for x in l)); [open(B + '/F1/' + x.split()[0], 'w').write('x') for x in l]
    def news(t): open(nf, 'w', encoding='cp437', newline='').write(t); os.utime(nf, (time.time() - 1000,) * 2)
    add('OLD.ZIP Old'); news('\u2554\u2550\u2550\u2557\r\n\u2551 |15Old news|CR \u2551\r\n'); open(B + '/DATA/BADGES.TXT', 'w').write('20270101\tMia Mixed\tOld badge\n'); al = 'AreaLevel = 20\nNewFiles = Yes\nBadges = Yes\nNews = Yes\nLogon = Yes\n'; posts.clear(); ini(al); face(); check(not posts and not waiting(), 'what is there is not new')
    add('NEW.ZIP A tool'); open(B + '/DATA/BADGES.TXT', 'a').write('20270101\tMia Mixed\tRegular\n'); news('\u2554\u2550\u2550\u2557\r\n\u2551 |14Party on Friday|CR \u2551\r\n\u2551 |15Old news|CR \u2551\r\n'); os.path.exists(SO + 'DAILY.TXT') and os.remove(SO + 'DAILY.TXT'); t = face()
    check(sorted(sent()) == ['1 new file on Test BBS:\nNEW.ZIP: A tool', 'New badges for callers of Test BBS:\nNight_Owl: Regular'], 'files and badges %s %s' % (sent(), t)); w = [open(x).read() for x in waiting()]; check(len(w) == 1 and 'Kind=news' in w[0] and 'Text=Party on Friday\nEnd' in w[0] and 'State=wait' in w[0], 'news waits %s' % w)
    face(); check(len(waiting()) == 1, 'news once'); os.remove(waiting()[0]); open(nf, 'a').write('Fresh\r\n'); face(); check(not waiting(), 'somebody is still writing it'); ini(); call('Mia Mixed', []); check(not glob.glob(SO + 'Q/*.CALL'), 'no logons here')
    now = time.localtime(time.time() - 60); posts.clear(); ini('Say = Daily %s Come and play!\n' % time.strftime('%H:%M', now)); face(); face(); check(sent() == ['Come and play!'], 'a text %s' % sent())
    # ---- comments and private messages
    P = posts[0]['id']; c = lambda i, who, text, ago=60: {'id': i, 'post': P, 'message': text, 'created_time': iso(ago), 'from': {'id': '5' + i, 'name': who}}
    comments[:] = [c('c900', 'Old One', 'old', 9 * 86400), c('c901', 'Al |12Red', 'Nice |CR board \U0001f600 \u00e9'), c('c902', 'Bo', 'spam'), dict(c('c903', '', 'nobody'), **{'from': {}}), dict(c('c904', 'me', 'ours'), **{'from': {'id': PAGE, 'name': 'me'}})]
    talks[:] = [{'id': 't1', 'who': '77', 'messages': {'data': [{'id': 'm3', 'message': 'Which port?', 'created_time': iso(50), 'from': {'id': '77', 'name': 'Cy'}}, {'id': 'm2', 'message': 'hi', 'created_time': iso(90), 'from': {'id': PAGE}}, {'id': 'm1', 'message': 'hello', 'created_time': iso(99), 'from': {'id': '77', 'name': 'Cy'}}]}}, {'id': 't2', 'who': '78', 'messages': {'data': [{'id': 'm9', 'message': 'late', 'created_time': iso(2 * 86400), 'from': {'id': '78', 'name': 'Di'}}]}}]
    face(read=True); check(not waiting('IN'), 'not asked for'); ini('Comments = Yes\nMessages = Yes\n'); face(read=True); check(len(waiting('IN')) == 5, 'fetched %s' % [open(x, encoding='cp437').read() for x in waiting('IN')]); face(read=True); check(len(waiting('IN')) == 5, 'each once'); n = len(calls); face(); check(not calls, 'not with every run')
    t = call('Real Sysop', [('messages on Facebook: \\d', b'2\r')]); check('messages on Facebook: 5' in t, 'the sysop is told ' + t); t = call('Mia Mixed', [('done\\.\\s+\\d+ $', b'3\r')]); check('Nice' not in t, 'not for callers ' + t)
    t = call('Real Sysop', [('uit: ', b'3\r'), ('\\d+ $', b'R'), ('sysop\\s+\\d+ $', b'Thanks, says the sysop\r'), ('as the Page', b'\r'), ('uit: ', b'y'), ('everybody else', b'H'), ('uit: ', b'y'), ('uit: ', b'D'), ('\\d+ $', b'R'), ('2323\\s+\\d+ $', b'Port 2323\r'), ('as the Page', b'\r'), ('uit: ', b'y'), ('24 hours', b'R'), ('uit: ', b'\r'), ('PICK', b'Q')])
    check('From: Al !12Red' in t and 'Nice |CR board \u00e9' in t and 'Under: Come and play!' in t and 'Private message 1 of' in t and 'Comment 1 of 5' in t, 'what the sysop sees ' + t); check(len(waiting('IN')) == 1 and len(waiting()) == 3, 'decided %s %s' % (waiting('IN'), waiting()))
    m['lost'] = 'comments|messages'; face(); older(); face(); older(); face(); reset(); older(); t = face(); mine = [x for x in comments if x.get('parent')]; check([x['message'] for x in mine] == ['Thanks, says the sysop'] and mine[0]['parent'] == 'c901' and hidden == ['c902'], 'answered and hidden once, in spite of lost answers %s %s %s' % (mine, hidden, t))
    check([x['message'] for x in talks[0]['messages']['data']][:2] == ['Port 2323', 'Which port?'] and not waiting(), 'the message is answered once %s' % talks[0]); face(read=True); check(len(waiting('IN')) == 1, 'our own answers are not news')
    put(2, 'too late', kind='message', extra='To=78\n'); m['fail'] = {'POST 1000/mess': err(10, 2018278, 'outside of allowed window')}; face(); check('Why=outside' in open(waiting()[0], encoding='cp437').read() and not os.path.exists(SO + 'STOP.TXT'), 'an answer they refuse: back, and the rest goes on'); os.remove(waiting()[0]); reset()
    m['fail'] = {'GET 1000/conv': err(200, 0, 'needs pages_messaging')}; t = face(read=True); check("Can't read the private messages" in t and 'pages_messaging' in face('status'), 'a missing permission is told'); reset()
    # ---- reading the Page on the board
    posts.append({'id': PAGE + '_x', 'message': 'Party \U0001f389 now', 'created_time': iso(5)}); face(read=True); t = call('Mia Mixed', [('now[^$]*?nter', b'4\r')]); check('Our posts on Facebook' in t and 'Shadow ! BBS' in t and 'Party now' in t and 'Come and play!' in t, 'the posts ' + t)
    everything = ''.join(outs).encode('cp437', 'replace') + b''.join(open(f, 'rb').read() for f in glob.glob(B + '/**/*.*', recursive=True) if os.path.isfile(f) and not f.endswith('PBX.INI')); check(b'SECRET' not in everything.replace(b'F1/SECRET', b''), 'token and secret are in no file but PBX.INI, and never shown')
finally: srv.shutdown()
print('%d failed' % fails if fails else 'ok'); sys.exit(1 if fails else 0)
