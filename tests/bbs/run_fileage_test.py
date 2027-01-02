#!/usr/bin/env python3
"""A file area's minimum age, for callers on a terminal: who is old enough, and every way in (area list, next area, current area, an area in
the menu, keyword and name search, new files, view, download, tagged files, scripts).  No birth date, or one that can't be, is too young,
for a sysop too.  And an area's level counts for the file list.  Six calls at once.
run_fileage_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch"""
import concurrent.futures, datetime, os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D); run = lambda *a: subprocess.check_call(a, stdout=subprocess.DEVNULL)
run(SN, 'setup', B); run(SI, 'board', B)
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L); os.makedirs(B + '/JS/mods')
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
run(TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL')
ITEMS = (('1', 31, '1'), ('2', 31, '2'), ('3', 31, '3'), ('X', 31, 'X'), ('C', 1, 'TOP /F=2'), ('O', 1, 'TOP /F=1'), ('+', 1, 'TOP /F=+'), ('S', 54, ''), ('K', 35, '*'), ('F', 36, '*'),
         ('N', 37, '*'), ('V', 34, ''), ('D', 32, '*'), ('J', 81, 'age.js'))
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' + ''.join('%s %d 7 "%s" "" terminals=255\r\n' % i for i in ITEMS))
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 100, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
open(B + '/PROTOCOL.PRO', 'wb').write(struct.pack('<50scB60s60s126sH128s80s80s40s40sh', b'Zmodem', b'Z', 2, b'', b'', b'', 100, b'', b'', b'', b'', b'', 1))
c = bytearray(open(B + '/CONFIG.PRO', 'rb').read()); c[1675:1717] = b'\xff' * 42; open(B + '/CONFIG.PRO', 'wb').write(c)   # downloads at any time
t = datetime.date.today(); back = lambda d: (min(d.day, 28) if d.month == 2 else d.day, d.month, d.year - 18)
USERS = {'Old Enough': (100, (1, 1, 1970), True), 'Just Eighteen': (100, back(t), True), 'Not Yet': (100, back(t + datetime.timedelta(2)), False),
         'No Date': (100, None, False), 'Odd Date': (100, (30, 2, 1980), False), 'Sue Sysop': (255, None, False)}
LONG = 'Adult picture pack.zip'
for u, (lv, born, _) in USERS.items():
    run(SN, 'adduser', B, u, 'secret99', str(lv), u.split()[0])
    if born: run(SN, 'birth', B, u, *map(str, born))
with open(B + '/FILECFG.PRO', 'wb') as f:                       # one for all, one from 18, one from level 200
    for name, d, lv, age in ((b'Open Files', b'F1', 10, 0), (b'Adult Stuff', b'F2', 100, 18), (b'Staff Files', b'F3', 200, 0)):
        f.write(struct.pack('<80s80s80sHIBhhBB4sBBIBBB', name, b'', b'C:\\PB\\' + d + b'\\', lv, 0, 0, 0, 0, 0, 0, bytes(4), 1, age, 0, 0, 0, 0))
for d, names in (('F1', ['OPEN.ZIP']), ('F2', ['ADULT.ZIP', LONG]), ('F3', ['STAFF.ZIP'])):
    os.makedirs(B + '/' + d)
    for n in names: open(B + '/%s/%s' % (d, n), 'wb').write(b'PK\x03\x04' + bytes(40))
    open(B + '/%s/FILES.BBS' % d, 'w', newline='').write(''.join(('"%s"' % n if ' ' in n else n) + ' Findme\r\n' for n in names))
open(B + '/FILESIDX.PB', 'wb').write(b''.join(struct.pack('<13sH', n, a) for n, a in ((b'OPEN.ZIP', 1), (b'ADULT.ZIP', 2), (b'STAFF.ZIP', 3))))
open(B + '/FILESIDX.PBX', 'w').write('2\t%s\n' % LONG)
open(B + '/TAGLIST.PBX', 'w').write(''.join('%s\t2\t%s\n' % (u, LONG) for u in USERS))      # tagged in an earlier call
open(B + '/JS/mods/age.js', 'w').write('var d = file_area.dir["adult_stuff"]; console.write("JS=" + [d.can_access, d.can_download, user.can_access_dir("adult_stuff"), user.compare_ars(d.ars), d.ars, '
                                       'file_area.dir["open_files"].can_access].join(",") + "=\\r\\n");\n')
MENU = re.escape(b'PICK-ONE:')
class Call:
    def __init__(s, who, node):
        s.who, s.log, s.got = who, [], b''; s.a, b = socket.socketpair(); s.a.settimeout(.15)
        s.p = subprocess.Popen([PBX, '-D' + B, '-N%d' % node, '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
        s.until(b'last name'); s.send(who + '\r'); s.until(b'our password'); s.send('secret99\r'); s.check(s.until(MENU, True, 30) != '', 'logged in')
    def check(s, ok, what): s.log.append(('ok   ' if ok else 'FAIL ') + s.who + ': ' + what)
    def send(s, t): s.a.sendall(t.encode())
    def until(s, t, enter=False, secs=15):
        quiet, end = 0, time.time() + secs
        while not re.search(t, s.got) and time.time() < end:
            try: x = s.a.recv(65536); quiet = 0
            except socket.timeout:
                quiet += 1
                if enter and quiet % 4 == 0: s.send('\r')
                continue
            except OSError: break
            if not x: break
            s.got += x
        m = re.search(t, s.got)
        if not m: s.check(False, 'no %r in %r' % (t, s.got[-600:])); s.got = b''; return ''
        r, s.got = s.got[:m.end()], s.got[m.end():]; return re.sub(rb'\x1b\[[\d;]*[A-Za-z]', b'', r).decode('cp437')
    def key(s, k, *answers):
        """a menu key and the answers to its questions; what the caller saw until the menu came back"""
        t = ''; s.send(k + '\r')
        for q, a in answers: t += s.until(q); s.send(a + '\r')
        return t + s.until(MENU, True, 30)
def session(who, node):
    lv, _, old = USERS[who]; c = Call(who, node); staff = lv >= 200
    def sees(t, what, word='ADULT.ZIP', want=old): c.check((word in t) == want, '%s: %s' % (what, 'shown' if want else 'not shown') + ('' if (word in t) == want else ' - got %r' % t))
    try:
        sees(c.key('1'), 'the open area', 'OPEN.ZIP', True)
        t = c.key('2'); sees(t, 'its list'); sees(t, 'refused', 'Access denied', not old)
        t = c.key('3'); sees(t, 'an area above the level', 'STAFF.ZIP', staff); sees(t, 'refused', 'Access denied', not staff)
        c.key('C'); sees(c.key('X'), 'the current area')
        c.key('O'); c.key('+'); sees(c.key('X'), 'the next area')
        sees(c.key('S', (rb'File Area.*: ', '')), 'the list of areas', 'Adult Stuff')
        t = c.key('K', (rb'keyword to search for: *', 'FINDME')); sees(t, 'keyword search'); sees(t, 'keyword search, open', 'OPEN.ZIP', True)
        t = c.key('F', (rb'search filename.*: *', '*.ZIP')); sees(t, 'name search'); sees(t, 'name search, open', 'OPEN.ZIP', True)
        t = c.key('N', (rb'MM.DD.YY|ate', '01012000')); sees(t, 'new files'); sees(t, 'new files, open', 'OPEN.ZIP', True)
        t = c.key('V'); sees(t, 'view: the areas', 'Adult Stuff')
        t = c.key('V', (rb'(?s)Open Files.*: *', '/'), (rb'name of file to view.*: *', 'ADULT.ZIP')); sees(t, 'view by name: not there', 'could not be found', not old)
        def get(*names): return c.key('D', *[(b'File #', n) for n in names])
        t = get('', ''); c.check('No files found' not in t if old else 'No files found' in t, 'a file tagged earlier: ' + ('found' if old else 'refused') + ('' if ('No files found' in t) != old else ' - got %r' % t))
        t = c.key('J'); m = re.search('JS=(.*?)=', t); y = str(old).lower(); c.check(m and m[1] == '%s,%s,%s,%s,LEVEL 100 AGE 18,true' % (y, y, y, y), 'scripts: %s' % (m and m[1]))
    finally: c.p.kill(); c.p.wait(); c.a.close()
    return c.log
with concurrent.futures.ThreadPoolExecutor(6) as e: lines = [l for r in e.map(session, USERS, range(1, 7)) for l in r]
fails = sum(l.startswith('FAIL') for l in lines); print('\n'.join(lines)); print('%d failed' % fails); sys.exit(fails != 0)
