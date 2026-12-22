#!/usr/bin/env python3
"""A small FTP server for the pbxbink test:  mock_ftp.py <port> <root> <user> <password>
   USER PASS TYPE CWD PWD EPSV PASV NLST RETR STOR DELE QUIT (RFC 959 / 2428)"""
import os, socket, sys, threading
port, root, USER, PW = int(sys.argv[1]), os.path.abspath(sys.argv[2]), sys.argv[3], sys.argv[4]
def session(c):
    f = c.makefile('rb'); cwd = root; dl = None; authed = False; user = None
    def say(s): c.sendall((s + '\r\n').encode())
    def data():
        s, _ = dl.accept(); dl.close(); return s
    say('220 mock ftp')
    for line in f:
        cmd, _, arg = line.decode().strip().partition(' ')
        cmd = cmd.upper()
        if cmd == 'USER': user = arg; say('331 password')
        elif cmd == 'PASS':
            authed = user == USER and arg == PW; say('230 in' if authed else '530 no')
        elif not authed: say('530 log in')
        elif cmd == 'TYPE': say('200 ok')
        elif cmd == 'CWD':
            p = os.path.normpath(os.path.join(cwd, arg.lstrip('/')) if not arg.startswith('/') else os.path.join(root, arg.lstrip('/')))
            if p.startswith(root) and os.path.isdir(p): cwd = p; say('250 ok')
            else: say('550 no such dir')
        elif cmd in ('EPSV', 'PASV'):
            dl = socket.socket(); dl.bind(('127.0.0.1', 0)); dl.listen(1); p = dl.getsockname()[1]
            say('229 ok (|||%d|)' % p if cmd == 'EPSV' else '227 ok (127,0,0,1,%d,%d)' % (p // 256, p % 256))
        elif cmd == 'NLST':
            say('150 list'); s = data(); s.sendall(''.join(n + '\r\n' for n in sorted(os.listdir(cwd))).encode()); s.close(); say('226 done')
        elif cmd == 'RETR':
            p = os.path.join(cwd, os.path.basename(arg))
            if not os.path.isfile(p): say('550 no'); continue
            say('150 send'); s = data(); s.sendall(open(p, 'rb').read()); s.close(); say('226 done')
        elif cmd == 'STOR':
            say('150 go'); s = data(); b = b''
            while True:
                x = s.recv(65536)
                if not x: break
                b += x
            s.close(); open(os.path.join(cwd, os.path.basename(arg)), 'wb').write(b); say('226 stored')
        elif cmd == 'DELE':
            try: os.remove(os.path.join(cwd, os.path.basename(arg))); say('250 deleted')
            except OSError: say('550 no')
        elif cmd == 'QUIT': say('221 bye'); break
        else: say('502 no')
    c.close()
s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(('127.0.0.1', port)); s.listen(5)
while True:
    c, _ = s.accept(); threading.Thread(target=session, args=(c,), daemon=True).start()
