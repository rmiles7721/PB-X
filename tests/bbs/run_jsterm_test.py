#!/usr/bin/env python3
"""console.term_supports, console.autoterm and user.settings in the real pbx tell what the caller has, as in Synchronet (they said yes to everything, so
Flight Sim sent RIP graphics to everybody): a caller with ANSI, one without, one with RIP, one who turned IBM characters off.
run_jsterm_test.py pbx pbxtext smoke_import smoke_news theme-folder scratch"""
import os, re, shutil, socket, struct, subprocess, sys, time
PBX, TXT, SI, SN, TH, D = [os.path.abspath(a) for a in sys.argv[1:7]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; L = B + '/LANG/ENGLISH'
os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B])
os.makedirs(B + '/DATA', exist_ok=True); os.makedirs(L); os.makedirs(B + '/JS/mods')
shutil.copy(TH + '/ENGLISH.TXT', L); shutil.copytree(TH + '/MENUS', L + '/MENUS'); shutil.copytree(TH + '/TXTFILES', L + '/TXTFILES')
subprocess.check_call([TXT, 'txt2lang', L + '/ENGLISH.TXT', L + '/ENGLISH.PBL'], stdout=subprocess.DEVNULL)
open(L + '/MENUS/TOP.MNU', 'w', newline='').write('[Menu]\r\nPrompt = "PICK-ONE:"\r\nColor = 7\r\nHighlight = 3\r\nAttr = 0\r\nRIP = ""\r\n\r\n[Items]\r\n1 81 7 "show.js" "" terminals=255\r\n2 56 7 "TOGGLE" "" terminals=255\r\n')
open(B + '/LIMITS.PRO', 'wb').write(struct.pack('<Hhhh6sHBHHhh3x', 25, 60, 1000, 0, b'TEST', 0, 0, 1000, 0, 0, 60))
for n in (['Ann Ansi', 'secret99', '25', 'Ann', 'ansi'], ['Pat Plain', 'secret99', '25']): subprocess.check_call([SN, 'adduser', B, *n], stdout=subprocess.DEVNULL)
open(B + '/JS/mods/show.js', 'w').write("""var ANSI = 1<<1, COLOR = 1<<2, RIP = 1<<3, NOEX = 1<<15, PET = 1<<26, ICE = 1<<28, UTF8 = 1<<29, MOUSE = 1<<31;
var c = console, r = [c.term_supports(ANSI), c.term_supports(COLOR), c.term_supports(ANSI|COLOR), c.term_supports(RIP), c.term_supports(ANSI|RIP), c.term_supports(NOEX), c.term_supports(PET), c.term_supports(ICE), c.term_supports(UTF8), c.term_supports(MOUSE)];
console.write("<" + r.map(function(x) { return x === true ? "Y" : x === false ? "n" : "?"; }).join("") + " " + c.term_supports() + " " + c.term_supports(null) + " " + c.term_supports(undefined) + " " + c.autoterm + " " + user.settings + " " + [1, 2].map(function(n) { var u = new User(n); return u.alias.substr(0, 3) + "=" + u.settings; }).join(",") + ">ALL-DONE");
""")
fails = 0; OTHERS = []
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def call(name, rip=False, noibm=False):
    """what the script says to this caller"""
    a, b = socket.socketpair(); a.settimeout(.2); got = b''; end = time.time() + 40; step = 0; quiet = 0; seen = 0
    p = subprocess.Popen([PBX, '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], cwd=B, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
    STEPS = ((b'last name', name.encode() + b'\r'), (b'our password', b'secret99\r'), *(((b'PICK-ONE:', b'2\r'),) if noibm else ()), (b'PICK-ONE:', b'1\r'), (b'ALL-DONE', b''))
    try:
        while step < len(STEPS) and time.time() < end:
            try: x = a.recv(65536); quiet = 0
            except socket.timeout:
                quiet += 1
                if STEPS[step][0] == b'PICK-ONE:' and quiet % 5 == 0: a.sendall(b'\r')
                continue
            except OSError: break
            if not x: break
            got += x
            if b'\x1b[6n' in x: a.sendall(b'\x1b[24;80R')
            if rip and b'\x1b[!' in x: a.sendall(b'RIPSCRIP015400')
            while step < len(STEPS) and STEPS[step][0] in got[seen:]:
                seen = got.index(STEPS[step][0], seen) + len(STEPS[step][0]); a.sendall(STEPS[step][1]); step += 1
    finally:
        a.close()
        try: p.wait(20)
        except subprocess.TimeoutExpired: p.kill(); p.wait()
    m = re.search(rb'<([Yn?]{10} [^>]*)>', got)
    if not m: print(got[-500:])
    OTHERS.append(m[1].decode().split(' ', 6)[6] if m else ''); return ' '.join(m[1].decode().split(' ')[:6]) if m else ''
ALL = lambda f: ' '.join([str(f)] * 5)
r = call('Ann Ansi');       check(r == 'YYYnnnnnnn ' + ALL(6), 'ANSI: colours, no RIP: ' + r)
r = call('Pat Plain');      check(r == 'nnnnnnnnnn ' + ALL(0), 'no ANSI: nothing: ' + r)
r = call('Ann Ansi', True); check(r == 'YYYYYnnnnn ' + ALL(14), 'a RIP terminal: ' + r)
r = call('Ann Ansi', noibm=True); check(r == 'YYYnnYnnnn ' + ALL(6 | 1 << 15), 'IBM characters off: ' + r)
check(OTHERS[:3] == ['Ann=6,Pat=0', 'Ann=6,Pat=0', 'Ann=14,Pat=0'], 'user.settings of other users: ANSI as in the record: %r' % OTHERS)
print('%d failures' % fails); sys.exit(fails != 0)
