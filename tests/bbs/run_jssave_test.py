#!/usr/bin/env python3
"""MsgBase.save_msg and save_msg_from_file of a JavaScript module (function 81) in the real pbx: the line ends of the text stay,
whether it has CR LF, LF or CR, in a local and in an echo area (InterBBS last callers were sent as one long line).
run_jssave_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch"""
import os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L); os.makedirs(B + '/JS/mods')
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 81 7 "save.js" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '25'], stdout=subprocess.DEVNULL)
AREAS = {1: '1', 2: 'TEST.ECHO'}
LINES = ['>>> BEGIN', 'QWxhZGRpbjpvcGVu', '', 'last line', '<<< END']
ENDS = (('CR LF', '\\r\\n'), ('LF', '\\n'), ('CR', '\\r'))
open(B + '/JS/mods/body.txt', 'w', newline='').write('\n'.join(LINES) + '\n')
js = 'var ok = 0;\n'
for code in AREAS:
    js += 'var mb = new MsgBase("%s"); if(!mb.open()) console.write("NO-AREA " + mb.error);\n' % AREAS[code]
    for name, e in ENDS: js += 'if(mb.save_msg({to: "All", from: "Robot", subject: "%s"}, %s)) ok++; else console.write(mb.error);\n' % (name, '"' + e.join(LINES) + '"')
    js += 'if(mb.save_msg_from_file({to: "All", from: "Robot", subject: "file"}, js.exec_dir + "body.txt")) ok++; else console.write(mb.error);\nmb.close();\n'
open(B + '/JS/mods/save.js', 'w').write(js + 'console.write("SAVED=" + ok + " ALL-DONE");\n')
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
    t = until(b'ALL-DONE'); check(b'SAVED=8 ' in t, 'all messages saved: %r' % t[-200:])
finally:
    a.close()
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
for area in AREAS:
    d = subprocess.check_output([SN, 'dump', B, str(area)]).decode('latin-1'); found = re.findall(r'subj=\[(.*?)\].*?\n(.*?)\n----\n', d, re.S)
    check([n for n, _ in found] == [n for n, _ in ENDS] + ['file'], 'area %d has each message once' % area)
    for n, text in found:
        got = text.split('\n'); check(got[:len(LINES)] == LINES, 'area %d, %s: the lines are kept: %r' % (area, n, got))
        if area == 2: check(any(l.startswith('--- PB-X') for l in got) and any(l.startswith(' * Origin: ') for l in got), 'area 2, %s: tear line and origin on lines of their own' % n)
print('%d failures' % fails); sys.exit(fails != 0)
