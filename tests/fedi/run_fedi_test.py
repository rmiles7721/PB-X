#!/usr/bin/env python3
"""pbxfedi and the fediverse part of pbxweb: run_fedi_test.py pbxfedi pbxweb smoke_news web-folder scratch"""
import base64, hashlib, http.client, http.server, json, os, shutil, socket, subprocess, sys, threading, time
from email.utils import formatdate
try:
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import padding, rsa
except ImportError: print('needs python3-cryptography'); sys.exit(77)
FEDI, WEB, SN, SRC, D = [os.path.abspath(a) for a in sys.argv[1:6]]
shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
B = D + '/pb'
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
shutil.copytree(SRC, B + '/WEB')
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)
def freeport():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); p = s.getsockname()[1]; s.close(); return p
ENV = dict(os.environ, PBXFEDI_TEST='1', PBXWEB_KEY='k'); ENV.pop('TZ', None)
P1, P2 = freeport(), freeport()
US, THEM = '127.0.0.1:%d' % P1, 'localhost:%d' % P2
AS = 'https://www.w3.org/ns/activitystreams'; PUB = AS + '#Public'
G = 'http://%s/c/general' % THEM
new = lambda bits=2048: rsa.generate_private_key(65537, bits)
pem = lambda k: k.public_key().public_bytes(serialization.Encoding.PEM, serialization.PublicFormat.SubjectPublicKeyInfo).decode()
key = new()
kind = {'general': 'Group', 'alice': 'Person'}
got = []; outbox = []; answer = [202]
def req(method, path, body=None, headers=None, key_='k'):
    c = http.client.HTTPConnection('127.0.0.1', P1, timeout=10)
    c.request(method, path, body, dict(headers or {}, **{'Host': (headers or {}).get('Host', US), 'X-Pbx-Key': key_, 'X-Pbx-Peer': '10.0.0.1', 'X-Pbx-Tls': '1'}))
    r = c.getresponse(); return r.status, r.read().decode(), dict(r.getheaders())
def verify(h, method, path, body=b''):
    s = dict(x.split('=', 1) for x in h['Signature'].split(','))
    s = {k: v.strip('"') for k, v in s.items()}
    a = json.loads(req('GET', s['keyId'].split(US)[1].split('#')[0])[1])
    if a['publicKey']['id'] != s['keyId'] or a['publicKey']['owner'] != a['id']: return False
    t = '\n'.join('%s: %s' % (n, method.lower() + ' ' + path if n == '(request-target)' else h[n]) for n in s['headers'].split())
    if body and h['Digest'] != 'SHA-256=' + base64.b64encode(hashlib.sha256(body).digest()).decode(): return False
    try: serialization.load_pem_public_key(a['publicKey']['publicKeyPem'].encode()).verify(base64.b64decode(s['signature']), t.encode(), padding.PKCS1v15(), hashes.SHA256()); return True
    except Exception: return False
class Them(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def say(self, v, code=200):
        b = json.dumps(v).encode(); self.send_response(code); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        p = self.path
        if p.startswith('/.well-known/webfinger?resource=acct:'):
            n = p.split('acct:')[1].split('@')[0]
            if n not in kind: return self.say({}, 404)
            return self.say({'links': [{'rel': 'self', 'type': 'text/html', 'href': G}, {'rel': 'self', 'type': 'application/activity+json', 'href': 'https://evil.test/c/' + n},
                                       {'rel': 'self', 'type': 'application/activity+json', 'href': 'http://%s/c/%s' % (THEM, n)}]})
        if p == '/c/general/outbox': return self.say({'type': 'OrderedCollection', 'orderedItems': outbox})
        if p.startswith('/uid/'):
            got.append(('GET', p, 'Signature' in self.headers and verify(self.headers, 'GET', p))); w = {'2': 'Kichae', '3': 'a b', '5': 'Liar'}.get(p[5:])
            return self.say({'id': 'http://%s/uid/%s' % (THEM, '6' if w == 'Liar' else p[5:]), 'type': 'Person', 'preferredUsername': w} if w else {}, 200 if w else 404)
        n = p.split('/')[-1]; i = 'http://%s/c/%s' % (THEM, n)
        got.append(('GET', p, 'Signature' in self.headers and verify(self.headers, 'GET', p)))
        self.say({'id': i, 'type': kind[n], 'name': 'General', 'preferredUsername': n, 'inbox': i + '/inbox', 'outbox': i + '/outbox', 'publicKey': {'id': i + '#main-key', 'owner': i, 'publicKeyPem': pem(key)}})
    def do_POST(self):
        b = self.rfile.read(int(self.headers['Content-Length']))
        got.append(('POST', self.path, verify(self.headers, 'POST', self.path, b), json.loads(b))); self.say({}, answer[0])
srv = http.server.ThreadingHTTPServer(('127.0.0.1', P2), Them); threading.Thread(target=srv.serve_forever, daemon=True).start()

def ini(*follow, name='testbbs', more=''):
    with open(B + '/PBX.INI', 'w') as f:
        f.write('[Web]\nTitle = T\nPages = %s/WEB/PAGES\n[QWK Hub 1]\nID = X\nArea = 7 2001\n[Fediverse]\nEnabled = Yes\nHostName = %s\nName = %s\nFirstPosts = 2\n' % (B, US, name) + ''.join('Follow = %s\n' % x for x in follow) + more)
def fedi(*a):
    r = subprocess.run([FEDI, '-D' + B, *a], capture_output=True, text=True, env=ENV, timeout=60); check(r.returncode in (0, 1), 'pbxfedi ended with %d %s' % (r.returncode, r.stderr)); return r.stdout
base = [B + '/DATA/FEDI/', B + '/FEDI/']
F = lambda: next((d for d in base if os.path.isdir(d)), base[0])
dump = lambda area=1: subprocess.run([SN, 'dump', B, str(area)], capture_output=True).stdout.decode('cp437')
def page(n, text='<p>Hello</p>', name='Subject', typ='Page', by='alice', **k):
    o = {'type': typ, 'id': 'http://%s/post/%s' % (THEM, n), 'attributedTo': 'http://%s/u/%s' % (THEM, by), 'content': text, 'to': [PUB], 'published': '2026-12-30T10:00:00Z', 'audience': G}
    if name: o['name'] = name
    o.update(k); return o
def announce(o, typ='Create'): return {'@context': AS, 'type': 'Announce', 'id': G + '/announce/%s' % time.time(), 'actor': G, 'to': [PUB], 'object': {'type': typ, 'id': 'x', 'actor': 'y', 'object': o}}
def send(v, sign=None, sigkey=G + '#main-key', style='date', path='/fedi/inbox', change=None, when=None, drop=''):
    b = v if isinstance(v, bytes) else json.dumps(v).encode(); now = when or time.time()
    h = {'Host': US, 'Date': formatdate(now, usegmt=True), 'Digest': 'SHA-256=' + base64.b64encode(hashlib.sha256(b).digest()).decode(), 'Content-Type': 'application/activity+json'}
    n = '(request-target) host date digest content-type' if style == 'date' else '(request-target) (created) (expires) content-type digest host'
    n = ' '.join(x for x in n.split() if x != drop)
    val = {'(request-target)': 'post ' + path, '(created)': str(int(now)), '(expires)': str(int(now) + 3600), **{k.lower(): x for k, x in h.items()}}
    s = base64.b64encode((sign or key).sign('\n'.join('%s: %s' % (x, val[x]) for x in n.split()).encode(), padding.PKCS1v15(), hashes.SHA256())).decode()
    h['Signature'] = 'keyId="%s",algorithm="%s",%sheaders="%s",signature="%s"' % (sigkey, 'rsa-sha256' if style == 'date' else 'hs2019', '' if style == 'date' else 'created=%d, expires=%d, ' % (now, now + 3600), n, s)
    return req('POST', path, change or b, h)[0]

ini(); w = None
def web():
    global w
    if w: w.terminate(); w.wait(5)
    w = subprocess.Popen([WEB, '-D' + B, '-P%d' % P1], env=ENV, stdout=subprocess.DEVNULL)
    for _ in range(100):
        try: socket.create_connection(('127.0.0.1', P1), 1).close(); return
        except OSError: time.sleep(.05)
try:
    web()
    # ---- nothing to follow: nobody hears of us
    check('Nothing to follow' in fedi() and not got and not os.path.exists(F() + 'BOARD.KEY'), 'nothing to follow')
    check(req('GET', '/fedi/board')[0] == 404, 'no account before the first run')
    # ---- look first
    ini('1 !General@' + THEM, '2 general2@' + THEM); t = fedi('check')
    check('general@%s: General, into area 1' % THEM in t and 'area 2: that is a network area' in t and 'know' not in t.split('general@')[1].split('\n')[0], 'check: ' + t)
    check(not [g for g in got if g[0] == 'POST'] and not os.path.exists(F() + 'BOARD.KEY') and not os.path.exists(F() + 'ACTOR.TXT'), 'check tells nobody')
    ini('1 alice@' + THEM); check('that is a Person' in fedi('check'), 'a person')
    ini('1 nobody@' + THEM); check('answered 404' in fedi('check'), 'unknown')
    for bad in ('1 general', 'general@' + THEM, '0 general@' + THEM, '1 a/b@' + THEM, '1 a@evil/x'): ini(bad); check('it is <area number>' in fedi('check'), 'bad line ' + bad)
    ini('7 general@' + THEM); check('no such area' in fedi('check'), 'no area 7')
    # ---- an echo area is never used
    got.clear(); ini('2 general@' + THEM); t = fedi(); check('network area' in t and not [g for g in got if g[0] == 'POST'], 'network area refused ' + t)
    # ---- follow
    got.clear(); outbox[:] = [announce(page('o%d' % n, name='Old %d' % n, published='2026-12-%02dT10:00:00Z' % n)) for n in (3, 1, 2)] + [announce('http://x/1', 'Like')]
    ini('1 general@' + THEM); answer[0] = 500; t = fedi(); check('again in 5 minutes' in t, 'server down ' + t)
    out = F() + 'OUT/' + os.listdir(F() + 'OUT')[0]; s = open(out).read(); s = s.split('\t'); s[2] = '0'; open(out, 'w').write('\t'.join(s))
    answer[0] = 202; t = fedi(); posts = [g for g in got if g[0] == 'POST']
    check(len(posts) == 2 and all(p[2] for p in posts) and posts[1][3]['type'] == 'Follow' and posts[1][3]['object'] == G and not os.listdir(F() + 'OUT'), 'a signed Follow, sent again after an error %s %s' % (t, posts))
    check([g for g in got if g[0] == 'GET'][-1][2], 'signed GET'); fol = posts[1][3]
    check('asked' in fedi('status'), 'status asked')
    a = json.loads(req('GET', '/fedi/board')[1]); check(a['id'] == 'http://%s/fedi/board' % US and a['preferredUsername'] == 'testbbs' and 'PRIVATE' not in json.dumps(a), 'account')
    st, t, h = req('GET', '/.well-known/webfinger?resource=acct:testbbs@' + US); check(st == 200 and json.loads(t)['links'][0]['href'] == a['id'] and h['Content-Type'] == 'application/jrd+json', 'webfinger')
    check(req('GET', '/.well-known/webfinger?resource=acct:sysop@' + US)[0] == 404 and req('GET', '/fedi/x')[0] == 404 and json.loads(req('GET', '/fedi/outbox')[1])['totalItems'] == 0, 'nothing else')
    # ---- what isn't theirs stays out
    q = lambda: len(os.listdir(F() + 'IN'))
    ok = announce(page(1))
    check(send(ok, sigkey='http://evil.test/c/x#main-key') == 403, 'somebody else'); check(send(ok, sign=new()) == 401, 'another key')
    check(send(ok, change=json.dumps(announce(page(2))).encode()) == 401, 'changed text'); check(send(ok, when=time.time() - 90000) == 401 and send(ok, when=time.time() + 9000) == 401, 'old and future')
    for d in ('digest', 'date', 'host', '(request-target)'): check(send(ok, drop=d) == 401, 'not signed: ' + d)
    check(send(dict(ok, actor='http://%s/c/other' % THEM)) == 400, 'in another name'); check(send(b'[' * 200000) == 400 and send(b'{') == 400, 'not JSON')
    check(req('POST', '/fedi/inbox', b'{}')[0] == 401 and req('GET', '/fedi/inbox')[0] == 404 and q() == 0, 'unsigned; nothing kept')
    # ---- no answer: asked again with a new id, less and less often
    def back(sec):
        f = F() + 'FOLLOWS.TXT'; x = open(f).read().split('\t'); x[3] = str(int(time.time()) - sec); open(f, 'w').write('\t'.join(x))
    ask = lambda sec: (got.clear(), back(sec), fedi(), [g[3] for g in got if g[0] == 'POST'])[3]
    check(not ask(800), 'not before 15 minutes'); n1 = ask(1000); check([(x['type'], x['id'], x['object']) for x in n1] == [('Follow', fol['id'] + '-1', G)], 'asked again, new id %s' % n1)
    check(not ask(2600), 'then not before 45 minutes'); answer[0] = 500; n2 = ask(2800); check([x['id'] for x in n2] == [fol['id'] + '-2'] and not ask(90000), 'one at a time %s' % n2); answer[0] = 202
    for x in os.listdir(F() + 'OUT'): os.remove(F() + 'OUT/' + x)
    check(not ask(8000) and len(ask(8200)) == 1 and 'asked' in fedi('status'), 'and so on'); fol2 = dict(fol, id=fol['id'] + '-2')
    # ---- accepted
    check(send({'type': 'Accept', 'actor': G, 'object': dict(fol, id='http://%s/fedi/follow/0' % US)}) == 202, 'accept of something else'); t = fedi(); check('asked' in fedi('status'), 'still asked')
    check(send(ok) == 202 and q() == 1, 'a post before the accept'); got.clear(); t = fedi(); d = dump()
    check('their posts come in' in t and 'the first 2 posts' in t and 'following' in fedi('status') and q() == 0 and not [g for g in got if g[0] == 'POST'], 'their posts are a yes ' + t)
    x = open(F() + 'FOLLOWS.TXT').read(); open(F() + 'FOLLOWS.TXT', 'w').write(x.replace('\tfollowing\t', '\tasked\t'))
    check(send({'type': 'Accept', 'actor': G, 'object': fol2}, style='created') == 202 and q() == 1, 'accept'); t = fedi()
    check('they accepted' in t and 'following' in fedi('status') and q() == 0 and dump() == d and not ask(9999999), 'accepted, nothing twice ' + t)
    check('Old 1' not in d and -1 < d.find('Old 2') < d.find('Old 3') < d.find('Subject') and 'alice@localhost' in d, 'first posts, oldest first ' + d)
    # ---- posts
    check(send(announce({'type': 'x'}, 'Like')) == 202 and send(announce(page('p', to=['http://x/followers']) | {}) | {'to': []}) == 202 and q() == 0, 'votes and private posts are not kept')
    send(announce(page('r1', 'line one\nline &lt;two&gt;\n\nafter \u2019 \u00e9 <a href="https://a.test/x">here</a> <script>bad()</script>\x1b[2J', None, 'Note', 'bob', inReplyTo='http://%s/post/1' % THEM)))
    send(announce(page('t', '<p>First words of a post that has no title at all and goes on for a while</p>\n<p>--- tear</p>', None, 'Note')))
    send(announce(page('L' * 200, '<p>' + 'word ' * 60 + '</p>', 'Long id', attachment=[{'type': 'Link', 'href': 'https://pic.test/a.png'}])))
    send(announce(page('s', '<p>x</p>', 'Hidden', sensitive=True, summary='spoiler')))
    check('general@%s: 4 new' % THEM in fedi(), '4 new'); d = dump()
    check('Re: Subject' in d and 'line one' in d and 'line <two>' in d and 'here (https://a.test/x)' in d and 'bad()' not in d and '\x1b[2J' not in d and '\u00e9' in d, 'a reply ' + d)
    check('First words of a post that has no title at all and goes...' in d and ' --- tear' in d and 'https://pic.test/a.png' in d and 'Marked as sensitive: spoiler' in d and max(map(len, d.replace('\r', '\n').split('\n'))) < 300, 'no title ' + d)
    n = d.count('From:') or d.count('alice@'); send(ok); send(announce(page('r1', 'again'))); fedi(); check('again' not in dump() and dump() == d, 'nothing twice')
    # ---- servers with numbers for names
    uid = lambda n, h=THEM: 'http://%s/uid/%s' % (h, n); asked = lambda: [x[1:] for x in got if x[0] == 'GET' and x[1].startswith('/uid/')]
    got.clear(); [send(announce(page('nr%d' % i, 'numbered %d' % i, attributedTo=a))) for i, a in enumerate((uid(2), uid(2), uid(3), uid(4), uid(5), uid(2, 'elsewhere.test')))]; fedi(); e = dump()
    check(e.count('Kichae@' + THEM.split(':')[0]) == 2 and 'Liar' not in e and 'a b@' not in e and '3@localhost' in e and '4@localhost' in e and '2@elsewhere' in e, 'names for numbers ' + e[-2500:])
    check(asked() == [('/uid/%d' % i, True) for i in (2, 3, 4, 5)], 'each asked once, signed, nobody elsewhere %s' % asked())
    send(announce(page('nr7', 'numbered 7', attributedTo=uid(2)))); send(announce(page('nr8', 'numbered 8', attributedTo=uid(4)))); fedi(); check(len(asked()) == 4 and dump().count('Kichae@') == 3, 'kept for later runs')
    [send(announce('http://%s/post/nr%d' % (THEM, i), 'Delete')) for i in (0, 1, 2, 3, 4, 5, 7, 8)]; fedi()
    # ---- taken back
    send(announce('http://%s/post/r1' % THEM, 'Delete')); send(announce({'type': 'Tombstone', 'id': 'http://%s/post/never' % THEM}, 'Delete')); t = fedi(); check('taken back' in t and 'line one' not in dump(), 'deleted ' + t)
    send(announce(page('never', 'too late'))); send(announce(page('r1', 'back'))); fedi(); d = dump(); check('too late' not in d and 'back' not in d, 'stays deleted')
    # ---- a new key
    old, key = key, new(); check(send(announce(page('k1', 'newkey1'))) == 401, 'key not known yet'); check('has a new key' in fedi(), 'new key found')
    check(send(announce(page('k1', 'newkey1'))) == 202 and send(announce(page('k2')), sign=old) == 401, 'only the new key'); fedi(); check('newkey1' in dump(), 'after the new key')
    # ---- the name is for ever
    ini('1 general@' + THEM, name='other'); got.clear(); check("can't change" in fedi() and not got, 'another name'); web(); check(req('GET', '/fedi/board')[0] == 404, 'pbxweb too')
    ini('1 general@' + THEM); web()
    # ---- the area became one that goes to a network: posts wait
    ini('1 general@' + THEM, more='[QWK Hub 2]\nID = Y\nArea = 1 2002 g\n'); send(announce(page('w', 'waits'))); t = fedi(); check('sends that area to a network' in t and 'waits' not in dump(), 'area in a QWK network ' + t)
    check('following' in fedi('status') and q() == 1, 'still following, and they wait')
    # ---- what callers write goes out, with the word post
    sn = lambda *a: subprocess.run([SN, a[0], B, *a[1:]], capture_output=True).stdout.decode('cp437')
    sn('adduser', 'Real Person', 'pw', '20', 'Zapper'); sn('adduser', 'Shy Person', 'pw', '20')
    num = lambda t: t.split('#')[1].split('\n')[0]
    out = lambda: [g[3] for g in got if g[0] == 'POST']
    ini('1 general@' + THEM); got.clear(); sn('post', '1', 'Real Person', 'Before', 'too early'); fedi(); check(not out() and 'callers can post' not in fedi('status'), 'without the word nothing goes out')
    ini('1 general@' + THEM + ' reply'); check('the word post' in fedi('check'), 'another word'); ini('1 general@' + THEM + ' post', '1 other@' + THEM); check('only have one line' in fedi('check'), 'two on one area')
    time.sleep(1.1); ini('1 general@' + THEM + ' post'); t = fedi(); check(not out() and 'from now on goes there' in t and 'callers can post' in fedi('status'), 'nothing old goes out ' + t)
    time.sleep(1.1)
    a = num(sn('post', '1', 'Real Person', 'Hello <there>', 'I am \x1b[1;31mred\x1b[0m & <b>bold</b>\r\nsecond')); sn('post', '1', 'Some Feed', 'News', 'feed'); sn('bbsmail', '1', 'Real Person', 'Shy Person', 'Secret', 'private')
    up = [x for x in dump().split('#') if 'subj=[Subject]' in x][0].split(' ')[0]; b = num(sn('reply', '1', up, 'Shy Person', 'my answer'))
    t = fedi(); o = out(); check(len(o) == 2 and all(g[2] for g in got if g[0] == 'POST') and [g[1] for g in got if g[0] == 'POST'] == ['/c/general/inbox'] * 2, 'two go out, signed ' + t + str(o))
    p, r = o[0]['object'], o[1]['object']; me = 'http://%s/fedi/board' % US
    check(o[0]['type'] == 'Create' and p['type'] == 'Page' and p['name'] == 'Hello <there>' and p['content'] == '<p>Zapper wrote on Test BBS:</p><p>I am red &amp; &lt;b&gt;bold&lt;/b&gt;<br>second</p>' and p['audience'] == G and set(p['to']) == {G, PUB} and p['attributedTo'] == o[0]['actor'] == me, 'a new topic %s' % p)
    check(r['type'] == 'Note' and r['inReplyTo'] == 'http://%s/post/1' % THEM and 'A caller wrote' in r['content'] and 'my answer' in r['content'], 'an answer %s' % r)
    check('Real Person' not in json.dumps(o) and 'Shy' not in json.dumps(o), 'no real names')
    path = lambda x: x['id'].split(US)[1]; st, t, h = req('GET', path(p)); check(st == 200 and json.loads(t)['content'] == p['content'] and req('GET', '/fedi/p/' + '0' * 24)[0] == 404 and req('GET', '/fedi/p/../BOARD.KEY')[0] == 404, 'can be fetched')
    n = dump(); send(announce(p)); send(announce(r)); got.clear(); fedi(); check(not out() and dump() == n, 'our own come back: nothing twice')
    # ---- answers to ours, and to a long address; a deleted FOLLOWS or SENT sends nothing again
    send(announce(page('u1', 'to you', None, 'Note', 'bob', inReplyTo=p['id']))); fedi(); m = [x for x in dump().split('#') if 'to you' in x][0]; check('prev=%s ' % a in m and 'Re: Hello <there>' in m and 'to=[Real Person]' in m, 'an answer to ours ' + m)
    time.sleep(1.1); up = [x for x in dump().split('#') if 'subj=[Long id]' in x][0].split(' ')[0]; sn('reply', '1', up, 'Zapper', 'long one'); time.sleep(1.1); c = num(sn('reply', '1', a, 'Shy Person', 'to a caller')); fedi(); o = out()
    check(len(o) == 2 and o[0]['object']['inReplyTo'].endswith('L' * 200) and o[1]['object']['inReplyTo'] == p['id'], 'answers to a long address and to ours %s' % o)
    got.clear(); os.remove(F() + 'SENT.TXT'); t = fedi(); check(not out() and 'from now on goes there' in t, 'SENT.TXT is gone: nothing again ' + t)
    # ---- five a run
    time.sleep(1.1)
    for i in range(7): sn('post', '1', ('Zapper', 'Real Person', 'Shy Person')[i % 3], 'N%d' % i, 'x'); time.sleep(1.05 if i % 3 == 2 else 0)
    fedi(); o = [x['object']['name'] for x in out()]; check(o == ['N0', 'N1', 'N2', 'N3', 'N4'], 'five a run %s' % o); fedi(); check([x['object']['name'] for x in out()][5:] == ['N5', 'N6'], 'then the rest')
    # ---- deleted here
    N = lambda s: [x for x in dump().split('#') if 'subj=[%s]' % s in x][0].split(' ')[0]
    got.clear(); sn('delete', '1', N('N1')); t = fedi(); o = out(); check(len(o) == 1 and o[0]['type'] == 'Delete' and o[0]['object'].startswith('http://%s/fedi/p/' % US) and req('GET', o[0]['object'].split(US)[1])[0] == 410, 'taken back %s %s' % (t, o)); fedi(); check(len(out()) == 1, 'once')
    send(announce(out()[0]['object'], 'Delete')); send(announce('http://%s%s' % (US, '/fedi/p/x'), 'Delete')); fedi(); check('N2' in dump(), 'only here can ours be deleted')
    got.clear(); answer[0] = 500; time.sleep(1.1); x = num(sn('post', '1', 'Zapper', 'Oops', 'oops')); fedi(); sn('delete', '1', x); answer[0] = 202; got.clear(); fedi()
    for q_ in os.listdir(F() + 'OUT'): s = open(F() + 'OUT/' + q_).read().split('\t'); s[2] = '0'; open(F() + 'OUT/' + q_, 'w').write('\t'.join(s))
    fedi(); check([z['type'] for z in out()] == ['Delete'], 'deleted while it waited: never sent after it %s' % out())
    # ---- a network gets the area: nothing goes out
    got.clear(); time.sleep(1.1); sn('post', '1', 'Zapper', 'Held', 'x'); ini('1 general@' + THEM + ' post', more='[QWK Hub 2]\nID = Y\nArea = 1 2002 g\n'); fedi(); check(not out(), 'not from a network area')
    ini('1 general@' + THEM); fedi(); time.sleep(1.1); ini('1 general@' + THEM + ' post'); fedi(); check(not out(), 'switched off and on: nothing from before %s' % out())
    # ---- stop
    ini(); got.clear(); t = fedi(); check([g[3]['type'] for g in got if g[0] == 'POST'] == ['Undo'] and got[-1][3]['object']['id'] == fol['id'] and 'general' not in fedi('status'), 'stopped ' + t)
    check(send(announce(page('z'))) == 403, 'after the stop')
    ini(more='X = 1\n'); os.rename(B + '/PBX.INI', B + '/X.INI'); r = subprocess.run([FEDI, '-D' + B], capture_output=True, text=True, env=ENV); check(r.returncode == 2 or 'switched off' in r.stdout, 'no PBX.INI')
    os.rename(B + '/X.INI', B + '/PBX.INI')
    # ---- without the test switch: only https, no ports
    e = dict(ENV); del e['PBXFEDI_TEST']; ini('1 general@' + THEM); r = subprocess.run([FEDI, '-D' + B, 'check'], capture_output=True, text=True, env=e); check('!PBX.INI [Fediverse]' in r.stdout, 'only real names: ' + r.stdout)
finally:
    if w: w.terminate(); w.wait(5)
    srv.shutdown()
print('%d failed' % fails if fails else 'ok')
sys.exit(1 if fails else 0)
