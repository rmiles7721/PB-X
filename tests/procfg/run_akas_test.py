#!/usr/bin/env python3
"""Leaving a network: an address deleted in pbxcfg changes no other network's address, and nothing goes out twice.
run_akas_test.py pbxcfg pbxtoss smoke_news scratch"""
import codecs, fcntl, glob, os, pty, re, select, shutil, struct, subprocess, sys, termios, time
CFG, TOSS, SN, D = [os.path.abspath(a) for a in sys.argv[1:5]]
PKT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'ftn', 'pkt.py')
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def data(p): return open(B + '/' + p, 'rb').read()
AKA, NONE, LOCAL, NET, ECHO = 262, 0xFFFF, 0, 1, 2                # AKA: where a 500-byte area record has it
REC = data('MESSAGES.PB')[:500]
def area(n, kind, aka, tag):
    r = bytearray(REC); struct.pack_into('<H', r, 0, n)
    r[4:85] = ('Area ' + tag).encode().ljust(81, b'\0'); r[86] = kind
    r[88:169] = (r'C:\PB\JAM' + '\\' + tag).encode().ljust(81, b'\0')
    struct.pack_into('<H', r, AKA, aka); r[308:369] = tag.encode().ljust(61, b'\0')
    return bytes(r)
def akas(): d = data('AKA.PRO'); return ['%d:%d/%d.%d' % struct.unpack_from('<4H', d, i) for i in range(0, len(d), 8)]
def used(): d = data('MESSAGES.PB'); return [struct.unpack_from('<H', d, i + AKA)[0] for i in range(0, len(d), 500)]
FIDO, SST, CHEF = '1:3634/24.0', '7777:1/1.0', '369:1/4.0'
def board(numbers=(0, 0, 1, 2, 1, 9)):
    open(B + '/AKA.PRO', 'wb').write(struct.pack('<12H', 1, 3634, 24, 0, 7777, 1, 1, 0, 369, 1, 4, 0))
    kinds = [(LOCAL, 'LOC'), (ECHO, 'FIDO.T'), (ECHO, 'SST.T'), (ECHO, 'CHEF.T'), (NET, 'MAIL'), (ECHO, 'STALE')]
    open(B + '/MESSAGES.PB', 'wb').write(b''.join(area(i + 1, k, a, t) for i, ((k, t), a) in enumerate(zip(kinds, numbers))))
board()
assert data('MESSAGES.PB')[308:311] == b'LOC'
open(B + '/FTN.INI', 'w').write('''[FTN]
SysopName = Joe Sysop
BBSName = Test BBS
NetmailArea = 5
Packer = None
[Domains]
Domain = fidonet 1
Domain = sstest 7777
Domain = chefnet 369
[Link 1:3634/12]
[Link 7777:1/2]
[Link 369:1/1]
''')
open(B + '/AREAS.BBS', 'w').write('Test BBS ! Joe Sysop\r\n#2 FIDO.T 1:3634/12\r\n#3 SST.T 7777:1/2\r\n#4 CHEF.T 369:1/1\r\n')
def run(*a): return subprocess.run(a, cwd=B, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace').stdout
def post(n, subj): return run(SN, 'post', B, str(n), 'Joe Sysop', subj, 'Text of ' + subj)
def out():                                               # what lies ready for the links, and take it away
    t = ''
    for f in sorted(glob.glob(B + '/FTN/OUT/**/*.?ut', recursive=True) + glob.glob(B + '/FTN/OUT/**/*.pkt', recursive=True)): t += run(sys.executable, PKT, 'read', f); os.remove(f)
    return t

class Cfg:                                               # pbxcfg in a pseudo terminal with just enough of a screen
    def __init__(s, *args):
        s.pid, s.fd = pty.fork()
        if s.pid == 0:
            os.chdir(B); os.environ.update(TERM='xterm', PROBOARD='C:\\PB\\', PBX_DRIVE_C=D); os.execv(CFG, [CFG, *args])
        fcntl.ioctl(s.fd, termios.TIOCSWINSZ, struct.pack('HHHH', 25, 80, 0, 0))
        s.g = {}; s.x = s.y = 0; s.rest = ''; s.dec = codecs.getincrementaldecoder('utf-8')('replace')
    def pump(s, quiet=.15, most=10):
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
    def until(s, what, secs=8):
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
            time.sleep(.2)
        os.kill(s.pid, 9); os.waitpid(s.pid, 0); return False
ESC, ENT, DN, DEL, INS, HOME = '\x1b', '\r', '\x1b[B', '\x1b[3~', '\x1b[2~', '\x1b[H'
def screen():
    c = Cfg('IN'); c.until('MQTT'); c.key('A'); c.until('Delete Aka'); c.key(HOME); return c
def save(c): c.key(ESC); c.until('Save Changes'); c.key(ENT); c.pump(.5)

# before: every network has had its mail
for n, s in ((2, 'Old fido'), (3, 'Old sstest'), (4, 'Old chef')): post(n, s)
run(TOSS, 'scan'); t = out()
check(all(re.search(o + r'.* -> .*subj=\[' + s, t) for o, s in (('3634/24', 'Old fido'), ('1/1', 'Old sstest'), ('1/4', 'Old chef'))), 'before: each from its own address')

# the address in the middle goes
c = screen(); c.key(DN, DEL)
check(c.until('1 echo area uses 7777:1/1') and 'Area SST.T' in c.text() and '7777:1/2' in c.text() and '369' not in re.sub(r'(?m)^.*369:1/4\.0.*$', '', c.text()), 'Delete says which areas and links go by it')
c.key(' '); check(c.until('Delete address 7777:1/1'), 'and asks'); c.key('n'); c.pump(.3); c.key(ESC); c.pump(.3)
check(akas() == [FIDO, SST, CHEF] and used() == [0, 0, 1, 2, 1, 9] and 'Save Changes' not in c.text(), 'No: nothing is changed'); c.close()
c = screen(); c.key(DN, DEL); c.until('1 echo area'); c.key(' '); c.key('y'); c.key(ESC); c.until('Save Changes'); c.key(DN, ENT); c.pump(.3)
check(akas() == [FIDO, SST, CHEF] and used() == [0, 0, 1, 2, 1, 9], 'Cancel Changes: nothing is changed'); c.close()
was = data('MESSAGES.PB')
c = screen(); c.key(DN, DEL); c.until('1 echo area'); c.key(' '); c.key('y'); save(c)
check(akas() == [FIDO, CHEF], 'the address is gone: %s' % akas())
check(used() == [0, 0, NONE, 1, 0, NONE], 'ChefNet kept its own, the area of the old one has none, netmail the main one: %s' % used())
check(data('MESSAGES.BAK') == was, 'the old areas are in MESSAGES.BAK')
now = data('MESSAGES.PB'); check(all(now[i] == was[i] for i in range(len(was)) if i % 500 not in (AKA, AKA + 1)), 'nothing else in the areas changed'); c.close()

run(TOSS, 'scan', '-all'); check('subj=' not in out(), 'no old message goes out again')
for n, s in ((2, 'New fido'), (3, 'New sstest'), (4, 'New chef')): post(n, s)
r = run(TOSS, 'scan'); t = out(); print(r)
check('2 echomail' in r and re.search(r'1/4 -> .*subj=\[New chef', t) and '(369:1/4)' in t and '3634/24 -> ' in t and '(1:3634/24)' in t, 'new messages: each from its own address')
check('New sstest' not in t and 'SST.T: 1 message(s) not sent: area 3 has no network address' in r, 'the area without one sends nothing, and it is said')
r = run(TOSS, 'config'); check('area 3 (SST.T) has no network address' in r and 'CHEF.T' not in r, 'pbxtoss config names it')
c = Cfg('MA'); c.until('Select Message Area'); c.key(HOME, DN, DN, ENT); check(c.until(r'Use AKA: \(none: not sent\)'), 'and pbxcfg shows it'); c.close()

# a new address isn't taken by areas that had none; an empty one isn't kept
c = screen(); c.key(INS); c.until('Zone'); c.key(ESC); c.pump(.3); c.key(ESC); c.pump(.3)
check('Save Changes' not in c.text() and akas() == [FIDO, CHEF], 'Insert and Esc leaves no empty address'); c.close()
c = screen(); c.key(INS); c.until('Zone'); c.key('555', ENT, '1', ENT, '7', ENT, '0', ENT, ESC); c.pump(.3); c.key(ESC); c.until('Save Changes'); c.key(ENT); c.pump(.5)
check(akas() == [FIDO, CHEF, '555:1/7.0'] and used() == [0, 0, NONE, 1, 0, NONE], 'a new address changes no area: %s %s' % (akas(), used())); c.close()

# waiting for pbxtoss; then the first address goes
open(B + '/FTN/PBXTOSS.bsy', 'w').close()
c = screen(); c.key(DEL); check(c.until('Area FIDO.T'), 'the first one is asked about too'); c.key(' ', 'y'); c.key(ESC); c.until('Save Changes'); c.key(ENT)
check(c.until('pbxtoss is working') and akas()[0] == FIDO, 'not while pbxtoss runs'); os.remove(B + '/FTN/PBXTOSS.bsy'); c.key(' ', 'n'); c.pump(.5)
check(akas() == [CHEF, '555:1/7.0'] and used() == [0, NONE, NONE, 0, 0, NONE], 'then it is done: %s %s' % (akas(), used())); c.close()
for n, s in ((2, 'Last fido'), (4, 'Last chef')): post(n, s)
run(TOSS, 'scan', '-all'); t = out(); check(t.count('subj=') == 1 and re.search(r'1/4 -> .*subj=\[Last chef', t), 'only ChefNet still sends, from its own address, nothing twice')

# the area gets an address: what waited goes once, with a right origin line
d = bytearray(data('MESSAGES.PB')); struct.pack_into('<H', d, 2 * 500 + AKA, 1); open(B + '/MESSAGES.PB', 'wb').write(d)
run(TOSS, 'scan', '-all'); t = out(); check(t.count('subj=[New sstest]') == 1 and t.count('subj=') == 1 and '(555:1/7)' in t and '0:0/0' not in t and t.count('Origin:') == 1, 'what waited goes once, from the address picked: ' + t)

# a setting that must be a number: [Bluesky] ApproveLevel, where 0 would let everybody approve
def level(): return [l.split('=')[1].strip() for l in open(next(p for p in (B + '/DATA/PBX.INI', B + '/PBX.INI') if os.path.exists(p))) if l.startswith('ApproveLevel')]
os.makedirs(B + '/DATA', exist_ok=True); open(B + '/PBX.INI', 'w').write('[Bluesky]\nApproveLevel = \n')
c = Cfg('PB'); c.until('Networks'); c.key('B'); c.until('Bluesky'); c.key('K'); check(c.until('Level that approves'), 'the Bluesky settings'); c.key(ESC)
check(c.until('A level from 1 up, please; the default is 255'), 'a blank level that is there already is refused'); c.key(' ')
for bad in ('abc', '0'): c.key(bad, ENT, ESC); check(c.until('A level from 1 up'), 'refused: ' + bad); c.key(' ')
c.key('200', ENT, ESC); c.until('Save Changes'); c.key(ENT); c.pump(.5); c.key(ESC); c.pump(.5); c.close(); check(level() == ['200'], 'a number is kept: %s' % level())
# a text that is longer than its field was made for stays whole, also when it is edited
long = ';'.join('*area %03d*' % i for i in range(40)); f = next(p for p in (B + '/DATA/PBX.INI', B + '/PBX.INI') if os.path.exists(p)); open(f, 'w').write('[Bluesky]\nApproveLevel = 200\nSkipAreas = %s\n' % long)
kept = lambda: [l.split('=', 1)[1].strip() for l in open(f) if l.startswith('SkipAreas')]
for keys, want in ((('200', DN, 'y'), long), ((DN, DN, DN, '\x1b[F', 'Z'), long + 'Z')):
    c = Cfg('PB'); c.until('Networks'); c.key('B'); c.until('Bluesky'); c.key('K'); c.until('Level that approves'); c.key(DN, DN, DN, DN); c.key(*keys); c.key(ENT, ESC); c.until('Save Changes'); c.key(ENT); c.pump(.5); c.key(ESC); c.pump(.5); c.close()
    check(kept() == [want], '%d characters: %s' % (len(want), kept()))
# the entry for the Synchronet BBS List
c = Cfg('PB'); c.until('Networks'); c.key('B'); c.until('Synchronet BBS List'); c.key('L'); check(c.until('Description, line 5'), 'the Synchronet BBS List settings')
c.key(' ', DN, DN, 'Test BBS', DN, 'Sys', DN, '1991', ESC); c.until('Save'); c.key(ENT); c.pump(1); c.close()
t = ''.join(open(os.path.join(r, 'PBX.INI')).read() for r, _, f in os.walk(B) if 'PBX.INI' in f).split('[BBSList]')[-1]
check(all(re.search(r'(?m)^%s\s*= %s\r?$' % x, t) for x in (('Enabled', 'Yes'), ('Name', 'Test BBS'), ('Sysop', 'Sys'), ('Year', '1991'))), 'they are saved ' + t[:200])
# the Facebook Page: the last entry, and a token that is there stays
open(next(p for p in (B + '/DATA/PBX.INI', B + '/PBX.INI') if os.path.exists(p)), 'w').write('[Facebook]\nToken = SECRETTOKEN\nSay = Fri 18:00 Hi\n')
c = Cfg('PB'); c.until('Networks'); c.key('B'); check(c.until('Facebook: the Page'), 'the entry for Facebook'); c.key('A'); check(c.until('Show me private messages'), 'the Facebook settings'); c.key(' ', DN, '7712345', ESC); c.until('Save'); c.key(ENT); c.pump(.5); c.key(ESC); c.pump(1); c.close()
t = ''.join(open(os.path.join(r, 'PBX.INI')).read() for r, _, f in os.walk(B) if 'PBX.INI' in f); check(re.search(r'(?m)^Enabled\s*= Yes', t) and re.search(r'(?m)^AppID\s*= 7712345', t) and 'Token = SECRETTOKEN' in t and 'Say = Fri 18:00 Hi' in t, 'they are saved ' + t[:300])
# the access flags of a verified address and of social media: one letter each, never the same
open(next(p for p in (B + '/DATA/PBX.INI', B + '/PBX.INI') if os.path.exists(p)), 'w').write('[Login]\nLockAfter = 5\n')
c = Cfg('PB'); c.until('Login, matrix'); c.key('F'); c.until('Two-factor'); c.key('V'); check(c.until('Ask about social media'), 'the flags'); c.key('S', ENT, ESC); check(c.until('need different letters'), 'two equal letters'); c.key(' ')
c.key('W', ENT, ESC); c.until('Save Changes'); c.key(ENT); c.pump(.5); c.key(ESC); c.pump(.5); c.close(); t = open(next(p for p in (B + '/DATA/PBX.INI', B + '/PBX.INI') if os.path.exists(p))).read(); check(re.search(r'VerifiedFlag *= *W', t) and 'SocialFlag' not in t, 'another letter is kept: ' + t)
print('%d failed' % fails); sys.exit(1 if fails else 0)
