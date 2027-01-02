#!/usr/bin/env python3
"""What the caller's record has after an outside program (menu function 7): the email address, its verified mark, social media, Internet
email, the password.   run_dooruser_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch
Everybody in here is made up."""
import glob, os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
q = dict(stdout=subprocess.DEVNULL); fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what, flush=True); fails += not ok
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'; os.makedirs(D)
subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES'); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copy(TH + '/ENGLISH.TXT', L)
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
def script(name, text):
    f = D + '/' + name; open(f, 'w').write('#!/bin/sh\n' + text + '\n'); os.chmod(f, 0o755); return f
ITEMS = [(7, '*N*Q' + script('door', 'echo ran >>"%s/ran"; echo DOOR-RAN' % D)), (7, '*N*Q*E' + D + '/door'), (94, 'social'), (94, 'social off'), (84, ''),
         (82, 'mailbox send'), (7, '*N*Q' + script('web', '"%s" verify "%s" "Mia Mixed" new@home.example >/dev/null' % (SN, B))),
         (7, '*N*Q' + script('webnot', '"%s" verify "%s" "Mia Mixed" third@home.example >/dev/null; "%s" verify "%s" "Mia Mixed" - >/dev/null' % (SN, B, SN, B))),
         (9, 'bye')]
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n'
    + ''.join('%d %d 7 "%s" "" terminals=255\r\n' % (i + 1, f, d) for i, (f, d) in enumerate(ITEMS)))
open(B + '/LIMITS.PRO', 'wb').write(b''.join(struct.pack('<Hhhh6sHBHHhh3x', l, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60) for l in (20, 25)))
open(B + '/PBX.INI', 'a').write('\n[Email]\nDomain = test.bbs\nMailArea = 1\nMinLevel = 20\n[Badges]\nEnabled = No\n[Login]\nAskSocial = Yes\nEncryptPasswords = Yes\n')
for n, h in (('Mia Mixed', 'Night Owl'), ('Una New', 'Newbie')): subprocess.check_call([SN, 'adduser', B, n, 'secret99', '20', h], **q)
subprocess.check_call([SN, 'verify', B, 'Mia Mixed', 'mia@home.example'], **q)
def rec(name):
    """PB-X's own part of the record: password (salt, hash, rounds), address, mark; and the access flags"""
    u, p = (open(glob.glob(B + '/**/' + f, recursive=True)[0], 'rb').read() for f in ('USERS.BBS', 'USERSPB.BBS'))
    i = [u[k + 1:k + 1 + u[k]].decode('cp437') for k in range(0, len(u), 1016)].index(name); size = len(p) // (len(u) // 1016); x = p[(i + 1) * size - 119:(i + 1) * size]
    v = struct.unpack_from('<I', u, i * 1016 + 436)[0]
    return dict(pw=x[4:56], mail=x[56:117].split(b'\0')[0].decode(), mark=x[117], flags=''.join(chr(65 + j) for j in range(26) if v >> j & 1))
class Call:
    def __init__(s, name):
        s.a, b = socket.socketpair(); s.a.settimeout(.1); s.got = ''
        s.p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw:80:25'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **q); b.close()
        s.until('last name'); s.say(name + '\r'); s.until('our password'); s.say('secret99\r')
    def say(s, k): time.sleep(.2); s.a.sendall(k.encode('cp437'))
    def until(s, t, enter=False, secs=15):
        n, end = 0, time.time() + secs
        while not (m := re.search(t, s.got)) and time.time() < end:
            try: x = s.a.recv(65536); n = 0
            except socket.timeout:
                n += 1
                if enter and n % 6 == 0: s.a.sendall(b'\r')
                continue
            except OSError: break
            if not x: break
            if b'\x1b[6n' in x: s.a.sendall(b'\x1b[25;80R')
            s.got += re.sub(rb'\x1b\[[0-9;?]*[A-Za-z]', b'', x).decode('cp437')
        if not m: print('   (waited in vain for %r: %r)' % (t, s.got[-400:])); m = re.search('$', s.got)
        r, s.got = s.got[:m.end()], s.got[m.end():]; return r
    def menu(s): return s.until('PICK-ONE:', True)
    def pick(s, n, want='PICK-ONE:'): s.say('%d\r' % n); return s.until(want, want == 'PICK-ONE:')
    def bye(s):
        s.say('9\r')
        try: s.p.wait(10)
        except subprocess.TimeoutExpired: s.p.kill(); s.p.wait()
        s.a.close()
ASK, NOW = 'access to social media\\? ', 'address now\\?'
def code():
    c = []
    for f in glob.glob(B + '/**/*', recursive=True):
        if os.path.isfile(f): c += [(os.path.getmtime(f), m.start(), m[1].decode()) for m in re.finditer(rb'validation code for[^:]*:\s+(\d{6})', open(f, 'rb').read())]
    return max(c)[2] if c else '0'

# ---- a verified caller, a door, then everything that asks for the mark
c = Call('Mia Mixed'); c.until(ASK, True); c.say('n'); c.menu(); c.bye(); r0 = rec('Mia Mixed')        # this login encrypts the password
check(r0['mail'] == 'mia@home.example' and r0['mark'] & 2 and any(r0['pw'][:48]), 'verified, and the password is encrypted: %s' % r0)
c = Call('Mia Mixed'); c.menu(); c.pick(1); check(os.path.exists(D + '/ran') and rec('Mia Mixed') == r0, 'the door ran; the record is as before')
t = c.pick(3, ASK + '|' + NOW); check('verified email address' not in t, 'social media after a door: not asked to verify again'); c.say('y' if 'access' in t else 'n'); c.menu()
r = rec('Mia Mixed'); check(r == dict(r0, flags='SV'), 'switched on, the rest stays: %s' % r)
c.pick(1); t = c.pick(4); r = rec('Mia Mixed'); check('Social media: Off' in t and r == r0, 'a door, then off: address, mark and password stay: %s' % r)
c.pick(1); t = c.pick(6, 'Internet email'); c.say('I'); t = c.until('Internet address|' + NOW); check('address now' not in t, 'Internet email after a door'); c.say('\r' if 'Internet address' in t else 'n'); c.menu()
c.pick(1); t = c.pick(5); check('already' in t and 'mia@home.example' in t, 'Validate Email after a door knows the address')
c.pick(2); t = c.pick(5); check('already' in t, 'and with the old EXITINFO.BBS (*E)')
c.bye(); check(rec('Mia Mixed') == r0, 'after the call too: %s' % rec('Mia Mixed'))
# ---- the record was changed while the door ran: this call's copy never goes over it
c = Call('Mia Mixed'); check('social media?' not in c.menu(), 'the password still works, and the answer is remembered')
c.pick(7); c.pick(4); r = rec('Mia Mixed'); check(r['mail'] == 'new@home.example' and r['mark'] & 2 and r['flags'] == 'V', 'an address from elsewhere stays: %s' % r)
c.pick(8); c.pick(4); r = rec('Mia Mixed'); check(r['mail'] == 'third@home.example' and not r['mark'] & 2 and r['flags'] == '', 'and one that is not verified gets no mark: %s' % r)
c.pick(3, NOW); c.say('n'); c.menu(); c.bye(); r = rec('Mia Mixed'); check(r['mail'] == 'third@home.example' and not r['mark'] & 2 and r['pw'] == r0['pw'], 'after the call too: %s' % r)
# ---- verified in this call, then a door
c = Call('Una New'); c.menu(); c.pick(1); c.pick(5, 'address: '); c.say('una@home.example\r'); c.until('code: '); c.say(code() + '\r'); c.until(ASK, True); c.say('y'); c.menu(); r1 = rec('Una New')
check(r1['mail'] == 'una@home.example' and r1['mark'] & 2 and r1['flags'] == 'SV', 'verified in this call: %s' % r1)
c.pick(1); t = c.pick(4); check('Social media: Off' in t and rec('Una New') == dict(r1, flags='V'), 'then a door and off: %s' % rec('Una New')); c.bye(); check(rec('Una New') == dict(r1, flags='V'), 'after the call too')
print('%d failures' % fails); sys.exit(fails != 0)
