#!/usr/bin/env python3
"""pbximport messages: run_import_msgs_test.py pbximport pbxtoss pbxmaint smoke_import smoke_news scratch
Everybody and every message in here is made up."""
import calendar, glob, hashlib, os, re, shutil, struct, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE + '/../ftn')
import pkt
PI, PT, PM, SI, SN, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/pb'; M = D + '/mystic'
os.makedirs(D); subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
os.makedirs(B + '/DATA/MAIL'); os.makedirs(M + '/data'); os.makedirs(M + '/msgs')
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)
def out(*a, cwd=None):
    r = subprocess.run(a, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=cwd); return r.returncode, r.stdout.decode('cp437').replace('\r', '')
rd = lambda p: open(p, 'rb').read()
def crc(s):
    c = 0xFFFFFFFF
    for b in s.lower().encode('cp437'):
        c ^= b
        for _ in range(8): c = c >> 1 ^ (0xEDB88320 if c & 1 else 0)
    return c

# ---- PB-X: 1 Hudson-less local, 2 echo, 3 netmail, 4 mail with strict limits, 5 dupes, 6 only here
def area(n, name, kind, typ, path, tag='', flags=0, limits=(0, 0, 0), aka=0):
    r = bytearray(500); struct.pack_into('<HH', r, 0, n, n)
    def s(o, t): r[o:o + len(t)] = t.encode()
    s(4, name); r[85], r[86], r[87] = typ, kind, 3; s(88, 'C:\\PB\\JAM\\' + path); r[169] = flags
    struct.pack_into('<4H', r, 262, aka, *limits); s(308, tag); r[386] = 1
    return bytes(r)
AREAS = [area(1, 'General Discussion', 0, 2, 'GENERAL'), area(2, 'Echo here', 2, 2, 'ECHO', 'TEST.ECHO'), area(3, 'Netmail', 1, 1, 'NETMAIL'),
         area(4, 'Email', 0, 1, 'EMAIL', limits=(14, 30, 500)), area(5, 'Duplicate Messages', 0, 0, 'DUPES'), area(6, 'Only here', 0, 2, 'ONLY')]
open(B + '/MESSAGES.PB', 'wb').write(b''.join(AREAS))
open(B + '/PBX.INI', 'a').write('[Email]\nMailArea = 4\nForwardNetmailArea = 3\n')
open(B + '/AKA.PRO', 'wb').write(struct.pack('<4h', 2, 250, 1, 0) + struct.pack('<4h', 21, 1, 157, 0))
open(B + '/FTN.INI', 'w').write('[FTN]\nSysopName = Joe Sysop\nBBSName = Hub\nNetmailArea = 3\nDupeArea = 5\n[Domains]\nDomain = fidonet 2\nDomain = fsxnet 21\n[Link 2:250/2]\nName = Up\nPacker = None\nUplink = Yes\nRoute = 2:*\n')
open(B + '/AREAS.BBS', 'w').write('Hub ! Joe\n#2 TEST.ECHO 2:250/2\n')
os.makedirs(B + '/FTN/IN')

# ---- Mystic: users, areas, messages
def user(id, handle, real, flags=0):
    r = bytearray(1536); struct.pack_into('<ii', r, 0, id, flags)
    for o, t in ((109, handle), (140, real), (977, 'shadowscope')): r[o] = len(t); r[o + 1:o + 1 + len(t)] = t.encode()
    r[8] = 2; struct.pack_into('<I', r, 9, 1000); struct.pack_into('<h', r, 1006, 25)
    return bytes(r)
USERS = [user(1, 'Head Honcho', 'Sam Sysop'), user(12, 'Mixer', 'Mia Mixed'), user(5, 'Plain Name', 'Plain Name'), user(7, 'Gone', 'Gail Gone', 4)]
def mbase(i, name, file, net=0, tag='', addr=1, flags=0x46, acs=('s10', 's20', 's255'), limits=(999999, 65535), origin='Home'):
    r = bytearray(768); struct.pack_into('<H', r, 0, i)
    def s(o, t): r[o] = len(t); r[o + 1:o + 1 + len(t)] = t.encode()
    s(2, name); s(63, file[:13]); s(138, file); s(179, 'c:\\mystic\\msgs\\'); r[260] = net; s(294, acs[0]); s(325, acs[1]); s(356, acs[2]); r[454] = addr; s(455, origin)
    struct.pack_into('<iH', r, 508, *limits); struct.pack_into('<i', r, 577, flags); s(585, tag)
    return bytes(r)
my = bytearray(5208)
for i, (a, d) in enumerate([((2, 250, 1, 0), 'fidonet'), ((21, 1, 157, 0), 'fsxnet'), ((46, 1, 120, 0), 'agoranet')]):
    struct.pack_into('<4H', my, 2373 + 8 * i, *a); my[2823 + 9 * i] = len(d); my[2824 + 9 * i:2824 + 9 * i + len(d)] = d.encode()
open(M + '/mystic.dat', 'wb').write(my)
NOW = int(time.time()); LOC = calendar.timegm(time.localtime(NOW)); DAY = 86400
def msg(frm, to, subj, text='Hello.\r', attr=0, when=LOC - 9 * DAY, mid=None, came=None, extra=(), links=(0, 0, 0), addr=None, dest=None):
    f = []
    if addr: f.append((0, addr))
    if dest: f.append((1, dest))
    if frm is not None: f.append((2, frm))
    if to is not None: f.append((3, to))
    if subj is not None: f.append((6, subj))
    if mid: f.append((4, mid))
    f += list(extra)
    return dict(sub=b''.join(struct.pack('<HHI', i, 0, len(t)) + t.encode('cp437') for i, t in f), text=text.encode('cp437'), attr=attr, when=when, came=when if came is None else came, to=to or '', links=links)
def base(file, msgs, first=1, marks=()):
    hr = bytearray(1024); dt = bytearray(); dx = bytearray(); live = 0
    for i, m in enumerate(msgs):
        if m is None: dx += b'\xff' * 8; continue
        live += not m['attr'] >> 31
        dx += struct.pack('<II', crc(m['to']), m.get('at', len(hr)))
        hr += struct.pack('<4sHHIIIIIIIIIIIIIIIII', b'JAM\0', 1, 0, len(m['sub']), 0, 0xFFFFFFFF, 0xFFFFFFFF, *m['links'], m['when'], 0, m['came'], first + i, m['attr'], 0, m.get('off', len(dt)), len(m['text']), 0xFFFFFFFF, 0) + m['sub']
        dt += m['text']
    struct.pack_into('<4sIIIII', hr, 0, b'JAM\0', NOW, 7, live, 0xFFFFFFFF, first)
    p = M + '/msgs/' + file
    for e, d in (('.jhr', hr), ('.jdt', dt), ('.jdx', dx), ('.jlr', b''.join(struct.pack('<IIII', c, u, l, h) for c, u, l, h in marks))): open(p + e, 'wb').write(d)
PRIV, READ, SENT, LOCAL, ECHO, NET, TL = 4, 8, 0x10, 1, 0x01000000, 0x02000000, 0x00800000
MB = [mbase(1, 'E-mail', 'email', flags=0x50, limits=(0, 0)), mbase(2, 'General Discussion', 'gendisc'), mbase(3, 'The echo', 'testecho', 1, 'Test.Echo', flags=0x47), mbase(4, 'Netmail', 'netmail', 3, flags=0x57),
      mbase(5, 'Dupes', 'dupes', tag='DUPES'), mbase(6, 'FSX General', 'fsx_gen', 1, 'FSX_GEN', 2, 6, limits=(9999, 9999), acs=('s25', 's30', 's255')), mbase(7, 'Agora', 'agn_gen', 1, 'AGN_GEN', 3, acs=('s255(g3|s255g1)', 's25(g1|g3)', 's255g3|s255g1')), mbase(8, 'Empty one', 'empty', acs=('s10 & (g1|g2)', '!s20', 's90|u36')),
      mbase(9, 'Agora open', 'agn_two', 1, 'AGN_TWO', 3, acs=('s25(g12|g1)', 's100(g3|g1', ''))]
open(M + '/data/mbases.dat', 'wb').write(b''.join(MB)); open(M + '/data/users.dat', 'wb').write(b''.join(USERS))
MAIL = [msg('Head Honcho', 'mixer', 'Hi Mixer', 'SECRETWORD one\r', LOCAL | PRIV | READ | TL, when=LOC - 900 * DAY), msg('Mixer', 'Head Honcho', 'Re: Hi Mixer', attr=LOCAL | TL, links=(1, 0, 0)), msg('Somebody', 'Long Gone', 'x', attr=LOCAL | PRIV | TL)]
base('email', MAIL, marks=[(crc('mixer'), 12, 2, 2)])
base('gendisc', [msg('Mixer', 'All', 'One', attr=LOCAL | TL), msg('Plain Name', 'Mixer', 'Two', 'two\r\nlines\r\n', attr=LOCAL | TL, when=calendar.timegm((2070, 1, 1, 0, 0, 0)), came=LOC - 3 * DAY), None, msg('Mixer', 'All', 'Deleted', 'DELETEDWORD\r', attr=LOCAL | TL | 1 << 31),
                 msg(None, '', None, attr=TL), msg('A' * 50, 'B' * 50, 'C' * 80, attr=TL)], marks=[(1, 1, 5, 5), (99, 99, 3, 3), (crc('mixer'), 12, 1, 77)])
OLD = LOC - 5 * DAY; BODY = 'Old mail.\r--- t\r * Origin: x (2:250/9)\r'
E3 = [msg('Al', 'All', 'E%d' % i, BODY, ECHO, OLD, '2:250/9 %08x' % i, addr='2:250/9', extra=((2001, '250/1 2'), (2002, '250/2'), (2000, 'CHRS: CP437 2'))) for i in range(3)] + [msg('Al', 'All', 'NoId', BODY, ECHO, OLD, addr='2:250/9'), msg('Head Honcho', 'All', 'Mine', 'Mine\r', ECHO | LOCAL, OLD, '2:250/1 aaaa')]
base('testecho', E3, first=70000, marks=[(5, 5, 70002, 70002)])
base('netmail', [msg('Al', 'Mixer', 'For Mia', attr=NET | PRIV, addr='2:250/9', dest='2:250/1', mid='2:250/9 bbbb'), msg('Sam Sysop', 'Mixer', 'For another Mixer', attr=NET | LOCAL | PRIV, addr='2:250/1', dest='2:250/9')])
base('dupes', [msg('Al', 'All', 'dup', attr=TL)])
base('fsx_gen', [dict(msg('Al', 'All', 'far off', attr=ECHO), off=999999), msg('Al', 'All', 'fine', attr=ECHO | PRIV)], first=0, marks=[(1, 1, 1, 1)])
base('agn_gen', [msg('Al', 'All', 'agora', attr=ECHO)]); 
src = {f: rd(f) for f in glob.glob(M + '/**/*', recursive=True) if os.path.isfile(f)}

imp = lambda *a: out(PI, '-D' + B, 'messages', M, *a)
where = lambda n: next((p for p in (B + '/DATA/' + n, B + '/' + n) if os.path.exists(p)), B + '/DATA/' + n)
def dump(a):
    t = out(SN, 'dump', B, str(a))[1]; r = {}
    for x in re.finditer(r'#(\d+) attr=(\w+) from=\[(.*?)\] to=\[(.*?)\] subj=\[(.*?)\] prev=(\d+) date=(\S+)\n(.*?)\n----\n', t, re.S): r[int(x[1])] = (int(x[2], 16), x[3], x[4], x[5], int(x[6]), x[7], x[8])
    return r
def marks(f): d = rd(B + '/JAM/' + f + '.JLR'); return {struct.unpack_from('<I', d, i)[0]: struct.unpack_from('<II', d, i + 8) for i in range(0, len(d), 16)}
def files():
    return {f: rd(f) for f in glob.glob(B + '/**/*', recursive=True) if os.path.isfile(f) and '/LOGS/' not in f}

same = lambda was: not [print('changed:', f) for f in sorted(set(was) | set(files())) if was.get(f) != files().get(f)]

# ---- the users come first
rc, t = imp(); check(rc == 3 and 'users first' in t, 'without users: ' + t)
rc, t = out(PI, '-D' + B, 'users', M, '--replace'); check(rc == 0, 'users ' + t)
# messages in PB-X, and what goes by their numbers
out(SN, 'post', B, '1', 'Tester', 'A test', 'TESTWORD'); out(SN, 'post', B, '6', 'Tester', 'Stays', 'stays')
for p, x in (('NEWS/PBXNEWS.PTR', '1 some.group 0 0\n6 other.group 3 4\n'), ('NEWS/A1.IDS', '1\tI\t<x@y>\n'), ('QWKNET/PBXQWK.PTR', 'HUB1:1 0 0\nHUB1:6 5 5\n'), ('MAIL/FORWARD.PTR', '4 0\n9 1\n'), ('MAIL/OUT_1.EML', 'old')):
    os.makedirs(os.path.dirname(B + '/DATA/' + p), exist_ok=True); open(B + '/DATA/' + p, 'w').write(x)
os.makedirs(B + '/MAILATT/4_1'); os.makedirs(B + '/MAILATT/44_1')
was = files()
rc, t = imp(); check(rc == 3 and '--replace' in t and same(was), 'not empty: ' + t)
rc, t = imp('--replace', '--make-areas', '-n'); check(rc == 0 and 'nothing changed' in t and same(was), 'dry run: ' + t)
rc, t = imp('--replace'); check(rc == 0 and t.count('!NOT brought over') == 4 and 'only in PB-X, not touched: 6' in t, 'without new areas: ' + t)
check(len(glob.glob(B + '/DATA/MSGBAK/*')) == 1 and b'TESTWORD' in rd(glob.glob(B + '/DATA/MSGBAK/*/1.JDT')[0]), 'backup')
check('TESTWORD' not in str(dump(1)) and 'stays' in str(dump(6)), 'areas not in Mystic stay')
rp = lambda p: open(B + '/DATA/' + p).read()
check(rp('NEWS/PBXNEWS.PTR') == '6 other.group 3 4\n' and rp('QWKNET/PBXQWK.PTR') == 'HUB1:6 5 5\n' and rp('MAIL/FORWARD.PTR') == '9 1\n' and not os.path.exists(B + '/DATA/NEWS/A1.IDS') and not os.path.exists(B + '/DATA/MAIL/OUT_1.EML')
      and os.listdir(B + '/MAILATT') == ['44_1'], 'pointers of the gateways, waiting mail, attachments')
rc, t = imp('--replace', '--make-areas'); check(rc == 0 and 'new areas: 4' in t and 'NOT brought' not in t, 'import: ' + t)
for w in ('SECRETWORD', 'Mixer', 'Mia', 'Honcho', 'Hi '): check(w not in t, 'nothing out of a message on the screen: ' + w)
check(all(rd(f) == b for f, b in src.items()) and len(glob.glob(M + '/**/*', recursive=True)) == len(src) + 2, "Mystic's files are as they were")
check(not glob.glob(B + '/JAM/*.N*') and not glob.glob(B + '/**/*.new', recursive=True), 'nothing left behind')

P_, L_, S_, R_ = 1, 0x40, 0x200, 2
d = dump(4); check(sorted(d) == [1, 2, 3] and all(m[0] & P_ and m[0] & S_ for m in d.values()), 'mail is private and sent %r' % d)
check(d[1][1:4] == ('Sam Sysop', 'Mia Mixed', 'Hi Mixer') and d[2][1:3] == ('Mia Mixed', 'Sam Sysop') and d[2][4] == 1 and d[1][0] & R_ and not d[2][0] & R_ and d[3][2] == 'Long Gone' and 'SECRETWORD' in d[1][6], 'mail by the real name, reply link, read mark %r' % d)
d = dump(1); check(sorted(d) == [1, 2, 5, 6], 'deleted ones stay away, numbers stay %r' % d)
check(d[1][1] == 'Mixer' and d[2][5] == time.strftime('%m-%d-%Y', time.gmtime(LOC - 3 * DAY)) and d[6][1:4] == ('A' * 35, 'B' * 35, 'C' * 65), 'handles stay in public areas, future dates, long names %r' % d)
check(b'DELETEDWORD' not in rd(B + '/JAM/GENERAL.JDT') and b'two\r\nlines\r\n' in rd(B + '/JAM/GENERAL.JDT'), 'text byte for byte')
check(marks('GENERAL') == {crc('Sam Sysop'): (5, 5), crc('Mia Mixed'): (6, 6)} and marks('ECHO') == {crc('Plain Name'): (70002, 70002)} and marks('EMAIL') == {crc('Mia Mixed'): (2, 2)}, 'last-read marks %r' % marks('GENERAL'))
d = dump(2); check(sorted(d) == list(range(70000, 70005)) and all(m[0] & S_ for m in d.values()) and d[70004][0] & L_, 'echo %r' % d)
d = dump(3); check(d[1][2] == 'Mia Mixed' and d[2][2] == 'Mixer', "netmail to a caller by the real name, somebody else's Mixer stays %r" % d)
A = rd(where('MESSAGES.PB')); rec = [A[i:i + 500] for i in range(0, len(A), 500)]
f = lambda r, o, n: r[o:o + n].split(b'\0')[0].decode(); h = lambda r, o: struct.unpack_from('<H', r, o)[0]
check(len(rec) == 10 and [f(r, 4, 81) for r in rec[6:]] == ['FSX General', 'Agora', 'Empty one', 'Agora open'], 'new areas')
lev = [(h(r, 170), h(r, 180), h(r, 190)) for r in rec[7:]]; check(lev == [(255, 25, 255), (10, 255, 90), (25, 255, 255)], 'levels from access strings %r' % lev)
x = rec[6]; check(f(x, 308, 61) == 'FSX_GEN' and (h(x, 170), h(x, 180), x[86], x[169], h(x, 262), h(x, 266), h(x, 268)) == (25, 30, 2, 3, 1, 9999, 9999) and f(x, 88, 81).endswith('FSX_GEN') and f(x, 200, 62) == 'Home', 'a new echo area %r' % x)
x = rec[7]; check(all('access "%s"' % s in t for s in ('!s20', 's90|u36', 's100(g3|g1')) and t.count(': access "') == 3 and '46:1/120' in t and h(x, 262) == 0, 'access strings that are more than a level, an address PB-X lacks')
check((h(rec[3], 264), h(rec[3], 266), h(rec[3], 268)) == (0, 0, 0), 'the mail area cleans nothing away')
g = rd(where('MGROUPS.PB')); check([g[i:i + 80].split(b'\0')[0] for i in range(0, len(g), 100)] == [b'fsxnet', b'agoranet', b'Local Bases'] and [r[383 - 1] for r in rec[6:]] == [1, 2, 3, 2] and [h(g, i + 80) for i in range(0, len(g), 100)] == [25, 25, 10], 'groups %r' % [r[380:390] for r in rec[6:]])
d = dump(7); check(sorted(d) == [2] and not d[2][0] & P_ and 'DAMAGED' in t and rd(B + '/FSX_GEN.JLR')[12:] == struct.pack('<I', 2), 'a damaged one, base that starts at 0 %r' % d)
rc, m = out(PM, '-D' + B, 'messages', '-n'); check('; 0 messages to remove' in m, 'pbxmaint keeps all: ' + m)

# ---- nothing goes out, old mail that comes in again is known, a new message goes out once
def outbound(): return sum(len(re.findall(b'E?AREA:', rd(f))) + 0 for f in glob.glob(B + '/FTN/OUT/**/*.pkt', recursive=True))
rc, t = out(PT, 'scan', 'all', cwd=B); check('0 echomail, 0 netmail' in t, 'scan: ' + t)
rc, t = out(PT, 'scan', cwd=B); check('0 echomail, 0 netmail' in t and not glob.glob(B + '/FTN/OUT/**/*.pkt', recursive=True), 'scan: ' + t)
def packed(subj, mid, tag='TEST.ECHO'):
    b = 'AREA:%s\r' % tag + ('\x01MSGID: %s\r' % mid if mid else '') + BODY + 'SEEN-BY: 250/2 9\r\x01PATH: 250/9 2\r'
    return struct.pack('<HHHHHHH', 2, 2, 1, 250, 250, 0, 0) + time.strftime('%d %b %y  %H:%M:%S', time.gmtime(OLD)).encode() + b'\0All\0Al\0' + subj.encode() + b'\0' + b.encode() + b'\0'
def toss(n, *m): open(B + '/FTN/IN/%08d.pkt' % n, 'wb').write(pkt.header((2, 250, 2, 0), (2, 250, 1, 0), '') + b''.join(m) + b'\0\0'); return out(PT, 'toss', cwd=B)[1]
t = toss(1, *[packed('E%d' % i, '2:250/9 %08x' % i) for i in range(3)], packed('NoId', '')); check('4 dupe(s)' in t and len(dump(2)) == 5, 'old mail again: ' + t)
os.remove(B + '/FTN/DUPES.DAT'); t = toss(2, packed('E1', '2:250/9 00000001')); check('1 dupe(s)' in t, 'the area knows it too: ' + t)
t = toss(3, packed('Fresh', '2:250/9 ffff0001')); check('1 echomail' in t and 70005 in dump(2), 'a new one comes in: ' + t)
out(SN, 'post', B, '2', 'Sam Sysop', 'Brand new', 'new'); rc, t = out(PT, 'scan', 'all', cwd=B); check('1 echomail, 0 netmail' in t, 'exactly one goes out: ' + t)

# ---- again on moving day, with more in it
E3.append(msg('Al', 'All', 'E9', BODY, ECHO, OLD, '2:250/9 00000009')); base('testecho', E3, first=70000)
rc, t = imp('--make-areas'); check(rc == 3, 'again: asks for --replace')
rc, t = imp('--make-areas', '--replace'); d = dump(2); check(rc == 0 and 'new area' not in t and sorted(d) == list(range(70000, 70006)) and d[70005][3] == 'E9' and len(rd(where('MESSAGES.PB'))) == 5000, 'again: ' + t)

# ---- what isn't right stops it, and nothing changes
was = files()
p = M + '/msgs/testecho.jhr'; o = rd(p); open(p, 'wb').write(b'XXXX' + o[4:]); rc, t = imp('--replace'); check(rc == 1 and 'nothing is changed' in t and same(was), 'a broken header ' + t); open(p, 'wb').write(o)
os.rename(M + '/msgs/testecho.jdt', M + '/x'); rc, t = imp('--replace'); check(rc == 1 and same(was), 'a missing file ' + t); os.rename(M + '/x', M + '/msgs/testecho.jdt')
open(B + '/MESSAGES.PB' if os.path.exists(B + '/MESSAGES.PB') else where('MESSAGES.PB'), 'ab').write(area(11, 'Twice', 2, 2, 'TWICE', 'test.echo')); was = files()
rc, t = imp('--replace'); check(rc == 1 and 'two PB-X areas' in t and same(was), 'two areas with one tag ' + t)
rc, t = imp('--replace', '--area', 'test.echo=Twice'); check(rc == 0 and len(dump(11)) == 6, '--area ' + t)
# the last area can't be written (a folder is in the way): all is as it was
os.remove(where('MESSAGES.PB')); open(B + '/DATA/MESSAGES.PB', 'wb').write(b''.join(rec)); shutil.rmtree(B + '/DATA/MSGBAK')
open(M + '/data/mbases.dat', 'ab').write(mbase(9, 'Last', 'last')); os.makedirs(B + '/LAST.NDX/x')
was = files(); rc, t = imp('--replace', '--make-areas'); check(rc == 1 and same(was) and not glob.glob(B + '/DATA/MSGBAK/*'), 'no half import ' + t)
print('import_msgs: %d failures' % fails); sys.exit(fails != 0)
