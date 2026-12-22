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
    s.send_message(msg('Captain Obvious <captain.obvious@test.bbs>', 'friend@example.com', 'Out we go', 'Sent from a mail program.'))
    s.send_message(msg('Captain Obvious <captain.obvious@test.bbs>', 'joe.sysop@test.bbs', 'Local one', 'To a BBS user.'))
    s.quit(); print('submit ok')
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
