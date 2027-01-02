#!/usr/bin/env python3
"""pbxcfg in a terminal of its own: starting and ending it touches no menu or language file, the menu editor brings only the chosen theme
in step, edits and deletions reach the text files, files in step are not written again, Space on a Group field lists the groups.
run_editors_test.py pbxcfg pbxtext smoke_import smoke_news theme-folder scratch"""
import codecs, fcntl, os, pty, re, select, shutil, struct, subprocess, sys, termios, time
CFG, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True)
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def read(p): return open(p, encoding='latin-1', newline='').read()
def write(p, t): open(p, 'w', encoding='latin-1', newline='').write(t)
def edit(p, a, b): t = read(p); assert a in t, (p, a); write(p, t.replace(a, b, 1))
OLD = time.time() - 86400
def age(p, back=0): os.utime(p, (OLD - back, OLD - back))
def state(d): return {os.path.join(r, f): (os.stat(os.path.join(r, f)).st_mtime_ns, os.stat(os.path.join(r, f)).st_ino) for r, _, fs in os.walk(d) for f in fs}
def sync(): return subprocess.run([TXT, 'sync', B], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout
for n in ('ENGLISH', 'MOON'):
    L = B + '/LANG/' + n; os.makedirs(L + '/MENUS')
    write(L + '/' + n + '.TXT', re.sub(r'(?m)^(Name\s*= )"[^"]*"', r'\1"%s"' % n.title(), read(TH + '/ENGLISH.TXT'), count=1))
    subprocess.check_call([TXT, 'txt2lang', L + '/%s.TXT' % n, L + '/%s.PBL' % n])
    for m in ('MAIN', 'TOP', 'FILES'): shutil.copy(TH + '/MENUS/%s.MNU' % m, L + '/MENUS')
    for r, _, fs in os.walk(L):
        for f in fs: age(os.path.join(r, f), 0 if f.endswith('.PBL') else 60)
E, M = B + '/LANG/ENGLISH/', B + '/LANG/MOON/'

# 1. in step means in step
sync(); a = state(B + '/LANG'); sync(); sync(); b = state(B + '/LANG')
check(len(a) == 16 and a == b, 'sync: a pair in step is not written again')
t = os.path.getmtime
check(int(t(E + 'MENUS/MAIN.PBM')) == int(t(E + 'MENUS/MAIN.MNU')), 'sync: the copy has the time of the file it was made from')
edit(E + 'MENUS/MAIN.MNU', 'Prompt    = "', 'Prompt    = "BYHAND '); sync()
check('BYHAND' in read(E + 'MENUS/MAIN.PBM') and 'BYHAND' in read(E + 'MENUS/MAIN.MNU'), 'sync: a .MNU changed by hand goes to the .PBM')
age(E + 'MENUS/MAIN.PBM', -7200); age(E + 'MENUS/MAIN.MNU', -7200); edit(E + 'MENUS/MAIN.PBM', 'BYHAND', 'BINARY'); sync()
check('BINARY' in read(E + 'MENUS/MAIN.MNU'), 'sync: a changed .PBM goes to the .MNU')
edit(E + 'ENGLISH.TXT', '"English"', '"Anglais"'); sync()
check('Anglais' in read(E + 'ENGLISH.PBL'), 'sync: a .TXT changed by hand goes to the .PBL')
write(E + 'MENUS/TOP.MNU', '[Menu]\r\nNonsense = 1\r\n'); was = read(E + 'MENUS/TOP.PBM')
check('Nonsense' in sync() and read(E + 'MENUS/TOP.PBM') == was and 'Nonsense' in sync(), 'sync: a mistake in a .MNU is told every time, the .PBM stays')
shutil.copy(M + 'MENUS/TOP.MNU', E + 'MENUS/TOP.MNU'); sync()

# a pseudo terminal with just enough of a screen
class Cfg:
    def __init__(s, *args):
        s.pid, s.fd = pty.fork()
        if s.pid == 0:
            os.chdir(B); os.environ.update(TERM='xterm', PROBOARD='C:\\PB\\', PBX_DRIVE_C=D); os.execv(CFG, [CFG, *args])
        fcntl.ioctl(s.fd, termios.TIOCSWINSZ, struct.pack('HHHH', 25, 80, 0, 0))
        s.g = {}; s.x = s.y = 0; s.rest = ''; s.dec = codecs.getincrementaldecoder('utf-8')('replace')
    def pump(s, quiet=.25, most=10):
        end = time.time() + most
        while time.time() < end and select.select([s.fd], [], [], quiet)[0]:
            try: d = os.read(s.fd, 65536)
            except OSError: return
            if not d: return
            s.rest += s.dec.decode(d); i = 0
            for m in re.finditer(r'\x1b\[([?\d;]*)([A-Za-z])|\x1b[^\[]|([^\x1b])', s.rest, re.S):
                i = m.end(); v = [int(n or 0) for n in re.sub(r'\?', '', m[1] or '').split(';')]
                if m[2] in ('H', 'f'): s.y, s.x = max(1, v[0]), max(1, v[1] if len(v) > 1 else 1)
                elif m[2] == 'J': s.g = {}
                elif m[3] == '\r': s.x = 1
                elif m[3] == '\n': s.y += 1
                elif m[3]: s.g[s.y, s.x] = m[3]; s.x += 1
            s.rest = s.rest[i:]
    def text(s): return '\n'.join(''.join(s.g.get((y, x), ' ') for x in range(1, 81)) for y in range(1, 26))
    def until(s, what, secs=15):
        end = time.time() + secs
        while time.time() < end:
            s.pump()
            if re.search(what, s.text()): return True
        print('no %r in\n%s' % (what, s.text())); return False
    def key(s, *ks):
        for k in ks: os.write(s.fd, k.encode()); s.pump()
    def close(s):
        for _ in range(12):
            s.pump(.1)
            if os.waitpid(s.pid, os.WNOHANG)[0]: return True
            try: os.write(s.fd, b'\x1b')
            except OSError: pass
            time.sleep(.3)
        os.kill(s.pid, 9); os.waitpid(s.pid, 0); return False
ESC, ENT, DN, F9, DEL, ALTP = '\x1b', '\r', '\x1b[B', '\x1b[20~', '\x1b[3~', '\x1bp'

def editor(theme):                                       # the menu editor's list of menus; theme = its row
    c = Cfg(); c.until('Configuration Utility'); c.key(F9, 'M'); c.until('Select language for menus')
    c.key(*[DN] * theme); c.key(ENT); c.until('Edit Menu'); return c

# 2. start and end: nothing is read or written, however far out of step
for f in state(B + '/LANG'): age(f)
for d in (E, M):
    edit(d + 'MENUS/MAIN.MNU', 'Prompt    = "', 'Prompt    = "HAND2 '); edit(d + d.split('/')[-2] + '.TXT', 'Copyright   = "', 'Copyright   = "HAND2 ')
a = state(B + '/LANG'); c = Cfg(); check(c.until('Configuration Utility'), 'pbxcfg starts'); check(c.close(), 'pbxcfg ends')
check(state(B + '/LANG') == a, 'start and end leave every menu and language file alone')

# 3. the menu editor: the chosen theme only
moon = state(M); c = editor(1)
check('HAND2' in read(E + 'MENUS/MAIN.PBM') and 'HAND2' in read(E + 'ENGLISH.PBL'), 'menu editor: text changed by hand is picked up when it opens')
check(state(M) == moon, 'menu editor: the other theme is left alone')
c.key(DN, ENT); c.until('Prompt/RIP'); c.key(ALTP, '\x1b[H'); c.pump(1)
check('HAND2' in c.text(), 'menu editor: shows the text changed by hand')
c.key('Typed here: ', ESC); c.key(ESC); c.until('Save')
os.utime(E + 'MENUS/MAIN.MNU', (time.time() + 7200,) * 2)            # a text file with a time ahead of the clock mustn't win
c.key(ENT); c.until('Edit Menu')
check('Typed here' in read(E + 'MENUS/MAIN.PBM') and 'Typed here' in read(E + 'MENUS/MAIN.MNU'), 'menu editor: a saved menu is in its .MNU at once')
c.key(DN, DEL); c.until('Delete menu'); c.key('y')
check(not os.path.exists(E + 'MENUS/TOP.PBM') and not os.path.exists(E + 'MENUS/TOP.MNU'), 'menu editor: a deleted menu takes its .MNU along')
c.close(); sync(); check(not os.path.exists(E + 'MENUS/TOP.PBM') and 'Typed here' in read(E + 'MENUS/MAIN.PBM'), 'and stays deleted; the edit stays too')

# 4. Space on a Group field
def groups(p, names): open(p, 'wb').write(b''.join(struct.pack('<80sHII10x', n.encode(), 0, 0, 0) for n in names))
groups(B + '/FGROUPS.PB', ['All File Bases', 'Door games', '', 'Fonts']); groups(B + '/MGROUPS.PB', ['Local talk', 'FidoNet'])
open(B + '/FILECFG.PRO', 'wb').write(struct.pack('<80s80s80sHIBhhBB4sBBIB2x', b'Dir', b'C:\\PB\\FILES\\A1.BBS', b'C:\\PB\\FILES\\A1\\', 0, 0, 0, 0, 0, 0, 0, bytes(4), 0, 0, 0, 0))
for n in ('FILECFG.PRO', 'FGROUPS.PB', 'MGROUPS.PB'):
    if os.path.isdir(B + '/DATA'): shutil.copy(B + '/' + n, B + '/DATA/' + n)
c = Cfg('FA'); c.until('Select file area'); c.key(ENT); c.until('Group #1'); c.key(*[DN] * 8); c.key(' ')
check(c.until('Select File Area Group'), 'file area: Space opens the group list'); t = c.text()
check(all(re.search(r, t) for r in (r' 0  \(none\)', ' 1  All File Bases', ' 2  Door games', ' 4  Fonts')) and not re.search(r'  3  ', t), 'numbers and names, with (none), without the empty one')
c.key(DN, DN, DN, ENT); check(c.until(r'Group #1: 4 '), 'Enter takes the group'); c.key(ENT, '2', ENT)
check(c.until(r'Group #2: 2 '), 'a typed number still works'); c.key(' ', ESC); check(c.until(r'Group #3: 0 '), 'Esc in the list changes nothing')
c.key('\x1b[A', '\x1b[A'); c.key(' ', '\x1b[A', '\x1b[A', '\x1b[A', ENT); check(c.until(r'Group #1: 0 '), '(none) clears the group'); c.close()
FC = B + '/DATA/FILECFG.PRO' if os.path.exists(B + '/DATA/FILECFG.PRO') else B + '/FILECFG.PRO'
c = Cfg('FA'); c.until('Select file area'); c.key(ENT); check(c.until('Virus Scan: Yes'), 'file area: scanned unless it says No'); c.key(*[DN] * 16); c.key('n', ENT, ESC); c.until('Save'); c.key(ENT); c.pump(.5); c.close()
check(open(FC, 'rb').read()[264] == 1, 'Virus Scan = No is saved')
c = Cfg('FA'); c.until('Select file area'); c.key(ENT); check(c.until('New files: Yes'), 'file area: in new file scans unless it says No'); c.key(*[DN] * 17); c.key('n', ENT, ESC); c.until('Save'); c.key(ENT); c.pump(.5); c.close()
check(open(FC, 'rb').read()[263:] == bytes([0, 1, 1]), 'New files = No is saved, and nothing else')
one = open(FC, 'rb').read(); open(FC, 'wb').write(b''.join(n.ljust(80, b'\0') + one[80:265] + b'\0' for n in (b'Simtel 1', b'Games', b'Simtel 2', b'Tools')))
flags = lambda: [open(FC, 'rb').read()[i * 266 + 265] for i in range(4)]
c = Cfg('FA'); c.until('<AltW> New files'); c.key('\x1bf'); c.until('Show only'); c.key(*'simtel'); c.key(ENT); c.until('only "simtel"'); c.key('\x1bw'); check(c.until(r'New files of the listed 2 file areas \(0 say No\)'), 'Alt-W: every area in the list'); c.key('n'); check(c.until('New files = No for 2 file areas'), 'it asks first'); check(flags() == [0] * 4, 'nothing yet'); c.key('y'); c.until('2 file areas changed'); c.key(ENT); check(flags() == [1, 0, 1, 0], 'two areas changed')
c.key('\x1bf'); c.until('Show only'); c.key(*['\x7f'] * 8); c.key(*'files: no'); c.key(ENT); c.until('only "files: no"'); t = c.text(); check('Simtel 1' in t and 'Simtel 2' in t and 'Games' not in t and 'Tools' not in t, 'the filter finds the areas that say No')
c.key('\x1bw'); c.until('2 say No'); c.key('y'); c.until('New files = Yes for 2'); c.key('y'); c.until('changed'); c.key(ENT); check(flags() == [0] * 4, 'and back'); c.close()
open(FC, 'wb').write(one[:264] + bytes(2))
c = Cfg('MA'); c.until('Select Message Area'); c.key(ENT); c.until('Group #1'); c.key(*[DN] * 18); c.key(' ')
check(c.until('Select Message Area Group') and ' 2  FidoNet' in c.text(), 'message area: Space opens its own groups')
c.key('\x1b[F', ENT); check(c.until(r'Group #1: 2 '), 'and Enter takes one'); c.close()
MP = B + '/DATA/MESSAGES.PB' if os.path.exists(B + '/DATA/MESSAGES.PB') else B + '/MESSAGES.PB'
for was, k, want in (('Yes', 'n', 2), ('No', 'y', 0)):
    c = Cfg('MA'); c.until('Select Message Area'); c.key(ENT); check(c.until('Color codes: ' + was), 'message area: Color codes is ' + was); c.key(*[DN] * 27); c.key(k, ENT, ESC); c.until('Save'); c.key(ENT); c.pump(.5); c.close()
    check(open(MP, 'rb').read()[499] & 3 == want, 'and changing it is saved, nothing else in that byte')

# 4a. the groups of new areas (FidoNet): a list, numbers, names
def fini(more=''): write(B + '/FTN.INI', '[FTN]\r\nSysopName = Joe\r\n[New Areas]\r\nCreateAreas = Yes\r\n%s[Link 2:250/2]\r\nName = Up\r\n' % more)
def fval(sec, key): m = re.search(r'(?ms)^\[%s\]\r\n(.*?)(?=^\[|\Z)' % re.escape(sec), read(B + '/FTN.INI')); m = re.search(r'(?m)^%s\s*= (.*?)\r?$' % key, m[1]); return m and m[1]
def newAreas(link):
    c = Cfg('IN'); c.until('FidoNet .tosser'); c.key('F'); c.until('New areas from links')
    if link: c.key('L'); c.until('2:250/2'); c.key(ENT); c.until('New areas .message')
    c.key('N'); c.until('in message group'); c.key(DN); return c
def save(c): c.key(ESC); ok = c.until('Save'); c.key(ENT); c.pump(.5); return c.close() and ok
for n in ('MGROUPS.PB', 'FGROUPS.PB'):
    for d in ('/', '/DATA/'): groups(B + d + n, ['All ' + n[0], 'Local', '', 'FidoNet', '#1 games'])
fini(); c = newAreas(True); check(c.until('Space.*lists the groups'), 'new areas: the help line on the group field'); c.key(' ')
check(c.until('Message groups of new areas'), 'new areas: Space opens the list'); t = c.text()
check(all(re.search(r, t) for r in (r"\[ \] +\(the network's own group\)", r'\[ \] +1  All M', r'\[ \] +4  FidoNet')), 'with the network, numbers and names')
c.key(DN, ' ', DN, DN, ' '); t = c.text(); check('[1]    1  All M' in t and '[2]    4  FidoNet' in t, 'Space marks more than one'); c.key(ENT)
check(c.until('in message group +: All M, FidoNet'), 'Enter puts the names in the field'); c.key(*[DN] * 10); c.key(' '); check(c.until('File groups of new areas'), 'the file group has its own list'); c.key(DN, DN, ENT)
check(c.until('in file group +: Local'), 'Enter alone takes the one under the bar'); check(save(c), 'saved'); check((fval('Link 2:250/2', 'MsgGroup'), fval('Link 2:250/2', 'FileGroup')) == ('All M, FidoNet', 'Local'), 'and in the link: %s' % read(B + '/FTN.INI'))
c = newAreas(True); c.key(' '); check(c.until(r'\[2\] +4  FidoNet') and '[1]    1  All M' in c.text(), 'the list opens with the marks of before'); c.key(' ', ESC); check(c.until('in message group +: All M, FidoNet'), 'Esc changes nothing')
c.key(' ', ' ', ENT); check(c.until('in message group +: FidoNet '), 'Space takes a mark off'); c.close()
fini(); c = newAreas(False); c.key('1,4', DN); check(save(c) and fval('New Areas', 'MsgGroup') == 'All M, FidoNet', 'the defaults: 3,10 typed is saved as names: %s' % fval('New Areas', 'MsgGroup'))
fini(); c = newAreas(False); c.key('1 5', DN); check(save(c) and fval('New Areas', 'MsgGroup') == 'All M, 5', 'also with a space; a name that an INI file cannot hold stays a number: %s' % fval('New Areas', 'MsgGroup'))
fini(); c = newAreas(False); c.key('New One, Local', DN); check(save(c) and fval('New Areas', 'MsgGroup') == 'New One, Local', 'a new name can be typed, with spaces')
c = newAreas(False); c.key(' '); check(c.until(r'\[1\] +new  New One'), 'and is in the list as new'); c.close()
fini(); c = newAreas(False); c.key('1,3', ESC); check(c.until('There is no message group 3'), 'a number without a group is refused'); c.key(' '); c.key('1,2,4,5', DN); check(save(c) and fval('New Areas', 'MsgGroup') == 'All M, Local, FidoNet, 5', 'and can be corrected')
fini('MsgGroup = My Old Net\r\n'); c = newAreas(False); check(c.until('My Old Net'), 'one name, as before'); c.key(DN, DN); check(c.close() and fval('New Areas', 'MsgGroup') == 'My Old Net', 'stays as it is')
for d in ('/', '/DATA/'): groups(B + d + 'FGROUPS.PB', ['All File Bases', 'Door games', '', 'Fonts']); groups(B + d + 'MGROUPS.PB', ['Local talk', 'FidoNet'])

# 4b. the language editor
for p in (B + '/DEFLANG.PB', B + '/DATA/DEFLANG.PB'): shutil.copy(E + 'ENGLISH.PBL', p)
edit(M + 'MOON.TXT', '"HAND2 ', '"HAND3 '); english = state(E)
c = Cfg(); c.until('Configuration Utility'); c.key(F9, 'L'); c.until('Select language to edit'); c.key(DN, ENT); c.until('Restore default')
check('HAND3' in read(M + 'MOON.PBL') and state(E) == english, 'language editor: a .TXT changed by hand is picked up, that theme only')
os.utime(M + 'MOON.TXT', (time.time() + 7200,) * 2)
c.key(ENT); c.pump(.5); c.key('Typed prompt', ESC); c.until('Save'); c.key(ENT); c.pump(.5); c.key(ESC); c.until('Select language')
check('Typed prompt' in read(M + 'MOON.PBL') and 'Typed prompt' in read(M + 'MOON.TXT') and 'HAND3' in read(M + 'MOON.TXT'), 'language editor: what is saved is in the .TXT at once'); c.close()

# 5. Alt-G: groups of many areas
def area(name, g, every=0): return struct.pack('<80s80s80sHIBhhBB4sBBIB2x', name, b'C:\\PB\\FILES\\A.BBS', b'C:\\PB\\FILES\\A\\', 0, 0, 0, 0, 0, 0, 0, bytes(g), every, 0, 0, 0)
FA = B + '/DATA/FILECFG.PRO' if os.path.exists(B + '/DATA/FILECFG.PRO') else B + '/FILECFG.PRO'
def put(*a):
    for p in {FA, B + '/FILECFG.PRO'}: open(p, 'wb').write(b''.join(a))
def got(): d = open(FA, 'rb').read(); return [(list(d[i + 253:i + 257]), d[i + 257]) for i in range(0, len(d), len(area(b'', [0] * 4)))]
put(area(b'One', [0, 0, 0, 0]), area(b'Two', [1, 2, 0, 0]), area(b'', [0] * 4), area(b'Three', [2, 0, 0, 0]), area(b'Full', [2, 4, 5, 6]))
check(got()[1] == ([1, 2, 0, 0], 0), 'the test knows the record')
c = Cfg('FA'); c.until('Select file area'); check('<AltG> Groups' in c.text(), 'the list shows Alt-G')
ALTG = '\x1bg'; c.key(ALTG); check(c.until('Groups of all 4 file areas'), 'Alt-G without marks: every area'); c.key('A'); c.until('All File Bases')
check('(none)' not in c.text(), 'no (none) here'); c.key(ENT)
check(c.until(r'Add 2 file areas to group 1 All File Bases\?') and '1 have four groups already' in c.text(), 'asks first, with the count'); was = got(); c.key('N')
check(got() == was, 'No changes nothing'); c.key(ALTG, 'A', ENT, 'Y'); check(c.until('2 areas changed'), 'done'); c.key(' ')
check(got() == [([1, 0, 0, 0], 0), ([1, 2, 0, 0], 0), ([0] * 4, 0), ([2, 1, 0, 0], 0), ([2, 4, 5, 6], 0)], 'added in the first free field, no doubles, a full area and a deleted one left alone: %s' % got())
c.key(ALTG, 'A', ENT); check(c.until('Nothing to change'), 'a second time: nothing to change'); c.key(' ')
c.key(ALTG, 'R', ENT); check(c.until('Remove 3 file areas from group 1') and '1 will be in no group at all' in c.text(), 'remove asks too'); c.key('Y'); c.until('3 areas changed'); c.key(' ')
check([g for g, _ in got()] == [[0] * 4, [0, 2, 0, 0], [0] * 4, [2, 0, 0, 0], [2, 4, 5, 6]], 'removed')
c.key(ALTG, 'Y'); check(c.until('"All groups" on for 4 file areas'), 'All groups on'); c.key('Y'); c.until('4 areas changed'); c.key(' ')
check([e for _, e in got()] == [1, 1, 0, 1, 1], 'All groups is on for every area, not for a deleted number')
c.key('\x1b[H', ' ', ' '); c.key(ALTG); check(c.until('Groups of the 2 marked file areas'), 'with marks: only those'); c.key('N'); c.until('off for 2 file areas'); c.key('Y'); c.until('2 areas changed'); c.key(' ')
check([e for _, e in got()] == [0, 0, 0, 1, 1], 'All groups off for the marked ones')
c.key('\x1bf', 'Full', ENT); c.until('only "Full"'); c.key(ALTG); check(c.until('Groups of the listed 1 file areas'), 'filtered: only what the list shows, not the marks'); c.close()
# 6. a saved file area gets its folders
def new(path, lst):
    c = Cfg('FA'); c.until('Select file area'); c.key('\x1b[F', ENT); c.until('Area name'); c.key('Plans', ENT, path, ENT, lst); return c
c = new('c:\\pb\\files\\wood\\plans', 'c:\\pb\\lists2\\plans.bbs')
low = lambda: sorted(p[len(B):].upper() for p, ds, fs in os.walk(B)); check(not [p for p in low() if 'WOOD' in p], 'no folder while the path is typed')
c.key(ESC); c.until('Save'); c.key(ENT); c.pump(1)
check('/FILES/WOOD/PLANS' in low() and '/LISTS2' in low(), 'saved: the folder, its parent and the folder of the list are there'); c.close()
c = new('c:\\pb\\files\\wood2', ''); c.key(ESC); c.until('Save'); c.key(DN, ENT); c.pump(1); c.close(); check('/FILES/WOOD2' not in low(), 'not saved: no folder')
open(B + '/AFILE', 'w').close(); c = new('c:\\pb\\afile\\x', ''); c.key(ESC); c.until('Save'); c.key(ENT); check(c.until('Folder not created') and 'AFILE' in c.text(), 'a folder that can\'t be made is told'); c.key(' '); c.close()

c = Cfg('MA'); c.until('Select Message Area'); check('<AltG> Groups' in c.text(), 'message areas show Alt-G too'); c.key(ALTG, 'A', ENT)
check(c.until('message areas? to group 1 Local talk'), 'and add to a message group'); c.key('Y'); check(c.until('changed'), 'done'); c.close()

# 7. the user editor leaves out numbers that are only reserved
for n in ('Ann First', 'Bob Second', 'Cat Third', 'Dan Fourth', 'Eve Fifth'): subprocess.check_call([SN, 'adduser', B, n, 'secret99', '20'], stdout=subprocess.DEVNULL)
total = next(os.path.getsize(os.path.join(r, f)) for r, _, fs in os.walk(B) for f in fs if f.upper() == 'USERS.BBS') // 1016; first = total - 5
for i in (1, 2): subprocess.check_call([SN, 'reserve', B, str(first + i)])
c = Cfg('UE'); c.until(r'Record 1/%d' % total)
PGUP, PGDN = '\x1b[5~', '\x1b[6~'
c.key(*[PGDN] * first); check(c.until(r'Record %d/%d ' % (first + 1, total)) and 'Ann First' in c.text(), 'user editor: the first user')
c.key(PGDN); check(c.until(r'Record %d/' % (first + 4)) and 'Dan Fourth' in c.text(), 'Page Down goes over the reserved numbers to the next user')
c.key('X', ENT); c.key(PGUP); c.until('Save'); c.key(ENT); check(c.until(r'Record %d/' % (first + 1)) and 'Ann First' in c.text(), 'Page Up goes back over them')
c.key(PGDN); check(c.until('Record %d/' % (first + 4)) and re.search('User Name: X ', c.text()), 'the change was saved in the right record')
c.key('\x1bl'); c.until('Select User'); t = c.text()
check(re.search(r' %d .*X ' % (first + 4), t) and 'Eve Fifth' in t and 'Ann First' in t and not re.search(r' (%d|%d) \S ' % (first + 2, first + 3), t), 'the list has their own numbers, without the reserved ones')
c.key(DN, ENT); check(c.until('Record %d/' % (first + 5)) and 'Eve Fifth' in c.text(), 'picked from the list')
c.key('\x1bd'); c.pump(1); c.key(PGUP); c.until('Save Changes'); c.key(ENT); c.until('Record %d/' % (first + 4)); c.key(PGDN); check(c.until('Record %d/' % (first + 5)), 'a deleted user is still shown')
c.key('\x1ba'); check(c.until('Record %d/%d ' % (total + 1, total + 1)), 'a new user comes at the end'); c.close()
c = Cfg('UE', str(first + 4)); check(c.until('Record %d/' % (first + 4)), 'pbxcfg UE <number> opens that number'); c.close()
# 8. marks go along with their areas, whatever happens to the list; what isn't shown as marked stays
ALTF, ALTO, ALTC, ALTM, ALTS, HOME, INS = '\x1bf', '\x1bo', '\x1bc', '\x1bm', '\x1bs', '\x1b[H', '\x1b[2~'
NAMES = ['Kiwi', 'Apple', 'Plum', 'Fig', 'Lime', 'Date']
def names(): d = open(FA, 'rb').read(); return [d[i:i + 80].split(b'\0')[0].decode() for i in range(0, len(d), len(area(b'', [0] * 4)))]
def shown(c):                                            # the names in the list, top to bottom
    return [m[1] for m in re.finditer(r'(?m)^.{3,12}\d+ . (\w+) ', c.text())]
def fresh(row, count, *a):                               # a new board, the list open, count areas marked from row on
    for r, _, fs in os.walk(B):
        for f in fs:
            if f == 'FILORDER.PBX': os.remove(os.path.join(r, f))
    put(*[area(n.encode(), [0] * 4) for n in NAMES]); c = Cfg('FA'); c.until('Select file area'); c.key(HOME, *[DN] * row); c.key(*[' '] * count); return c
def without(*gone): return ['' if n in gone else n for n in NAMES]
def sure(c, what, how): check(c.until(what), how + ': asks for the right thing'); c.key('y'); c.pump(.5)
c = fresh(1, 2); check(shown(c) == NAMES, 'the test reads the list: %s' % shown(c)); c.key(DEL); sure(c, 'Delete all marked', 'Delete'); check(names() == without('Apple', 'Plum'), 'Delete takes the marked areas: %s' % names()); c.close()
c = fresh(1, 2); c.key(ALTF, 'Lime', ENT); c.until('only "Lime"'); c.key(DEL); sure(c, 'Delete current area', 'filter, Delete'); check(names() == without('Lime'), 'marks, a filter, Delete: the area under the bar only: %s' % names()); c.close()
c = fresh(0, 1); c.key(ALTF, 'Lime', ENT); c.until('only "Lime"'); c.key(ALTC); sure(c, 'Clear this area', 'filter, Clear'); check(names() == without('Lime'), 'marks, a filter, Clear: the area under the bar only: %s' % names()); c.close()
c = fresh(1, 2); c.key(ALTO, ALTO); c.until('by name'); c.key(HOME, DEL); sure(c, 'Delete current area', 'order, Delete'); check(names() == without('Apple'), 'marks, another order, Delete: the area under the bar only: %s' % names()); c.close()
c = fresh(1, 2); c.key(ALTF, 'Lime', ENT); c.until('only "Lime"'); c.key(ALTF, ' ', ENT); c.pump(.5); check('only' not in c.text() and shown(c) == NAMES, 'the whole list again'); c.key(DN, DN, DN, DEL); sure(c, 'Delete current area', 'filter off again'); check(names() == without('Fig'), 'and the marks are gone: %s' % names()); c.close()
c = fresh(1, 2); c.key(HOME, INS); c.until('Area name'); c.key('New', ESC); c.until('Save'); c.key(ENT); c.pump(.5)
check(shown(c) == ['New'] + NAMES, 'a new area above the marked ones: %s' % shown(c)); c.key(ALTG); check(c.until('Groups of the 2 marked'), 'Alt-G: still two'); c.key('Y'); c.until('for 2 file areas'); c.key('Y'); c.until('2 areas changed'); c.key(' ')
check([e for _, e in got()] == [0, 1, 1, 0, 0, 0, 0], 'Alt-G: the marked ones: %s' % got()); c.key(DEL); sure(c, 'Delete all marked', 'Delete after Insert'); check(names() == without('Apple', 'Plum') + ['New'], 'Delete: the marked ones: %s' % names()); c.close()
c = fresh(1, 4); c.key(ALTS); c.pump(.5); check(shown(c) == ['Kiwi', 'Apple', 'Fig', 'Lime', 'Plum', 'Date'], 'Alt-S sorts the marked ones: %s' % shown(c)); c.key(DEL); sure(c, 'Delete all marked', 'Delete after Sort'); check(names() == without('Apple', 'Plum', 'Fig', 'Lime'), 'the same ones are marked after it: %s' % names()); c.close()
c = fresh(0, 0); c.key(ALTC); sure(c, 'Clear this area', 'Clear'); c.key(HOME, DN, DN, ' ', ' ', HOME, DN, ALTM); c.pump(.5); check([n for n in shown(c) if n in NAMES] == ['Plum', 'Fig', 'Apple', 'Lime', 'Date'], 'a cleared area above, Alt-M: the marked ones move: %s' % shown(c)); check(names() == without('Kiwi'), 'and keep their numbers'); c.close()
c = fresh(0, 0); c.key(ALTC); sure(c, 'Clear this area', 'Clear'); c.key(HOME, DN, DN, ' ', ' ', ALTS); c.pump(.5); check([n for n in shown(c) if n in NAMES] == ['Apple', 'Fig', 'Plum', 'Lime', 'Date'], 'a cleared area above, Alt-S: the marked ones are sorted: %s' % shown(c)); c.close()
c = fresh(1, 2); c.key(ALTF, 'Lime', ENT); c.until('only "Lime"'); c.key(ALTM); check(c.until('Only in the whole list'), 'Alt-M: not in a filtered list'); c.key(' '); c.key(ALTF, ' ', ENT); c.pump(.5); c.key(DN, DN, DN, DN, ALTM); c.pump(.5); check(shown(c) == NAMES, 'and moves nothing after it without new marks: %s' % shown(c)); c.close()

# 7. PB-X Settings: every port up to 65535, and the file is written whole
PI = B + '/DATA/PBX.INI'; INO = lambda: os.stat(PI).st_ino
write(PI, '[Telnet]\r\nEnabled = Yes\r\nPort = 23\r\n'); os.chmod(PI, 0o640); was = INO(); keep = open(PI)                 # kept open: its number can't be given to the new file
def settings(*ks): c = Cfg('PB'); c.until('General settings'); c.key('G'); c.until('Telnet server'); c.key(DN, *ks); return c
def port(): return re.search(r'(?ms)^\[Telnet\].*?^Port\s*= (\S+)', read(PI))[1]
c = settings('50023', ENT, ESC); c.until('Save'); c.key(ENT); c.pump(.5); c.close(); check(port() == '50023', 'telnet port 50023 is saved as it is: ' + port())
check(INO() != was and os.stat(PI).st_mode & 0o777 == 0o640 and read(PI).splitlines()[-1] == '; (end of file)' and not os.path.exists(PI + '.new'), 'PBX.INI is a new file in place of the old one, with its rights and the end mark')
c = settings(); check(c.until(r'Port   : +50023'), 'and shown as it is'); c.key('70000', ENT, ESC); check(c.until('from 1 to 65535'), '70000 is refused'); c.key(' ', '2323', ENT, ESC); c.until('Save'); c.key(ENT); c.pump(.5); c.close()
check(port() == '2323' and read(PI).count('(end of file)') == 1, 'the next try counts: ' + port())
c = Cfg('PB'); c.until('General settings'); c.key('S'); c.until('SSH port'); c.key(DN, '99999', ENT, ESC); check(c.until('from 1 to 65535'), 'SSH port 99999 is refused'); c.key(' ', '40022', ENT, ESC); c.until('Save'); c.key(ENT); c.pump(.5); c.close()
check(re.search(r'(?m)^Port\s*= 40022', read(PI)) and port() == '2323' and read(PI).count('(end of file)') == 1, 'and 40022 is saved, one end mark'); keep.close()

# 9. Options, Yelling: what C does under a node message
def yell(ini, *ks): write(PI, ini); c = Cfg(); c.until('Configuration Utility'); c.key('\x1bOP', 'Y'); c.until('C under a node message'); c.key(*ks); return c
def nm(k): m = re.search(r'(?m)^%s\s*= (.*?)\r?$' % k, read(PI)); return m and m[1]
ON = '[Addons]\r\nLoad = WEATHER tgrelay\r\n'
c = yell('[Telnet]\r\nPort = 23\r\n'); check(c.until('node message: Nothing') and 'elegram' not in c.text(), 'C under a node message: Nothing at first, no Telegram without the add-on')
c.key(DN, DN, DN, DN, ' '); check(c.until('node message: Page'), 'Space: Page'); c.key(' '); check(c.until('node message: Nothing'), 'and Nothing again: no third choice'); c.key(' '); c.pump(.5); check(save(c) and nm('ChatKey') == 'Page', 'Page is saved: %s' % nm('ChatKey'))
c = yell(ON); check(c.until('Telegram program') and c.until('from level: +25'), 'with the add-on: its program and level too'); c.key(DN, DN, DN, DN, ' ', ' '); check(c.until('node message: Telegram'), 'and the choice Telegram')
c.key(DN, 'run.py {theme} *$', DN); c.pump(.5); check(save(c) and (nm('ChatKey'), nm('TelegramDoor'), nm('TelegramLevel')) == ('Telegram', 'run.py {theme} *$', None), 'Telegram and its program are saved: %s' % ((nm('ChatKey'), nm('TelegramDoor')),))
c = yell('[NodeMsg]\r\nChatKey = Telegram\r\n'); check(c.until('node message: Nothing'), 'the add-on is out: it says Nothing'); c.close()
# 10. the language editor: V shows a prompt as a caller sees it, and changes nothing
sync(); T = M + 'TXTFILES/'; os.makedirs(T, exist_ok=True); os.makedirs(E + 'TXTFILES', exist_ok=True); KEEP = read(M + 'MOON.TXT')
def prompt(n, text): t = read(M + 'MOON.TXT'); t, k = re.subn(r'(?m)^%03d (\S+) +\d+ +\d+ +\d+ +\d+ "[^"]*" ".*"' % n, lambda m: '%03d %s 7 15 14 0 "" "%s"' % (n, m[1], text), t); assert k == 1, n; write(M + 'MOON.TXT', t)
write(T + 'PICT.ANS', '\x1b[2J\x1b[5;10HPicture of |UN\x1b[1;31m!\x1b[20;1Hlast line\x1aSAUCE00'); write(E + 'TXTFILES/PARENT.ASC', '|DFPICT||CRFrom the parent'); write(T + 'TALL.ANS', ''.join('row %d\r\n' % i for i in range(1, 61))); write(T + 'SPIN.ANM', '120\r\n{one}\r\n{two}\r\n:wait 5\r\n')
if not re.search(r'(?m)^FallsBackTo *= "ENGLISH"', read(M + 'MOON.TXT')): write(M + 'MOON.TXT', re.sub(r'(?m)^FallsBackTo *= .*?(\r?)$', r'FallsBackTo = "ENGLISH"\1', read(M + 'MOON.TXT')))
for n, t in enumerate(('@aPICT@|[X10|[Y07Name:|IW16', 'Left %-10a|PI %5b|PI|CRnext |$R08|UH|PI', '|DFPARENT|', '|DFNOTHERE|Still here', '|DFTALL|', 'Wait |ANSPIN|', '|PXGAME one|@pOTHER@')): prompt(n, t)
sync(); a = state(B + '/LANG'); a = {k: v for k, v in a.items() if not k.endswith(('.TXT', '.PBL'))}; was = read(M + 'MOON.TXT')
for d in (B, B + '/DATA'): shutil.copy(E + 'ENGLISH.PBL', d + '/DEFLANG.PB')
c = Cfg(); c.until('Configuration Utility'); c.key(F9, 'L'); c.until('Select language to edit'); c.key(DN, ENT); check(c.until(r'\[V\] View') and c.until('Prompt #1 '), 'the language editor names the key')
c.key('v'); c.until('Picture of'); L = c.text().split('\n')
check(L[4].startswith(' ' * 9 + 'Picture of John Doe!') and L[6].startswith(' ' * 9 + 'Name:') and L[19].startswith('last line') and 'Prompt #' not in c.text() and 'SAUCE' not in c.text(), 'V: the picture and the prompt at their places, nothing else on the screen')
c.key('x'); check(c.until('Prompt #1 ') and '@aPICT@' in c.text(), 'any key goes back to the list')
def view(*ks): c.key(*ks); c.key('V'); c.pump(.3); t = c.text(); c.key(' '); c.until('Prompt #'); return t
t = view(DN); check(re.match(r'Left %a        \|    %b\| *\nnext Johnny  \| ', t), 'a value keeps its width, filled columns too: %r' % t[:60])
t = view(DN); check('From the parent' in t and 'Picture of John' in t, 'a screen of the theme it falls back to, and one inside it')
t = view(DN); check('Still here' in t and 'There is no screen NOTHERE.ANS' in t, 'a screen that is missing is told')
c.key(DN, 'v'); c.until('row 60'); check('row 37' in c.text() and 'row 36' not in c.text(), 'a long screen: its end, as the caller is left with'); c.key('\x1b[5~'); check(c.until('row 13') and 'row 60' not in c.text(), 'Page Up goes back'); c.key(ENT); c.until('Prompt #')
t = view(DN); check('{one}' in t and '{two}' not in t, 'the first frame of an animation')
t = view(DN); check('isn\'t run here: |PXGAME one|' in t and '@pOTHER@' in t, 'programs are named, not run')
c.key('\x1b[H', ENT); c.until('Edit Language String'); c.key('Typed |BN', '\x1bv'); check(c.until('Typed ') and 'String #1' not in c.text() and '|BN' not in c.text(), 'Alt-V while editing: what is typed now'); c.key(' '); c.until('String #1'); c.key('more'); check(c.until(r'Typed \|BNmore'), 'and typing goes on behind it')
c.key(ESC); c.until('Save'); c.key(ESC); c.until('Prompt #'); c.close()
b = state(B + '/LANG'); check(all(b.get(k) == v for k, v in a.items()) and '@aPICT@|[X10|[Y07Name:|IW16' in read(M + 'MOON.TXT'), 'and nothing is changed by looking')
print('%d failed' % fails); sys.exit(1 if fails else 0)
