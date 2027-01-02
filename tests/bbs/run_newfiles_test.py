#!/usr/bin/env python3
"""The new file scan, menu function 37: names with small letters, long names, more than 200 new files, files dated in the future.  And "New files" = No of a file area (pbxcfg): left out for *, ranges and groups, not for a
number or X.  FSCAN.PEX 1.1 from the repository's package: these areas are off until the caller switches them on, also above area
1000, what 1.0 kept still counts, and another user's choice never does.
run_newfiles_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch pbxpost"""
import os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
import glob, zipfile
ITEMS = ((1, 37, '*'), (2, 37, '1-9'), (3, 37, '* /FG=7'), (4, 37, '2'), (5, 37, '* 2 -1'), (6, 37, 'X'), (7, 60, 'FSCAN SCAN'), (8, 60, 'FSCAN AREAS'), (9, 37, '/LIST=C:\\PB\\NONE.X *'), ('B', 37, '1200'))
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' + ''.join('%s %d 7 "%s" "" terminals=255\r\n' % i for i in ITEMS))
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 100, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
for u in ('Mia Mixed', 'Ann Other'): subprocess.check_call([SN, 'adduser', B, u, 'secret99', '100', u.split()[0], 'ansi'], stdout=subprocess.DEVNULL)
os.makedirs(B + '/PEX', exist_ok=True)
with zipfile.ZipFile(glob.glob(os.path.dirname(os.path.abspath(__file__)) + '/../../addons/SSFSCN*.ZIP')[0]) as z: open(B + '/PEX/FSCAN.PEX', 'wb').write(z.read('FSCAN.PEX'))
p = (B + '/DATA' if os.path.exists(B + '/DATA/CONFIG.PRO') else B) + '/CONFIG.PRO'; d = bytearray(open(p, 'rb').read()); d[1287:1348] = b'C:\\PB\\PEX\\'.ljust(61, b'\0'); open(p, 'wb').write(d)
HIGH = 1293; HAVE = {1: 0, 2: 1, 3: 0, 1100: 0, HIGH: 1}         # area: 1 = "New files" is No
with open(B + '/FILECFG.PRO', 'wb') as f:
    for n in range(1, HIGH + 1):
        q = HAVE.get(n, 1)                                      # the others: hundreds that say No, without files
        f.write(struct.pack('<80s80s80sHIBhhBB4sBBIBBB', b'Dir %d' % n, b'C:\\PB\\FILES\\A%d.BBS' % n, b'C:\\PB\\FILES\\A%d\\' % n, 0, 0, 0, 0, 0, 0, 0, bytes([7 if n < 3 else 1, 0, 0, 0]), 0, 0, 0, 0, 0, q))
        if n not in HAVE: continue
        d = '%s/FILES/A%d' % (B, n); os.makedirs(d); open(d + '/F%04d.ZIP' % n, 'w').write('x'); open(d + '.BBS', 'w').write('F%04d.ZIP A file\r\n' % n)
MENU = b'PICK-ONE:'
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
class Call:
    def __init__(s, who, size=''):
        s.a, b = socket.socketpair(); s.a.settimeout(.2); s.got = b''
        s.p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw' + size], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
        s.until(b'last name'); s.send(who + '\r'); s.until(b'our password'); s.send('secret99\r'); check(s.until(re.escape(MENU), True, 30) != b'', who + ' logged in')
    def send(s, t): s.a.sendall(t.encode())
    def until(s, t, enter=False, secs=15):
        quiet, end = 0, time.time() + secs
        while not re.search(t, s.got) and time.time() < end:
            try: x = s.a.recv(65536); quiet = 0
            except socket.timeout:
                quiet += 1
                if enter and quiet % 5 == 0: s.send('\r')
                continue
            except OSError: break
            if not x: break
            s.got += x
            if b'\x1b[6n' in x: s.send('\x1b[24;80R')
        m = re.search(t, s.got)
        if not m: print('no %r in %r' % (t, s.got[-600:])); s.got = b''; return b''
        r, s.got = s.got[:m.end()], s.got[m.end():]; return r
    def scan(s, key):                                           # the areas whose file was listed
        s.send('%s\r' % key); s.until(rb'MM.DD.YY|ate'); time.sleep(.3); s.send('01012000\r'); t = s.until(re.escape(MENU), True)
        return sorted({int(x) for x in re.findall(rb'F(\d{4})\.ZIP', t)})
    def areas(s, *keys):
        s.send('8\r'); t = s.until(rb'Enter = done: ')
        for k in keys: s.send(k + '\r'); t = s.until(rb'Enter = done: ')
        s.send('\r'); s.until(re.escape(MENU), True); return t
    def end(s): s.p.kill(); s.p.wait(); s.a.close()
def is_(got, want, what): check(got == want, '%s: %s' % (what, got))
DATA = B + '/DATA/'
c = Call('Mia Mixed')
try:
    is_(c.scan(1), [1, 3, 1100], '* leaves them out')
    is_(c.scan(2), [1, 3], 'a range too')
    is_(c.scan(3), [1], 'and a group')
    is_(c.scan(4), [2], 'an area by its number is scanned')
    is_(c.scan(5), [2, 3, 1100], '* and a number, less another')
    is_(c.scan(6), [1], 'X, an area that says Yes')
    is_(c.scan(9), [1, 3, 1100], 'no list file: the rest of the line')
    is_(c.scan(7), [1, 3, 1100], 'FSCAN: nothing chosen yet')
    t = c.areas(); last = re.sub(rb'\x1b\[[\d;]*[A-Za-z]', b'', t).decode('cp437').split('\n')[-1].strip('\r'); check(50 < len(last) < 76, 'the key help leaves room for a number: %d' % len(last))
    check(b'[X]' in t and re.search(rb'2 (\x1b\[[\d;]*m)*\[ \]', t) is not None, 'the list shows area 2 as off')
    c.areas('2', '%d' % HIGH, '3'); is_(c.scan(7), [1, 2, 1100, HIGH], 'two switched on, one off')
    check(not glob.glob(DATA + 'FSCAN.[0-9]*'), 'its list file is gone')
    f = open(B + '/FILECFG.PRO', 'r+b'); f.seek(1100 * 266 - 1); f.write(b'\1'); f.close()
    is_(c.scan(7), [1, 2, HIGH], 'an area that says No now is off at once')
    c.areas('3'); is_(c.scan(7), [1, 2, 3, HIGH], 'on again')
    c.areas('A'); is_(c.scan(7), [1, 2, 3, 1100, HIGH], 'all on')
    c.areas('N', '2'); is_(c.scan(7), [2], 'all off but one')
    c.areas('D'); is_(c.scan(7), [1, 3], 'back to the default'); c.areas('2')
finally: c.end()
c = Call('Ann Other')
try: is_(c.scan(7), [1, 3], 'another user has the default')
finally: c.end()
# what 1.0 kept: a bit = switched off
size = os.path.getsize(DATA + 'FSCAN2.DAT'); d = open(DATA + 'FSCAN2.DAT', 'rb').read(); n = d.index(b'Mia Mixed') // 2536; check(size % 2536 == 0, 'whole records')
os.remove(DATA + 'FSCAN2.DAT'); open(DATA + 'FSCAN.DAT', 'wb').write(bytes(125 * n) + b'\x01' + bytes(124))
c = Call('Mia Mixed')
try:
    is_(c.scan(7), [3], 'from FSCAN.DAT: area 1 is off'); c.areas('1'); is_(c.scan(7), [1, 3], 'and can be switched on')
finally: c.end()
d = bytearray(open(DATA + 'FSCAN2.DAT', 'rb').read()); d[n * 2536:n * 2536 + 9] = b'Old Owner'; d[n * 2536 + 36:n * 2536 + 2536] = b'\x55' * 2500; open(DATA + 'FSCAN2.DAT', 'wb').write(d)
c = Call('Mia Mixed')
try: is_(c.scan(7), [1, 3], "a record of another name doesn't count")
finally: c.end()
c = Call('Mia Mixed', ':40:25')
try:
    t = c.areas(); w = [len(x.strip('\r\f')) for x in re.sub(rb'\x1b\[[\d;]*[A-Za-z]', b'', t).decode('cp437').split('\n')]
    check(max(w) < 40 and b'D = default' in t, '40 columns: %d wide' % max(w)); is_(c.scan(7), [1, 3], 'and its scan')
finally: c.end()
# an area with a lot of files: small letters, long names, dates that are old or wrong
d = B + '/FILES/A1200'; os.makedirs(d); day = 86400; now = time.time()
lot = ['small%03d.zip' % i for i in range(450)] + ['Mixed.Zip', 'UPPER.ZIP', 'A Long name (1994) of a file.zip', 'other.zip', 'today.zip', 'tomorrow.zip']
when = {'past.zip': now - 9000 * day, 'Future.zip': now + 3 * day, 'FAR.ZIP': now + 31000 * day, 'tomorrow.zip': now + day}
for n in lot + list(when): open(d + '/' + n, 'w').write('x'); os.utime(d + '/' + n, (when.get(n, now),) * 2)
open(B + '/FILES/A1200.BBS', 'w', newline='').write(''.join(('"%s"' % n if ' ' in n else n.upper() if n == 'other.zip' else n) + ' A file\r\n' for n in [*lot, 'past.zip 01-01-2033  5 [0]', 'Future.zip', 'FAR.ZIP', 'GONE.ZIP']))
c = Call('Mia Mixed')
try:
    c.send('B\r'); c.until(rb'MM.DD.YY|ate'); time.sleep(.3); c.send('01012010\r'); t = b''; t0 = time.time()
    while time.time() - t0 < 60 and MENU not in t:
        t += c.until(re.escape(MENU) + rb'|ontinue', False, 5); time.sleep(.05)
        if MENU not in t: c.send('\r')
    t = re.sub(rb'\x1b\[[\d;]*[A-Za-z]', b'', t).decode('cp437').lower(); miss = [n for n in lot if n.lower() not in t]
    check(not miss, 'all %d new files are listed, missing: %s' % (len(lot), miss[:5]))
    is_([n for n in ('past.zip', 'future.zip', 'far.zip', 'gone.zip') if n in t], [], 'not the old ones, not those dated in the future, whatever the date in the list')
finally: c.end()
# new = came into the list since then, not the file's date: an old file that is listed now, and a list of an area that was empty
def put(a, n, when=1e9, text='', lst=True):
    os.makedirs(B + '/FILES/A%d' % a, exist_ok=True); p = B + '/FILES/A%d/%s' % (a, n); open(p, 'w').write('x'); os.utime(p, (when, when))
    if lst: open(B + '/FILES/A%d.BBS' % a, 'a', newline='').write(n + text + ' A file\r\n')
def new_today():
    c.send('B\r'); c.until(rb'MM.DD.YY|ate'); time.sleep(.3); c.send(time.strftime('%m%d%Y') + '\r'); t = b''; t0 = time.time()
    while time.time() - t0 < 60 and MENU not in t:
        t += c.until(re.escape(MENU) + rb'|ontinue', False, 5); time.sleep(.05)
        if MENU not in t: c.send('\r')
    return re.sub(rb'\x1b\[[\d;]*[A-Za-z]', b'', t).decode('cp437').lower()
put(1200, 'AGED.ZIP', text='  09-09-2001  1 [0]'); put(1200, 'NOLINE.ZIP', lst=False); open(B + '/FILES/A1200.BBS', 'a').write('NOTHERE.ZIP Gone\r\n')
os.utime(B + '/FILES/A1200/past.zip', (now, now))
c = Call('Mia Mixed')
try:
    t = new_today(); check('aged.zip' in t and '2001' in t, 'an old file that came into the list today is new, and keeps its own date')
    is_([n for n in ('noline.zip', 'nothere.zip', 'past.zip') if n in t], [], "not one without a line, not one that isn't there, not a listed one with a new date on the disk")
finally: c.end()
check(glob.glob(B + '/DATA/LISTED/*.TXT') and not os.path.exists(B + '/LISTED'), 'the records are in DATA, not beside it')
rec = glob.glob(B + '/**/LISTED/*.TXT', recursive=True); d = [open(r, 'rb').read() for r in rec if b'A1200.BBS' in open(r, 'rb').read()]
check(len(d) == 1 and d[0][:13] == b'PBX-LISTED 1 ' and d[0][62:64] == b'\r\n' and d[0].count(b'AGED.ZIP') == 1 and (time.strftime('%Y%m%d') + ' AGED.ZIP').encode() in d[0], 'the record: %r' % [x[:90] for x in d])
# three at once
ps = [subprocess.Popen([sys.argv[7], '-D' + B, 'listed', '20000101'], stdout=subprocess.PIPE) for _ in range(3)]; put(1200, 'RACE.ZIP'); o = [p.communicate()[0].decode('cp437') for p in ps]
o = subprocess.run([sys.argv[7], '-D' + B, 'listed', time.strftime('%Y%m%d')], stdout=subprocess.PIPE).stdout.decode('cp437')
rec = [open(r, 'rb').read() for r in glob.glob(B + '/**/LISTED/*.TXT', recursive=True)]; d = [x for x in rec if b'A1200.BBS' in x][0]
check('listed|1200|%s|RACE.ZIP' % time.strftime('%Y%m%d') in o and d.count(b'RACE.ZIP') == 1 and '|PAST.ZIP' not in o, 'pbxpost listed, three at once: each name once')
print('%d failed' % fails); sys.exit(1 if fails else 0)
