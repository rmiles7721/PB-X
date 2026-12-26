#!/usr/bin/env python3
"""pbxpost and newfann.py: run_post_test.py pbxpost smoke_news newfann.py scratch"""
import os, shutil, struct, subprocess, sys
POST, SN, NF, D = [os.path.abspath(a) for a in sys.argv[1:5]]
shutil.rmtree(D, ignore_errors=True); os.makedirs(D); B = D + '/pb'
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)
def run(*a):
    r = subprocess.run([POST, '-D' + B] + list(a), stdout=subprocess.PIPE, stderr=subprocess.STDOUT); return r.returncode, r.stdout.decode('cp437')
os.makedirs(B + '/F1')
open(B + '/F1/A.ZIP', 'wb').write(b'x' * 3000)
open(B + '/F1/FILES.BBS', 'wb').write(b'A.ZIP  [3] First file\r\n+ more |04of it\r\n+[Uploader: Joe]\r\nGONE.ZIP not here\r\n')
z = lambda t, n: t.encode().ljust(n, b'\0')
open(B + '/FILECFG.PRO', 'wb').write(z('Games', 80) + z('', 80) + z('C:\\PB\\F1\\', 80) + struct.pack('<H4sBhhBB4sBB4sB2s', 10, b'', 0, 0, 0, 0, 0, b'\0' * 4, 1, 0, b'', 1, b''))
rc, t = run('areas'); msg = [l.split('|') for l in t.splitlines() if l.startswith('msg|')]
check(rc == 0 and msg and t.startswith('file|1|Games|'), 'areas ' + t)
area = msg[0][1]
everything = lambda: b''.join(open(os.path.join(p, f), 'rb').read() for p, _, fs in os.walk(B) for f in fs if f.upper().endswith(('.JDT', '.SQD', 'MSGTXT.BBS', '.JHR', '.MSG')))
open(B + '/AD.ANS', 'wb').write(b'\x1b[1;31mBig ad\x1b[0m\n\x01MSGID: fake\n\xdb\xdb\r\n\x1aSAUCE00')
with open(B + '/PBX.INI', 'a') as f:
    f.write('\n[Post 1]\nName = Weekly ad\nFile = C:\\PB\\AD.ANS\nAreas = %s, 999\nFrom = Shadow\nSubject = [ANSI] ad {date}\n[Post 2]\nName = Off\nEnabled = No\nFile = C:\\PB\\AD.ANS\nAreas = %s\nSubject = Second\n' % (area, area))
rc, t = run('ads'); check(rc == 1 and 'posted "[ANSI] ad 2' in t and 'no message area 999' in t and 'Second' not in t, 'ads ' + t)
e = everything(); check(b'\x1b[1;31mBig ad' in e and b'SAUCE00' not in e and b'\x01MSGID: fake' not in e, 'the ad in the area')
rc, t = run('ads', 'off'); check(rc == 0 and 'Second' in t, 'one by name ' + t)
check(run('ads', 'none')[0] == 1 and run('text', area, 'a', 'b', 's', B + '/none.txt')[0] == 1, 'errors')
check(not [x for x in os.listdir(B + '/LOGS') if x.startswith('POST') and x != 'POST.LOG'], 'nothing left behind')
# the announcer
S = B + '/SCRIPTS'; os.makedirs(S + '/newfann'); shutil.copy(NF, S + '/newfann.py')
open(S + '/newfann.ini', 'w').write('[General]\nPBX = %s\nPBXPOST = %s\nBBSName = Test BBS\n[Job local]\nMsgBase = %s\nFrom = Announcer\nSubject = New at {bbsName}\nExclude = zz*\n' % (B, POST, area))
for n, x in dict(header='New {fromDate}\n', area_header='Area {areaName} {areaFiles}\n', entry='{fileName:<14}{fileSize:>8}\n{fileDesc}\n{uploaderLine}\n', area_footer='{areaMore}\n', footer='{totalFiles} files\n').items(): open(S + '/newfann/%s.txt' % n, 'w').write(x)
nf = lambda *a: subprocess.run([sys.executable, S + '/newfann.py'] + list(a), stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout.decode('cp437')
t = nf(); check('1 new file(s) in 1 area(s)' in t and 'posted "New at Test BBS"' in t, 'announcer ' + t)
e = everything(); check(b'A.ZIP            2.9kB' in e and b' more of it' in e and b'Uploaded by Joe on' in e and b'GONE.ZIP' not in e, 'its message ' + repr(open(B + '/LOGS/newfann_local.txt').read()))
t = nf(); check('0 new file(s)' in t, 'nothing new ' + t)
open(B + '/F1/B.ZIP', 'wb').write(b'y'); os.utime(B + '/F1/B.ZIP', (1e9, 1e9)); open(B + '/F1/FILES.BBS', 'ab').write(b'B.ZIP Old date, new here\r\n')
import time; time.sleep(1.1)             # newfann keeps times in whole seconds
t = nf('--dry-run'); check('1 new file(s)' in t and 'dry run' in t, 'dry run ' + t)
import time; time.sleep(1.1)
t = nf(); check('1 new file(s)' in t and 'posted' in t, 'a new file with an old date ' + t)
sys.exit(1 if fails else 0)
