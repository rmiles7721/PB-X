#!/usr/bin/env python3
"""The welcome screen (INTRO) shows once before the name question, with the stock theme's prompt 000; and the notice before the mailbox is
the sysop's own: none unless prompt 821 or a screen MAILMON has one.  In the real pbx.
run_welcome_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch"""
import os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
q = dict(stdout=subprocess.DEVNULL); fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what, flush=True); fails += not ok
def call(name, prompt821=None, screen=False, prompt000=None, ini=''):
    """what is sent up to the name question, after an empty name, and on opening the mailbox"""
    B = D + '/' + name; L = B + '/LANG/ENGLISH'; shutil.rmtree(B, ignore_errors=True); os.makedirs(D, exist_ok=True)
    subprocess.check_call([SN, 'setup', B], **q); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
    shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES'); os.makedirs(L + '/MENUS')
    for e in ('ANS', 'ASC'): open(L + '/TXTFILES/INTRO.' + e, 'w').write('\r\nTHE-WELCOME\r\n')
    if screen: os.makedirs(B + '/TXTFILES'); open(B + '/TXTFILES/MAILMON.ASC', 'w').write('\r\n|12OUR-SCREEN|07\r\n')      # the system's: for every theme
    t = open(TH + '/ENGLISH.TXT', 'rb').read()
    if prompt000 is not None: t = t.replace(b'|DFINTRO|', prompt000)
    if prompt821: t += b'821 MAILMON_NOTICE             12  15   0   0 "" "' + prompt821 + b'"\r\n'
    open(L + '/ENGLISH.TXT', 'wb').write(t); subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], **q)
    open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 82 7 "mailbox" "" terminals=255\r\n')
    open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 20, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
    subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '20', 'Night Owl'], **q)
    if ini: open(B + '/PBX.INI', 'a').write(ini)
    a, b = socket.socketpair(); a.settimeout(.2)
    p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **q); b.close()
    def until(t, enter=False, secs=15):
        got, n, end = b'', 0, time.time() + secs
        while not re.search(t, got) and time.time() < end:
            try: x = a.recv(65536); n = 0
            except socket.timeout:
                n += 1
                if enter and n % 5 == 0: a.sendall(b'\r')
                continue
            except OSError: break
            if not x: break
            got += x
            if b'\x1b[6n' in x: a.sendall(b'\x1b[24;80R')
        if not re.search(t, got): print('no %r in %r' % (t, got[-600:]))
        return got
    try:
        first = until(b'last name:'); time.sleep(.3); a.sendall(b'\r'); again = until(b'last name:')
        time.sleep(.3); a.sendall(b'Mia Mixed\r'); until(b'assword'); time.sleep(.3); a.sendall(b'secret99\r'); until(b'PICK-ONE:', True); time.sleep(.5); a.sendall(b'1\r')
        return first.count(b'THE-WELCOME'), again.count(b'THE-WELCOME'), until(b'to continue|Inbox')
    finally: a.close(); p.kill(); p.wait()
one, two, mail = call('stock')
check(one == 1, 'the welcome screen once (%d)' % one); check(two == 1, 'again with the next try (%d)' % two)
check(b'Inbox' in mail and b'to continue' not in mail.split(b'Inbox')[0] and b'monitored' not in mail, 'no notice and no pause before the mailbox')
one, two, mail = call('own', b'|CR|OUR-NOTICE|CR|')
check(b'OUR-NOTICE' in mail and b'to continue' in mail, "the sysop's own text in prompt 821, then a pause")
one, two, mail = call('screen', b'|CR|OUR-NOTICE|CR|', True, b'')
check(b'OUR-SCREEN' in mail and b'OUR-NOTICE' not in mail and b'to continue' in mail, 'a screen MAILMON goes before the prompt')
check(one == 1 and two == 0, 'a name prompt without INTRO: the welcome screen once (%d, %d)' % (one, two))
print('%d failed' % fails); sys.exit(fails != 0)
