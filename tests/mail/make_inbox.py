#!/usr/bin/env python3
"""Messages for the catch-all INBOX of the pbxmail IMAP test.   make_inbox.py <INBOX dir> [reply TOKEN FROM]"""
import sys, os
from email.message import EmailMessage
d = sys.argv[1]; os.makedirs(d, exist_ok=True)
def put(uid, m): open(os.path.join(d, '%d.eml' % uid), 'wb').write(bytes(m))
if len(sys.argv) > 2 and sys.argv[2] == 'reply':
    tok, frm = sys.argv[3], sys.argv[4]
    m = EmailMessage(); m['From'] = 'Cap At Home <%s>' % frm; m['To'] = 'reply-%s@test.bbs' % tok; m['Subject'] = 'Re: Fwd test'
    m['Delivered-To'] = 'reply-%s@test.bbs' % tok
    m.set_content('My answer from home.\n\nOn Tue, someone wrote:\n> the original text\n'); put(int(sys.argv[5]), m); sys.exit()
m = EmailMessage(); m['From'] = 'Ann Example <ann@example.com>'; m['To'] = 'captain.obvious@test.bbs, joe.sysop@test.bbs'
m['Delivered-To'] = 'captain.obvious@test.bbs'; m['Subject'] = 'With a file'; m['Message-ID'] = '<file1@example.com>'
m.set_content('See the file.'); m.add_attachment(b'PK\x03\x04 fake zip data', maintype='application', subtype='zip', filename='stuff.zip')
put(1, m)
m = EmailMessage(); m['From'] = 'News <news@example.com>'; m['To'] = 'joe.sysop@test.bbs'; m['Subject'] = 'HTML only'
m.set_content('<html><body><p>Hello <b>Joe</b> &amp; friends</p><p>Line two</p></body></html>', subtype='html'); put(2, m)
m = EmailMessage(); m['From'] = 'spam@example.com'; m['To'] = 'nobody@test.bbs'; m['Subject'] = 'For nobody'; m.set_content('x'); put(3, m)
