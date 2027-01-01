#!/usr/bin/env python3
"""FileBase: a new description keeps the date, size and counter in the list.  MsgBase.save_msg and save_msg_from_file of a JavaScript module (function 81) in the real pbx: the line ends of the text stay,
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
os.makedirs(B + '/F1'); FB = B + '/F1/FILES.BBS'
open(FB, 'wb').write(b'GEMS.ZIP 01-01-2027  29767196 [7] Gems\r\n+more\r\nOLD.ZIP      [3] Old\r\nTEN.ZIP 10 games\r\n')
for n, when in (('GEMS.ZIP', 0), ('OLD.ZIP', 400 * 86400), ('TEN.ZIP', -3600)): open(B + '/F1/' + n, 'w').write('x'); os.utime(B + '/F1/' + n, (time.time() + when,) * 2)
open(B + '/FILECFG.PRO', 'wb').write(struct.pack('<80s80s80sH24x', b'Games', b'', b'C:\\PB\\F1\\', 0))
js += '''var fb = new FileBase("games"); if(!fb.open()) console.write("NO-FILES " + fb.error);
var l = ["GEMS.ZIP", "OLD.ZIP", "TEN.ZIP"].map(function(n) { var f = fb.get(n); return f.desc + "/" + f.times_downloaded; });
console.write("FILES=" + l.join(";") + "=\\r\\n");
console.write("NEW=" + fb.get_list("*", 0, 1000).map(function(f) { return f.name; }).join(";") + "=\\r\\n");
fb.update("GEMS.ZIP", {desc: "New gems"}); fb.update("OLD.ZIP", {desc: "Older"}); fb.update("TEN.ZIP", {desc: "Eleven"}); fb.close();
'''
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
    check(b'FILES=Gems/7;Old/3;10 games/0=' in t, 'descriptions and counters of files: %r' % t[-300:])
    check(b'NEW=GEMS.ZIP;TEN.ZIP=' in t, 'a file dated in the future is not new: %r' % t[-300:])
    l = open(FB, 'rb').read(); check(l == b'GEMS.ZIP     01-01-2027  29767196 [7] New gems\r\n+more\r\nOLD.ZIP      [3] Older\r\nTEN.ZIP      Eleven\r\n', 'the list keeps date, size and counter: %r' % l)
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
