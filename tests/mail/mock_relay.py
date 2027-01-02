#!/usr/bin/env python3
"""A tiny SMTP relay for the pbxmail test: accepts AUTH PLAIN/LOGIN (relay/rp),
saves each message to <dir>/relay-<n>.eml with an envelope header."""
import socket, sys, threading, base64, os
port, d = int(sys.argv[1]), sys.argv[2]
n = [0]
def session(c):
    f = c.makefile('rb')
    def say(s): c.sendall((s + '\r\n').encode())
    say('220 mock relay')
    mfrom, rcpt, authed = '', [], False
    while True:
        l = f.readline()
        if not l: return
        l = l.decode('latin-1').rstrip('\r\n'); u = l.upper()
        if u.startswith('EHLO'): say('250-mock'); say('250 AUTH PLAIN LOGIN')
        elif u.startswith('AUTH PLAIN'):
            parts = base64.b64decode(l.split()[2]).split(b'\0')
            authed = parts[1] == b'relay' and parts[2] == b'rp'; say('235 ok' if authed else '535 no')
        elif u.startswith('MAIL FROM:'):
            if not authed: say('530 auth first'); continue
            mfrom = l[10:]; rcpt = []; say('250 ok')
        elif u.startswith('RCPT TO:'):
            if 'bounce' in l: say('550 no such user'); continue
            rcpt.append(l[8:]); say('250 ok')
        elif u == 'DATA':
            say('354 go'); data = []
            while True:
                x = f.readline().decode('latin-1').rstrip('\r\n')
                if x == '.': break
                data.append(x[1:] if x.startswith('.') else x)
            n[0] += 1
            open(os.path.join(d, 'relay-%d.eml' % n[0]), 'w').write('X-Env-From: %s\nX-Env-To: %s\n' % (mfrom, ' '.join(rcpt)) + '\n'.join(data) + '\n')
            if 'silent' in ' '.join(rcpt): c.shutdown(socket.SHUT_RDWR); c.close(); return      # taken, but the answer is lost
            say('250 queued')
        elif u == 'QUIT': say('221 bye'); c.close(); return
        else: say('250 ok')
s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(('127.0.0.1', port)); s.listen(5)
while True:
    c, _ = s.accept(); threading.Thread(target=session, args=(c,), daemon=True).start()
