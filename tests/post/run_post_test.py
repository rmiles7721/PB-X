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
open(B + '/FILECFG.PRO', 'wb').write(z('Games', 80) + z('', 80) + z('C:\\PB\\F1\\', 80) + struct.pack('<H4sBhhBB4sBB4sB2s', 10, b'', 0, 0, 0, 0, 0, b'\0' * 4, 1, 0, b'', 0, b''))
rc, t = run('areas'); msg = [l.split('|') for l in t.splitlines() if l.startswith('msg|')]
check(rc == 0 and msg and t.startswith('file|1|Games|') and t.splitlines()[0].endswith('|new'), 'areas ' + t)
area = msg[0][1]
everything = lambda: b''.join(open(os.path.join(p, f), 'rb').read() for p, _, fs in os.walk(B) for f in fs if f.upper().endswith(('.JDT', '.SQD', 'MSGTXT.BBS', '.JHR', '.MSG')))
open(B + '/AD.ANS', 'wb').write(b'\x1b[1;31mBig ad\x1b[0m\n\x01MSGID: fake\n\xdb\xdb\r\n\x1aSAUCE00')
with open(B + '/PBX.INI', 'a') as f:
    f.write('\n[Post 1]\nName = Weekly ad\nFile = C:\\PB\\AD.ANS\nAreas = %s, 999\nFrom = Shadow\nSubject = [ANSI] ad {date}\n[Post 2]\nName = Off\nEnabled = No\nFile = C:\\PB\\AD.ANS\nAreas = %s\nSubject = Second\n' % (area, area))
rc, t = run('ads'); check(rc == 1 and 'posted "[ANSI] ad ' in t and 'no message area 999' in t and 'Second' not in t, 'ads ' + t)
e = everything(); check(b'\x1b[1;31mBig ad' in e and b'SAUCE00' not in e and b'\x01MSGID: fake' not in e, 'the ad in the area')
rc, t = run('ads', 'off'); check(rc == 0 and 'Second' in t, 'one by name ' + t)
check(run('ads', 'none')[0] == 1 and run('text', area, 'a', 'b', 's', B + '/none.txt')[0] == 1, 'errors')
check(not [x for x in os.listdir(B + '/LOGS') if x.startswith('POST') and x != 'POST.LOG'], 'nothing left behind')
# the entry for the Synchronet BBS List
import json, datetime
def ini(**kv):
    t = open(B + '/PBX.INI').read().split('\n[BBSList]')[0]
    open(B + '/PBX.INI', 'w').write(t + '\n[BBSList]\n' + ''.join('%s = %s\n' % x for x in kv.items()))
entry = dict(Enabled='Yes', Name='Test "A" BBS', Sysop='Captain Obvious', Year='1991', Address='bbs.example.com', Location='Villa Rica, GA', Description1='One\\two', Description3='Three', Doors='12')
m = bytearray(open(B + '/MESSAGES.PB', 'rb').read()); i = 500 * (int(area) - 1)
ini(**entry); rc, t = run('bbslist'); check(rc == 1 and 'SYNCDATA is not in AREAS.BBS' in t, 'no echo ' + t)
ini(**dict(entry, Area=area)); m[i + 86] = 0; open(B + '/MESSAGES.PB', 'wb').write(m)
rc, t = run('bbslist'); check(rc == 1 and 'is no echo' in t, 'a local area ' + t)
m[i + 86] = 2; open(B + '/MESSAGES.PB', 'wb').write(m)
ini(**dict(entry, Area=area, Name='N' * 31, Description1='d' * 51)); rc, t = run('bbslist'); check(rc == 1 and 'the name is longer' in t and 'description is longer' in t, 'too long ' + t)
state = B + '/BBSLIST.DAT'; state = state if os.path.exists(state) else B + '/DATA/BBSLIST.DAT'
check(open(state).read() == '', 'nothing noted for entries that were refused')
ini(**dict(entry, Area=area)); rc, t = run('bbslist', 'show'); check(rc == 0 and 'PROBLEM' not in t, 'show ' + t)
j = json.loads(t.split('json-begin')[1].split('json-end')[0])
check(j['name'] == 'Test "A" BBS' and j['description'] == ['One\\two', 'Three'] and j['first_online'][:4] == '1991' and j['total']['doors'] == 12 and j['total']['files'] == 2
      and j['service'][0] == dict(protocol='telnet', address='bbs.example.com', port=23) and j['software'].startswith('PB-X ') and j['sysop'] == [dict(name='Captain Obvious')], 'the JSON %r' % j)
akas = open(B + '/AKA.PRO', 'rb').read(); open(B + '/AKA.PRO', 'wb').write(struct.pack('<4H', 911, 1770, 1, 0))
open(B + '/FTN.INI', 'w').write('[Domains]\nDomain = zeronet 911\n[Link 911:1423/0@zeronet]\nActive = Yes\n')
t = run('bbslist', 'show')[1]; check('"name": "Zer0net", "address": "911:1770/1"' in t, 'a network by the name people know ' + t)
os.remove(B + '/FTN.INI'); open(B + '/AKA.PRO', 'wb').write(akas)
sent = lambda: everything().count(b'json-begin')
check(sent() == 0, 'show posts nothing')
both = [subprocess.Popen([POST, '-D' + B, 'bbslist'], stdout=subprocess.DEVNULL) for _ in range(6)]; [x.wait() for x in both]
check(sent() == 1, 'six at once post %d' % sent())
today = datetime.date.today(); check(open(state).read().strip() == str(today), 'the day is noted')
rc, t = run('bbslist'); check(rc == 0 and "this month's went out" in t and sent() == 1, 'again the same month ' + t)
for last, want in (('junk', 'no date'), (str(today + datetime.timedelta(40)), 'is the clock right')):
    open(state, 'w').write(last); rc, t = run('bbslist'); check(want in t and sent() == 1, last + ' ' + t)
if today.day < 7: open(state, 'w').write(str(today - datetime.timedelta(today.day))); rc, t = run('bbslist'); check('less than a week' in t and sent() == 1, 'within a week ' + t)
open(state, 'w').write(str(today - datetime.timedelta(40)))
if today.day < 28: ini(**dict(entry, Area=area, Day='28')); rc, t = run('bbslist'); check('on day 28' in t and sent() == 1, 'not the day yet ' + t)
ini(**dict(entry, Area=area)); rc, t = run('bbslist'); check(rc == 0 and sent() == 2, 'the next month ' + t)
ini(**dict(entry, Area=area, Enabled='No')); open(state, 'w').write(''); rc, t = run('bbslist'); check('is off' in t and sent() == 2, 'off ' + t)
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
# an area with "New files" = No: only a job that has its number
def quiet(on): f = open(B + '/FILECFG.PRO', 'r+b'); f.seek(265); f.write(bytes([on])); f.close()
def job(areas): i = S + '/newfann.ini'; t = open(i).read().split('Areas =')[0]; open(i, 'w').write(t + 'Areas = %s\n' % areas)
quiet(1); check(run('areas')[1].splitlines()[0].endswith('|quiet'), 'areas: quiet'); check('(New files: No)' in nf('--list-bases'), 'its list says so')
open(B + '/F1/C.ZIP', 'wb').write(b'z'); open(B + '/F1/FILES.BBS', 'ab').write(b'C.ZIP Quiet\r\n'); time.sleep(1.1); job('*'); nf('--dry-run'); time.sleep(1.1)
for areas, n in (('*', 0), ('games', 0), ('1', 1)): job(areas); t = nf('--dry-run'); check('%d new file(s)' % n in t, 'Areas = %s: %s' % (areas, t))
quiet(0); job('*'); check('1 new file(s)' in nf('--dry-run'), 'Yes again')
# NotBefore: the day the file was first listed counts, whatever its own date
i = S + '/newfann.ini'; was = open(i).read()
def since(d): open(i, 'w').write(was.replace('BBSName', 'NotBefore = %s\nBBSName' % d))
nf(); today_ = time.strftime('%m-%d-%Y'); time.sleep(1.1)
for n, d in (('OLD.ZIP', '12-31-2020  [0] '), ('NEW.ZIP', today_ + '  12 [0] '), ('BARE.ZIP', ''), ('WRONG.ZIP', '01-01-2099 [0] ')): open(B + '/F1/' + n, 'wb').write(b'n'); open(B + '/F1/FILES.BBS', 'ab').write(('%s %sText of %s\r\n' % (n, d, n)).encode())
since('2021-01-01'); t = nf('--dry-run'); m = open(B + '/LOGS/newfann_local.txt').read(); check('4 new file(s)' in t and 'OLD.ZIP' in m and 'NEW.ZIP' in m and 'BARE.ZIP' in m and 'Text of NEW.ZIP' in m and '[0]' not in m and today_ not in m, 'NotBefore: %s %s' % (t, m))
since('2098-01-01'); check('0 new file(s)' in nf('--dry-run'), 'NotBefore: nothing is from then')
# files that were listed before this looked first have the date in the list; an area that is new to it with old files
import glob
check(glob.glob((B + '/DATA' if os.path.isdir(B + '/DATA') else B) + '/LISTED/*.TXT') and not (os.path.isdir(B + '/DATA') and os.path.exists(B + '/LISTED')), 'pbxpost: the records are in the right place')
idx = S + '/NEWFANN.IDX'; kept = open(idx, 'rb').read(); os.remove(idx); [os.remove(f) for f in glob.glob(B + '/LISTED/*') + glob.glob(B + '/DATA/LISTED/*')]
since('2021-01-01'); t = nf('--dry-run'); m = open(B + '/LOGS/newfann_local.txt').read(); check('NEW.ZIP' in m and 'OLD.ZIP' not in m and 'B.ZIP ' not in m and 'WRONG.ZIP' not in m, 'the first time: %s %s' % (t, m))
os.utime(B + '/F1/NEW.ZIP', (1e9, 1e9)); t = nf('--dry-run'); check('NEW.ZIP' in open(B + '/LOGS/newfann_local.txt').read(), 'an area it never saw, old file listed today: ' + t)
# an area it never saw: only the day is known, so the hour of the last run that day must not matter
import importlib.util
spec = importlib.util.spec_from_file_location('newfann', NF); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
at = lambda s: time.mktime(time.strptime(s, '%Y%m%d %H:%M')); b = {'num': 1, 'list': B + '/F1/FILES.BBS', 'path': B + '/F1'}; m.LISTED = {(1, 'old.zip'): '20260104', (1, 'new.zip'): '20260105'}
for last, now in (('20260105 02:05', '20260105 09:00'), ('20260105 14:00', '20260105 14:05'), ('20260105 14:00', '20260106 14:00'), ('20260105 23:58', '20260105 23:59')):
    index = {}; m.look({'notbefore': '20260101'}, [b], index, at(now)); got = [f['name'] for f in m.new_files(b, index, at(last), at(now))]
    check('NEW.ZIP' in got and 'OLD.ZIP' not in got, 'an area it never saw, last run %s, now %s: %s' % (last, now, got))
# a pbxpost that doesn't know "listed" yet: said, and the date in the list counts as before
open(idx, 'wb').write(kept); old = B + '/oldpost'; open(old, 'w').write('#!/bin/sh\n[ "$2" = listed ] && exit 2\nexec %s "$@"\n' % POST); os.chmod(old, 0o755)
since('2021-01-01'); open(i, 'a').close(); x = open(i).read(); open(i, 'w').write(x.replace('PBXPOST = ' + POST, 'PBXPOST = ' + old))
t = nf('--dry-run'); check('too old' in t, 'an old pbxpost ' + t)
since('Jan 1'); check('must be a day' in nf('--dry-run'), 'NotBefore: a slip is told'); open(i, 'w').write(was)
sys.exit(1 if fails else 0)
