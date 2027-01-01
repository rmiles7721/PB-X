#!/usr/bin/env python3
"""|IW## in a prompt: the box of the next answer is ## places wide and leaves the picture beside it alone, the answer can be as long as before.
run_inputbox_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch
Everybody in here is made up."""
import os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True)
L = B + '/LANG/ENGLISH'; os.makedirs(L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
text = open(TH + '/ENGLISH.TXT', encoding='latin-1', newline='').read()
LONG = 'Bartholomew Featherstonehaugh'; PASS = 'correct-horse-battery'      # 29 and 21 characters
subprocess.check_call([SN, 'adduser', B, LONG, PASS, '100', '', 'ansi'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 69 7 "" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 100, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
def theme(name, pw):
    t = text
    for n, p in (('000', name), ('002', pw)): t, k = re.subn(r'(?m)^(%s .*?"" )".*"' % n, lambda m: m[1] + '"' + p + '"', t, count=1); assert k == 1
    open(L + '/ENGLISH.TXT', 'w', encoding='latin-1', newline='').write(t); subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
class Line:
    """the line the cursor is on"""
    def __init__(s): s.new(); s.keep = 0
    def new(s): s.t = [' '] * 200; s.x = 0
    def feed(s, d):
        for m in re.finditer(r'\x1b\[([\d;?]*)([A-Za-z])|([^\x1b])', d):
            n = int(m[1]) if m[1] and m[1].isdigit() else 1
            if m[2] == 'D': s.x = max(0, s.x - n)
            elif m[2] == 'C': s.x += n
            elif m[2] == 'G': s.x = n - 1
            elif m[2] == 'H': s.x = int(m[1].split(';')[1]) - 1 if ';' in m[1] else 0
            elif m[2] == 's': s.keep = s.x
            elif m[2] == 'u': s.x = s.keep
            elif m[2] == 'J': s.new()
            elif m[2] == 'K': s.t[s.x:] = [' '] * (200 - s.x)
            elif m[3] == '\n': s.new()
            elif m[3] == '\r': s.x = 0
            elif m[3] == '\b': s.x = max(0, s.x - 1)
            elif m[3] and m[3] >= ' ': s.t[s.x] = m[3]; s.x += 1
    def text(s): return ''.join(s.t).rstrip()
class Call:
    def __init__(s):
        s.a, b = socket.socketpair(); s.a.settimeout(.2); s.l = Line(); s.raw = ''
        s.p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
    def more(s):
        try: x = s.a.recv(65536)
        except socket.timeout: return False
        except OSError: return None
        x = x.decode('latin-1'); s.raw += x; s.l.feed(x)
        if '\x1b[!' in x: s.a.sendall(b'\x1b[?1;2c')
        return bool(x) or None
    def until(s, want, enter=False):
        end = time.time() + 20; quiet = 0
        while want not in s.raw and time.time() < end:
            r = s.more()
            if r is None: break
            quiet = 0 if r else quiet + 1
            if enter and quiet and quiet % 5 == 0: s.a.sendall(b'\r')
        ok = want in s.raw; s.raw = ''
        if not ok: print('no %r, the line is %r' % (want, s.l.text()))
        while s.more(): pass
        return ok
    def type(s, t):
        s.a.sendall(t.encode())
        while s.more(): pass
    def end(s):
        s.a.close()
        try: s.p.wait(20)
        except subprocess.TimeoutExpired: s.p.kill(); s.p.wait()
# a picture of xxxx from column 21 on the line of the prompt; the box begins at 11, after the blank that ends every prompt
def prompt(word, code): return word.ljust(9, '.') + '|SS|[X21' + 'x' * 40 + '|RS' + code
theme(prompt('NAME', '|IW10'), prompt('PASS', '|IW10')); c = Call()
try:
    check(c.until('xxxx'), 'the name is asked'); pic = 'x' * 40
    check(c.l.text()[20:] == pic and c.l.x == 10, 'the picture beside the box stays: %r' % c.l.text())
    c.type(LONG); t = c.l.text()
    check(t[20:] == pic, '29 characters typed: still there: %r' % t)
    check(t[10:20].strip() and LONG.endswith(t[10:20].strip()), 'the box shows the end of the name: %r' % t[10:20])
    c.type('xy\b\b\b\b\b\b\b\b\b\b'); t = c.l.text(); check(t[20:] == pic and LONG[:-8].endswith(t[10:20].strip()), 'and after ten times Backspace: %r' % t[10:20])
    c.type(LONG[-8:]); c.raw = ''; c.a.sendall(b'\r'); check(c.until('xxxx'), 'the whole name was taken: the password is asked')
    c.type(PASS); t = c.l.text(); check(t[20:] == pic and len(set(t[10:20].strip())) == 1, 'the password in its box: %r' % t)
    c.raw = ''; c.a.sendall(b'\r'); check(c.until('PICK-ONE:', True), 'all 21 characters of it were taken: logged in')
finally: c.end()
theme(prompt('NAME', '|IW10'), prompt('PASS', '')); c = Call()
try:
    c.until('xxxx'); c.type(LONG); c.raw = ''; c.a.sendall(b'\r'); c.until('xxxx'); t = c.l.text()
    check(t[20:].lstrip() == 'x' * 25 and t[10:35].strip() == '', 'it counts once: the password has its 25 places again: %r' % t)
finally: c.end()
theme(prompt('NAME', '|IW50'), prompt('PASS', '')); c = Call()
try: c.until('xxxx'); t = c.l.text(); check(t[10:45].strip() == '' and t[45:] == 'x' * 15, 'a number above the longest answer: 35 places: %r' % t)
finally: c.end()
theme(prompt('NAME', '|IW01'), prompt('PASS', '')); c = Call()
try:
    c.until('xxxx'); c.type(LONG); t = c.l.text(); check(t[14:] == ' ' * 6 + pic and LONG.endswith(t[10:14].strip()), 'less than 4 is 4: %r' % t)
    c.raw = ''; c.a.sendall(b'\r'); check(c.until('xxxx'), 'and the whole name was taken')
finally: c.end()
print('%d failures' % fails); sys.exit(fails != 0)
