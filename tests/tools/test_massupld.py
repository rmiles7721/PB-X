#!/usr/bin/env python3
"""massupld.py: an area with Virus Scan = No, and -k, with a clamd that finds something in every file with EICAR in it"""
import io, os, shutil, socket, struct, subprocess, sys, tarfile, tempfile, threading, time, zipfile
PBXDIZ = os.path.abspath(sys.argv[1])
SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools', 'scripts', 'massupld.py')
srv = socket.create_server(('127.0.0.1', 0))
scanned = []
def one(s):
    f = s.makefile('rb')
    if f.read(10) != b'zINSTREAM\0': return
    d = b''
    while n := struct.unpack('>I', f.read(4))[0]: d += f.read(n)
    scanned.append(d)
    s.sendall(b'stream: Old.DOS FOUND\0' if b'EICAR' in d else b'stream: OK\0')
def serve():
    while True:
        s = srv.accept()[0]
        with s: one(s)
threading.Thread(target=serve, daemon=True).start()
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
with tempfile.TemporaryDirectory() as t:
    D = t + '/DATA'; os.mkdir(D)
    rec = b''
    def cracks(no): open(D + '/FILECFG.PRO', 'r+b').write(rec[:264] + bytes([no]) + rec[265:])
    for name, folder in (('Cracks', 'crack'), ('Games', 'games')):
        os.mkdir(t + '/' + folder)
        rec += name.encode().ljust(80, b'\0') + ('C:\\LIST\\' + folder).encode().ljust(80, b'\0') + ('C:\\bbs\\' + folder + '\\').encode().ljust(80, b'\0') + bytes(26)
    open(D + '/FILECFG.PRO', 'wb').write(rec)
    for f in ('crack/KEY.COM', 'games/OLD.COM', 'games/GOOD.COM'):
        open(t + '/' + f, 'w').write(f + (' EICAR' if 'GOOD' not in f else '')); os.utime(t + '/' + f, (1e9, 1e9))
    def ini(x): open(D + '/PBX.INI', 'w').write('[Uploads]\nClamAV = 127.0.0.1:%d\n%s\n' % (srv.getsockname()[1], x))
    code = "import sys,runpy; sys.argv=sys.argv[1:]; g=runpy.run_path(sys.argv[0]); g['main'].__globals__['WAIT']=0; sys.exit(g['main']())"
    maps = ['-MC:\\bbs\\%s=%s/%s' % (f, t, f) for f in ('crack', 'games')] + ['-MC:\\LIST\\%s=%s/%s.bbs' % (f, t, f) for f in ('crack', 'games')]
    def run(*a): return subprocess.run([sys.executable, '-c', code, SCRIPT, '-D' + t, *maps, *a], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout
    def listed(f):
        try: return open(t + '/' + f + '.bbs').read()
        except OSError: return ''
    ini('')
    o = run(); check("pbxdiz isn't in" in o and not listed('games') and not os.path.exists(D + '/MASSUPLD.DAT'), 'without pbxdiz nothing is done')
    shutil.copy(PBXDIZ, t + '/pbxdiz')
    o = run()
    check('KEY.COM is INFECTED' in o and 'OLD.COM is INFECTED' in o and 'GOOD.COM' in listed('games') and 'OLD' not in listed('games') and not listed('crack'), 'infected files stay out of the lists')
    cracks(1); scanned.clear()
    o = run()
    check('KEY.COM' in listed('crack') and not any(b'KEY' in d for d in scanned) and 'OLD.COM is INFECTED' in o, 'Virus Scan = No: listed, never sent to ClamAV; others still scanned')
    o = run('-k'); check('OLD.COM' in listed('games') and listed('games').count('GOOD') == 1, '-k lists what was found before')
    # descriptions: from a tar.xz, a zip, else from the folder's DESCRIPT.ION
    g = t + '/games/'
    def tar(n, f, d):
        with tarfile.open(g + n, 'w:xz') as z: i = tarfile.TarInfo(f); i.size = len(d); z.addfile(i, io.BytesIO(d))
    tar('TOOL.TXZ', 'tool-1.0/README.md', b'# Tool\n\nIt does things.\n')
    with zipfile.ZipFile(g + 'DOOR.ZIP', 'w') as z: z.writestr('FILE_ID.DIZ', '\x1b[1;31mDoor 1.0\r\nFun')
    open(g + 'PIC.GIF', 'wb').write(b'GIF89a' + bytes(700)); open(g + 'NONE.GIF', 'wb').write(b'GIF89a' + bytes(700))
    open(g + 'Descript.ion', 'w').write('pic.gif A picture\ndoor.zip Not this\n')
    for f in os.listdir(g): os.utime(g + f, (1e9, 1e9))
    o = run(); l = {x.split()[0]: x.split('[0] ')[1] for x in listed('games').replace('\n' + ' ' * 31 + '| ', '/').splitlines()}
    check(l.get('TOOL.TXZ') == 'Tool//It does things.' and l.get('DOOR.ZIP') == '|12Door 1.0/|12Fun' and l.get('PIC.GIF') == 'A picture' and l.get('NONE.GIF') == 'No description', 'descriptions ' + repr(l))
    # -u: only entries that say "No description", first shown, then put in
    tar('OLD.TXZ', 'old/README', b'[beta] Old tool\nDoes more.\n'); tar('HAND.TXZ', 'README', b'Not this\n'); tar('MORE.TXZ', 'README', b'Not this\n')
    tar('My long file.tar.xz', 'FILE_ID.DIZ', b'Long one\n'); tar('FTP.TXZ', 'README', b'From FTP\n'); tar('PLAIN.TXZ', 'README', b'[beta] Plain\n')
    before = (b'; Games\r\nOLD.TXZ  01-02-1995  1234 [17] No description\r\nHAND.TXZ  01-02-1995  9 [2] It has No description\r\n'
              b'MORE.TXZ  01-02-1995  9 [2] No description\r\n' + b' ' * 31 + b'| typed by hand\r\n"My long file.tar.xz"  01-02-1995  9 [0] no description\r\n'
              b'GONE.ZIP  01-02-1995  9 [0] No description\r\nFTP.TXZ (uploaded by FTP, no description)\r\nPLAIN.TXZ   No description\nNONE.GIF  No description')
    open(t + '/games.bbs', 'wb').write(before); raw = lambda: open(t + '/games.bbs', 'rb').read()
    o = run('-u', '-w'); check('run it with -u alone first' in o and raw() == before, '-u -w before -u: nothing done')
    o = run('-u'); rep = open(t + '/NEWDESC.TXT').read()
    check('4 descriptions found, 2 files have none inside, 1 are not on the disk' in o and raw() == before and 'OLD.TXZ  (from old/README)\n    [beta] Old tool\n    Does more.' in rep, '-u shows, changes nothing ' + o[-300:])
    new = before + b'\r\nLATER.ZIP  Came in later\r\n'; open(t + '/games.bbs', 'wb').write(new)
    o = run('-u', '-w')
    want = new.replace(b'[17] No description\r\n', b'[17] [beta] Old tool\r\n' + b' ' * 31 + b'| Does more.\r\n').replace(b'[0] no description', b'[0] Long one')\
              .replace(b'(uploaded by FTP, no description)', b'From FTP').replace(b'PLAIN.TXZ   No description\n', b'PLAIN.TXZ   [0] [beta] Plain\n')
    check(raw() == want and '4 descriptions put in' in o, '-u -w puts them in, all else stays as it was ' + repr(raw()))
    k = [f for f in os.listdir(t) if f.startswith('before-descriptions-')]
    check(len(k) == 1 and open(t + '/' + k[0] + '/AREA2.BBS', 'rb').read() == new and 'AREA2.BBS' in open(t + '/' + k[0] + '/RESTORE.BAT').read(), 'the old list is kept')
    o = run('-u', '-w'); check('0 descriptions put in' in o and raw() == want, 'a second -w changes nothing')
    # -c: one line that is the end of the FILE_ID.DIZ's first line, or that line alone; nothing else
    diz = 'Easy step by step setup\r\nfor Allfix.\r\n'
    for n in ('CUT', 'FIRST', 'HAND', 'WHOLE', 'TWO', 'COLOUR', 'CHANGED'):
        with zipfile.ZipFile(g + n + '.ZIP', 'w') as z: z.writestr('FILE_ID.DIZ', {'WHOLE': 'A tool\r\n', 'COLOUR': '|12One\r\n'}.get(n, diz))
    tar('CUT.TXZ', 'FILE_ID.DIZ', b'[1995] A box tool\nGood.\n'); tar('READ.TXZ', 'README', b'A reader\nGood.\n')
    e = b'  01-02-1995  9 [3] '; m = b' ' * 31 + b'| '
    before = (b'CUT.ZIP' + e + b'p by step setup\r\nFIRST.ZIP' + e + b'Easy step by step setup\r\nHAND.ZIP' + e + b'My step setup\r\nWHOLE.ZIP' + e + b'A tool\r\n'
              b'TWO.ZIP' + e + b'p by step setup\r\n' + m + b'by hand\r\nCOLOUR.ZIP' + e + b'One\r\nCHANGED.ZIP' + e + b'by step setup\r\n'
              b'CUT.TXZ' + e + b'box tool\r\nREAD.TXZ' + e + b'reader\r\nGONE.ZIP' + e + b'x y z\r\n')
    before += b'PIC.GIF' + e + b'icture of it\r\nNONE.GIF' + e + b'My own words\r\nDATED.GIF' + e + b'A dated one\r\nDATECUT.GIF' + e + b'dated one\r\nNODES.GIF' + e + b'available\r\n'
    open(g + 'FILES.BBS', 'wb').write(b'PIC.GIF   [00] A picture of it\r\n +\r\n + by me\r\nNONE.GIF  [00] Something else\r\n'
                                       b'DATED.GIF   1234  08-03-93  A dated one\r\nDATECUT.GIF  1234  08-03-93  A dated one\r\nNODES.GIF  No description available\r\n')
    for n in ('DATED', 'DATECUT', 'NODES'): open(g + n + '.GIF', 'wb').write(b'GIF')
    open(t + '/games.bbs', 'wb').write(before)
    o = run('-c', '-w'); check('run it with -c alone first' in o and raw() == before, '-c -w before -c: nothing done')
    o = run('-c'); rep = open(t + '/CUTDESC.TXT').read()
    check('6 cut off descriptions found' in o and raw() == before and 'CUT.ZIP  (from FILE_ID.DIZ)\n  now\n    p by step setup\n  then\n    Easy step by step setup\n    for Allfix.' in rep, '-c shows, changes nothing ' + o[-400:])
    new = before.replace(b'by step setup\r\nCUT.TXZ', b'Typed since\r\nCUT.TXZ'); open(t + '/games.bbs', 'wb').write(new)
    o = run('-c', '-w'); full = b'Easy step by step setup\r\n' + m + b'for Allfix.\r\n'
    want = new.replace(b'CUT.ZIP' + e + b'p by step setup\r\n', b'CUT.ZIP' + e + full).replace(b'FIRST.ZIP' + e + b'Easy step by step setup\r\n', b'FIRST.ZIP' + e + full)\
              .replace(b'box tool\r\n', b'[1995] A box tool\r\n' + m + b'Good.\r\n')
    want = want.replace(b'icture of it\r\n', b'A picture of it\r\n' + m + b'\r\n' + m + b'by me\r\n').replace(b'GIF' + e + b'dated one', b'GIF' + e + b'A dated one')
    check(raw() == want and '5 descriptions put in' in o, '-c -w repairs them, all else stays as it was ' + repr(raw()))
    # the file's own date goes into the list, today's when it can't be right; pbxpost notes the day before and after
    open(t + '/pbxpost', 'w').write('#!/bin/sh\nprintf "%%s\\n" "$1 $2 $PBX_MAP $(grep -c AGED %s/games.bbs)" >> %s/called\n' % (t, t)); os.chmod(t + '/pbxpost', 0o755)
    now = time.time(); today = time.strftime('%m-%d-%Y')
    for n, w in (('AGED.GIF', 1e9), ('AHEAD.GIF', now + 9e7), ('ANCIENT.GIF', 1e8), ('NOW.GIF', now)): open(g + n, 'wb').write(b'GIF89a'); os.utime(g + n, (w, w))
    o = run('-n'); check(not os.path.exists(t + '/called'), '-n notes nothing')
    o = run(); d = {x.split()[0]: x.split()[1] for x in listed('games').splitlines() if x.split()[0] in ('AGED.GIF', 'AHEAD.GIF', 'ANCIENT.GIF', 'NOW.GIF')}
    check(d == {'AGED.GIF': time.strftime('%m-%d-%Y', time.localtime(1e9)), 'AHEAD.GIF': today, 'ANCIENT.GIF': today, 'NOW.GIF': today}, 'dates %r' % d)
    check(int(os.stat(g + 'ANCIENT.GIF').st_mtime) == int(1e8), 'the file keeps its date')
    v = open(t + '/called').read().splitlines(); check(len(v) == 2 and v[0].endswith(' 0') and v[1].endswith(' 1') and v[0].startswith('-D' + t + ' listed ') and 'C:\\bbs\\games=' in v[0], 'pbxpost ran before and after %r' % v)
    os.remove(t + '/pbxpost'); open(g + 'ONE.GIF', 'wb').write(b'GIF89a'); check("isn't noted" in run() and 'ONE.GIF' in listed('games'), 'without pbxpost it says so')
    left = [f for r, _, fs in os.walk(t) for f in fs if f.endswith('.COM')]
    check(len(left) == 3, 'no file was touched')
sys.exit(1 if fails else 0)
