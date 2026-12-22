#!/usr/bin/env python3
"""A tiny IMAP server for the pbxmail test: one user (catch@test.bbs / imappw),
folders are sub-folders of <dir>; INBOX = <dir>/INBOX/*.eml.  Enough of RFC 3501
for pbxmail: LOGIN CAPABILITY LIST CREATE SELECT UID SEARCH/FETCH/MOVE LOGOUT."""
import socket, sys, threading, os, re
port, root = int(sys.argv[1]), sys.argv[2]
def folders(): return sorted(os.listdir(root))
def session(c):
    f = c.makefile('rb'); sel = None
    def say(s): c.sendall((s + '\r\n').encode('latin-1'))
    say('* OK mock IMAP ready')
    while True:
        l = f.readline()
        if not l: return
        l = l.decode('latin-1').rstrip('\r\n'); tag, _, rest = l.partition(' '); cmd, _, arg = rest.partition(' '); C = cmd.upper()
        if C == 'LOGIN':
            u, p = re.findall(r'"((?:[^"\\]|\\.)*)"', arg)
            say(tag + (' OK logged in' if (u, p) == ('catch@test.bbs', 'imappw') else ' NO bad login'))
        elif C == 'CAPABILITY': say('* CAPABILITY IMAP4rev1 MOVE'); say(tag + ' OK')
        elif C == 'LIST':
            name = re.findall(r'"([^"]*)"', arg)[-1]
            if name == '': say('* LIST (\\Noselect) "." ""')
            elif name in folders(): say('* LIST () "." "%s"' % name)
            say(tag + ' OK')
        elif C == 'CREATE':
            name = arg.strip('"'); os.makedirs(os.path.join(root, name), exist_ok=True); say(tag + ' OK')
        elif C == 'SELECT':
            sel = arg.strip('"'); say('* %d EXISTS' % len(os.listdir(os.path.join(root, sel)))); say(tag + ' OK [READ-WRITE]')
        elif C == 'UID':
            sub, _, a2 = arg.partition(' '); S = sub.upper()
            files = sorted(os.listdir(os.path.join(root, sel)))
            if S == 'SEARCH': say('* SEARCH ' + ' '.join(x.split('.')[0] for x in files)); say(tag + ' OK')
            elif S == 'FETCH':
                uid = a2.split()[0]; data = open(os.path.join(root, sel, uid + '.eml'), 'rb').read()
                c.sendall(('* 1 FETCH (UID %s BODY[] {%d}\r\n' % (uid, len(data))).encode() + data + b')\r\n'); say(tag + ' OK')
            elif S == 'MOVE':
                uid, dest = a2.split(' ', 1); dest = dest.strip('"')
                os.rename(os.path.join(root, sel, uid + '.eml'), os.path.join(root, dest, uid + '.eml')); say(tag + ' OK')
            else: say(tag + ' BAD')
        elif C == 'LOGOUT': say('* BYE'); say(tag + ' OK'); c.close(); return
        else: say(tag + ' BAD unknown')
s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(('127.0.0.1', port)); s.listen(5)
while True:
    c, _ = s.accept(); threading.Thread(target=session, args=(c,), daemon=True).start()
