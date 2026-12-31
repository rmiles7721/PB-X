#!/usr/bin/env python3
"""[Web] FrameSites: only /terminal and /watch, only for the sites in it: run_frame_test.py pbxd smoke_import smoke_news web-folder scratch
A real pbxd and pbxweb, asked over http."""
import os, shutil, socket, subprocess, sys, time
PBXD, SI, SN, WEB, D = [os.path.abspath(a) for a in sys.argv[1:6]]
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def port():
    s = socket.socket(); s.bind(('127.0.0.1', 0)); n = s.getsockname()[1]; s.close(); return n
def head(web, path):
    s = socket.create_connection(('127.0.0.1', web), 5); s.settimeout(10)
    s.sendall(('GET %s HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n' % path).encode()); r = b''
    while b'\r\n\r\n' not in r:
        x = s.recv(4096)
        if not x: break
        r += x
    s.close(); return r.split(b'\r\n\r\n')[0].decode('latin-1')
def board(sites):
    shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; os.makedirs(D)
    subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True)
    shutil.copytree(WEB, B + '/WEB')
    tel, web = port(), port()
    open(B + '/DATA/PBX.INI', 'a').write('\n[Telnet]\nEnabled = Yes\nPort = %d\n[Web]\nEnabled = Yes\nWatch = Yes\nPort = %d\nTLSPort = 0\nFrameSites = %s\n' % (tel, web, sites))
    log = open(D + '/pbxd.out', 'wb')
    p = subprocess.Popen([PBXD, '-D' + B, '-p%d' % tel, '-n2', '-q'], cwd=B, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
    end = time.time() + 20
    while time.time() < end:
        try:
            if ' 200 ' in head(web, '/terminal').split('\r\n')[0]: break
        except OSError: pass
        time.sleep(.2)
    return p, web
def closed(h): return 'X-Frame-Options: DENY' in h and "frame-ancestors 'none';" in h
def stop(p): p.terminate(); p.wait(15)
p, web = board('')
try:
    h = head(web, '/terminal'); check(' 200 ' in h.split('\r\n')[0], 'the terminal page is there'); check(closed(h), 'nothing filled in: nobody may show the terminal')
finally: stop(p)
p, web = board('Example.com, https://www.example.com/blog/ http://old.example.com:8080 * https://*.evil.com x;y\'z')
try:
    for path in ('/terminal', '/terminal?cols=40', '/watch'):
        h = head(web, path)
        check('frame-ancestors https://example.com https://www.example.com http://old.example.com:8080 https://x;' in h and 'X-Frame-Options' not in h, path + ': the sites, cleaned up, and no *')
    for path in ('/', '/?home=1', '/login', '/files', '/terminal/', '/terminalx', '/watch/now', '/watchx', '/term/term.js', '/nothing?x=/terminal'): check(closed(head(web, path)), path + ' stays closed')
    s = open(D + '/pbxd.out', 'rb').read() + b''.join(open(os.path.join(r, f), 'rb').read() for r, _, fs in os.walk(D + '/PB') for f in fs if f.upper() == 'PBXD.LOG')
    check(s.count(b'is not a site name') >= 3, 'what is no site name is in the log')
finally: stop(p)
sys.exit(1 if fails else 0)
