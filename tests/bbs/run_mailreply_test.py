#!/usr/bin/env python3
"""Replies to one Internet email, from the mailbox of the real pbx (twice) and the web site, the last one written just before
the original is deleted: every one goes out.  run_mailreply_test.py pbx pbxweb pbxmail pbxtext smoke_import smoke_news theme-folder web-folder scratch"""
import glob, http.client, os, re, shutil, smtplib, socket, struct, subprocess, sys, time, urllib.parse
PBX, WEB, MAIL, TXT, SI, SN, TH, WSRC, D = [os.path.abspath(a) for a in sys.argv[1:10]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'; os.makedirs(D + '/relay')
q = dict(stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 82 7 "mailbox" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 100, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '100', 'Night Owl'], **q); subprocess.check_call([SN, 'verify', B, 'Mia Mixed'], **q)
os.makedirs(B + '/WEB'); shutil.copytree(WSRC + '/pages', B + '/WEB/PAGES')
def free():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); n = s.getsockname()[1]; s.close(); return n
smtp, relay, web = free(), free(), free()
open(B + '/PBX.INI', 'a').write('\n[Web]\nEnabled = Yes\n[Email]\nDomain = test.bbs\nMailArea = 1\nMinLevel = 25\nSmtpPort = %d\nListen = 127.0.0.1\nRelay = 127.0.0.1:%d\nRelayTLS = No\nRelayUser = relay\nRelayPassword = rp\nRetryMinutes = 600\n' % (smtp, relay))
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def wait(port):
    for _ in range(50):
        try: socket.create_connection(('127.0.0.1', port), 1).close(); return
        except OSError: time.sleep(.1)
import atexit
procs = [subprocess.Popen([sys.executable, os.path.dirname(os.path.abspath(__file__)) + '/../mail/mock_relay.py', str(relay), D + '/relay'], **q)]
atexit.register(procs[0].kill)
srv = subprocess.Popen([MAIL, '-D' + B, 'server'], **q); wait(smtp); wait(relay)
s = smtplib.SMTP('127.0.0.1', smtp)
s.sendmail('ann@example.com', ['night.owl@test.bbs'], 'From: Ann Example <ann@example.com>\r\nTo: night.owl@test.bbs\r\nSubject: Question\r\nMessage-ID: <q1@example.com>\r\n\r\nHow are you?\r\n'); s.quit()
srv.terminate(); srv.wait()
a, b = socket.socketpair(); a.settimeout(.2); got = b''
p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **q); b.close()
def until(t, enter=False, secs=15):
    global got
    quiet, end = 0, time.time() + secs
    while not re.search(t, got) and time.time() < end:
        try: x = a.recv(65536); quiet = 0
        except socket.timeout:
            quiet += 1
            if enter and quiet % 5 == 0: a.sendall(b'\r')
            continue
        except OSError: break
        if not x: break
        got += x
        if b'\x1b[6n' in x: a.sendall(b'\x1b[24;80R')
    m = re.search(t, got)
    if not m: print('no %r in %r' % (t, got[-1500:])); got = b''; return b''
    r, got = got[:m.end()], got[m.end():]; return r
def mailbox():
    a.sendall(b'1\r')
    if b'continue' in until(b'to continue|Inbox'): a.sendall(b'\r'); until(b'Inbox')
    until(b'Question'); time.sleep(.5)
def dump(): return subprocess.run([SN, 'dump', B, '1'], capture_output=True).stdout.decode('latin-1')
def saved(n):
    for _ in range(50):
        if dump().count('subj=[') >= n: return True
        time.sleep(.1)
    return False
try:
    until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(b'secret99\r')
    check(until(b'PICK-ONE:', True, 30) != b'', 'logged in')
    mailbox(); a.sendall(b'\r'); check(until(b'How are you') != b'', 'the mail is shown')
    for n in (1, 2):
        time.sleep(.5); a.sendall(b'R'); until(b'Subject:.*Question'); a.sendall(b'\r'); until(b'Private'); a.sendall(b'\r')
        time.sleep(1); a.sendall(b'Answer %d\r\x1a' % n); until(b'Reading Messages')
        check(saved(1 + n), 'reply %d saved' % n)
    # changing a reply that hasn't gone out yet keeps where it goes
    a.sendall(b'Q'); until(b'Inbox|Sent'); time.sleep(.5); a.sendall(b'Q'); until(b'PICK-ONE:'); mailbox(); a.sendall(b'\t'); until(b'Sent'); time.sleep(.5); a.sendall(b'\r'); check(until(b'Answer 2') != b'', 'the second reply in Sent')
    time.sleep(.5); a.sendall(b'E'); time.sleep(1); a.sendall(b'\x1a'); check(until(b'Message saved') != b'' and 'prev' in dump() and saved(3), 'the second reply edited')
    until(b'Reading Messages'); a.sendall(b'Q'); until(b'Inbox|Sent'); time.sleep(.5); a.sendall(b'Q'); until(b'PICK-ONE:'); mailbox(); a.sendall(b'\r'); check(until(b'How are you') != b'', 'back at the original')
    # the web site: a third one
    procs.append(subprocess.Popen([WEB, '-D' + B, '-P%d' % web], env=dict(os.environ, PBXWEB_KEY='k3y'))); atexit.register(procs[-1].kill); wait(web)
    cookie = ''
    def req(m, path, form=None):
        global cookie
        c = http.client.HTTPConnection('127.0.0.1', web, timeout=20)
        h = {'X-PBX-Key': 'k3y', 'X-PBX-Peer': '10.1.1.1', 'X-PBX-TLS': '1', 'Host': 'bbs.test', 'Cookie': cookie, 'Content-Type': 'application/x-www-form-urlencoded'}
        c.request(m, path, urllib.parse.urlencode(form) if form else None, h); r = c.getresponse(); t = r.read().decode('utf-8', 'replace')
        if r.headers['Set-Cookie']: cookie = r.headers['Set-Cookie'].split(';')[0]
        return r.status, t
    check(req('POST', '/login', dict(name='Mia Mixed', password='secret99'))[0] == 303, 'web login')
    st, t = req('GET', '/messages/1/post?reply=1'); key = re.search(r'name="csrf" value="(\w+)"', t)
    check(key and req('POST', '/messages/1/post', dict(csrf=key.group(1), reply='1', to='Ann Example', subject='Re: Question', text='Answer 3'))[0] == 303 and saved(4), 'reply 3, on the web site')
    # the original goes before pbxmail has sent anything
    a.sendall(b'D'); until(b'\\?'); a.sendall(b'Y'); time.sleep(1)
    check('from=[Ann Example]' not in dump(), 'the original is deleted')
finally:
    a.close()
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
def send(): return subprocess.run([MAIL, '-D' + B, 'send'], capture_output=True).returncode
def body(f):
    import email
    env, to, m = open(f, 'rb').read().split(b'\n', 2); m = email.message_from_bytes(m)
    return m.get_payload(decode=True).decode().strip().split('\n')[-1].strip(), to.strip(), m['From'], m['In-Reply-To']
send(); r = sorted(body(f) for f in glob.glob(D + '/relay/*.eml'))
want = [('Answer %d' % n, b'X-Env-To: <ann@example.com>', 'Night Owl <night.owl@test.bbs>', '<q1@example.com>') for n in (1, 2, 3)]
check(r == want, 'every reply went to the writer, once, tied to the question: %r' % r)
send(); check(len(glob.glob(D + '/relay/*.eml')) == 3 and 'Not delivered' not in dump(), 'nothing twice')
print('%d failures' % fails); sys.exit(fails != 0)
