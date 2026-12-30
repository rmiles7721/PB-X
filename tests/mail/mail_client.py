#!/usr/bin/env python3
"""pbxmail test client steps.   mail_client.py <step> <smtp port> <pop3 port> [cafile]"""
import smtplib, poplib, ssl, sys, email
from email.message import EmailMessage
import os
step, sp, pp = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
CA = os.environ.get('MAIL_CA')
def ctx():
    c = ssl.create_default_context(cafile=CA); c.check_hostname = False; return c
def pop_tls():
    p = poplib.POP3('127.0.0.1', pp); p.stls(context=ctx()); return p
def msg(frm, to, subj, body):
    m = EmailMessage(); m['From'] = frm; m['To'] = to; m['Subject'] = subj; m['Message-ID'] = '<t-%s@example.com>' % subj.replace(' ', '-')
    m.set_content(body); return m
def ok(c, why):
    if not c: print('FAIL:', why); sys.exit(1)
if step == 'inbound':
    s = smtplib.SMTP('127.0.0.1', sp)
    s.send_message(msg('Ann Example <ann@example.com>', 'captain.obvious@test.bbs', 'Hello Captain', 'Hi there, caf\u00e9 time?\n\nAnn'))
    for to, code in (('nobody@test.bbs', 550), ('low.level@test.bbs', 550), ('someone@elsewhere.com', 554)):
        try: s.sendmail('ann@example.com', [to], 'Subject: x\r\n\r\nx'); ok(False, 'accepted ' + to)
        except smtplib.SMTPRecipientsRefused as e: ok(list(e.recipients.values())[0][0] == code, '%s gave %s' % (to, e.recipients))
    s.quit(); print('inbound ok')
elif step == 'pop':
    p = pop_tls()
    try: p.user('captain.obvious'); p.pass_('wrong'); ok(False, 'wrong password accepted')
    except poplib.error_proto: pass
    p = pop_tls(); p.user('captain.obvious@test.bbs'); p.pass_('pw2')
    cnt, size = p.stat(); ok(cnt == 1, 'stat %d' % cnt)
    uid = p.uidl(1); ok(b'1.' in uid, 'uidl %r' % uid)
    raw = b'\r\n'.join(p.retr(1)[1]); m = email.message_from_bytes(raw)
    print(raw.decode('latin-1'))
    ok(m['Subject'] == 'Hello Captain', 'subject')
    ok('ann@example.com' in m['From'], 'from ' + m['From'])
    ok('café' in m.get_payload(decode=True).decode('utf-8'), 'body')
    top = p.top(1, 0)[1]; ok(b'Subject: Hello Captain' in b'\n'.join(top), 'top')
    p.dele(1); p.quit()
    p = pop_tls(); p.user('Captain Obvious'); p.pass_('pw2'); ok(p.stat()[0] == 0, 'not deleted'); p.quit()
    print('pop ok')
elif step == 'submit':
    s = smtplib.SMTP('127.0.0.1', sp); s.starttls(context=ctx()); s.ehlo()
    try: s.login('captain.obvious', 'bad'); ok(False, 'bad login accepted')
    except smtplib.SMTPAuthenticationError: pass
    s.login('captain.obvious', 'pw2')
    m = msg('Captain Obvious <captain.obvious@test.bbs>', 'friend@example.com', 'Out we go', 'Sent from a mail program.')
    m['Cc'] = 'Captain Obvious <captain.obvious@test.bbs>'; m['Sender'] = 'captain.obvious@test.bbs'; m['Reply-To'] = 'Me <cap@home.example>'
    s.send_message(m, to_addrs=['friend@example.com'])
    s.send_message(msg('Captain Obvious <captain.obvious@test.bbs>', 'joe.sysop@test.bbs', 'Local one', 'To a BBS user.'))
    s.quit(); print('submit ok')
elif step == 'handles':
    # both forms of the address arrive at the same caller; postmaster is the sysop
    s = smtplib.SMTP('127.0.0.1', sp)
    for to in ('night.owl@test.bbs', 'captain.obvious@test.bbs', 'postmaster@test.bbs'):
        s.send_message(msg('Ann Example <ann@example.com>', to, 'For ' + to.split('@')[0], 'x'))
    s.quit()
    def subjects(user, pw):
        p = pop_tls(); p.user(user); p.pass_(pw); r = b'\n'.join(b'\n'.join(p.top(i, 0)[1]) for i in range(1, p.stat()[0] + 1)); p.quit(); return r
    a = subjects('night.owl', 'pw2'); ok(b'For night.owl' in a and b'For captain.obvious' in a, 'both addresses')
    ok(b'For postmaster' in subjects('joe.sysop', 'secret'), 'postmaster')
    ok(b'For night.owl' not in subjects('copy.cat', 'pw5'), 'the other night.owl')
    # no handle: refused at once for the Internet, fine for a BBS user
    s = smtplib.SMTP('127.0.0.1', sp); s.starttls(context=ctx()); s.login('plain.jane', 'pw4')
    try: s.sendmail('plain.jane@test.bbs', ['x@example.com'], 'Subject: x\r\n\r\nx'); ok(False, 'relayed without a handle')
    except smtplib.SMTPRecipientsRefused as e: ok(b'need a handle' in list(e.recipients.values())[0][1], repr(e))
    s.sendmail('plain.jane@test.bbs', ['night.owl@test.bbs'], 'From: plain.jane@test.bbs\r\nSubject: Jane here\r\n\r\nx'); s.quit()
    ok(b'Jane here' in subjects('night.owl', 'pw2'), 'local mail without a handle')
    print('handles ok')
elif step == 'tls':
    ctx = ssl.create_default_context(cafile=sys.argv[4]); ctx.check_hostname = False
    s = smtplib.SMTP('127.0.0.1', sp); s.starttls(context=ctx); s.login('joe.sysop', 'secret')
    s.send_message(msg('Joe <joe.sysop@test.bbs>', 'captain.obvious@test.bbs', 'Over TLS', 'secret stuff')); s.quit()
    p = poplib.POP3('127.0.0.1', pp); p.stls(context=ctx); p.user('captain.obvious'); p.pass_('pw2')
    n = p.stat()[0]; ok(n >= 1, 'tls stat')
    ok(any(b'Subject: Over TLS' in b'\n'.join(p.top(i, 0)[1]) for i in range(1, n + 1)), 'message sent over TLS')
    p.quit(); print('tls ok')
elif step == 'fwdmail':
    s = smtplib.SMTP('127.0.0.1', sp)
    m = msg('Ann Example <ann@example.com>', 'captain.obvious@test.bbs', 'Fwd test', 'Please forward me.')
    del m['Message-ID']; m['Message-ID'] = '<fwd2@example.com>'
    m.add_attachment(b'note contents', maintype='text', subtype='plain', filename='note.txt')
    s.send_message(m); s.quit(); print('fwdmail ok')
elif step == 'ports':
    sub, smtps, pop3s = [int(x) for x in os.environ['MAIL_PORTS'].split()]
    # no login without TLS (plain port 25-style and POP3)
    s = smtplib.SMTP('127.0.0.1', sp); s.ehlo(); ok('auth' not in s.esmtp_features, 'AUTH offered without TLS')
    code, _ = s.docmd('AUTH PLAIN AGNhcHRhaW4ub2J2aW91cwBwdzI='); ok(code == 538, 'AUTH without TLS gave %d' % code); s.quit()
    p = poplib.POP3('127.0.0.1', pp)
    try: p.user('captain.obvious'); ok(False, 'POP3 USER without TLS')
    except poplib.error_proto as e: ok(b'Encryption required' in e.args[0], repr(e))
    p.quit()
    # 587: log in first (after STARTTLS)
    s = smtplib.SMTP('127.0.0.1', sub); s.starttls(context=ctx()); s.ehlo()
    code, _ = s.docmd('MAIL FROM:<x@example.com>'); ok(code == 530, '587 without login gave %d' % code)
    s.login('captain.obvious', 'pw2'); s.send_message(msg('Captain Obvious <captain.obvious@test.bbs>', 'joe.sysop@test.bbs', 'Via 587', 'x')); s.quit()
    # 465: TLS from the start
    s = smtplib.SMTP_SSL('127.0.0.1', smtps, context=ctx()); s.login('captain.obvious', 'pw2')
    s.send_message(msg('Captain Obvious <captain.obvious@test.bbs>', 'joe.sysop@test.bbs', 'Via 465', 'x')); s.quit()
    # 995
    p = poplib.POP3_SSL('127.0.0.1', pop3s, context=ctx()); p.user('joe.sysop'); p.pass_('secret')
    subs = [b'\n'.join(p.top(i, 0)[1]) for i in range(1, p.stat()[0] + 1)]
    ok(any(b'Subject: Via 587' in x for x in subs) and any(b'Subject: Via 465' in x for x in subs), 'mail sent on 587/465')
    p.quit(); print('ports ok')
elif step == 'imap':
    import imaplib, re, time
    ip, ips = [int(x) for x in os.environ['MAIL_IMAP'].split()]
    m = imaplib.IMAP4('127.0.0.1', ip)
    ok('LOGINDISABLED' in m.capabilities, 'LOGIN allowed without TLS')
    try: m.login('joe.sysop', 'secret'); ok(False, 'login without TLS')
    except imaplib.IMAP4.error: pass
    m.starttls(ssl_context=ctx()); m.login('joe.sysop', 'secret')
    typ, lst = m.list(); names = b' '.join(lst); ok(b'"INBOX"' in names and b'\\Sent' in names and b'\\Trash' in names, 'LIST %r' % names)
    typ, d = m.select('INBOX'); n = int(d[0]); ok(n >= 3, 'EXISTS %d' % n)
    typ, d = m.uid('SEARCH', None, 'SUBJECT', '"Via 465"'); uids = d[0].split(); ok(len(uids) == 1, 'search %r' % d)
    u = uids[0]
    typ, d = m.uid('FETCH', u, '(FLAGS BODYSTRUCTURE ENVELOPE RFC822.SIZE INTERNALDATE)'); print(d)
    ok(b'"TEXT" "PLAIN"' in d[0] and b'"Via 465"' in d[0] and b'"night.owl" "test.bbs"' in d[0], 'fetch meta %r' % d)
    ok(b'\\Seen' not in d[0], 'already seen')
    typ, d = m.uid('FETCH', u, '(BODY.PEEK[HEADER.FIELDS (SUBJECT FROM)])'); ok(b'Subject: Via 465' in d[0][1] and b'Date' not in d[0][1], 'header fields %r' % d)
    typ, d = m.uid('FETCH', u, '(BODY[])'); ok(b'Subject: Via 465' in d[0][1], 'BODY[]')
    typ, d = m.uid('FETCH', u, '(FLAGS)'); ok(b'\\Seen' in d[0], 'BODY[] marks seen %r' % d)
    typ, d = m.uid('SEARCH', None, 'UNSEEN'); ok(u not in d[0].split(), 'UNSEEN search')
    m.uid('STORE', u, '+FLAGS', '(\\Flagged \\Answered)')
    typ, d = m.uid('FETCH', u, '(FLAGS)'); ok(b'\\Flagged' in d[0] and b'\\Answered' in d[0], 'store %r' % d)
    typ, d = m.uid('FETCH', u, '(BODY.PEEK[]<0.20>)'); ok(len(d[0][1]) == 20, 'partial')
    m.select('INBOX')
    typ, d = m.uid('SEARCH', None, 'SUBJECT', '"HTML only"'); h = d[0].split()[0]
    typ, d = m.status('INBOX', '(MESSAGES UNSEEN UIDNEXT UIDVALIDITY)'); ok(b'MESSAGES' in d[0] and b'UIDVALIDITY 1001' in d[0], 'status %r' % d)
    # delete the way mail programs do: copy to Trash, flag, expunge
    m.uid('COPY', h, 'Trash'); m.uid('STORE', h, '+FLAGS', '(\\Deleted)'); m.expunge()
    typ, d = m.uid('SEARCH', None, 'SUBJECT', '"HTML only"'); ok(d[0].strip() == b'', 'expunged %r' % d)
    typ, d = m.select('Sent', readonly=True); ok(int(d[0]) >= 0, 'sent')
    m.logout()
    # a message with an attachment: multipart BODYSTRUCTURE, part 2 is the file
    m = imaplib.IMAP4_SSL('127.0.0.1', ips, ssl_context=ctx()); m.login('captain.obvious', 'pw2'); m.select('INBOX')
    typ, d = m.uid('SEARCH', None, 'SUBJECT', '"With a file"'); w = d[0].split()[0]
    typ, d = m.uid('FETCH', w, '(BODYSTRUCTURE)'); print(d)
    ok(b'"MIXED"' in d[0] and b'"stuff.zip"' in d[0], 'multipart bodystructure %r' % d)
    import base64
    typ, d = m.uid('FETCH', w, '(BODY.PEEK[2])'); ok(base64.b64decode(d[0][1]) == b'PK\x03\x04 fake zip data', 'part 2 %r' % d)
    m.logout()
    # IMAPS + IDLE: a new mail shows up while idling
    s = ssl.create_default_context(cafile=CA); s.check_hostname = False
    raw = s.wrap_socket(__import__('socket').create_connection(('127.0.0.1', ips)))
    f = raw.makefile('rb')
    def rd(): return f.readline().decode()
    def tagged(t):
        out = []
        while True:
            l = rd(); out.append(l)
            if l.startswith(t + ' '): return out
    rd(); raw.sendall(b'a1 LOGIN captain.obvious pw2\r\n'); ok('OK' in tagged('a1')[-1], 'imaps login')
    raw.sendall(b'a2 SELECT INBOX\r\n'); tagged('a2')
    raw.sendall(b'a3 IDLE\r\n'); ok(rd().startswith('+'), 'idle')
    sm = smtplib.SMTP('127.0.0.1', sp); sm.sendmail('x@example.com', ['captain.obvious@test.bbs'], 'Subject: during idle\r\n\r\nhi'); sm.quit()
    raw.settimeout(30); l = rd(); ok('EXISTS' in l, 'IDLE EXISTS %r' % l)
    raw.sendall(b'DONE\r\n'); ok('OK' in tagged('a3')[-1], 'idle done')
    raw.sendall(b'a4 LOGOUT\r\n'); tagged('a4')
    print('imap ok')
elif step == 'filter':
    eicar = 'X5O!P%@AP[4\\PZX54(P^)7CC)7}$EICAR-STANDARD-ANTIVIRUS-TEST-FILE!$H+H*'
    s = smtplib.SMTP('127.0.0.1', sp)
    s.sendmail('spammer@example.com', ['joe.sysop@test.bbs'], 'From: spammer@example.com\r\nSubject: Cheap pills\r\n\r\nBuy VIAGRA now\r\n')
    for body, code in ((eicar, 554), ('MEGASPAM here', 550)):
        try: s.sendmail('bad@example.com', ['joe.sysop@test.bbs'], 'Subject: x\r\n\r\n' + body + '\r\n'); ok(False, 'accepted ' + body)
        except smtplib.SMTPDataError as e: ok(e.smtp_code == code, 'got %d for %s' % (e.smtp_code, body))
    s.sendmail('friend@example.com', ['joe.sysop@test.bbs'], 'From: friend@example.com\r\nSubject: Clean one\r\n\r\nhello\r\n')
    s.quit(); print('filter ok')
