#!/usr/bin/env python3
"""console.print in a JavaScript module (function 81) in the real pbx: as in Synchronet, a number after ONE text is the print mode and
isn't shown (the chess menu showed 16384, P_AUTO_UTF8); everything else is printed, and write and writeln print all they get.
run_jsprint_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch"""
import os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L); os.makedirs(B + '/JS/mods')
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 81 7 "show.js" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '25'], stdout=subprocess.DEVNULL)
CASES = (('print("chess", 16384)', 'chess'), ('print("\\x01hbold", 1<<14)', 'bold'), ('print("null", null)', 'null'), ('print("undef", undefined)', 'undef'), ('print("float", 1.5)', 'float'),
         ('print("one")', 'one'), ('print(12)', '12'), ('print(1, 2)', '12'), ('print("a", "b")', 'ab'), ('print("a", 1, 2)', 'a12'), ('print("t", true)', 'ttrue'), ('print()', ''),
         ('write("w", 16384)', 'w16384'), ('writeln("l", 16384)', 'l16384\n'))
open(B + '/JS/mods/show.js', 'w').write(''.join('console.write("<%d:"); console.%s; console.write(">");\n' % (i, c) for i, (c, _) in enumerate(CASES)) + 'console.write("ALL-DONE");\n')
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
a, b = socket.socketpair(); a.settimeout(.2); got = b''
p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
def until(t, enter=False, secs=20):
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
    if not m: print('no %r in %r' % (t, got[-600:])); got = b''; return b''
    r, got = got[:m.end()], got[m.end():]; return r
try:
    until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(b'secret99\r')
    check(until(b'PICK-ONE:', True, 30) != b'', 'logged in'); a.sendall(b'1\r')
    t = re.sub(rb'\x1b\[[\d;]*[A-Za-z]', b'', until(b'ALL-DONE')).decode('latin-1').replace('\r', '')
    for i, (c, want) in enumerate(CASES):
        m = re.search(r'<%d:(.*?)>' % i, t, re.S); check(m and m[1] == want, 'console.%s shows %r: %r' % (c, want, m and m[1]))
finally:
    a.close()
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
print('%d failures' % fails); sys.exit(fails != 0)
