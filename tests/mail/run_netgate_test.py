#!/usr/bin/env python3
"""An email becomes a netmail (pbxmail): run_netgate_test.py pbxmail smoke_news scratch.  Needs dkimpy and cryptography (an independent signer); skipped without."""
try: import dkim, cryptography
except ImportError: print("netgate: skipped, no dkimpy"); raise SystemExit(0)
import sys,base64,dkim,time,email.utils,socketserver,threading,struct
from cryptography.hazmat.primitives.asymmetric import rsa
from cryptography.hazmat.primitives import serialization as S
k=rsa.generate_private_key(65537,2048)
pem=k.private_bytes(S.Encoding.PEM,S.PrivateFormat.TraditionalOpenSSL,S.NoEncryption())
pub=base64.b64encode(k.public_key().public_bytes(S.Encoding.DER,S.PublicFormat.SubjectPublicKeyInfo)).decode()
def mail(frm='me@gmail.test',to='john.doe.1-229-426@bbs.test',subj='Hi  there',body='Hello \r\n\r\n  two\t words\r\n.dot\r\n\r\n\r\n',mid=None,date=None,dom=None,extra=b''):
    h=(f'From: Rich <{frm}>\r\nDate: {date or email.utils.formatdate()}\r\nMessage-ID: {mid or email.utils.make_msgid()}\r\nSubject: {subj}\r\n folded\r\nTo: {to}\r\nMIME-Version: 1.0\r\nContent-Type: text/plain; charset="UTF-8"\r\n').encode()
    m=h+b'\r\n'+body.encode()
    sig=dkim.sign(m,b'k1',(dom or frm.split('@')[1]).encode(),pem,canonicalize=(b'relaxed',b'relaxed'),include_headers=[b'from',b'to',b'subject',b'date',b'message-id',b'mime-version',b'cc'])
    return b'Received: from x\r\n by y\r\n'+sig+m
class Dns(socketserver.BaseRequestHandler):
    def handle(s):
        tcp=isinstance(s.request,__import__('socket').socket)
        if tcp: d=s.request.recv(4096)[2:]
        else: d=s.request[0]
        p=12
        while d[p]: p+=d[p]+1
        q=d[12:p+5]; n=b'.'.join
        ok=b'k1\x0a_domainkey' in q and b'gmail' in q
        t=('v=DKIM1; k=rsa; p='+pub).encode(); r=b''.join(bytes([len(t[i:i+255])])+t[i:i+255] for i in range(0,len(t),255))
        a=d[:2]+struct.pack('>5H',0x8180 if ok else 0x8183,1,int(ok),0,0)+q+(b'\xc0\x0c'+struct.pack('>HHIH',16,1,60,len(r))+r if ok else b'')
        if tcp: s.request.sendall(struct.pack('>H',len(a))+a)
        else: s.request[1].sendto(a,s.client_address)
def dns(port):
    socketserver.TCPServer.allow_reuse_address=True
    for c in (socketserver.ThreadingTCPServer,socketserver.ThreadingUDPServer): threading.Thread(target=c(('127.0.0.1',port),Dns).serve_forever,daemon=True).start()
import os, shutil, smtplib, subprocess
M, SN, D = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), os.path.abspath(sys.argv[3])
shutil.rmtree(D, True); os.makedirs(D); B = D + '/pb'
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'adduser', B, 'Joe Sysop', 'secret', '100'], stdout=subprocess.DEVNULL)
P = 25000 + os.getpid() % 3000; dns(P + 1); os.makedirs(D + '/relay')
here = os.path.dirname(os.path.abspath(__file__))
relay = subprocess.Popen([sys.executable, here + '/mock_relay.py', str(P + 2), D + '/relay'])
open(B + '/PBX.INI', 'w').write(f'[Email]\nDomain = bbs.test\nMailArea = 1\nMinLevel = 25\nSmtpPort = {P}\nListen = 127.0.0.1\nDnsServers = 127.0.0.1:{P+1}\nRelay = 127.0.0.1:{P+2}\nRelayTLS = No\nRelayUser = relay\nRelayPassword = rp\nNetmailFrom = Me@gmail.test; Rich Miles\n')
open(B + '/FTN.INI', 'w').write('[FTN]\nSysopName = Joe Sysop\nNetmailArea = 1\n[Domains]\nDomain = fidonet 2\n[Link 2:250/2]\nName = Up\nRoute = 1:* 2:*\n')
srv = subprocess.Popen([M, '-D' + B, 'server'], stdout=open(D + '/out', 'w'), stderr=subprocess.STDOUT)
bad = 0
def check(ok, what):
    global bad
    if not ok: bad += 1; print('FAIL:', what)
def send(m, to='john.doe.1-229-426@bbs.test'):
    s = smtplib.SMTP('127.0.0.1', P, timeout=20)
    try: s.sendmail('x@gmail.test', [to], m); return 250
    except smtplib.SMTPDataError as e: return e.smtp_code
    except smtplib.SMTPRecipientsRefused as e: return list(e.recipients.values())[0][0]
    finally:
        try: s.quit()
        except Exception: pass
def area(): return subprocess.run([SN, 'dump', B, '1'], capture_output=True, text=True, errors='replace').stdout
for _ in range(50):
    try: smtplib.SMTP('127.0.0.1', P, timeout=2).quit(); break
    except OSError: time.sleep(.2)
try:
    g = mail(); check(send(g) == 250, 'accepted'); a = area(); check('from=[Rich Miles] to=[John Doe] subj=[Hi there folded]' in a.replace('  ', ' ') and 'words' in a, 'the netmail: ' + a)
    n = a.count('to=[John Doe]'); check(send(g) == 250 and area().count('to=[John Doe]') == n, 'the same one twice')
    for what, m in (('changed text', mail().replace(b'Hello', b'Hullo')), ('other sender', mail(frm='you@gmail.test')), ('forged domain', mail(dom='evil.gmail')), ('old', mail(date=email.utils.formatdate(time.time() - 9 * 86400))), ('not in To', mail(to='jane.doe.1-229-426@bbs.test')), ('unsigned', b'From: me@gmail.test\r\nTo: john.doe.1-229-426@bbs.test\r\nMessage-ID: <1@x>\r\n\r\nhi')):
        check(send(m) == 550, what)
    check(area().count('to=[John Doe]') == n, 'something refused got in')
    check(send(mail(to='al.21-1-100@bbs.test'), 'al.21-1-100@bbs.test') == 250 and not area().count('to=[Al]'), 'no link'); time.sleep(1)
    check(any('no link for zone 21' in email.message_from_file(open(D + '/relay/' + f, errors='replace')).get_payload(decode=True).decode() for f in os.listdir(D + '/relay')), 'the sender is told')
    check(send(mail(to='no.body@bbs.test'), 'no.body@bbs.test') == 550, 'no such user')
    check(os.path.exists(B + '/FTNPOST.SEM'), 'pbxd is told')
finally:
    srv.terminate(); relay.terminate()
if bad: print(open(D + '/out').read()[-3000:])
print('netgate:', 'FAILED' if bad else 'PASSED'); sys.stdout.flush(); os._exit(bad != 0)
