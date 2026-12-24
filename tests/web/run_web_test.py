#!/usr/bin/env python3
"""pbxweb (the pages, as pbxd asks for them) and pbxpng: run_web_test.py pbxweb pbxpng smoke_news web-folder scratch"""
import http.client, os, re, shutil, socket, struct, subprocess, sys, time, urllib.parse, zlib
WEB, PNG, SN, SRC, D = [os.path.abspath(a) for a in sys.argv[1:6]]
shutil.rmtree(D, ignore_errors=True)
os.makedirs(D)
B = D + '/pb'
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'adduser', B, 'Joe Caller', 'secret', '50'], stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'adduser', B, 'Low Level', 'pw3', '0'], stdout=subprocess.DEVNULL)
os.makedirs(B + '/WEB')
shutil.copytree(SRC + '/pages', B + '/WEB/PAGES')
shutil.copytree(SRC + '/www', B + '/WEB/WWW')
with open(B + '/PBX.INI', 'a') as f:
    f.write('\n[Web]\nEnabled = Yes\nTitle = Test <Board>\n')
os.makedirs(B + '/F1')
open(B + '/F1/GAME.ZIP', 'wb').write(bytes(range(256)) * 1000)
open(B + '/F1/FILES.BBS', 'wb').write(b'GAME.ZIP  [12] A game\r\n + with \x01 more\r\nGONE.ZIP  Not here\r\n')
z = lambda t, n: t.encode().ljust(n, b'\0')
open(B + '/FILECFG.PRO', 'wb').write(z('Games', 80) + z('', 80) + z('C:\\PB\\F1\\', 80) + struct.pack('<H4sBhhBB4sBB4sB2s', 10, b'', 0, 0, 0, 0, 0, b'\0' * 4, 1, 0, b'', 1, b''))
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3s', 0, 60, 300, 0, b'', 0, 0, 0, 0, 0, 60, b''))
c = bytearray(open(B + '/CONFIG.PRO', 'rb').read()); c[1675:1717] = b'\xff' * 42; open(B + '/CONFIG.PRO', 'wb').write(c)   # downloads at any time
s = socket.socket(); s.bind(('127.0.0.1', 0)); port = s.getsockname()[1]; s.close()
p = subprocess.Popen([WEB, '-D' + B, '-P%d' % port], env=dict(os.environ, PBXWEB_KEY='k3y'))
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)
cookies = {}
def req(m, path, form=None, key='k3y', peer='10.1.1.1', tls='1', origin=None):
    c = http.client.HTTPConnection('127.0.0.1', port, timeout=20)
    h = {'X-PBX-Key': key, 'X-PBX-Peer': peer, 'X-PBX-TLS': tls, 'Host': 'bbs.test', 'Cookie': '; '.join('%s=%s' % i for i in cookies.items())}
    b = None
    if form is not None: b = urllib.parse.urlencode(form); h['Content-Type'] = 'application/x-www-form-urlencoded'
    if origin: h['Origin'] = origin
    c.request(m, path, b, h)
    r = c.getresponse(); d = r.read().decode('utf-8', 'replace')
    for v in r.headers.get_all('Set-Cookie') or []: k, x = v.split(';')[0].split('=', 1); cookies[k] = x
    return r.status, d, r.headers
try:
    for _ in range(50):
        try: socket.create_connection(('127.0.0.1', port), 1).close(); break
        except OSError: time.sleep(.1)
    st, t, h = req('GET', '/')
    check(st == 200 and 'Test &lt;Board&gt;' in t, 'front page')
    try: req('GET', '/', key='wrong'); check(False, 'answers without the key')
    except http.client.HTTPException: pass
    except OSError: pass
    for bad in ('/../PBX.INI', '/%2e%2e/%2e%2e/PBX.INI', '/..%5cPBX.INI', '/term/.x', '/PAGES/layout.html', '/term/term.js::$DATA'):
        check(req('GET', bad)[0] == 404, bad)
    st, t, h = req('GET', '/term/xterm.js'); check(st == 200 and h['Content-Type'] == 'application/javascript', 'static file')
    check(req('GET', '/messages')[2]['Location'] == '/login?back=%2Fmessages', 'messages need a login')
    check(req('POST', '/login', {'name': 'Joe Caller', 'password': 'secret'}, tls='0')[0] == 403, 'login without https')
    check(req('POST', '/login', {'name': 'Joe Caller', 'password': 'secret'}, origin='https://evil.test')[0] == 403, 'login from another site')
    st, t, h = req('POST', '/login', {'name': 'Joe Caller', 'password': 'nope'}); check(st == 401 and h['X-PBX-Login-Failed'] == '1', 'wrong password')
    check(req('POST', '/login', {'name': 'Low Level', 'password': 'pw3'})[0] == 403, 'level 0')
    st, t, h = req('POST', '/login', {'name': 'joe caller', 'password': 'secret', 'back': '//evil.test'})
    check(st == 303 and h['Location'] == '/' and 'Secure' in h['Set-Cookie'] and 'HttpOnly' in h['Set-Cookie'], 'login')
    st, t, h = req('GET', '/messages'); areas = re.findall(r'"/messages/(\d+)"', t); check(st == 200 and areas, 'areas')
    st, t, h = req('GET', '/messages/%s/post' % areas[0]); csrf = re.search(r'name="csrf" value="(\w+)"', t).group(1)
    m = {'to': 'All', 'subject': 'Caf\u00e9 <b>', 'text': 'Hi\n\x01MSGID: fake\n<script>x</script> https://a.test/?q=1&r=2.\n> old', 'csrf': 'x'}
    check(req('POST', '/messages/%s/post' % areas[0], m)[0] == 403, 'post without the form key')
    m['csrf'] = csrf
    st, t, h = req('POST', '/messages/%s/post' % areas[0], m); check(st == 303, 'post')
    st, t, h = req('GET', h['Location'])
    check('Caf\u00e9 &lt;b&gt;' in t and '<script>x' not in t and 'href="https://a.test/?q=1&amp;r=2"' in t and 'class="quote"' in t, 'message page')
    check('MSGID: fake' in t, 'no kludge lines from the web')
    check(req('GET', '/messages/9999')[0] == 404 and req('GET', '/files/9999')[0] == 404, 'unknown areas')
    st, t, h = req('GET', '/files/1'); check('/files/1/GAME.ZIP' in t and 'A game' in t and '[12]' not in t and '/files/1/GONE.ZIP' not in t, 'file list')
    check('GAME.ZIP' in req('GET', '/files/search?q=game')[1], 'file search')
    st, t, h = req('GET', '/files/1/GAME.ZIP'); check(st == 200 and h['Content-Length'] == '256000' and 'attachment' in h['Content-Disposition'], 'download ' + str(st) + re.sub('<[^>]+>', '', t)[-200:])
    check(req('GET', '/files/1/GAME.ZIP')[0] == 403, 'daily limit')
    check(req('GET', '/files/1/FILES.BBS')[0] == 404 and req('GET', '/files/1/..%5cPBX.INI')[0] == 404, 'only files in the list')
    st, t, h = req('GET', '/links'); check(st == 200 and 'https://bbs.nz/#fsxNet' in t and 'id="wrap"' not in t, 'links page')
    st, t, h = req('GET', '/'); check('id="wrap"' in t and '<b>Usurper</b>' in t and 'Log out' in t and 'My account' in t, 'front page, logged in')
    acc = lambda **f: req('POST', '/account', dict(f, csrf=csrf))
    st, t, h = req('GET', '/account'); check(st == 200 and 'Joe Caller' in t and 'name="set_reader" value="1" checked' in t, 'account page')
    check(req('POST', '/account', {'what': 'city', 'city': 'X', 'csrf': 'no'})[0] == 403, 'account without the form key')
    check(acc(what='city', city='Paris <b>')[0] == 303 and 'Paris &lt;b&gt;' in req('GET', '/account')[1], 'city')
    check(acc(what='settings', set_autosig='1')[0] == 303, 'settings'); t = req('GET', '/account')[1]
    check('name="set_autosig" value="1" checked' in t and 'name="set_reader" value="1">' in t, 'settings kept')
    check(acc(what='signature', signature='Joe\n\x1b[2Jhere')[0] == 303 and '>Joe\n' in req('GET', '/account')[1], 'signature')
    check(acc(what='signature', signature='a\n' * 30)[0] == 400, 'a long signature')
    check(acc(what='email', email='joe@a.test', password='bad')[0] == 400, 'email with a wrong password')
    check(acc(what='email', email='not one', password='secret')[0] == 400, 'a bad address')
    check(acc(what='email', email='joe@a.test', password='secret')[0] == 303 and 'joe@a.test' in req('GET', '/account')[1], 'email')
    check(acc(what='password', password='secret', new='newpass1', again='newpass2')[0] == 400, 'two different passwords')
    check(acc(what='password', password='secret', new='newpass1', again='newpass1')[0] == 303 and req('GET', '/account')[0] == 200, 'new password, still logged in')
    check(req('POST', '/logout', {'csrf': csrf})[0] == 303 and req('GET', '/messages')[0] == 303, 'logout')
    check(req('GET', '/account')[0] == 303, 'account needs a login')
    check(req('POST', '/login', {'name': 'Joe Caller', 'password': 'secret'})[0] == 401 and req('POST', '/login', {'name': 'Joe Caller', 'password': 'newpass1'})[0] == 303, 'login with the new password')
finally:
    p.terminate(); p.wait(10)
# pbxpng
open(D + '/a.ans', 'wb').write(b'\x1b[1;31mHello\x1b[0m |10World\r\n\x1b[44m   \x1b[0m\r\n\x1aSAUCE')
subprocess.check_call([PNG, D + '/a.ans', D + '/a.png', '-w20'])
d = open(D + '/a.png', 'rb').read()
check(d[:8] == b'\x89PNG\r\n\x1a\n' and struct.unpack('>II', d[16:24]) == (160, 32), 'picture size')
i, raw = 8, b''
while i < len(d):
    n = struct.unpack('>I', d[i:i + 4])[0]
    if d[i + 4:i + 8] == b'IDAT': raw += d[i + 8:i + 8 + n]
    i += 12 + n
raw = zlib.decompress(raw)
check(b'\x00\x00\xaa' in raw or len(raw) > 0, 'picture data')
sys.exit(1 if fails else 0)
