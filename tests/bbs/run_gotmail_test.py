#!/usr/bin/env python3
""""You've got mail" while a caller sits at the menu, and the mail list after reading, in the real pbx (pbxmail brings the Internet mail).
run_gotmail_test.py pbx pbxmail pbxtext smoke_import smoke_news theme-folder scratch"""
import atexit, os, re, shutil, smtplib, socket, struct, subprocess, sys, time
PBX, MAIL, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:8]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'; os.makedirs(D)
q = dict(stdout=subprocess.DEVNULL)
subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA/MAIL', exist_ok=True); os.makedirs(L)
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
open(L + '/ENGLISH.TXT', 'a', newline='').write('432 MC_COMMANDS_LIST            7  15   0   2 "" ""\r\n')      # no pop-up: Esc quits the reader
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 82 7 "mailbox" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 20, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
for n, pw, h in (('Mia Mixed', 'secret99', 'Night Owl'), ('Una New', 'secret98', 'Newbie')): subprocess.check_call([SN, 'adduser', B, n, pw, '20', h], **q)
subprocess.check_call([SN, 'verify', B, 'Mia Mixed'], **q)
s = socket.socket(); s.bind(('127.0.0.1', 0)); smtp = s.getsockname()[1]; s.close()
open(B + '/PBX.INI', 'a').write('\n[Email]\nDomain = test.bbs\nMailArea = 1\nMinLevel = 20\nSmtpPort = %d\nListen = 127.0.0.1\nLoginNeedsTLS = No\n' % smtp)
srv = subprocess.Popen([MAIL, '-D' + B, 'server'], **q); atexit.register(srv.kill)
def local(subj, frm='Una New'): subprocess.check_call([SN, 'bbsmail', B, '1', frm, 'Mia Mixed', subj, 'Body of ' + subj])
def inbound(subj, name):
    for _ in range(50):
        try: c = smtplib.SMTP('127.0.0.1', smtp); break
        except OSError: time.sleep(.2)
    c.sendmail('me@example.com', ['night.owl@test.bbs'], 'From: %s <me@example.com>\r\nTo: night.owl@test.bbs\r\nSubject: %s\r\nMessage-ID: <%s@example.com>\r\n\r\nBody of %s\r\n' % (name, subj, subj, subj)); c.quit()
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what, flush=True); fails += not ok
for i in range(1, 41): local('Letter%02d' % i)
a, b = socket.socketpair(); a.settimeout(.2); got = b''
p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **q); b.close()
def until(t, enter=False, secs=15, quietly=False):
    global got
    quiet, end = 0, time.time() + secs
    while not re.search(t, got) and time.time() < end:
        try: x = a.recv(65536); quiet = 0
        except socket.timeout:
            quiet += 1
            if enter and quiet % 5 == 0: a.sendall(b'\r')
            continue
        except OSError: break
        if not x: break
        got += x
        if b'\x1b[6n' in x: a.sendall(b'\x1b[24;80R')
    m = re.search(t, got)
    if not m:
        if not quietly: print('no %r in %r' % (t, got[-1500:]))
        got = b''; return b''
    r, got = got[:m.end()], got[m.end():]; return r
def say(t, pause=.4): time.sleep(pause); a.sendall(t)
def drain(secs=1.0):
    global got
    end = time.time() + secs
    while time.time() < end:
        try: got += a.recv(65536)
        except socket.timeout: pass
    r, got = got, b''; return r
def reads(n):      # Enter on the list: which mail opens
    drain(); a.sendall(b'\r'); t = until(b'Body of (\\w+)', secs=8); m = re.search(rb'Body of (\w+)', t); return m and m.group(1).decode() == n
try:
    until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(b'secret99\r')
    check(until(b'PICK-ONE:', True, 30) != b'', 'logged in'); drain(2)
    # sitting at the menu, no key pressed
    inbound('Outside', 'Mia Mixed'); t = until(b'got mail from[^!]*!', secs=25)
    check(b'Mia Mixed' in t, 'Internet mail is told without a key, also from somebody with the same name'); say(b'\r')
    check(until(b'PICK-ONE:') != b'', 'and the menu comes back')
    local('Second'); t = until(b'got mail from[^!]*!', secs=25); check(b'Newbie' in t and b'Una New' not in t, 'mail from another caller too, by handle'); say(b'\r'); until(b'PICK-ONE:')
    check(until(b'got mail', secs=17, quietly=True) == b'', 'each mail is told once')
    # half a typed command is left alone
    a.sendall(b'1'); local('Typing'); check(until(b'got mail', secs=17, quietly=True) == b'', 'not in the middle of typing'); a.sendall(b'\b\r'); check(until(b'got mail') != b'', 'but right after it'); say(b'\r'); until(b'PICK-ONE:'); drain()
    # the mailbox: quitting the reader gives the list, at the same place
    say(b'1\r')
    if b'continue' in until(b'to continue|Letter40'): a.sendall(b'\r'); until(b'Letter40')
    say(b'\x1b[F'); drain(); say(b'\x1b[A'); say(b'\x1b[A'); say(b'\x1b[A'); check(reads('Letter04'), 'a mail far down the list is read')
    local('Third'); drain(); a.sendall(b'Q'); t = drain(2)
    check(b'Letter04' in t and b'Third' not in t and b'PICK-ONE:' not in t, 'back in the list at the same place, though new mail came')
    check(reads('Letter04'), 'on the same mail')
    say(b'\x1b'); t = drain(2); check(b'Letter04' in t and b'PICK-ONE:' not in t, 'Esc in the reader does the same')
    say(b'Q'); check(until(b'PICK-ONE:') != b'', 'Q in the list goes to the menu')
    # a caller who goes straight to the new mail, the oldest first
    i = open(B + '/PBX.INI').read(); open(B + '/PBX.INI', 'w').write(i + '\n[Callers]\nMailList = Off\n')
    drain(); a.sendall(b'1\r'); check(until(b'Body of Letter01') != b'', 'straight to the new mail'); say(b'Q'); t = drain(2)
    check(b'Letter01' in t and b'PICK-ONE:' not in t, 'quitting it gives the list'); check(reads('Letter01'), 'with the bar on that mail')
    say(b'Q'); drain(); say(b'Q'); check(until(b'PICK-ONE:|got mail') != b'', 'and the menu after that (it tells about the mail that came since)')
finally:
    a.close()
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
print('%d failures' % fails); sys.exit(fails != 0)
