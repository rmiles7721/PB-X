#!/usr/bin/env python3
"""Names others see - user list (function 13), who's online (50), node messages (83), Telegram posts - in the real pbx, two callers:
run_userlist_test.py pbx pbxtext pbximport smoke_import smoke_news tgrelay.so mock_telegram.py theme-folder scratch
Everybody in here is made up."""
import hashlib, os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, PI, SI, SN, TG, MOCK, TH, D = [os.path.abspath(a) for a in sys.argv[1:10]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; M = D + '/mystic'; L = B + '/LANG/ENGLISH'
os.makedirs(M + '/data'); os.makedirs(D + '/mock')
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(B + '/ADDONS', exist_ok=True); shutil.copy(TG, B + '/ADDONS')
os.makedirs(L); shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' + ''.join(
    '%s 13 7 "%s" "" terminals=255\r\n' % x for x in (('1', ''), ('2', '/H'), ('3', '/S'), ('4', '/h /s'))) + '5 83 7 "2;Hello from &1." "" terminals=255\r\n6 50 7 "/H" "" terminals=255\r\n7 50 7 "" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))   # struct limits: the level of the callers
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def user(id, handle, real, pw):
    r = bytearray(1536)
    def s(o, t): r[o] = len(t); r[o + 1:o + 1 + len(t)] = t.encode()
    struct.pack_into('<i', r, 0, id); s(109, handle); s(140, real); s(202, 'Sampleton'); struct.pack_into('<h', r, 1006, 25)
    salt = hashlib.sha256(handle.encode()).digest(); r[8] = 2; struct.pack_into('<I', r, 9, 1000); r[13:45] = salt
    r[45:109] = hashlib.pbkdf2_hmac('sha512', hashlib.sha512(pw.encode()[:25]).digest(), salt, 1000, 64)
    return bytes(r)
open(M + '/data/users.dat', 'wb').write(user(1, 'Head Honcho', 'Sam Sysop', 'SysopPass1') + user(3, 'Mixer', 'Mia Mixed', 'MiXedCase9') + user(4, 'Long One', 'Lou Longpass', 'Another1'))
p = subprocess.run([PI, '-D' + B, 'users', M], stdout=subprocess.PIPE, stderr=subprocess.STDOUT); check(p.returncode == 0, 'import')
s = socket.socket(); s.bind(('127.0.0.1', 0)); port = s.getsockname()[1]; s.close()
for d in (B, B + '/DATA'):
    ini = d + '/PBX.INI'; old = open(ini).read() if os.path.exists(ini) else ''
    if old or d.endswith('DATA'): open(ini, 'w').write(old + '\n[Addons]\nLoad = TGRELAY\n[Telegram]\nConfig = %s/tg.cfg\nApiBase = http://127.0.0.1:%d\n' % (D, port))
open(D + '/tg.cfg', 'w').write('telegram_enabled = yes\ntelegram_token = T\ntelegram_chat = -1\nlogon_text = {user} on\nlogoff_text = {user} off\n')
mock = subprocess.Popen([sys.executable, MOCK, str(port), D + '/mock'])
ASK, MENU = b'Enter name to search for', b'PICK-ONE:'
class Caller:
    def __init__(s, node, name, pw):
        s.a, b = socket.socketpair(); s.got = b''; s.a.settimeout(.2)
        s.p = subprocess.Popen([PBX, '-D' + B, '-N%d' % node, '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
        s.until(b'last name'); s.a.sendall(name + b'\r'); s.until(b'our password'); s.a.sendall(pw + b'\r')
        check(s.until(MENU, True) != b'', '%s logged in' % name.decode())
    def until(s, t, enter=False):
        """everything up to t; enter: Enter for what waits on the way"""
        quiet, end = 0, time.time() + 15
        while t not in s.got and time.time() < end:
            try: x = s.a.recv(65536); quiet = 0
            except socket.timeout:
                quiet += 1
                if enter and quiet % 5 == 0: s.a.sendall(b'\r')
                continue
            except OSError: break
            if not x: break
            s.got += x
            if b'\x1b[6n' in x: s.a.sendall(b'\x1b[24;80R')
        if t not in s.got: print('no %r in %r' % (t, s.got[-600:])); s.got = b''; return b''
        r, s.got = s.got.split(t, 1); return r
    def key(s, k, then=MENU): s.a.sendall(k + b'\r'); return s.until(then, then == MENU)
    def bye(s):
        s.a.close()
        try: s.p.wait(20)
        except subprocess.TimeoutExpired: s.p.kill(); s.p.wait()
SYSOP = lambda t: b'Sam Sysop' in t or b'Head Honcho' in t      # cfg.discrete: in no list
mia = lou = None
try:
    mia = Caller(1, b'Mia Mixed', b'MiXedCase9')
    t = mia.key(b'1'); check(ASK not in t and b'Mia Mixed' in t and b'Lou Longpass' in t and not SYSOP(t), 'no option: everyone, no question')
    t = mia.key(b'2'); check(ASK not in t and b'Mixer' in t and b'Long One' in t and b'Lou Longpass' not in t and not SYSOP(t), '/H: handles, no question, no hidden sysop')
    mia.key(b'3', ASK); t = mia.key(b'longpass'); check(b'Lou Longpass' in t and b'Mia Mixed' not in t, '/S asks and finds')
    mia.key(b'4', ASK); t = mia.key(b'mixer'); check(b'Mixer' in t and b'Long One' not in t and b'Mia Mixed' not in t, '/h /s finds a handle')
    # the look: USERLIST.INI of the theme, read again each time
    ini = lambda t: open(L + '/TXTFILES/USERLIST.INI', 'wb').write(t.replace('\n', '\r\n').encode('cp437'))
    plain = lambda t: re.sub(rb'\x1b\[[\d;?]*[A-Za-z]', b'', t).decode('cp437').replace('\r', '')
    t = plain(mia.key(b'2')); check('Last call' in t and re.search(r'(?m)^Mixer {26}Sampleton {11}.*, \d\d:\d\d +\d+ TEST$', t), "the ENGLISH theme's own file")
    ini('[List]\nHead1=|12CALLERS OF |BN\nHead3="  third"\nRow=|10<{name,8}|{City,5}|{calls,4}|{level}|{id}|{nosuch}>\nRow2="   {count,3}. {posts}/{uploads}/{downloads} {dd}.{mm}.{yy} {mon} {first} {time}"\nFoot1=|14{count} in all\nFoot2=\nPause="|09Go on? "\n')
    t = mia.key(b'2', b'Go on? '); r = plain(t)
    check('CALLERS OF ' in r and '\n\n  third\n' in r and 'End of list' not in r and 'User Name' not in r, 'head: its own lines, one left out is empty')
    check(re.search(r'\n<Mixer   \|Sampl\| +\d+\|25\|TEST\|\{nosuch\}>\n +1\. \d+/0/0 ', r) and '\n<Long One|Sampl|' in r and re.search(r'\n +2\. ', r), 'rows: two lines, widths, an unknown field stays in sight')
    check('\n2 in all\n' in r, 'foot: how many'); check(b'\x1b[' in t and b'|1' not in t, 'colours'); mia.a.sendall(b'\r'); check(mia.until(MENU) != b'', 'the pause waits for Enter')
    ini('[List]\nHeader=ULHEAD\nFooter=NOTHERE\nRow=' + ''.join('{%s}/' % f for f in 'name city calls level id posts uploads downloads dd mm yy mon time date first count'.split()) + '\nFoot1=after\n')
    open(L + '/TXTFILES/ULHEAD.ANS', 'wb').write(b'THE SCREEN\r\n'); r = plain(mia.key(b'2'))
    check('THE SCREEN\n' in r and 'after' in r, 'a screen over the list; Foot1 when the Footer screen is missing'); check('{first}/{count}/' in r and 'Mixer/Sampleton/' in r, 'more than 14 fields in a line')
    ini('[List]\nHead1=no row\n'); r = plain(mia.key(b'2')); check('User Name' in r and 'Mixer' in r and 'no row' not in r, 'no Row: the language prompts')
    os.remove(L + '/TXTFILES/USERLIST.INI'); r = plain(mia.key(b'2')); check('User Name' in r and 'Mixer' in r and 'End of list' in r, 'no file: the language prompts')
    log = ''.join(open(os.path.join(d, f), errors='replace').read() for d, _, n in os.walk(B) for f in n if d.endswith('LOGS'))
    check(all(log.count(x) == 1 for x in ('no such field: {nosuch}', 'no screen NOTHERE', 'has no Row')), 'the log says what is wrong, once')
    lou = Caller(2, b'Lou Longpass', b'Another1')
    t = mia.key(b'6'); check(b'Long One' in t and b'Lou Longpass' not in t, "who's online /H")
    t = mia.key(b'7'); check(b'Lou Longpass' in t, "who's online")
    mia.key(b'5'); lou.a.sendall(b'\r'); t = lou.until(b'Hello from Mixer.'); check(b'Mixer' in t and b'Mia' not in t, 'node message: from the handle')
    t = lou.until(b'go on'); check(b'eply' in t and b'hat' not in t, 'no ChatKey: only Reply'); lou.a.sendall(b'R'); time.sleep(1); lou.a.sendall(b'Back to you\r'); lou.until(MENU, True)
    mia.a.sendall(b'\r'); t = mia.until(b'Back to you'); check(b'Long One' in t and b'Lou' not in t, 'the reply arrives, from the handle'); mia.until(MENU, True)
    # C under a node message: [NodeMsg] ChatKey
    PI = B + '/DATA/PBX.INI'; base = open(PI).read(); SENT = D + '/mock/sent.txt'; GROUP = b'our Telegram group.'
    def told(key, more='', load='TGRELAY'):
        open(PI, 'w').write(base.replace('Load = TGRELAY', 'Load = ' + load) + '\n[NodeMsg]\nChatKey = %s\n%s\n' % (key, more)); mia.key(b'5'); lou.a.sendall(b'\r')
        lou.until(b'Hello from Mixer.'); return lou.until(b'Enter')
    def c_is_nothing(what):
        lou.a.sendall(b'C'); time.sleep(.7); lou.a.sendall(b'\r'); r = lou.until(MENU, True); check(GROUP not in r and b'aging' not in r and b'reason' not in r, what)
    for key, more, load, what in (('Nothing', '', 'TGRELAY', 'Nothing'), ('Rubbish', '', 'TGRELAY', 'an unknown word'), ('Telegram', '', 'WEATHER', 'Telegram without the add-on'),
                                  ('Telegram', 'TelegramLevel = 26', 'TGRELAY', 'Telegram below the level')):
        check(b'hat' not in told(key, more, load), what + ': no C'); c_is_nothing(what + ': C does nothing')
    check(b'hat on Telegram' in re.sub(rb'\x1b\[[0-9;]*m', b'', told('telegram')), 'Telegram: C is there'); lou.a.sendall(b'C'); check(lou.until(GROUP) != b'', 'Telegram: where it goes'); time.sleep(.5)
    lou.a.sendall(b'Anybody there?\r'); check(lou.until(b'It is on Telegram') != b'', 'Telegram: sent'); lou.until(MENU, True)
    check('-1|[BBS] Long One: Anybody there?' in open(SENT).read(), 'Telegram: the group gets the handle and the line')
    told('Telegram'); n = len(open(SENT).read()); lou.a.sendall(b'C'); lou.until(GROUP); time.sleep(.5); lou.a.sendall(b'\r'); lou.until(MENU, True); check(len(open(SENT).read()) == n, 'Telegram: an empty line sends nothing')
    told('Telegram', 'TelegramDoor = *Q*N/bin/sh -c "echo DOOR {theme} *$ >%s/door.txt"' % D); lou.a.sendall(b'C'); lou.until(MENU, True)
    check(os.path.exists(D + '/door.txt') and open(D + '/door.txt').read() == 'DOOR english Long_One\n', 'Telegram: the chat door instead, with theme and handle')
    t = re.sub(rb'\x1b\[[0-9;]*m', b'', told('Page')); check(b'hat with sysop' in t, 'Page: C is there'); lou.a.sendall(b'C'); t = lou.until(MENU, True); check(len(t) > 20 and GROUP not in t, 'Page: the sysop is paged')
    mock.terminate(); mock.wait(); told('Telegram'); lou.a.sendall(b'C'); lou.until(GROUP); time.sleep(.5); lou.a.sendall(b'Lost\r'); check(lou.until(b'take it') != b'', 'Telegram is down: the caller is told'); lou.until(MENU, True)
    mock = subprocess.Popen([sys.executable, MOCK, str(port), D + '/mock']); time.sleep(1); open(PI, 'w').write(base)
    mia.bye(); lou.a.sendall(b'\r'); t = lou.until(MENU, True) + lou.key(b''); check(b'Mixer' in t and b'Mia' not in t, 'logout alert: the handle')
finally:
    for c in (mia, lou):
        if c: c.bye()
    mock.terminate()
sent = open(D + '/mock/sent.txt', encoding='utf-8').read() if os.path.exists(D + '/mock/sent.txt') else ''
sent = sent.replace('-1|[BBS] Long One: Anybody there?\n', ''); check(sent.split() == '-1|Mixer on -1|Long One on -1|Mixer off -1|Long One off'.split(), 'Telegram: the handle at logon and logoff'); check('Mia' not in sent and 'Lou' not in sent, 'Telegram: no real name')
print('%d failures' % fails); sys.exit(fails != 0)
