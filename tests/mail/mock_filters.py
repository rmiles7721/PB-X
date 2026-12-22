#!/usr/bin/env python3
"""Mock spamd (SPAMC/1.5), clamd (INSTREAM) and rspamd (/checkv2) for the pbxmail test.
   mock_filters.py <spamd port> <clamd port> <rspamd port>
   spam: "VIAGRA" scores 10, "MEGASPAM" 30 (required 5); virus: the EICAR string;
   rspamd: "RSPAMD-REJECT" -> reject, "RSPAMD-SPAM" -> add header"""
import socket, sys, threading, json
EICAR = b'X5O!P%@AP[4\\PZX54(P^)7CC)7}$EICAR-STANDARD-ANTIVIRUS-TEST-FILE!$H+H*'
def serve(port, fn):
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(('127.0.0.1', port)); s.listen(5)
    while True:
        c, _ = s.accept(); threading.Thread(target=fn, args=(c,), daemon=True).start()
def read_http(c):
    f = c.makefile('rb'); head = {}
    first = f.readline()
    while True:
        l = f.readline().decode().rstrip('\r\n')
        if not l: break
        k, _, v = l.partition(':'); head[k.strip().lower()] = v.strip()
    return first, head, f.read(int(head.get('content-length', '0')))
def spamd(c):
    first, head, body = read_http(c)
    score = 30.0 if b'MEGASPAM' in body else 10.0 if b'VIAGRA' in body else 0.5
    c.sendall(('SPAMD/1.1 0 EX_OK\r\nSpam: %s ; %.1f / 5.0\r\n\r\n' % ('True' if score >= 5 else 'False', score)).encode()); c.close()
def clamd(c):
    f = c.makefile('rb'); cmd = b''
    while not cmd.endswith(b'\0'): cmd += f.read(1)
    data = b''
    while True:
        n = int.from_bytes(f.read(4), 'big')
        if n == 0: break
        data += f.read(n)
    c.sendall(b'stream: Eicar-Test-Signature FOUND\0' if EICAR in data else b'stream: OK\0'); c.close()
def rspamd(c):
    first, head, body = read_http(c)
    act, score = ('reject', 20) if b'RSPAMD-REJECT' in body else ('add header', 8) if b'RSPAMD-SPAM' in body else ('no action', 1)
    j = json.dumps({'action': act, 'score': score, 'required_score': 15}).encode()
    c.sendall(b'HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: %d\r\n\r\n' % len(j) + j); c.close()
for p, fn in zip(sys.argv[1:4], (spamd, clamd, rspamd)):
    threading.Thread(target=serve, args=(int(p), fn), daemon=True).start()
threading.Event().wait()
