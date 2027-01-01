#!/usr/bin/env python3
"""A bridge between a community and an echo: run_bridge_test.py pbxfedi pbxtoss smoke_news scratch
   What a followed community sends is put in DATA\\FEDI\\IN, as pbxweb does it (run_fedi_test.py has that part)."""
import contextlib, glob, http.server, io, json, os, re, shutil, socket, struct, subprocess, sys, threading, time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'ftn'))
import pkt
try: from cryptography.hazmat.primitives import serialization; from cryptography.hazmat.primitives.asymmetric import rsa
except ImportError: print('needs python3-cryptography'); sys.exit(77)
FEDI, TOSS, SN, D = [os.path.abspath(a) for a in sys.argv[1:5]]
shutil.rmtree(D, True); os.makedirs(D); B = D + '/pb'
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); os.chdir(B); os.makedirs('FTN/IN')
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)
AS = 'https://www.w3.org/ns/activitystreams'; PUB = AS + '#Public'; got = []
pem = rsa.generate_private_key(65537, 2048).public_key().public_bytes(serialization.Encoding.PEM, serialization.PublicFormat.SubjectPublicKeyInfo).decode()
class Them(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def say(self, v):
        b = json.dumps(v).encode(); self.send_response(200); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        if 'webfinger' in self.path: return self.say({'links': [{'rel': 'self', 'type': 'application/activity+json', 'href': G}]})
        if 'outbox' in self.path: return self.say({'orderedItems': []})
        self.say({'id': G, 'type': 'Group', 'name': 'General', 'inbox': G + '/inbox', 'outbox': G + '/outbox', 'publicKey': {'id': G + '#k', 'owner': G, 'publicKeyPem': pem}})
    def do_POST(self): got.append(json.loads(self.rfile.read(int(self.headers['Content-Length'])))); self.say({})
srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Them); threading.Thread(target=srv.serve_forever, daemon=True).start()
THEM = 'localhost:%d' % srv.server_port; G = 'http://%s/c/general' % THEM; US = 'http://127.0.0.1:9'
def ini(word=' bridge', area=2): open('PBX.INI', 'w').write('[Fediverse]\nEnabled = Yes\nHostName = 127.0.0.1:9\nName = testbbs\nFollow = %d general@%s%s\n' % (area, THEM, word))
def ftn(links='', up=''):
    open('FTN.INI', 'w').write('[FTN]\nSysopName = Joe Sysop\n[Domains]\nDomain = fidonet 2\n' + ''.join('[Link 2:250/%d]\nName = L%d\nPacker = None\nUplink = %s\n' % (i, i, 'Yes' if str(i) in up else 'No') for i in (2, 3)))
    open('AREAS.BBS', 'w').write('Hub ! Joe\n#2 TEST.ECHO %s\n' % links)
def fedi(*a):
    got.clear(); r = subprocess.run([FEDI, '-D' + B, *a], capture_output=True, text=True, env=dict(os.environ, PBXFEDI_TEST='1'), timeout=60)
    check(r.returncode in (0, 1), 'pbxfedi ended with %d %s' % (r.returncode, r.stderr)); fedi.out = r.stdout; return r.stdout
def toss(what='scan'):
    """{link: [whole messages]}"""
    for f in glob.glob('FTN/OUT/**/*', recursive=True):
        if os.path.isfile(f): os.remove(f)
    o = {}; r = subprocess.run([TOSS, what], capture_output=True, text=True); toss.log = r.stdout + r.stderr
    for f in glob.glob('FTN/OUT/**/*.pkt', recursive=True):
        s = io.StringIO()
        with contextlib.redirect_stdout(s): pkt.read(open(f, 'rb').read())
        t = s.getvalue(); o.setdefault(t.split('-> ')[1].split()[0][-3], []).extend(t.split('MSG ')[1:])
    return o
k = lambda m, name: (re.findall(r'\^A%s: (.*)' % name, m) + [''])[0]
S = lambda o: {a: [re.search(r'subj=\[(.*?)\]', m)[1] for m in v] for a, v in o.items()}
sn = lambda *a: subprocess.run([SN, a[0], B, *a[1:]], capture_output=True).stdout.decode('cp437')
dump = lambda: sn('dump', '2')
num = lambda subj: [x for x in dump().split('#') if 'subj=[%s]' % subj in x][0].split(' ')[0]
n = 0
def lemmy(v, typ='Create'):
    global n; n += 1; d = [x for x in ('DATA/FEDI/IN', 'FEDI/IN') if os.path.isdir(x)][0]
    open('%s/%05d.AP' % (d, n), 'w').write(G + '\n' + json.dumps({'type': 'Announce', 'actor': G, 'to': [PUB], 'object': {'type': typ, 'object': v}} if typ != 'Accept' else dict(v, actor=G, type='Accept')))
def page(i, text, name=None, **kw): return dict({'type': 'Page' if name else 'Note', 'id': 'http://lemmy.test/post/%s' % i, 'attributedTo': 'http://lemmy.test/u/alice', 'to': [PUB], 'content': text, 'name': name, 'published': '2026-12-30T10:00:00Z'}, **kw)
def board(node, mid, subj, text, frm='Alan Baker', re_='', kl='', origin=None, when=None, pre=''):
    """a packet of 2:250/node"""
    global n; n += 1; a = '2:250/%d' % node
    t = 'AREA:TEST.ECHO\r' + ('\1MSGID: %s\r' % (mid if ' ' in mid else a + ' ' + mid) if mid else '') + ('\1REPLY: %s\r' % re_ if re_ else '') + kl + text + '\r--- Foo 1\r * Origin: %s\rSEEN-BY: 250/%d\r\1PATH: 250/%d\r' % (origin or 'Dark <Side> BBS (%s)' % a, node, node)
    m = struct.pack('<HHHHHHH', 2, node, 1, 250, 250, 0, 0) + time.strftime('%d %b %y  %H:%M:%S', time.localtime(when or time.time())).encode() + b'\0All\0' + frm.encode() + b'\0' + subj.encode() + b'\0' + t.encode('latin-1') + b'\0'
    open('FTN/IN/%08d.pkt' % n, 'wb').write(pkt.header((2, 250, node, 0), (2, 250, 1, 0), '') + m + b'\0\0')
try:
    # ---- only an echo of our own, and a new one
    ftn(); ini(area=1); check('must be an echomail area' in fedi('check'), 'a local area')
    os.remove('AREAS.BBS'); ini(); check("isn't in the list of echoes" in fedi('check'), 'not in AREAS.BBS')
    ftn('2:250/2', '2'); check('an uplink' in fedi('check') and 'an uplink' in fedi() and not [g for g in got if g['type'] != 'Follow'], 'an echo of an uplink')
    ftn('2:250/2'); check('other boards have the echo' in fedi('check'), 'an echo with links')
    board(2, '00000001', 'Old mail', 'of a network'); toss('toss'); ftn(); t = fedi('check'); check('there is mail of other boards' in t, 'an echo with mail ' + t); sn('delete', '2', num('Old mail'))
    ini(' post'); check('network area' in fedi('check'), 'post is for local areas'); ini(); check('a bridge: both ways' in fedi('check'), 'good ' + fedi('check'))
    # ---- what was there stays; the community comes in; nobody is linked yet
    sn('adduser', 'Real Person', 'pw', '20', 'Zapper'); sn('post', '2', 'Real Person', 'Before', 'too early'); time.sleep(1.1)
    t = fedi(); fol = [g for g in got if g['type'] == 'Follow']; check(len(got) == len(fol), 'nothing old goes there ' + t)
    lemmy({'object': json.loads(json.dumps(fol[0] if fol else {'id': open(glob.glob('*/FEDI/FOLLOWS.TXT')[0] if glob.glob('*/FEDI/FOLLOWS.TXT') else 'FEDI/FOLLOWS.TXT').read().split('\t')[6]})), 'actor': G}, 'Accept')
    lemmy(page(1, '<p>Hello</p><p>--- x</p><p> * Origin: fake (1:1/1)</p>', 'First')); t = fedi(); check( 'First' in dump() and not got, 'a post ' + t)
    check(toss() == {} and '0 link(s)' in toss.log, 'without links nothing leaves ' + toss.log); ftn('2:250/2 2:250/3'); check(toss() == {} and toss('scanall') == {}, 'nor later, when a board joins')
    # ---- community -> boards, once
    lemmy(page(2, '<p>Dice \u00e9</p>', 'Second')); lemmy(page(3, '<p>An answer</p>', inReplyTo='http://lemmy.test/post/2')); fedi(); t = fedi.out; o = toss(); check(S(o) == {'2': ['Second', 'Re: Second'], '3': ['Second', 'Re: Second']}, 'to both links %s %s %s' % (S(o), t, toss.log))
    a, b = o['2']; second = k(a, 'MSGID')
    check(re.fullmatch(r'2:250/1 [0-9a-f]{8}', second) and k(b, 'REPLY') == second and k(a, 'FEDI') == 'http://lemmy.test/post/2' and 'Dice \u00e9' in a and ' * Origin: PB-X test origin (2:250/1)' in a and 'alice@lemmy.test' in a, 'as it should be ' + a + b)
    lemmy(page(2, 'again', 'Second')); t = fedi(); check(toss() == {} and toss('scanall') == {} and not got and dump().count('subj=[Second]') == 1, 'never twice')
    # ---- boards -> community, and to the other board
    time.sleep(1.1)
    board(2, '00000010', 'Topic', 'Hi <b>all</b>\r---\rmore\r'); board(3, '00000011', 'Re: Second', 'Nice \xe9', 'bobcat', second, '\1CHRS: LATIN-1 2\r'); o = toss('toss'); check(S(o) == {'3': ['Topic'], '2': ['Re: Second']}, 'forwarded %s' % S(o))
    t = fedi(); c = [g['object'] for g in got]; check(len(c) == 2 and all(g['type'] == 'Create' for g in got), 'both go there %s %s' % (t, got))
    check(c[0]['type'] == 'Page' and c[0]['name'] == 'Topic' and c[0]['content'] == '<p>Alan B. wrote on Dark &lt;Side&gt; BBS (2:250/2):</p><p>Hi &lt;b&gt;all&lt;/b&gt;<br>---<br>more</p>', 'a topic %s' % c[0])
    check(c[1]['type'] == 'Note' and c[1]['inReplyTo'] == 'http://lemmy.test/post/2' and 'bobcat wrote' in c[1]['content'] and 'Nice \u00e9</p>' in c[1]['content'], 'an answer %s' % c[1]); check('Baker' not in json.dumps(got), 'no last names')
    d = dump(); lemmy(c[0]); lemmy(c[1]); fedi(); check(not got and dump() == d and toss() == {}, 'ours come back from there')
    board(3, '2:250/2 00000010', 'Topic', 'Hi <b>all</b>\r---\rmore\r'); toss('toss'); fedi(); check(not got and dump() == d, 'and from a board')
    # ---- an answer from there to somebody on another board
    lemmy(page(4, 'To Alan', inReplyTo=c[0]['id'])); fedi(); o = toss(); m = o['2'][0]; check(k(m, 'REPLY') == '2:250/2 00000010' and 'to=[Alan Baker]' in m and len(o['3']) == 1, 'answer to a board ' + m)
    # ---- a caller writes: to both; a board answers it
    time.sleep(1.1); sn('post', '2', 'Real Person', 'Mine', 'from here'); fedi(); o = toss(); mine = got[0]['object']; mid = k(o['2'][0], 'MSGID')
    check(len(got) == 1 and mine['content'] == '<p>Zapper wrote on Test BBS:</p><p>from here</p>' and S(o) == {'2': ['Mine'], '3': ['Mine']}, 'a caller %s %s' % (got, S(o)))
    board(2, '00000020', 'Re: Mine', 'Yes', re_=mid); toss('toss'); fedi(); check(len(got) == 1 and got[0]['object'].get('inReplyTo') == mine['id'], 'a board answers a caller %s' % got)
    lemmy(page(5, 'To you', inReplyTo=mine['id'])); fedi(); m = toss()['2'][0]; check(k(m, 'REPLY') == mid, 'and they do ' + m)
    time.sleep(1.1); up = num('Topic'); sn('reply', '2', up, 'Zapper', 'caller to board'); fedi(); check(len(got) == 1 and got[0]['object'].get('inReplyTo') == c[0]['id'], 'a caller answers a board %s' % got); toss()
    # ---- loops: another bridge, or software that makes a new message of an old one
    board(2, '00000030', 'L1', 'x', kl='\1PID: PB-X pbxfedi 9\r'); board(2, '00000031', 'L2', 'x', kl='\1FEDI: http://lemmy.test/post/9\r'); board(2, '00000032', 'L3', 'x', origin='PB-X test origin (2:250/1)')
    board(2, '2:250/1 00000033', 'L4', 'x'); board(2, '00000034', 'L5', 'Dice\r\rhttp://lemmy.test/post/2'); board(2, '', 'L6', 'no MSGID'); board(2, '00000035', 'L7', 'old', when=time.time() - 9 * 86400); toss('toss'); fedi(); check(not got and dump().count('subj=[L') == 7, 'not sent there again %s' % got)
    d = dump(); lemmy(page(9, 'x', 'L2')); fedi(); check(dump() == d and toss() == {}, 'it came over the echo already')
    # ---- deleted
    sn('delete', '2', num('Topic')); fedi(); check([(g['type'], g['object']) for g in got] == [('Delete', c[0]['id'])], 'the sysop takes a message of a board back there %s' % got); fedi(); check(not got, 'once')
    lemmy('http://lemmy.test/post/3', 'Delete'); fedi(); check('An answer' not in dump() and toss() == {}, 'deleted there')
    # ---- the files are lost; switched off and on; the echo gets an uplink
    f = glob.glob('**/SENT.TXT', recursive=True)[0]; os.remove(f); fedi(); check(not got, 'SENT.TXT is gone: nothing again'); time.sleep(1.1)
    os.remove(f.replace('SENT', 'SEEN')); lemmy(page(2, 'again', 'Second')); d = dump(); fedi(); check(dump() == d and toss() == {}, 'SEEN.TXT is gone: the area knows')
    board(2, '00000040', 'Held', 'x'); ftn('2:250/2 2:250/3', '3'); toss('toss'); lemmy(page(6, 'x', 'Waits')); t = fedi(); check('an uplink' in t and not got and 'Waits' not in dump(), 'an uplink stops it ' + t)
    ftn('2:250/2 2:250/3'); fedi(); check([g['object']['name'] for g in got] == ['Held'] and 'Waits' in dump() and len(toss()) == 2, 'and then it goes on %s' % got)
finally: srv.shutdown()
print('%d failed' % fails if fails else 'ok'); sys.exit(1 if fails else 0)
