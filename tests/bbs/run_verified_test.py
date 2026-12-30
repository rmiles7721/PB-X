#!/usr/bin/env python3
"""Internet email only with a verified address, in the real pbx, pbxweb and pbxmail: sending is refused with the reason, mail from the
Internet waits and arrives after the address is verified, mail between callers always works, nothing goes twice.
run_verified_test.py pbx pbxweb pbxmail pbxtext smoke_import smoke_news theme-folder web-folder scratch"""
import base64, glob, http.client, os, re, shutil, smtplib, socket, struct, subprocess, sys, time, urllib.parse
PBX, WEB, MAIL, TXT, SI, SN, TH, WSRC, D = [os.path.abspath(a) for a in sys.argv[1:10]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'; os.makedirs(D + '/relay')
q = dict(stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA/MAIL', exist_ok=True); os.makedirs(L)
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n'
    '1 82 7 "mailbox" "" terminals=255\r\n2 84 7 "" "" terminals=255\r\n3 82 7 "mailbox send" "" terminals=255\r\n4 82 7 "drafts" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(b''.join(struct.pack('<Hhhh6sHBHHhh3x', n, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60) for n in (20, 25)))
for n, pw, lv, h in (('Mia Mixed', 'secret99', '20', 'Night Owl'), ('Una New', 'secret98', '20', 'Newbie'), ('Wes Web', 'secret97', '20', 'Spider')):
    subprocess.check_call([SN, 'adduser', B, n, pw, lv, h], **q)
subprocess.check_call([SN, 'verify', B, 'Mia Mixed'], **q)
os.makedirs(B + '/WEB'); shutil.copytree(WSRC + '/pages', B + '/WEB/PAGES')
def free():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); n = s.getsockname()[1]; s.close(); return n
smtp, relay, web = free(), free(), free()
open(B + '/PBX.INI', 'a').write('\n[Web]\nEnabled = Yes\n[Email]\nDomain = test.bbs\nMailArea = 1\nMinLevel = 20\nVerifiedLevel = 25\nSmtpPort = %d\nListen = 127.0.0.1\nLoginNeedsTLS = No\n'
    'Relay = 127.0.0.1:%d\nRelayTLS = No\nRelayUser = relay\nRelayPassword = rp\nRetryMinutes = 600\n' % (smtp, relay))
MD = glob.glob(B + '/DATA/MAIL')[0]
open(MD + '/FORWARD.TXT', 'w').write('Una New = una@home.example\n')
os.makedirs(B + '/DATA/DRAFTS', exist_ok=True)
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what, flush=True); fails += not ok
def eventually(f, secs=15):
    end = time.time() + secs
    while time.time() < end:
        if f(): return True
        time.sleep(.2)
    return False
import atexit
procs = [subprocess.Popen([sys.executable, os.path.dirname(os.path.abspath(__file__)) + '/../mail/mock_relay.py', str(relay), D + '/relay'], **q),
         subprocess.Popen([MAIL, '-D' + B, 'server'], stdout=open(D + '/server.txt', 'w')),
         subprocess.Popen([WEB, '-D' + B, '-P%d' % web], env=dict(os.environ, PBXWEB_KEY='k3y'))]
for x in procs: atexit.register(x.kill)
def up(port):
    try: socket.create_connection(('127.0.0.1', port), 1).close(); return True
    except OSError: return False
for port in (smtp, relay, web): eventually(lambda: up(port))
def dump(): return subprocess.run([SN, 'dump', B, '1'], capture_output=True).stdout.decode('latin-1')
def has(to, subj): return len(re.findall(r'to=\[%s\] subj=\[%s' % (re.escape(to), re.escape(subj)), dump()))
def out(): return [open(f, 'rb').read() for f in sorted(glob.glob(D + '/relay/*.eml'), key=os.path.getmtime)]
def held(): return glob.glob(MD + '/HELD/*.EML')
def inbound(to, subj):
    s = smtplib.SMTP('127.0.0.1', smtp)
    s.sendmail('ann@example.com', [to + '@test.bbs'], 'From: Ann Example <ann@example.com>\r\nTo: %s@test.bbs\r\nSubject: %s\r\nMessage-ID: <%s@example.com>\r\n\r\nText of %s\r\n' % (to, subj, subj.replace(' ', '-'), subj)); s.quit()

inbound('newbie', 'Held one'); inbound('una.new', 'Held two'); inbound('night.owl', 'For Mia')
check(has('Mia Mixed', 'For Mia') == 1, 'a verified caller gets Internet mail')
check(len(held()) == 2 and 'Held' not in dump(), 'mail for one who is not is kept, not delivered')
check(has('Una New', 'Internet email is waiting') == 1, 'and the caller is told, once')
# a mail program
s = smtplib.SMTP('127.0.0.1', smtp); s.login('newbie', 'secret98')
try: s.sendmail('newbie@test.bbs', ['ann@example.com'], 'Subject: Out\r\n\r\nx\r\n'); check(False, 'mail program: refused')
except smtplib.SMTPRecipientsRefused as e: check(b'verified' in list(e.recipients.values())[0][1], 'mail program: refused, with the reason')
s.sendmail('newbie@test.bbs', ['night.owl@test.bbs'], 'Subject: Program to Mia\r\n\r\nx\r\n'); s.quit()
check(has('Mia Mixed', 'Program to Mia') == 1, 'mail program: to another caller works')
# whatever wrote it: back to the writer, once
subprocess.check_call([SN, 'bbsmail', B, '1', 'Una New', 'bob@example.com', 'By a door', 'x'])
for _ in range(2): subprocess.run([MAIL, '-D' + B, 'send'], **q)
check(out() == [] and has('Una New', 'Not delivered: By a door') == 1, 'a door\'s message comes back once, nothing went out')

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
def say(t): time.sleep(.3); a.sendall(t)
try:
    until(b'last name'); a.sendall(b'Una New\r'); until(b'our password'); a.sendall(b'secret98\r')
    check(until(b'PICK-ONE:', True, 30) != b'', 'logged in at level 20, without a verified address')
    say(b'3\r'); 
    if b'continue' in until(b'to continue|Internet email'): a.sendall(b'\r'); until(b'Internet email')
    say(b'L'); until(b'which user'); say(b'Night Owl\r'); until(b'Subject'); say(b'From Una\r'); time.sleep(1); say(b'Hello Mia\r\x1a'); until(b'ttach'); say(b'N')
    check(until(b'PICK-ONE:') != b'' and has('Mia Mixed', 'From Una') == 1, 'mail to another caller is written')
    say(b'3\r'); until(b'Internet email'); say(b'I'); check(until(b'only for callers with a verified') != b'', 'Internet email: the reason is shown'); until(b'now\\?'); say(b'N')
    check(b'Internet address' not in until(b'PICK-ONE:'), 'and no address is asked')
    # a draft to an Internet address stays a draft
    open(B + '/DATA/DRAFTS/2_20260101000000.TXT', 'w', newline='').write('Area=1\r\nTo=bob@example.com\r\nSubject=Half done\r\nReply=0\r\n\r\nSome text\r\n')
    say(b'4\r'); until(b'Half done'); say(b'1'); until(b'esume'); say(b'R'); until(b'now\\?'); say(b'N'); until(b'PICK-ONE:')
    d = glob.glob(B + '/DATA/DRAFTS/2_*.TXT'); check(len(d) == 1 and 'Some text' in open(d[0]).read() and 'bob@example.com' in open(d[0]).read(), 'a refused draft is kept')
    # an address of this board can't verify anything
    say(b'2\r'); until(b'address'); say(b'newbie@test.bbs\r'); check(until(b'on this BBS') != b'' and out() == [], 'an address here is refused'); say(b'\r'); until(b'PICK-ONE:')
    # verify from the refusal, then go on writing
    say(b'3\r'); until(b'Internet email'); say(b'I'); until(b'now\\?'); say(b'Y'); until(b'address'); say(b'una@home.example\r')
    check(eventually(lambda: len(out()) == 1), 'the code goes out')
    m = out()[0]; code = re.search(rb'\b(\d{6})\b', m.split(b'\n\n', 1)[-1])
    check(b'<una@home.example>' in m and code is not None, 'to the address given')
    until(b'code'); say(code.group(1) + b'\r'); t = until(b'Internet address|PICK-ONE:', True); check(b'has been verified' in t and t.endswith(b'Internet address'), 'verified, and on to the address')
    say(b'bob@example.com\r'); until(b'Subject'); say(b'At last\r'); time.sleep(1); say(b'Hello Bob\r\x1a'); until(b'ttach'); say(b'N'); until(b'PICK-ONE:')
    check(eventually(lambda: has('Una New', 'Held one') == has('Una New', 'Held two') == 1 and not held()), 'the mail that waited is there, during the call')
    subprocess.run([MAIL, '-D' + B, 'send'], **q); subprocess.run([MAIL, '-D' + B, 'send'], **q)
    check(sum(b'Hello Bob' in x for x in out()) == 1 and not any(b'Subject: By a door' in x for x in out()), 'the new mail went out once, the refused one never')
finally:
    a.close()
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
check(re.search(r'Una New +newbie@test.bbs\n', subprocess.run([MAIL, '-D' + B, 'users'], capture_output=True, text=True).stdout) is not None, 'still verified after the call')
check(re.search(r'Wes Web .*not verified', subprocess.run([MAIL, '-D' + B, 'users'], capture_output=True, text=True).stdout) is not None, 'pbxmail users says who is not')
# the web site
cookie = ''
def req(m, path, form=None):
    global cookie
    c = http.client.HTTPConnection('127.0.0.1', web, timeout=20)
    h = {'X-PBX-Key': 'k3y', 'X-PBX-Peer': '10.1.1.1', 'X-PBX-TLS': '1', 'Host': 'bbs.test', 'Cookie': cookie, 'Content-Type': 'application/x-www-form-urlencoded'}
    c.request(m, path, urllib.parse.urlencode(form) if form else None, h); r = c.getresponse(); t = r.read().decode('utf-8', 'replace')
    if r.headers['Set-Cookie']: cookie = r.headers['Set-Cookie'].split(';')[0]
    return r.status, t
req('POST', '/login', dict(name='Wes Web', password='secret97')); st, t = req('GET', '/messages/1/post'); key = re.search(r'name="csrf" value="(\w+)"', t).group(1)
st, t = req('POST', '/messages/1/post', dict(csrf=key, to='bob@example.com', subject='Web out', text='Kept text')); check(st == 400 and 'verified email address' in t and 'Kept text' in t, 'web: refused with the reason, the text stays')
check(req('POST', '/messages/1/post', dict(csrf=key, to='Night Owl', subject='Web local', text='x'))[0] == 303 and has('Night Owl', 'Web local') == 1, 'web: to another caller works')
print('%d failures' % fails); sys.exit(fails != 0)
