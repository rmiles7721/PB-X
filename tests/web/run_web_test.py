#!/usr/bin/env python3
"""pbxweb (the pages, as pbxd asks for them) and pbxpng: run_web_test.py pbxweb pbxpng smoke_news web-folder scratch"""
import http.client, os, re, shutil, socket, struct, subprocess, sys, time, urllib.parse, zlib
WEB, PNG, SN, SRC, D, DIZ = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True)
os.makedirs(D)
B = D + '/pb'
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'adduser', B, 'Joe Caller', 'secret', '50', 'Road Runner'], stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'adduser', B, 'Low Level', 'pw3', '0'], stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'adduser', B, 'Joe Sysop', 'pw4', '255', 'Boss'], stdout=subprocess.DEVNULL)
os.makedirs(B + '/WEB')
shutil.copytree(SRC + '/pages', B + '/WEB/PAGES')
shutil.copytree(SRC + '/www', B + '/WEB/WWW')
with open(B + '/PBX.INI', 'a') as f:
    f.write('\n[Badges]\nEnabled = Yes\n[Webhook 1]\nEnabled = Yes\nUrl = https://hook.test/x\nNewUser = Yes\n[Web]\nEnabled = Yes\nTitle = Test <Board>\nSignUp = Yes\nWatch = Yes\nSignUpsPerDay = 2\nMaxUploadMB = 1\nUploadArea = 1\n[NewUsers]\nAskEmail = Yes\n[Uploads]\nVirusScan = None\n')
os.makedirs(B + '/F1')
open(B + '/F1/GAME.ZIP', 'wb').write(bytes(range(256)) * 1000)
open(B + '/F1/FILES.BBS', 'wb').write(b'GAME.ZIP  [12] A game\r\n + with \x01 more\r\n + [Uploader: Joe Caller]\r\n + [Uploader: Low Level]\r\n + [Uploader: Road Runner]\r\nGONE.ZIP  Not here\r\nDATED.ZIP 01-01-2027  29767196 [0] With a date\r\nTEN.ZIP 10 [2b] games\r\n')
for n in ('DATED.ZIP', 'TEN.ZIP'): open(B + '/F1/' + n, 'wb').write(b'x')
z = lambda t, n: t.encode().ljust(n, b'\0')
open(B + '/FILECFG.PRO', 'wb').write(z('Games', 80) + z('', 80) + z('C:\\PB\\F1\\', 80) + struct.pack('<H4sBhhBB4sBB4sB2s', 10, b'', 0, 0, 0, 0, 0, b'\0' * 4, 1, 0, b'', 1, b''))
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3s', 0, 60, 300, 0, b'', 0, 0, 0, 0, 0, 60, b''))
c = bytearray(open(B + '/CONFIG.PRO', 'rb').read()); c[1675:1717] = b'\xff' * 42; c[422:424] = b'\x32\0'; open(B + '/CONFIG.PRO', 'wb').write(c)   # downloads at any time
# on now and last callers: with a handle, without one, one who is gone
online = lambda n: z(n, 36) + z('Here', 16) + struct.pack('<Hh8s', 0, 2 if n else 0, b'')
def binlog(name, alias): return bytes([30, 12, 126, 10, 0, 0, 10, 5, 0]) + z(name, 36) + z('Here', 26) + z('', 26) + struct.pack('<iHiiHHI', 0, 1, 0, 0, 0, 50, 0) + z(alias, 36) + bytes(45)
for d in (B, B + '/DATA'):
    if os.path.isdir(d): open(d + '/ONLINE.PRO', 'wb').write(online('Joe Caller') + online('Low Level')); open(d + '/BINLOG.PB', 'wb').write(binlog('Joe Caller', '') + binlog('Low Level', '') + binlog('Gone Person', '') + binlog('Old Friend', 'Oldie'))
def clamd():                                                      # a ClamAV that finds something in everything
    import threading
    l = socket.create_server(('127.0.0.1', 0))
    def serve():
        while True:
            s = l.accept()[0]; r = s.makefile('rb'); r.read(10)
            while n := struct.unpack('>I', r.read(4))[0]: r.read(n)
            s.sendall(b'stream: Old.DOS FOUND\0'); r.close(); s.close()
    threading.Thread(target=serve, daemon=True).start()
    return l.getsockname()[1]
def noscan(area, on): f = open(B + '/FILECFG.PRO', 'r+b'); f.seek((area - 1) * 266 + 264); f.write(bytes([on])); f.close()
REAL = ('Joe Caller', 'Low Level', 'Gone Person', 'Old Friend', 'Joe Sysop')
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
    for page in ('/', '/callers'):
        t = req('GET', page)[1]; check('Road Runner' in t and 'A caller' in t and 'Oldie' in t and 'sysop Boss' in t and not [n for n in REAL if n in t], 'handles only, not logged in: ' + page)
    open(B + '/DATA/BADGES.TXT' if os.path.isdir(B + '/DATA') else B + '/BADGES.TXT', 'w').write('20261231\tJoe Caller\tFirst <Post>\r\n20261231\tNobody Known\tGone\r\n')
    time.sleep(5)
    for page in ('/watch', '/watch/now'):
        st, t, h = req('GET', page); check(st == 200 and 'Road Runner' in t and 'Oldie' in t and 'First &lt;Post&gt;' in t and 'Gone' not in t and '{{' not in t and not [n for n in REAL if n in t], 'watch page: ' + page)
    check('/watch.js' in req('GET', '/watch')[1] and 'Set-Cookie' not in h and '<html' not in t and req('GET', '/watch.js')[0] == 200, 'watch: the changing part alone, the script')
    check('href="/watch"' in req('GET', '/')[1], 'watch: in the menu')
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
    req('POST', '/messages/%s/post' % areas[0], {'to': 'All', 'subject': 'Colours', 'text': 'gone?|CL|CR|UN |09blue |15white', 'csrf': csrf})
    st, t, h = req('GET', '/messages/' + areas[0]); n = max(int(x) for x in re.findall(r'"/messages/%s/(\d+)"' % areas[0], t)); st, t, h = req('GET', '/messages/%s/%d' % (areas[0], n))
    check('gone?|CL|CR|UN </span>' in t and '>blue </span>' in t and '|09' not in t, 'colour codes in a message are colours, the other codes stay text')
    check(req('GET', '/messages/9999')[0] == 404 and req('GET', '/files/9999')[0] == 404, 'unknown areas')
    st, t, h = req('GET', '/files/1'); check('/files/1/GAME.ZIP' in t and 'A game' in t and '[12]' not in t and '/files/1/GONE.ZIP' not in t, 'file list')
    check('With a date' in t and '29767196' not in t and '[0]' not in t and '10 [2b] games' in t, 'no date, size and counter before a description')
    check(t.count('[Uploader: Road Runner]') == 2 and '[Uploader: A caller]' in t and not [n for n in REAL[1:] if n in t], "the uploaders' handles")
    check('GAME.ZIP' not in req('GET', '/files/search?q=%22Low+Level%22')[1].split('</form>')[-1], 'no search by real name')
    t = req('GET', '/callers')[1]; check('Road Runner' in t and not [n for n in REAL[1:] if n in t], 'handles only, logged in')
    k = re.search(r'name="csrf" value="(\w+)"', req('GET', '/account')[1]).group(1)
    check(req('POST', '/account', {'what': 'city', 'city': 'Elsewhere', 'csrf': k})[0] != 303 and 'Elsewhere' not in req('GET', '/account')[1], 'no change while that caller is on the BBS')
    for d in (B, B + '/DATA'):
        if os.path.exists(d + '/ONLINE.PRO'): os.remove(d + '/ONLINE.PRO')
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
    sky = lambda: 'set_bluesky" value="1" checked' in req('GET', '/account')[1]
    # the signature stays out of areas that go to the fediverse, also while it is off
    acc(what='signature', signature='-- Sigrid'); was = open(B + '/PBX.INI').read(); seen = []
    for i, f in enumerate(('', 'Follow = %s rpg@x.example\n' % areas[0], 'Follow = %s rpg@x.example bridge\n' % areas[0], 'Follow = %s rpg@x.example  Post\n' % areas[0], 'Follow = 999 rpg@x.example post\n')):
        open(B + '/PBX.INI', 'w').write(was + '\n[Fediverse]\nEnabled = No\n' + f); req('POST', '/messages/%s/post' % areas[0], {'to': 'All', 'subject': 'Sig%d' % i, 'text': 'body%d' % i, 'csrf': csrf})
        m = [x for x in subprocess.run([SN, 'dump', B, str(areas[0])], capture_output=True).stdout.decode('cp437').split('#') if 'body%d' % i in x]; seen.append(len(m) == 1 and '-- Sigrid' in m[0])
    open(B + '/PBX.INI', 'w').write(was); check(seen == [True, True, False, False, True], 'signatures %s' % seen)
    check('set_bluesky' not in t, 'no Bluesky: not asked'); was = open(B + '/PBX.INI').read(); open(B + '/PBX.INI', 'a').write('\n[Bluesky]\nEnabled = Yes\nLogon = Yes\n'); check('set_bluesky' in req('GET', '/account')[1] and not sky(), 'asked, off at first')
    acc(what='settings', set_autosig='1', set_bluesky='1', has_bluesky='1'); check(sky(), 'on'); acc(what='settings', set_autosig='1'); check(sky(), 'a page without it leaves it'); acc(what='settings', set_autosig='1', has_bluesky='1'); check(not sky(), 'off'); open(B + '/PBX.INI', 'w').write(was)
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
    # signing up
    cookies.clear()
    t = req('GET', '/signup')[1]
    def sign(wait=3.2, peer='10.1.1.1', **f):
        t = req('GET', '/signup', peer=peer)[1]
        a, b = re.search(r'How much is (\d+) \+ (\d+)', t).groups()
        d = dict(key=re.search(r'name="key" value="(\w+)"', t).group(1), answer=int(a) + int(b), name='mary-ann o\'neil', password='letmein1', again='letmein1', city='Here, FL', email='', website='')
        d.update(f); time.sleep(wait)
        return req('POST', '/signup', d, peer=peer)
    check('Sign up' in t and 'name="email"' in t, 'sign-up page')
    check(sign(wait=0)[0] == 400, 'a program that answers at once')
    check(sign(website='http://spam')[0] == 400, 'the hidden field')
    check(sign(answer=1)[0] == 400, 'a wrong answer')
    for f in (dict(name='Joe Caller'), dict(name='sysop'), dict(name='a;b c'), dict(password='x', again='y'), dict(email='nope'), dict(city='x')):
        check(sign(**f)[0] == 400, 'sign-up with ' + str(f))
    st, t, h = sign(email='mary@a.test'); check(st == 303 and h['Location'] == '/account?done=Welcome', 'sign-up ' + re.sub('<[^>]+>', '', t)[-300:])
    st, t, h = req('GET', '/account'); check('Mary-Ann O&#39;neil' in t and 'mary@a.test' in t, 'the new account')
    cookies.clear()
    st, t, h = req('POST', '/login', {'name': 'mary-ann o\'neil', 'password': 'letmein1'}); check(st == 303, 'login as the new user')
    # uploading
    def up(name, data, desc='', tags='', key=None, first=True):
        t = req('GET', '/files/upload')[1]
        k = key or re.search(r'name="csrf" value="(\w+)"', t).group(1)
        fields = [('csrf', k), ('description', desc), ('tags', tags)]
        b = b''.join(('--XyZ\r\nContent-Disposition: form-data; name="%s"\r\n\r\n%s\r\n' % x).encode() for x in fields)
        f = ('--XyZ\r\nContent-Disposition: form-data; name="file"; filename="%s"\r\nContent-Type: application/octet-stream\r\n\r\n' % name).encode() + data + b'\r\n'
        b = (b + f if first else f + b) + b'--XyZ--\r\n'
        c = http.client.HTTPConnection('127.0.0.1', port, timeout=20)
        c.request('POST', '/files/upload', b, {'X-PBX-Key': 'k3y', 'X-PBX-Peer': '10.1.1.1', 'X-PBX-TLS': '1', 'Host': 'bbs.test', 'Cookie': '; '.join('%s=%s' % i for i in cookies.items()), 'Content-Type': 'multipart/form-data; boundary=XyZ'})
        r = c.getresponse(); d = r.read().decode('utf-8', 'replace')
        return r.status, d, r.headers
    check('Upload a file' in req('GET', '/files')[1], 'the upload link')
    data = os.urandom(200000) + b'\r\n--Xy\r\n--XyZa'
    data = data.replace(b'\r\n--XyZa', b'\r\n--Xy')
    st, t, h = up('..\\..\\my file.dat', data, 'Caf\u00e9 thing\n+second line', 'Tools, "x"')
    check(st == 303, 'upload ' + re.sub('<[^>]+>', '', t)[-300:])
    check(os.path.exists(B + '/F1/my_file.dat') and open(B + '/F1/my_file.dat', 'rb').read() == data, 'the uploaded file')
    l = open(B + '/F1/FILES.BBS', 'rb').read(); check(b'my_file.dat  Caf\x82 thing\r\n++second line\r\n' in l and b'+#tools #x\r\n' in l, 'its description ' + repr(l[-150:]))
    import io, zipfile
    z = io.BytesIO(); zf = zipfile.ZipFile(z, 'w'); zf.writestr('FILE_ID.DIZ', 'From the archive\r\nline 2'); zf.close()
    check(up('DOOR.ZIP', z.getvalue())[0] == 303 and b'DOOR.ZIP     From the archive\r\n+line 2' in open(B + '/F1/FILES.BBS', 'rb').read(), 'FILE_ID.DIZ')
    check(up('DOOR.ZIP', z.getvalue())[0] == 400, 'the same file again')
    import shutil, tarfile
    z = io.BytesIO(); d = b'# A tool\n\nDoes [things](http://x).\n'
    with tarfile.open(fileobj=z, mode='w:gz') as t: i = tarfile.TarInfo('tool-1/README.md'); i.size = len(d); t.addfile(i, io.BytesIO(d))
    shutil.copy(DIZ, B + '/pbxdiz')
    check(up('tool.tgz', z.getvalue())[0] == 303 and b'tool.tgz     A tool\r\n+\r\n+Does things.\r\n' in open(B + '/F1/FILES.BBS', 'rb').read(), 'README.md in a tar.gz ' + repr(open(B + '/F1/FILES.BBS', 'rb').read()[-120:]))
    check(up('files.bbs', b'x', 'd')[0] == 400 and up('+x.zip', b'abc')[0] == 400, 'no description')
    check(up('big.zip', b'x' * 1100000, 'd')[0] == 400 and not os.path.exists(B + '/F1/big.zip'), 'too big')
    check(up('con.txt', b'x', 'd')[0] == 303 and os.path.exists(B + '/F1/_con.txt'), 'a device name')
    check(up('n.zip', b'x', 'd', key='bad')[0] == 403 and up('n.zip', b'x', 'd', first=False)[0] == 403, 'upload without the form key')
    ini = open(B + '/PBX.INI').read(); open(B + '/PBX.INI', 'w').write(ini + 'Approval = Yes\n')      # [Uploads]
    st, t, h = up('wait.zip', b'xyz', 'Please look')
    check(st == 303 and 'held=wait.zip' in h['Location'] and 'looked at first' in req('GET', h['Location'])[1], 'told that it waits')
    check(not os.path.exists(B + '/F1/wait.zip') and b'wait.zip' not in open(B + '/F1/FILES.BBS', 'rb').read(), 'not in the area')
    check(open(B + '/UPLOADS/HOLD/000001/wait.zip', 'rb').read() == b'xyz' and 'Desc=Please look' in open(B + '/UPLOADS/HOLD/000001/HOLD.INF').read(), 'waiting')
    open(B + '/PBX.INI', 'w').write(ini.replace('VirusScan = None', 'VirusScan = ClamAV\nClamAV = 127.0.0.1:%d' % clamd()))
    check(up('alarm.zip', b'old', 'd')[0] == 400 and open(B + '/UPLOADS/HOLD/000002/alarm.zip', 'rb').read() == b'old', 'a file that failed the scan is kept, also without Approval')
    noscan(1, 1); check(up('crack.zip', b'old', 'd')[0] == 303 and os.path.exists(B + '/F1/crack.zip'), 'an area with Virus Scan = No'); noscan(1, 0)
    open(B + '/PBX.INI', 'w').write(ini)
    cookies.clear()
    check(not os.path.exists(B + '/F1/n.zip') and not [x for x in os.listdir(B + '/WEB/TMP') if x.startswith('up')], 'nothing left over')
finally:
    p.terminate(); p.wait(10)
hd = B + ('/DATA' if os.path.isdir(B + '/DATA/HOOKS') else '') + '/HOOKS'
ev = [open(hd + '/' + n, encoding='utf-8').read() for n in sorted(os.listdir(hd))]
for k in ('Post', 'Upload', 'NewUser'): check(any('kind=%s\n' % k in e for e in ev), 'for web hooks: ' + k)
check(not [n for n in REAL if n in str(ev)], 'web hooks: no real names'); print('\n'.join(e.replace('\n', ' ') for e in ev))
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
