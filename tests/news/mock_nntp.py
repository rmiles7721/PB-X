#!/usr/bin/env python3
"""mock_nntp.py - a small NNTP server for testing pbxnews

  python mock_nntp.py <port> <folder>

<folder>/groups.json: {"group.name": [article text (CRLF or LF), ...], ...}
Article numbers start at 1001.  Needs AUTHINFO USER test / PASS secret for
GROUP/ARTICLE/POST (answers 480 until then).  POSTed articles are appended
to <folder>/posted.txt (separated by a line "=====").  The conversation is
logged to <folder>/session.txt.  Plain TCP only.
"""
import json, os, socketserver, sys

PORT, DIR = int(sys.argv[1]), sys.argv[2]
GROUPS = json.load(open(os.path.join(DIR, 'groups.json'), encoding='utf-8'))
BASE = 1001


class H(socketserver.StreamRequestHandler):
    def send(self, s):
        self.wfile.write((s + '\r\n').encode('utf-8', 'surrogateescape'))

    def log(self, s):
        with open(os.path.join(DIR, 'session.txt'), 'a', encoding='utf-8', errors='replace') as f:
            f.write(s + '\n')

    def handle(self):
        authed, user, group = False, None, None
        self.send('200 mock NNTP ready (posting ok)')
        while True:
            line = self.rfile.readline()
            if not line:
                return
            line = line.decode('utf-8', 'surrogateescape').rstrip('\r\n')
            self.log('C: ' + (line if not line.upper().startswith('AUTHINFO PASS') else 'AUTHINFO PASS ****'))
            w = line.split()
            if not w:
                continue
            cmd = w[0].upper()
            if cmd == 'QUIT':
                self.send('205 bye'); return
            if cmd == 'MODE':
                self.send('200 reader'); continue
            if cmd == 'AUTHINFO' and len(w) > 2 and w[1].upper() == 'USER':
                user = w[2]; self.send('381 password please'); continue
            if cmd == 'AUTHINFO' and len(w) > 2 and w[1].upper() == 'PASS':
                if user == 'test' and w[2] == 'secret':
                    authed = True; self.send('281 ok')
                else:
                    self.send('481 bad')
                continue
            if not authed:
                self.send('480 authentication required'); continue
            if cmd == 'LIST':
                what = w[1].upper() if len(w) > 1 else 'ACTIVE'
                self.send('215 list follows')
                for g, arts in GROUPS.items():
                    if what == 'NEWSGROUPS':
                        self.send('%s\tTest group %s' % (g, g))
                    else:
                        self.send('%s %d %d y' % (g, BASE + len(arts) - 1, BASE))
                self.send('.'); continue
            if cmd == 'GROUP':
                if len(w) < 2 or w[1] not in GROUPS:
                    self.send('411 no such group'); continue
                group = w[1]
                n = len(GROUPS[group])
                self.send('211 %d %d %d %s' % (n, BASE, BASE + n - 1, group)); continue
            if cmd in ('XOVER', 'OVER'):
                lo, _, hi = w[1].partition('-')
                lo, hi = int(lo), int(hi or lo)
                self.send('224 overview')
                for i, a in enumerate(GROUPS[group]):
                    if lo <= BASE + i <= hi and a is not None:
                        self.send('%d\tsubject\tfrom\tdate\t<id>\t\t0\t0' % (BASE + i))
                self.send('.'); continue
            if cmd == 'ARTICLE':
                i = int(w[1]) - BASE
                arts = GROUPS[group]
                if i < 0 or i >= len(arts) or arts[i] is None:
                    self.send('423 no such article'); continue
                self.send('220 %s <x>' % w[1])
                enc = 'latin-1' if arts[i].startswith('X-Latin1:') else 'utf-8'   # binary test articles
                for l in arts[i].replace('\r\n', '\n').split('\n'):
                    l = '.' + l if l.startswith('.') else l
                    self.wfile.write((l + '\r\n').encode(enc))
                self.send('.'); continue
            if cmd == 'POST':
                self.send('340 send it')
                lines = []
                while True:
                    l = self.rfile.readline().decode('utf-8', 'surrogateescape').rstrip('\r\n')
                    if l == '.':
                        break
                    lines.append(l[1:] if l.startswith('..') else l)
                with open(os.path.join(DIR, 'posted.txt'), 'a', encoding='utf-8', errors='surrogateescape') as f:
                    f.write('\n'.join(lines) + '\n=====\n')
                self.send('240 posted'); continue
            self.send('500 what?')


class S(socketserver.ThreadingTCPServer):
    allow_reuse_address = True


S(('127.0.0.1', PORT), H).serve_forever()
