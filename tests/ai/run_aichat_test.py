#!/usr/bin/env python3
"""The screen of the AI chats (function 100) in the real pbx, with a stand-in for the bridge to Claude: an empty screen, the theme's
heading AI_CLAUDE that stays while the chat scrolls, and the whole screen back at the end.
run_aichat_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch [--save folder]
--save: what the caller's terminal got, for a picture.  Everybody in here is made up."""
import json, os, re, shutil, socket, struct, subprocess, sys, threading, time
SAVE = None
if '--save' in sys.argv: i = sys.argv.index('--save'); SAVE = os.path.abspath(sys.argv[i + 1]); del sys.argv[i:i + 2]
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'; C = B + '/CHAT'
os.makedirs(D); run = lambda *a: subprocess.check_call(a, stdout=subprocess.DEVNULL)
run(SN, 'setup', B); run(SI, 'board', B)
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L); [os.makedirs(C + x) for x in ('/req', '/resp')]
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
run(TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL')
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 100 7 "Claude" "" terminals=255\r\n2 100 7 "Other One" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
ini = next((p for p in (B + '/DATA/PBX.INI', B + '/PBX.INI') if os.path.exists(p)), B + '/DATA/PBX.INI')
open(ini, 'a').write(''.join('\n[AI %d]\nEnabled = Yes\nName = %s\nKind = Claude\nMinLevel = 20\nFolder = C:\\PB\\CHAT\n' % x for x in ((1, 'Claude'), (2, 'Other One'))))
for n, t in (('Mia Mixed', 'ansi'), ('Pat Plain', '')): run(SN, 'adduser', B, n, 'secret99', '25', '', *([t] if t else []))
fails = 0; stop = False
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def bridge():
    while not stop:
        open(C + '/bridge-heartbeat.txt', 'w').close()
        for f in os.listdir(C + '/req'):
            if not f.endswith('.json'): continue
            m = json.load(open(C + '/req/' + f)); os.remove(C + '/req/' + f); t = m.get('text', '')
            json.dump(dict(id=m['id'], text='\n'.join('Line %d of the answer' % i for i in range(1, 41)) if t == 'long' else 'You said: ' + t), open(C + '/x', 'w')); os.rename(C + '/x', C + '/resp/' + f)
        time.sleep(.1)
threading.Thread(target=bridge, daemon=True).start()
MENU = b'PICK-ONE:'; ANSI = re.compile(rb'\x1b\[[\d;]*[A-Za-z]'); plain = lambda t: ANSI.sub(b'', t)
class Call:
    def __init__(s, name, cols=80):
        s.a, b = socket.socketpair(); s.a.settimeout(.2); s.got = s.all = b''; s.cols = cols
        s.p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=dict(os.environ)); b.close()
        s.until(b'last name'); s.send(name + '\r'); s.until(b'our password'); s.send('secret99\r'); check(s.until(MENU, True, 30) != b'', name + ' logged in')
    def send(s, t): s.a.sendall(t.encode())
    def until(s, t, enter=False, secs=15):
        quiet, end = 0, time.time() + secs
        while not re.search(t, s.got) and time.time() < end:
            try: x = s.a.recv(65536); quiet = 0
            except socket.timeout:
                quiet += 1
                if enter and quiet % 5 == 0: s.a.sendall(b'\r')
                continue
            except OSError: break
            if not x: break
            s.got += x; s.all += x
            if b'\x1b[6n' in x: s.a.sendall(b'\x1b[24;%dR' % s.cols)
        m = re.search(t, s.got)
        if not m: print('no %r in %r' % (t, s.got[-600:])); s.got = b''; return b''
        r, s.got = s.got[:m.end()], s.got[m.end():]; return r
    def end(s): s.a.close(); s.p.wait(20)
YOU = rb'Mia Mixed[^>]*> ?(?:\x1b\[[\d;]*m)*'
try:
    c = Call('Mia Mixed'); head = open(L + '/TXTFILES/AI_CLAUDE.ANS', 'rb').read(); n = head.count(b'\x1b[', 0) and max(int(x) for x in re.findall(rb'\x1b\[(\d+);1H', head)) + 1
    start = len(c.all); c.send('1\r'); r = c.until(YOU)
    check(b'\x1b[2J' in r and b'starts over' in r[r.index(b'\x1b[2J'):], 'an empty screen, then the theme\'s heading')
    m = re.search(rb'\x1b\[(\d+);(\d+)r\x1b\[(\d+);1H', r); check(m is not None and int(m[1]) == int(m[3]) == n, 'the %d lines of the heading stay: %r' % (n - 1, m and m[0]))
    check(b'Type a message' not in r, 'not the built-in help too')
    c.send('hello\r'); r = c.until(YOU); check(b'You said: hello' in r, 'an answer')
    c.send('long\r'); r = c.until(rb'More \[|Mia Mixed[^>]*>'); k = len(re.findall(rb'Line \d+ of', r)); room = int(m[2]) - n + 1 if m else 0
    check(0 < k <= room - 1, 'a long answer stops before the top of it is gone: %d lines, room for %d' % (k, room))
    c.send('C'); r = c.until(YOU); check(b'Line 40' in r and b'\x1b[2J' not in r, 'and goes on')
    if SAVE: os.makedirs(SAVE, exist_ok=True); open(SAVE + '/chat.bin', 'wb').write(c.all[start:])
    c.send('/q\r'); r = c.until(MENU, True); check(b'\x1b[r' in r, '/q: the whole screen scrolls again')
    c.send('2\r'); r = c.until(YOU); i = r.find(b'\x1b[2J'); check(i >= 0 and re.search(rb'Other One.*Type a message', r[i:], re.S) is not None and re.search(rb'\x1b\[\d+;\d+r', r), 'a chat without a screen: empty screen, the built-in heading')
    t0 = time.time(); c.end(); check(time.time() - t0 < 15, 'hung up in a chat: pbx ends')
    c = Call('Pat Plain'); c.send('1\r'); r = c.until(rb'Pat Plain> ?'); check(b'Claude' in r and b'/new' in r and b'\x1b' not in r, 'plain text: no codes: %r' % r[-200:])
    c.send('/q\r'); r = c.until(MENU, True); check(b'\x1b' not in r, 'nor at the end'); c.end()
finally: stop = True
print('%d failed' % fails); sys.exit(1 if fails else 0)
