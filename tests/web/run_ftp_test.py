#!/usr/bin/env python3
"""pbxftp, the FTP server: run_ftp_test.py pbxftp smoke_news scratch"""
import ftplib, io, os, re, shutil, socket, ssl, struct, subprocess, sys, time, zipfile
HOST = os.environ.get('PBX_TEST_HOST', '127.0.0.1')          # ::1 tries it over IPv6 (EPSV)
FTP, SN, D, DIZ = [os.path.abspath(a) for a in sys.argv[1:5]]
shutil.rmtree(D, ignore_errors=True)
os.makedirs(D)
B = D + '/pb'
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'adduser', B, 'Joe Caller', 'secret', '50'], stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'adduser', B, 'Low Level', 'pw3', '5'], stdout=subprocess.DEVNULL)
for i in range(2): subprocess.check_call([SN, 'post', B, '1', 'Ann', 'Hello %d' % i, 'Text %d' % i], stdout=subprocess.DEVNULL)
z = lambda t, n: t.encode('cp437').ljust(n, b'\0')
area = lambda name, dir, level, group: z(name, 80) + z('', 80) + z('C:\\PB\\%s\\' % dir, 80) + struct.pack('<H4sBhhBB4sBB4sB2s', level, b'', 0, 0, 0, 0, 0, bytes([group, 0, 0, 0]), group == 0, 0, b'', 1, b'')
open(B + '/FILECFG.PRO', 'wb').write(area('Games / Fun', 'F1', 10, 1) + area('Secret', 'F2', 100, 1) + area('Caf\u00e9', 'F3', 10, 0) + area('Uploads here', 'UP', 100, 1))
open(B + '/FGROUPS.PB', 'wb').write(z('DOS stuff', 80) + struct.pack('<H', 0) + b'\0' * 18)
for d in ('F1', 'F2', 'F3', 'UP', 'NODE'): os.makedirs(B + '/' + d, exist_ok=True)
data = os.urandom(300000)
open(B + '/F1/GAME.ZIP', 'wb').write(data); open(B + '/F1/HIDDEN.ZIP', 'wb').write(b'not in the list')
open(B + '/F1/FILES.BBS', 'wb').write(b'GAME.ZIP  [12] A game\r\n+ more\r\nGONE.ZIP  Not here\r\n')
open(B + '/F2/S.ZIP', 'wb').write(b'secret'); open(B + '/F2/FILES.BBS', 'wb').write(b'S.ZIP  Secret\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3s', 0, 60, 400, 0, b'', 0, 0, 0, 0, 0, 60, b''))
c = bytearray(open(B + '/CONFIG.PRO', 'rb').read()); c[1675:1717] = b'\xff' * 42; open(B + '/CONFIG.PRO', 'wb').write(c)   # downloads at any time
s = socket.socket(socket.AF_INET6 if ':' in HOST else socket.AF_INET); s.bind((HOST, 0)); port = s.getsockname()[1]; s.close()
os.makedirs(B + '/CERTS')
subprocess.check_call(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', B + '/CERTS/domain.key', '-out', B + '/CERTS/fullchain.pem', '-days', '2', '-subj', '/CN=bbs.test'], stderr=subprocess.DEVNULL)
with open(B + '/PBX.INI', 'a') as f:
    f.write('\n[Certificate]\nFolder = C:\\PB\\CERTS\n[QWK]\nBBSID = TESTBBS\n[FTP]\nEnabled = Yes\nPort = %d\nPassivePorts = 42000-42050\nUploadArea = 4\nMaxUploadMB = 1\nPerAddress = 3\nLevel = 10\n[Uploads]\nVirusScan = None\n[QWK Node 1]\nID = FRIEND\nPassword = boardpw\nDirectory = C:\\PB\\NODE\n' % port)
p = subprocess.Popen([FTP, '-D' + B])
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)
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
def refused(what, f, *a):
    try: r = f(*a)
    except ftplib.all_errors as e: return str(e)
    check(False, what + ' was allowed: ' + repr(r)); return ''
def connect(user='joe caller', pw='secret', cls=ftplib.FTP, **k):
    f = cls(**k); f.encoding = 'utf-8'; f.connect(HOST, port, timeout=20); f.login(user, pw); return f
def fetch(f, n, **k):
    b = io.BytesIO(); f.retrbinary('RETR ' + n, b.write, **k); return b.getvalue()
try:
    for i in range(300):
        try: socket.create_connection((HOST, port), 1).close(); break
        except OSError: time.sleep(.1)
    check('530' in refused('a wrong password', connect, 'joe caller', 'nope'), 'wrong password')
    refused('nobody', connect, 'Nobody Here', 'x'); refused('a low level', connect, 'low level', 'pw3')
    f = connect()
    check(f.pwd() == '/', 'pwd ' + f.pwd())
    n = f.nlst(); check(n == ['DOS stuff', 'General', 'Uploads', 'TESTBBS.QWK'], 'the root ' + repr(n))
    check(f.nlst('DOS stuff') == ['Games - Fun'], 'areas of a group ' + repr(f.nlst('DOS stuff')))
    check(f.nlst('General') == ['Caf\u00e9'], 'UTF-8')
    def minage(a): g = open(B + '/FILECFG.PRO', 'r+b'); g.seek(2 * 266 + 258); g.write(bytes([a])); g.close()      # the third area
    minage(18)                                                       # from 18: no birth date, one that can't be, one that is old enough
    for born, seen in ((None, False), ((30, 2, 1980), False), ((1, 1, 1970), True)):
        if born: subprocess.check_call([SN, 'birth', B, 'Joe Caller', *map(str, born)])
        g = connect(); check(('General' in g.nlst('/')) == seen, 'minimum age, born %r: %r' % (born, g.nlst('/'))); g.quit()
    minage(0)
    f.cwd('/dos STUFF/games - fun'); check(f.pwd() == '/DOS stuff/Games - Fun', 'its name as it is written')
    check(f.nlst() == ['GAME.ZIP'], 'only what is in the list ' + repr(f.nlst()))
    l = []; f.retrlines('LIST -al', l.append); check(len(l) == 1 and re.match(r'-rw-r--r-- 1 pbx pbx +300000 \w{3} [ \d]\d [\d: ]{5} GAME\.ZIP$', l[0]), 'LIST ' + repr(l))
    m = list(f.mlsd()); check(m[0][0] == 'GAME.ZIP' and m[0][1]['size'] == '300000', 'MLSD')
    check(f.nlst('*.zip') == ['GAME.ZIP'] and f.nlst('*.txt') == [], 'wildcards')
    f.voidcmd('TYPE I'); check(f.size('GAME.ZIP') == 300000, 'SIZE')
    check(fetch(f, 'game.zip') == data, 'a download'); check(fetch(f, '/DOS stuff/Games - Fun/GAME.ZIP', rest=299000) == data[299000:], 'the rest of one')
    check('download limit' in refused('over the limit', fetch, f, 'GAME.ZIP'), 'the limit of a day')
    check(b'00001 C:\\PB\\F1\\GAME.ZIP' in open(B + '/DOWNLOAD.LOG', 'rb').read(), 'DOWNLOAD.LOG')
    for bad in ('HIDDEN.ZIP', '../../S.ZIP', '/DOS stuff/Secret/S.ZIP', '/etc/passwd', '..\\F2\\S.ZIP', 'C:\\PB\\CONFIG.PRO', '/Uploads/../../CONFIG.PRO', 'FILES.BBS'):
        check('550' in refused(bad, fetch, f, bad), bad)
    refused('CWD to a secret area', f.cwd, '/DOS stuff/Secret'); refused('CWD outside', f.cwd, '/../..//F2')
    # somebody else's address in PORT
    check('500' in refused('PORT to another address', f.sendcmd, 'PORT 10,1,2,3,100,1') and '500' in refused('a low port', f.sendcmd, 'PORT 127,0,0,1,0,25'), 'PORT')
    f.set_pasv(False); check(f.nlst('/General') == ['Caf\u00e9'], 'active mode'); f.set_pasv(True)
    # uploads
    b = io.BytesIO(); q = zipfile.ZipFile(b, 'w'); q.writestr('FILE_ID.DIZ', 'From the archive\r\nline 2'); q.close()
    f.storbinary('STOR /Uploads/New Door.zip', io.BytesIO(b.getvalue()))
    check(open(B + '/UP/New_Door.zip', 'rb').read() == b.getvalue() and b'New_Door.zip From the archive\r\n+line 2' in open(B + '/UP/FILES.BBS', 'rb').read(), 'an upload')
    import shutil, tarfile
    b = io.BytesIO(); d = b'Little Tool\r\n'
    with tarfile.open(fileobj=b, mode='w:xz') as t: i = tarfile.TarInfo('README.TXT'); i.size = len(d); t.addfile(i, io.BytesIO(d))
    shutil.copy(DIZ, B + '/pbxdiz'); f.storbinary('STOR /Uploads/tool.txz', io.BytesIO(b.getvalue()))
    check(b'tool.txz     Little Tool\r\n' in open(B + '/UP/FILES.BBS', 'rb').read(), 'README.TXT in a tar.xz')
    check('already' in refused('the same again', f.storbinary, 'STOR /Uploads/New Door.zip', io.BytesIO(b'x')), 'a dupe')
    def big():                                                         # the server closes before it has all of it: sending can fail first, then its answer is still to come
        try: return f.storbinary('STOR /Uploads/big.zip', io.BytesIO(b'x' * 1200000))
        except OSError: return f.voidresp()
    check('Too big' in refused('too big', big), 'too big')
    refused('an upload into an area', f.storbinary, 'STOR /DOS stuff/Games - Fun/x.zip', io.BytesIO(b'x')); refused('DELE', f.delete, '/DOS stuff/Games - Fun/GAME.ZIP')
    ini = open(B + '/PBX.INI').read(); open(B + '/PBX.INI', 'w').write(ini.replace('[Uploads]\n', '[Uploads]\nApproval = Yes\n'))
    r = f.storbinary('STOR /Uploads/wait.txt', io.BytesIO(b'xyz')); check('looked at first' in r and not os.path.exists(B + '/UP/wait.txt') and open(B + '/UPLOADS/HOLD/000001/wait.txt').read() == 'xyz', 'an upload that waits ' + r)
    open(B + '/PBX.INI', 'w').write(ini.replace('VirusScan = None', 'VirusScan = ClamAV\nClamAV = 127.0.0.1:%d' % clamd()))
    refused('a file that fails the scan', f.storbinary, 'STOR /Uploads/alarm.zip', io.BytesIO(b'old')); check(os.path.exists(B + '/UPLOADS/HOLD/000002/alarm.zip'), 'it is kept')
    noscan(4, 1); f.storbinary('STOR /Uploads/crack.zip', io.BytesIO(b'old')); check(os.path.exists(B + '/UP/crack.zip'), 'an area with Virus Scan = No'); noscan(4, 0)
    refused('scanned again at once', f.storbinary, 'STOR /Uploads/again.zip', io.BytesIO(b'old')); check(os.path.exists(B + '/UPLOADS/HOLD/000003/again.zip'), 'Virus Scan = Yes counts from the first upload')
    open(B + '/PBX.INI', 'w').write(ini)
    # QWK
    k = zipfile.ZipFile(io.BytesIO(fetch(f, '/TESTBBS.QWK'))); check(b'Hello 1' in k.read('MESSAGES.DAT') and b'TESTBBS' in k.read('CONTROL.DAT'), 'the QWK packet')
    check('No new messages' in refused('the packet again', fetch, f, '/TESTBBS.QWK'), 'read now')
    check('TESTBBS.QWK' not in f.nlst('/'), 'nothing new: no packet')
    def rep(id, conf, text):
        t = text.encode() + b'\xe3'; n = 1 + (len(t) + 127) // 128
        h = b' ' + str(conf).encode().ljust(7) + b'12-25-26' + b'10:00' + b'ALL'.ljust(25) + b'JOE CALLER'.ljust(25) + b'By FTP'.ljust(25) + b' ' * 12 + b' ' * 8 + str(n).encode().ljust(6) + b'\xe1' + struct.pack('<H', conf) + b'\0\0 '
        o = io.BytesIO(); w = zipfile.ZipFile(o, 'w'); w.writestr(id + '.MSG', id.encode().ljust(128) + h + t.ljust((n - 1) * 128)); w.close(); return io.BytesIO(o.getvalue())
    check('1 messages posted' in f.storbinary('STOR /testbbs.rep', rep('TESTBBS', 1, 'Reply text')), 'replies')
    d = subprocess.run([SN, 'dump', B, '1'], stdout=subprocess.PIPE).stdout; check(b'By FTP' in d and b'Reply text' in d, 'the posted reply')
    check('another board' in refused('a packet of another board', f.storbinary, 'STOR /TESTBBS.REP', rep('OTHER', 1, 'x')), 'another board')
    # a board of the QWK network
    open(B + '/NODE/TESTBBS.QWK', 'wb').write(b'packet'); open(B + '/NODE/note.txt', 'w').write('x')
    refused('a wrong board password', connect, 'FRIEND', 'x')
    n = connect('friend', 'boardpw'); check(sorted(n.nlst()) == ['TESTBBS.QWK', 'note.txt'], 'its folder')
    check(fetch(n, 'TESTBBS.QWK') == b'packet' and not os.path.exists(B + '/NODE/TESTBBS.QWK'), 'fetched = gone')
    n.storbinary('STOR TESTBBS.REP', io.BytesIO(b'reply')); check(open(B + '/NODE/TESTBBS.REP', 'rb').read() == b'reply', 'its reply packet')
    check('450' in refused('a second one', n.storbinary, 'STOR TESTBBS.REP', io.BytesIO(b'r2')), 'the first is kept')
    refused('another name', n.storbinary, 'STOR x.exe', io.BytesIO(b'r2')); refused('out of its folder', fetch, n, '../CONFIG.PRO')
    # too many from one address
    a = connect(); check('421' in refused('a fourth connection', connect), 'PerAddress'); a.quit(); n.quit()
    # TLS
    time.sleep(.3)
    x = ssl.create_default_context(); x.check_hostname = False; x.verify_mode = ssl.CERT_NONE
    t = connect(cls=ftplib.FTP_TLS, context=x); t.prot_p(); check(t.nlst('/DOS stuff') == ['Games - Fun'], 'TLS'); t.storbinary('STOR /Uploads/tls.bin', io.BytesIO(data)); check(open(B + '/UP/tls.bin', 'rb').read() == data, 'an upload with TLS')
    t.close(); f.quit()
    check(not os.listdir(B + '/UPLOADS/FTP'), 'nothing left over ' + repr(os.listdir(B + '/UPLOADS/FTP')))
finally:
    p.terminate(); p.wait(10)
log = open(B + '/LOGS/FTP.LOG').read()
check('secret' not in log and 'boardpw' not in log and 'wrong login as "joe caller"' in log, 'the log')
print('%d failed' % fails if fails else 'ftp: PASSED')
if fails: print(log)
sys.exit(fails != 0)
