#!/usr/bin/env python3
"""Questionnaires, menu options and area numbers in the real pbx: ASK and MENUCMND with numbers that are too high, colours in DISPLAY, a goto
menu item with only options, SAVE before OFF, and the codes for the area's number and its first and last message.
run_questmenu_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch"""
import os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
HEAD = '[Menu]\r\nPrompt = "%s"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n'
ITEMS = (('1', 1, '/M=2'), ('2', 1, '/M=1'), ('3', 2, '/M=+'), ('4', 4, '/M=+'), ('5', 5, 'CODES'), ('6', 12, 'QTEST'), ('7', 41, 'SAVE OFF /Q'), ('8', 41, 'RESTORE /Q'), ('9', 2, 'SUB'), ('B', 41, 'ON /Q'), ('A', 5, 'MACRO@<CURMSGAREA#>@'))
def menu(name, prompt, items): open(L + '/MENUS/%s.MNU' % name, 'w', newline='').write(HEAD % prompt + ''.join('%s %d 7 "%s" "" terminals=255\r\n' % i for i in items))
menu('TOP', 'TOP-MENU A=@<CURMSGAREA#>@ LO=@<LOWMSG>@ HI=@<HIGHMSG>@ ED=|UE:', ITEMS)
menu('SUB', 'SUB-MENU A=@<CURMSGAREA#>@:', (('3', 2, '/M=+'), ('P', 3, '')))
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 100, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '100', 'Night Owl', 'ansi'], stdout=subprocess.DEVNULL)
open(L + '/TXTFILES/CODES.ASC', 'w', newline='').write('\r\n<%M#/\x0b1/\x0bD/\x0bE>\r\n')
for n in (1, 2): open(L + '/TXTFILES/MACRO%d.ASC' % n, 'w', newline='').write('\r\n<real %d>\r\n' % n)
os.makedirs(L + '/QUEST', exist_ok=True)
Q = 'DISPLAY "|One|14Two|99Three|"\r\nASK 200 1\r\nASK 5 99\r\nMENUCMND 5000 "x"\r\nMENUCMND -3 "x"\r\nLISTANSWER 77\r\nDISPLAY "<"\r\nLISTANSWER 1\r\nDISPLAY ">|Q-DONE|"\r\n'
for d in (L + '/QUEST', B): open(d + '/QTEST.Q-A', 'w', newline='').write(Q)
for area, count in ((1, 3), (2, 0)):
    for i in range(count): subprocess.check_call([SN, 'bbsmail', B, str(area), 'Pat Poster', 'Mia Mixed', 'Subject %d' % i, 'Hello'], stdout=subprocess.DEVNULL)
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
a, b = socket.socketpair(); a.settimeout(.2); got = b''
p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
def until(t, enter=False, secs=8):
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
    if not m: print('no %r in %r' % (t, got[-600:])); got = b''; return ''
    r, got = got[:m.end()], got[m.end():]; return r.decode('latin-1')
plain = lambda s: re.sub(r'\x1b\[[\d;]*[A-Za-z]', '', s)
PROMPT = rb'(TOP|SUB)-MENU A=[^:]*:'
def press(k, enter=False):
    global got
    got = b''; a.sendall(k.encode() + b'\r'); return re.sub(r'\s*\n\s*', '\n', plain(until(PROMPT, enter)))
try:
    until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(b'secret99\r')
    t = plain(until(PROMPT, True, 30)); print('    ', t[-60:].strip())
    check('TOP-MENU' in t, 'logged in')
    t = press('2'); print('    ', t[-60:].strip()); check('TOP-MENU A=2 LO=1 HI=3 ' in t, 'area 1 is number 2 in the list; its first and last message')
    t = press('5', True); m = re.search(r'<(.*?)>', t); check(m and m[1].replace(' ', '') == '2/2/1/3', '%%M# ^K1 ^KD ^KE in a display file: %r' % (m and m[1]))
    t = press('A', True); check('<real 1>' in t, "a menu item's data keeps PB-X's own number")
    t = press('1'); print('    ', t[-60:].strip()); check('TOP-MENU A=1 LO=0 HI=0 ' in t, 'only /M=2 stays in the menu; an empty area has 0 and 0')
    t = press('3'); check('TOP-MENU A=2 ' in t, 'function 2 with only /M=+'); t = press('4'); check('TOP-MENU A=1 ' in t, 'function 4 with only /M=+')
    check('SUB-MENU A=1' in press('9'), 'a submenu'); check('SUB-MENU A=2' in press('3'), 'next area inside it'); check('TOP-MENU A=2' in press('P'), 'one step back leaves it')
    before = re.search(r'ED=(\w+)', press('B'))[1]
    t1 = re.search(r'ED=(\w+)', press('7'))[1]; t2 = re.search(r'ED=(\w+)', press('8'))[1]
    check((before, t1, t2) == ('Full', 'Line', 'Full'), 'SAVE OFF, then RESTORE: %s %s %s' % (before, t1, t2))
    got = b''; a.sendall(b'6\r'); t = until(b'Three'); check(re.search(r'\n(\x1b\[[\d;]*m)*One\x1b\[[\d;]*mTwo\r?\n', t) is not None, 'DISPLAY: |14 is a colour, any other | a new line: %r' % t[-40:])
    a.sendall(b'x' * 150 + b'\r'); time.sleep(.5); a.sendall(b'abc\r'); t = plain(until(b'Q-DONE')); m = re.search(r'<(x*)\s*>', t)
    check(m and len(m[1]) == 79, 'ASK 200 stops at 79: %r' % (m and len(m[1]))); check('TOP-MENU' in plain(until(PROMPT, True)), 'the node goes on after it')
    log = open(B + '/LOGS/PROBOARD.LOG', encoding='latin-1').read()
    check('no menu function 5000' in log and 'no menu function -3' in log and 'no answer 99' in log, 'the log says what was wrong')
finally:
    a.close()
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
print('%d failures' % fails); sys.exit(fails != 0)
