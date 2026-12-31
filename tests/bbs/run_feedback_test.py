#!/usr/bin/env python3
"""Messages written with ProBoard's own functions (27, the reply in 23) in the real pbx: the editor of the message center, saved,
aborted, kept as a draft; netmail; a message after wrong passwords; a caller without ANSI and a sysop with an external editor still get the old ones.
run_feedback_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch
Everybody in here is made up."""
import os, re, shutil, socket, struct, subprocess, sys, time, zlib
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L)
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
open(L + '/TXTFILES/MSG_EDITOR.INI', 'w').write('[Prompts]\r\nstr7 = "?ACSF |#V#2#28#7# Editor Commands #C-Continue Message,S-Save Message,A-Abort Message,F-Save as draft,-#"\r\n')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
ITEMS = ((1, 27, '1 /T=\\x22Sam Sysop\\x22'), (2, 23, '1'), (3, 27, '2 /T=\\x22Sam Sysop\\x22 /N=1:2/3'), (4, 82, 'drafts'), ('A', 21, 'ON /Q'), ('B', 21, 'OFF /Q'))
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n' + ''.join('%s %d 7 "%s" "" terminals=255\r\n' % i for i in ITEMS))
open(B + '/DATA/FTN.INI', 'w').write('[Link 1:2/3]\r\nName = Test Board\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
subprocess.check_call([SN, 'adduser', B, 'Mia Mixed', 'secret99', '25'], stdout=subprocess.DEVNULL)
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
low = lambda t: bytes(c + 32 if 65 <= c <= 90 else c for c in t.encode())
crc = lambda t: zlib.crc32(low(t)) ^ 0xFFFFFFFF
def base(path, msgs, lastread=None, first=1):
    """a JAM area; msgs: (to, private, deleted)"""
    hr = bytearray(struct.pack('<4sIIIII1000x', b'JAM\0', 1, 1, len(msgs), 0xFFFFFFFF, first)); dx = bytearray(); dt = bytearray()
    for i, (to, pvt, gone) in enumerate(msgs):
        sf = b''.join(struct.pack('<HHI', k, 0, len(v)) + v for k, v in ((2, b'Pat Poster'), (3, to.encode()), (6, b'Subject %d' % i), (4, b'1:2/3 %08x' % i), (2001, b'1/2 3 4 ' * 20)))
        dx += struct.pack('<II', 0xFFFFFFFF if gone else crc(to), len(hr))
        hr += struct.pack('<4sHHIIIIIIIIIIIIIIIII', b'JAM\0', 1, 0, len(sf), 0, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0, 0, 1750000000, 0, 1750000000, first + i,
                          0x00800000 | (4 if pvt else 0) | (0x80000000 if gone else 0), 0, len(dt), 6, 0xFFFFFFFF, 0) + sf
        dt += b'Hello\r'
    for e, b in (('.JHR', hr), ('.JDX', dx), ('.JDT', dt)): open(path + e, 'wb').write(b)
    open(path + '.JLR', 'wb').write(struct.pack('<IIII', crc('Someone Else'), 5, 9999999, 9999999) + (b'' if lastread is None else struct.pack('<IIII', crc('Mia Mixed'), crc('Mia Mixed'), lastread, lastread)))
rec = open(B + '/MESSAGES.PB', 'rb').read(); rec = rec[:len(rec) // 2]; m = b''
for i, (name, kind) in enumerate((('Sysop Messages', 0), ('Netmail', 1)), 1):
    r = bytearray(rec); struct.pack_into('<HH', r, 0, i, i); r[4:85] = name.encode().ljust(81, b'\0'); r[85] = 1; r[86] = kind
    r[88:169] = ('C:\\PB\\JAM\\A%d' % i).encode().ljust(81, b'\0'); struct.pack_into('<H', r, 170, 0); struct.pack_into('<H', r, 190, 255); m += bytes(r)
    base(B + '/JAM/A%d' % i, [('Mia Mixed', 0, 0)] if i == 1 else [])
open(B + '/MESSAGES.PB', 'wb').write(m)
MENU = b'PICK-ONE:'
a = p = None; got = b''
def call(password=b'secret99'):
    global a, p, got
    got = b''; a, b = socket.socketpair(); a.settimeout(.2)
    p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
    until(b'last name'); a.sendall(b'Mia Mixed\r'); until(b'our password'); a.sendall(password + b'\r')
    if password != b'secret99': return
    check(until(MENU, True, 30) != b'', 'logged in')
def bye():
    a.close()
    try: p.wait(20)
    except subprocess.TimeoutExpired: p.kill(); p.wait()
def until(t, enter=False, secs=15):
    global got
    quiet, end = 0, time.time() + secs
    while not re.search(t, got, re.S) and time.time() < end:
        try: x = a.recv(65536); quiet = 0
        except socket.timeout:
            quiet += 1
            if enter and quiet % 5 == 0: a.sendall(b'\r')
            continue
        except OSError: break
        if not x: break
        got += x
        if b'\x1b[6n' in x: a.sendall(b'\x1b[24;80R')
    m = re.search(t, got, re.S)
    if not m: print('no %r in %r' % (t, got[-600:])); sys.exit('stopped: the board never showed that')
    r, got = got[:m.end()], got[m.end():]; return r
ANSI = re.compile(rb'\x1b\[[\d;]*[A-Za-z]')
text = lambda n: open(B + '/JAM/A%d.JDT' % n, 'rb').read()
heads = lambda n: open(B + '/JAM/A%d.JHR' % n, 'rb').read()
drafts = lambda: [os.path.join(q, f) for q, _, fs in os.walk(B) if q.upper().endswith('DRAFTS') for f in fs]
EDITOR = rb'To: (?:\x1b\[[\d;]*m)*Sam Sysop.*?Subj: (?:\x1b\[[\d;]*m)*%s'
def write(k, subj):
    a.sendall(b'%s\r' % k)
    if k == b'3':
        for q in (b'crash', b'Attach'): until(q); keys(b'N')
    until(b'(?i)subject'); a.sendall(subj + b'\r'); return until(EDITOR % subj)
def keys(k): time.sleep(.6); a.sendall(k)
try:
    call(); a.sendall(b'A\r'); until(MENU, True)
    check(write(b'1', b'One') != b'', 'feedback: the message center editor'); keys(b'First words'); keys(b'\x1a'); until(MENU, True)
    check(b'First words' in text(1) and b'One' in heads(1), 'saved')
    n = len(heads(1)); write(b'1', b'Two'); keys(b'Second words'); keys(b'\x1b'); keys(b'A'); until(MENU, True)
    check(len(heads(1)) == n and not drafts(), 'aborted: nothing saved')
    write(b'1', b'Three'); keys(b'Third words'); keys(b'\x1b'); keys(b'F'); keys(b'Y'); until(MENU, True)
    d = drafts(); t = open(d[0]).read() if d else ''; check(len(heads(1)) == n and 'Area=1' in t and 'To=Sam Sysop' in t and 'Third words' in t, 'a draft, for the right area and name: %r' % t)
    write(b'3', b'Net'); keys(b'Net words'); keys(b'\x1b'); t = until(b'Abort'); check(b'draft' not in t, 'netmail: no draft offered'); keys(b'S'); until(MENU, True); check(b'Net words' in text(2), 'netmail saved')
    a.sendall(b'2\r'); until(b'elected'); keys(b'F'); until(b'first'); keys(b'\r'); until(b'Wait after'); keys(b'Y'); until(b'Hello'); keys(b'R'); until(b'(?i)change'); keys(b'N')
    t = until(rb'Pat Poster.*?Subject 0.*?Hello'); check(t != b'', 'reply: the editor, with the quote'); keys(b'\x1b[F'); keys(b'\x1a'); time.sleep(2); a.sendall(b'S'); until(MENU, True)
    check(text(1).count(b'Hello') == 2, 'the reply is saved, with the quote')
    a.sendall(b'B\r'); until(MENU, True); a.sendall(b'1\r'); until(b'(?i)subject'); a.sendall(b'Plain\r'); keys(b'Plain words\r'); keys(b'\r'); keys(b'S'); until(MENU, True)
    check(b'Plain words' in text(1), 'without ANSI: the line editor')
    bye(); c = bytearray(open(B + '/CONFIG.PRO', 'rb').read()); c[361:422] = b'@NOSUCH'.ljust(61, b'\0'); open(B + '/CONFIG.PRO', 'wb').write(c)
    call(); a.sendall(b'A\r'); until(MENU, True); a.sendall(b'1\r'); until(b'(?i)subject'); a.sendall(b'Own\r'); keys(b'\r'); t = until(b'Command'); check(t != b'' and not re.search(EDITOR % b'Own', t, re.S), 'an external editor set by the sysop: the old way')
    bye(); c[361:422] = bytes(61); struct.pack_into('<h', c, 1350, 1); open(B + '/CONFIG.PRO', 'wb').write(c); call(b'wrong')
    while b'message for' not in until(rb'our password|message for the sysop'): keys(b'wrong\r')
    keys(b'Y'); until(b'(?i)subject'); a.sendall(b'Help\r'); until(EDITOR % b'Help'); keys(b'Locked out'); keys(b'\x1b')
    t = until(b'Abort'); check(b'draft' not in t, 'wrong password, a message to the sysop: the same editor, no draft offered'); keys(b'S'); until(b'Hanging up', True)
    check(b'Locked out' in text(1), 'and it is saved')
finally: bye()
print('%d failures' % fails); sys.exit(fails != 0)
