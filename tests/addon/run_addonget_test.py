#!/usr/bin/env python3
"""Add-ons from a pretend GitHub.  run_addonget_test.py <addonget_cli> <an add-on .so> <work folder>"""
import hashlib, http.server, io, json, os, shutil, subprocess, sys, threading, zipfile
cli, so, work = sys.argv[1:4]; shutil.rmtree(work, ignore_errors=True); os.makedirs(work + '/ADDONS/DEMO'); os.makedirs(work + '/PEX')
SO = open(so, 'rb').read()
def mk(files):
    b = io.BytesIO(); z = zipfile.ZipFile(b, 'w')
    for n, d in files.items(): z.writestr(n, d)
    z.close(); return b.getvalue()
good = mk({'demo-1.0/DEMO.so': SO, 'demo-1.0/DEMO.SET': 'File=x', 'demo-1.0/DEMO/demo.ini': 'new', 'demo-1.0/DEMO/EN.LNG': 'words', 'demo-1.0/README.md': 'r', 'demo-1.0/HELLO.PEX': 'pex', 'FILE_ID.DIZ': 'A demo\r\nadd-on'})
wrong = bytearray(SO); wrong[4] = 1
Z = {'good': good, 'evil': mk({'DEMO.so': SO, 'DEMO/../../../etc/x': 'x'}), 'abs': mk({'DEMO.so': SO, 'C:/x.set': 'x'}), 'bits': mk({'DEMO.so': bytes(wrong)}), 'text': mk({'DEMO.so': 'hello'}), 'none': mk({'a.txt': 'x'}), 'junk': b'no zip', 'sum': good,
     'manout': mk({'DEMO.so': SO, 'PBXADDON.INI': '[Files]\nx.txt = ../etc\n', 'x.txt': 'x'}), 'manroot': mk({'PBXADDON.INI': '[Files]\nx.exe = .\n', 'x.exe': 'x'})}
MAN = '; what goes where\r\n[Files]\r\nM.INI = DATA   ; mine\r\nART.ANS=TXTFILES\r\nART.C40.ANS = TXTFILES\r\nAFK/* = TXTFILES/AFK\r\nTODAY/* = DATA\\TDIH\r\nS.JS = JS/MODS\r\nSET.INI = PBX.INI\r\n[Install]\r\nNote = Menu item: function 60, data DEMO2\r\n'
FOLD = {'demo2.zip': mk({'WIN32/DEMO2.so': bytes(wrong), 'WIN64/DEMO2.so': SO, 'PBXADDON.INI': MAN, 'M.INI': 'new', 'ART.ANS': 'art', 'ART.C40.ANS': 'a40', 'AFK/10.ANS': 'afk', 'TODAY/today.01': 'jan', 'S.JS': 'js2', 'SET.INI': '; words\n[Demo2]\nA=1\n\n[Login]\nB=2\n', 'SRC/M.INI': 'no'}),
        'INDEX.TXT': b'DEMO2.ZIP  A demo with a manifest\r\n', 'README.md': b'r'}
def gitsha(d): return hashlib.sha1(b'blob %d\0' % len(d) + d).hexdigest()
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(s):
        p = s.path.split('?')[0].split('/')
        if len(p) > 5 and p[4] == 'contents' and p[3] in ('fold', 'foldsum'):
            b = json.dumps([{'name': n, 'type': 'file', 'size': len(d), 'sha': gitsha(d) if p[3] == 'fold' else '1' * 40, 'download_url': 'http://127.0.0.1:%d/raw/%s' % (srv.server_port, n)} for n, d in FOLD.items()]).encode()
        elif p[1] == 'raw': b = FOLD[p[2]]
        elif p[1] == 'repos' and p[4] == 'releases' and p[3] in Z:
            z = Z[p[3]]; dig = hashlib.sha256(z).hexdigest() if p[3] != 'sum' else '0' * 64
            b = json.dumps([{'tag_name': 'v1', 'draft': False, 'assets': [{'name': 'x.txt', 'size': 1, 'browser_download_url': 'u'}, {'name': 'PBX-0.3.0-win32.zip', 'size': 9, 'browser_download_url': 'http://127.0.0.1:%d/dl/none' % srv.server_port}, {'name': 'demo.zip', 'size': len(z), 'digest': 'sha256:' + dig, 'browser_download_url': 'http://127.0.0.1:%d/dl/%s' % (srv.server_port, p[3])}]}]).encode()
        elif p[1] == 'dl': b = Z[p[2]]
        else: s.send_response(404); s.end_headers(); return
        s.send_response(200); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
    def log_message(s, *a): pass
srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
bad = 0
def run(r): x = subprocess.run([cli, 'http://127.0.0.1:%d' % srv.server_port, r, work + '/'], capture_output=True, text=True); return x.returncode, x.stdout
def check(ok, what, o=''):
    global bad
    if not ok: print('FAILED', what, o); bad += 1
open(work + '/ADDONS/DEMO/demo.ini', 'w').write('mine'); open(work + '/ADDONS/demo.so', 'w').write('old')
c, o = run('https://github.com/me/good.git/')
check(c == 0 and 'LEFT demo-1.0/README.md' in o and 'DIZ A demo' in o, 'install', o)
R = lambda p: open(work + '/' + p, 'rb').read()
check(R('ADDONS/DEMO/demo.ini') == b'mine' and R('ADDONS/DEMO/demo.ini.NEW') == b'new', 'settings kept'); check(R('ADDONS/DEMO/EN.LNG') == b'words', 'folder'); check(R('PEX/HELLO.PEX') == b'pex', 'pex')
check(R('ADDONS/demo.so') == SO and R('ADDONS/demo.so.OLD') == b'old', 'old one kept')
for r, w in (('evil', "isn't allowed"), ('abs', "isn't allowed"), ('bits', '32-bit; this PB-X is 64-bit'), ('text', "isn't a program"), ('none', 'no add-on'), ('junk', 'not a zip'), ('sum', 'damaged'), ('nothing', '404'), ('manout', "isn't allowed"), ('manroot', "isn't allowed"), ('foldsum', 'git checksum')):
    c, o = run('me/' + r); check(c == 1 and w in o, r, o)
for d in ('DATA', 'JS/MODS', 'TXTFILES'): os.makedirs(work + '/' + d, exist_ok=True)
open(work + '/DATA/M.INI', 'w').write('mine'); open(work + '/JS/MODS/S.JS', 'w').write('js1'); open(work + '/DATA/PBX.INI', 'w').write('[login]\nB=9')
c, o = run('me/fold'); check(c == 0 and 'TEXT A demo with a manifest' in o and 'NOTE Menu item: function 60, data DEMO2' in o, 'folder install', o)
check(R('ADDONS/DEMO2.so') == SO and R('DATA/M.INI') == b'mine' and R('DATA/M.INI.NEW') == b'new' and R('TXTFILES/ART.ANS') == b'art' and R('TXTFILES/ART.C40.ANS') == b'a40' and R('TXTFILES/AFK/10.ANS') == b'afk' and R('DATA/TDIH/today.01') == b'jan', 'manifest places')
check(R('JS/MODS/S.JS') == b'js2' and R('JS/MODS/S.JS.OLD') == b'js1', 'script replaced')
check(R('DATA/PBX.INI') == b'[login]\nB=9\r\n\r\n[Demo2]\r\nA=1\r\n\r\n; (end of file)\r\n' and R('DATA/PBX.INI.OLD') == b'[login]\nB=9', 'new sections only', R('DATA/PBX.INI'))
c, o = run('me/fold'); check('PBX.INI' not in o and 'TXTFILES' not in o, 'what is there already is left', o)
for r in ('nonsense', 'a/../b', 'a/b;rm'): check(run(r)[0] == 3, r)
print('addonget: %s' % ('%d FAILED' % bad if bad else 'PASSED')); sys.exit(bad != 0)
