#!/usr/bin/env python3
"""Nothing of a call goes into a user's record before the login is complete (theme picked before the login, last call, calls, time, last callers).
run_loginrecord_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch
Everybody in here is made up."""
import glob, os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True)
text = open(TH + '/ENGLISH.TXT', encoding='latin-1', newline='').read()
for t in ('ENGLISH', 'PICKED'):
    L = B + '/LANG/' + t; os.makedirs(L, exist_ok=True); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
    open('%s/%s.TXT' % (L, t), 'w', encoding='latin-1', newline='').write(re.sub(r'(?m)^Name  .*?"[^"]*"', 'Name        = "%s"' % t, text, count=1))
    subprocess.check_call([TXT, 'txt2lang', '%s/%s.TXT' % (L, t), '%s/%s.PBL' % (L, t)], stdout=subprocess.DEVNULL)
    open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "MENU-OF-%s:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 69 7 "" "" terminals=255\r\n' % t)
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '25'], stdout=subprocess.DEVNULL)
INI = B + '/DATA/PBX.INI'; base = open(INI).read() if os.path.exists(INI) else ''
def ini(login): open(INI, 'w').write(base + '\n[Themes]\nAsk = Yes\nPicker = Built-in\nTheme = ENGLISH\nTheme = PICKED\n\n[Login]\n' + login)
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def files():                                            # the user files and the last callers
    r = {}
    for f in glob.glob(B + '/**/*', recursive=True):
        n = os.path.basename(f).upper()
        if os.path.isfile(f) and (n.startswith('USERS') or n in ('BINLOG.PB', 'TIMELOG.PRO')): r[n] = open(f, 'rb').read()
    return r
ANSI = re.compile(rb'\x1b\[[\d;]*[A-Za-z]')
def call(*steps):
    """steps: (wait for, type); the caller hangs up after the last one"""
    a, b = socket.socketpair(); a.settimeout(.2); got = b''; ok = True
    p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
    for want, keys in steps:
        end, quiet = time.time() + 20, 0
        while not (m := re.search(want, got)) and time.time() < end:
            try: x = a.recv(65536); quiet = 0
            except socket.timeout:
                quiet += 1
                if want.startswith(b'MENU-OF') and quiet % 5 == 0: a.sendall(b'\r')
                continue
            except OSError: break
            if not x: break
            got += ANSI.sub(b'', x)
        if not m: ok = False; print('no %r in %r' % (want, got[-400:])); break
        got = got[m.end():]
        if keys: a.sendall(keys)
    time.sleep(.3); a.close()
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill(); p.wait(); ok = False
    return ok
PICK, NAME, PW = (rb'PICKED', b'2'), (rb'last name', b'Mia Mixed\r'), rb'our password'
def same(what, *steps):
    old = files(); ok = call(*steps); new = files()
    check(ok and old == new, '%s: nothing is written%s' % (what, '' if old == new else ', but these changed: %s' % ', '.join(n for n in new if new[n] != old.get(n))))
ini('LockAfter = 0\n')
check(any(n.startswith('USERS') for n in files()), 'the user file is there: %s' % sorted(files()))
same('another theme, a name, hung up at the password', PICK, NAME, (PW, b''))
same('another theme, a wrong password, hung up', PICK, NAME, (PW, b'wrong\r'), (PW, b''))
ini('LockAfter = 5\n'); old = files()
check(call(PICK, NAME, (PW, b'wrong\r'), (PW, b'')), 'a wrong password where they are counted'); new = files()
n = [f for f in new if new[f] != old.get(f)]
check(n == ['USERSPB.BBS'] and not any(b'PICKED' in x for x in new.values()), 'only the count of wrong passwords is written (%s)' % ', '.join(n))
ini('LockAfter = 0\nTwoFactor = Optional\n'); os.makedirs(B + '/DATA/USERX', exist_ok=True)
X = B + '/DATA/USERX/1.INI'; open(X, 'w').write('TwoFactorKey = JBSWY3DPEHPK3PXP\n')
CODE = rb'(?i)code[^\r\n]*: ?'
old = files(); ok = call(PICK, NAME, (PW, b'secret99\r'), (CODE, b'')); new = files()
check(ok and not any(b'PICKED' in v for v in new.values()) and old.get('BINLOG.PB') == new.get('BINLOG.PB'), 'the right password but no two-factor code: no theme, no call')
os.remove(X); ini('LockAfter = 0\n'); old = files()
check(call(PICK, NAME, (PW, b'secret99\r'), (rb'MENU-OF-PICKED', b'')), 'the right password: the menu of the theme picked'); new = files()
check(any(b'PICKED' in v for v in new.values()), 'the theme is saved then')
check(len(new.get('BINLOG.PB', b'')) > len(old.get('BINLOG.PB', b'')), 'the call is in the last callers')
print('%d failures' % fails); sys.exit(fails != 0)
