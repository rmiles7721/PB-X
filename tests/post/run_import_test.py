#!/usr/bin/env python3
"""pbximport users: run_import_test.py pbximport smoke_import smoke_news scratch
Everybody in here is made up."""
import calendar, datetime, hashlib, os, shutil, struct, subprocess, sys
PI, SI, SN, D = [os.path.abspath(a) for a in sys.argv[1:5]]
shutil.rmtree(D, ignore_errors=True); os.makedirs(D); B = D + '/pb'; M = D + '/mystic'
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(M + '/data/2fa'); os.makedirs(M + '/emailgw')
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)
def out(*a):
    r = subprocess.run(a, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return r.returncode, r.stdout.decode('cp437').replace('\r', '')
imp = lambda *a: out(PI, '-D' + B, 'users', M, *a)
rd = lambda p: open(p, 'rb').read()
jd = lambda y, m, d: datetime.date(y, m, d).toordinal() + 1721425
ts = lambda *a: calendar.timegm(a + (0,) * (6 - len(a)))

def user(id, handle, real, pw, **k):
    r = bytearray(1536)
    def s(o, n, t): b = t.encode('cp437'); assert len(b) <= n; r[o] = len(b); r[o + 1:o + 1 + len(b)] = b
    def n(o, f, v): struct.pack_into('<' + f, r, o, v)
    n(0, 'i', id); n(4, 'i', k.get('flags', 0)); s(109, 30, handle); s(140, 30, real)
    kind = k.get('kind', 2); r[8] = kind
    if kind == 2:
        salt = hashlib.sha256(handle.encode()).digest(); it = k.get('it', 1000)
        n(9, 'I', it); r[13:45] = salt
        r[45:109] = hashlib.pbkdf2_hmac('sha512', hashlib.sha512(pw.encode('cp437')[:25]).digest(), salt, it, 64)
    else: b = pw.encode()[:25]; r[9:9 + len(b)] = b
    s(171, 30, k.get('street', '')); s(202, 25, k.get('city', 'Sampleton')); s(228, 9, k.get('zip', '')); s(238, 15, k.get('phone', ''))
    n(270, 'i', k.get('birth', jd(1980, 2, 29))); r[274] = ord(k.get('sex', 'U')); s(275, 60, k.get('mail', '')); s(977, 20, k.get('theme', 'shadowscope'))
    n(998, 'I', k.get('af1', 0)); n(1006, 'h', k.get('sec', 25)); n(1013, 'i', jd(2026, 11, 1)); r[1044] = k.get('dates', 1); r[1045] = k.get('tag', 0)
    s(1174, 60, k.get('land', 'Unknown')); n(1235, 'i', k.get('first', ts(2025, 5, 6, 7, 8))); n(1239, 'i', k.get('last', ts(2026, 12, 1, 23, 45)))
    n(1243, 'i', k.get('calls', 1)); n(1249, 'H', k.get('dl', 0)); n(1253, 'i', k.get('dlk', 0)); n(1261, 'i', k.get('ul', 0)); n(1265, 'i', k.get('ulk', 0)); n(1269, 'i', k.get('posts', 0))
    r[1388] = 1; r[1389] = 1; r[1396] = k.get('hot', 1); r[1397] = 1; r[1398] = 0; r[1399] = 1; r[1400] = 1
    if 'sig' in k: r[1390] = 1; n(1391, 'i', k['sig'][0]); r[1395] = k['sig'][1]
    n(1408, 'i', k.get('val', 0))
    return bytes(r)
pstr = lambda t: bytes([len(t)]) + t.encode()
sig = b'junk' + pstr('-- Sam') + pstr('|14second line')
LONG = 'Abcdefghijklmnopqrstuvwxyz1234'
U = [user(1, 'Head Honcho', 'Sam Sysop', 'OLDCLEAR', kind=0, sec=255, flags=0xAA, calls=1623, dl=123, dlk=51995, ul=3, ulk=253, posts=1835, mail='sam@example.com', val=ts(2026, 1, 1), sig=(4, 2),
          theme='psychodelicioux', sex='M', street='1 Test Street', zip='00000', phone='555-0100', land='Canada'),
     user(12, 'Mixer', 'Mia Mixed', 'MiXedCase9', mail='mia@example.org', val=ts(2026, 2, 2), dates=2, theme='nosuchtheme', af1=2, tag=3),
     user(5, 'Long One', 'Lou Longpass', LONG, it=3000, sec=100, dates=3, hot=0),
     user(7, 'Gone', 'Gail Gone', 'whatever1', flags=4),
     user(14, 'Shut Out', 'Lee Locked', 'lockedpw1', flags=1),
     user(15, 'Jörg', 'Jörg Ümlaut', 'pässwort7', mail='j@example.net', birth=jd(2033, 1, 1)),
     user(9, 'Two Step!', 'Tia Twostep', 'case Sens1', kind=1)]
def write(us): open(M + '/data/users.dat', 'wb').write(b''.join(us))
write(U); open(M + '/data/autosig.dat', 'wb').write(sig)
KEY = 'JBSWY3DPEHPK3PXP'
open(M + '/data/2fa/two_step.key', 'w').write(KEY + '\n')
open(M + '/emailgw/forward.json', 'w').write('{\n "last": {},\n "users": {\n  "mixer": true,\n  "long one": false\n },\n "tokens": {"x": {"user": "Mixer", "kind": "L"}}\n}')
src = {f: rd(f) for f in (M + '/data/users.dat', M + '/data/autosig.dat', M + '/emailgw/forward.json')}
find = lambda f: next((p for p in (B + '/DATA/' + f, B + '/' + f) if os.path.exists(p)), B + '/DATA/' + f)
UD = os.path.dirname(find('USERS.BBS'))
dump = lambda: [l.split('|') for l in out(SI, 'dump', UD)[1].splitlines()]
login = lambda n, p, c='check': out(SI, c, UD, n, p)[1].strip()

check(out(SI, 'vector')[0] == 0, 'a password from Mystic itself')
for n in ('Tess Tester', 'Tom Tester', 'Ted Tester'): check(out(SI, 'new', UD, n)[0] == 0, 'setup')
was = rd(UD + '/USERS.BBS')

# ---- PB-X has users of its own: not without --replace
rc, t = imp(); check(rc == 3 and '--replace' in t and rd(UD + '/USERS.BBS') == was, 'refuses: ' + t)
rc, t = imp('--replace', '-n'); check(rc == 0 and 'nothing changed' in t and rd(UD + '/USERS.BBS') == was, 'dry run ' + t)
X = B + '/DATA/USERX'
os.makedirs(X, exist_ok=True); open(X + '/12.INI', 'w').write('Theme1 = left by a tester\nTwoFactorKey = AAAA\n'); open(X + '/3.SIG', 'w').write('old')
rc, t = imp('--replace'); check(rc == 0, 'import ' + t)
for secret in (KEY, 'example', 'Street', '1980', 'OLDCLEAR', '555'): check(secret not in t, 'no personal data on the screen: ' + secret)
check(all(rd(f) == b for f, b in src.items()), "Mystic's files are as they were")
d = dump()
check(len(d) == 15 and [int(r[0]) for r in d if r[1]] == [1, 5, 9, 12, 14, 15], 'the numbers %r' % [r[:3] for r in d])
r = {int(x[0]): x for x in d}
check(r[1][1:9] == ['Sam Sysop', 'Head Honcho', '255', 'Sampleton', '1 Test Street', '00000', 'Canada', '555-0100'], 'who %r' % r[1])
check(r[1][9:16] == ['19800229', '1623', '1835', '123', '51995', '3', '253'], 'statistics %r' % r[1])
fl = lambda n: int(r[n][16], 16)
check(fl(1) & 0x1D0 == 0x1D0 and not fl(5) & 0x190 and fl(12) & 0x10 and not fl(5) & 0x10, 'NoKill, ratio, hot keys %x %x' % (fl(1), fl(5)))
check(r[1][18] == 'sam@example.com' and r[1][19] == '2' and r[14][19] == '1' and r[15][19] == '0', 'address, checked, locked')
check(r[1][17] == r[12][17] != '00000000' and r[5][17] == '00000000', 'the flag for a checked address and no others')
check(r[1][23] == '20250506' and r[1][24] == '2345' and r[1][25] == '20261201', 'first and last call %r' % r[1][23:26])
check([r[n][26] for n in (1, 12, 5)] == ['0', '2', '1'] and r[1][27] == '1' and r[12][27] == '0', 'date format, sex')
check(r[12][7] == '' and r[15][9][:4] in ('1900', '0000'), 'unknown country, a birth date in the future %r' % r[15][9])
check(all(x[28] == '0' for x in d), 'no readable password')
check(int(r[1][20]) > 0 and r[1][21] == '0' and r[12][20:22] == ['0', '1000'] and r[5][21] == '3000', 'password forms')
raw = rd(find('USERSPB.BBS')) + rd(find('USERS.BBS')); check(b'OLDCLEAR' not in raw and b'case Sens1' not in raw, 'nor anywhere in the files')

# ---- passwords
for n, p, w in [('Sam Sysop', 'oldclear', 1), ('Head Honcho', 'OLDCLEAR', 1), ('Sam Sysop', 'OLDCLEA', 0), ('Mixer', 'MiXedCase9', 1), ('Mia Mixed', 'mixedcase9', 0), ('Mixer', 'MiXedCase', 0), ('Mixer', '', 0),
                ('Long One', LONG, 1), ('Long One', LONG[:25], 1), ('Long One', LONG[:24], 0), ('Long One', LONG[:15], 0), ('Two Step!', 'CASE SENS1', 1), ('Shut Out', 'lockedpw1', 1)]:
    check(login(n, p) == ('right' if w else 'wrong'), 'password of %s: %s' % (n, p))
check(login('Mixer', 'MiXedCase8', 'login') == 'wrong' and login('Mixer', 'MiXedCase9', 'login') == 'right', 'first login')
x = dump()[11]; check(int(x[20]) > 0 and x[21] == '0' and x[28] == '0' and x[1:20] == r[12][1:20], "kept in PB-X's own form, nothing else changed")
check(login('Mixer', 'mixedcase9') == 'right' and login('Mixer', 'nope') == 'wrong', 'after it upper and lower case are the same')
login('Long One', LONG[:25], 'login'); check(login('Long One', LONG[:25]) == 'right' and login('Long One', LONG[:15]) == 'wrong', 'a long password stays long')
out(SI, 'change', UD, 'Long One', 'fifteenletters1'); check(login('Long One', 'FIFTEENLETTERS1andmore') == 'right' and login('Long One', LONG[:25]) == 'wrong' and login('Long One', 'fifteenletters') == 'wrong', 'a password made here, typed too long')
out(SI, 'change', UD, 'Shut Out', 'newpw77'); x = dump()[13]; check(x[21] == '0' and login('Shut Out', 'lockedpw1') == 'wrong', "a changed password ends Mystic's")

# ---- settings, signature, forwarding, two-factor
ini = lambda n: dict(l.split(' = ', 1) for l in open(X + '/%d.INI' % n).read().splitlines())
check(ini(12).get('TaglineMode') == 'Personal' and 'Theme1' not in ini(12) and 'TwoFactorKey' not in ini(12), "a tester's settings don't go to the new number 12")
check(ini(9).get('TwoFactorKey') == KEY and ini(9)['LightbarReader'] == 'On' and ini(9)['MessageList'] == 'Off' and ini(9)['AutoSignature'] == 'Off', 'two-factor key, settings')
check(rd(X + '/1.SIG') == b'-- Sam\r\n|14second line\r\n' and ini(1)['AutoSignature'] == 'On' and not os.path.exists(X + '/3.SIG'), 'signature')
F = B + '/DATA/MAIL/FORWARD.TXT'
check(open(F).read().split() == 'Mia Mixed = mia@example.org'.split(), 'forwarding')
bak = sorted(os.listdir(B + '/DATA/USERBAK')); check(len(bak) == 1 and rd(B + '/DATA/USERBAK/%s/USERS.BBS' % bak[0]) == was and os.path.exists(B + '/DATA/USERBAK/%s/USERX/12.INI' % bak[0]), 'backup')
check(not os.path.exists(B + '/DATA/USERNEW'), 'nothing left behind')

# ---- a new caller doesn't get a number that somebody had in Mystic
check(out(SI, 'new', UD, 'Nora New')[1].strip() == '16', 'a new number')

# ---- again on moving day, with a newer file
open(X + '/9.INI', 'a').write('RSS2 = 77\n'); open(F, 'a').write('; a comment\nSomebody Else = e@example.com\n')
U[1] = user(12, 'Mixer', 'Mia Mixed', 'NewPass55', calls=50); U.append(user(16, 'Fresh', 'Fay Fresh', 'freshpw11'))
write(U); open(M + '/emailgw/forward.json', 'w').write('{"users": {"mixer": false}}')
rc, t = imp(); check(rc == 3, 'again: asks for --replace')
rc, t = imp('--replace'); check(rc == 0 and '7 came over' in t, 'again ' + t)
d = dump(); check(len(d) == 16 and d[11][10] == '50' and d[15][1] == 'Fay Fresh' and login('Mixer', 'NewPass55') == 'right' and login('Mixer', 'MiXedCase9') == 'wrong', 'the newer file counts')
check(ini(9).get('RSS2') == '77' and ini(9).get('TwoFactorKey') == KEY, 'the same person keeps what PB-X knew')
check('Mia' not in open(F).read() and 'Somebody Else' in open(F).read() and '; a comment' in open(F).read(), 'forwarding off again, others stay')
one = rd(find('USERS.BBS')); rc, t = imp('--replace'); check(rc == 0 and rd(find('USERS.BBS'))[:1016] [:36] == one[:36] and [x[:20] for x in dump()] == [x[:20] for x in d], 'twice is the same')

# ---- only the sysop there: no --replace needed
for f in ('USERS.BBS', 'USERSPB.BBS', 'USERSXI.BBS', 'USERSIDX.BBS'): os.remove(find(f))
for f in ('USERS.BBS', 'USERSPB.BBS', 'USERSXI.BBS', 'USERSIDX.BBS'): assert not os.path.exists(B + '/DATA/' + f)
rc, t = imp(); check(rc == 0 and all(os.path.exists(B + '/DATA/' + f) for f in ('USERS.BBS', 'USERSPB.BBS', 'USERSXI.BBS', 'USERSIDX.BBS')) and len(dump()) == 16, 'there are no user files yet ' + t)
for f in ('USERS.BBS', 'USERSPB.BBS', 'USERSXI.BBS', 'USERSIDX.BBS'): os.remove(find(f))
check(out(SI, 'new', UD, 'Joe Sysop')[1].strip() == '1', 'a fresh sysop'); rc, t = imp()
d = dump(); check(rc == 0 and len(d) == 16 and d[0][1] == 'Sam Sysop' and not any(x[1] == 'Joe Sysop' for x in d), 'only the sysop there ' + t)

# ---- a caller left over in ONLINE.PRO by a killed pbx
o = bytearray(64); o[:9] = b'Mia Mixed'; open(B + '/ONLINE.PRO', 'wb').write(bytes(64) + bytes(o))
rc, t = imp('--replace'); check(rc == 1 and 'node 2' in t and '--offline' in t, 'somebody online ' + t)
rc, t = imp('--replace', '--offline'); check(rc == 0, 'nobody really there ' + t); os.remove(B + '/ONLINE.PRO')

# ---- what isn't right is refused, and nothing changes
was = rd(find('USERS.BBS'))
for what, us in [('twice the same number', U + [user(12, 'Other', 'Otto Other', 'x1234567')]), ("a handle that is another's name", U + [user(30, 'mia mixed', 'Otto Other', 'x1234567')]), ('no number', U + [user(0, 'Zero', 'Zed Zero', 'x1234567')])]:
    write(us); rc, t = imp('--replace'); check(rc == 1 and 'nothing is changed' in t and rd(find('USERS.BBS')) == was, what + ' ' + t)
open(M + '/data/users.dat', 'wb').write(b''.join(U)[:-7]); rc, t = imp('--replace'); check(rc == 1 and rd(find('USERS.BBS')) == was, 'a file cut short ' + t)
print('import: %d failures' % fails); sys.exit(fails != 0)
