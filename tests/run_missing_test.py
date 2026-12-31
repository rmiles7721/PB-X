#!/usr/bin/env python3
"""A file that every program needs is missing or can't be opened: the program says so and ends with a code, it doesn't crash, and it leaves
no lock (.bsy) behind that would keep the next run out.  And with the file back, the next run works.
run_missing_test.py smoke_news scratch pbxtoss pbxfreq pbxqwk pbxrss pbxnews pbxmail pbxpost pbxmaint pbx"""
import glob, os, shutil, socket, struct, subprocess, sys
SN, D, *P = [os.path.abspath(a) for a in sys.argv[1:]]
P = {os.path.basename(p).split('.')[0]: p for p in P}
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'; os.makedirs(D)
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); os.chdir(B); os.makedirs('DATA', exist_ok=True); os.makedirs('OUT')
w = lambda n, t: open(n, 'w').write(t)
w('DATA/FTN.INI', '[FTN]\nSysopName = Joe\nBBSName = Hub\nNetmailArea = 1\n[Domains]\nDomain = fidonet 2\n[Link 2:250/2]\nName = Up\nPacker = None\n')
w('DATA/AREAS.BBS', 'Hub ! Joe\n#2 TEST.ECHO 2:250/2\n')
w('feed.xml', '<rss version="2.0"><channel><title>x</title><item><title>One</title><description>Text</description><guid>1</guid></item></channel></rss>')
w('DATA/PBX.INI', '[QWK]\nBBSID = TEST\n[QWK Hub 1]\nID = HUB\nDirectory = C:\\PB\\OUT\nArea = 1 1\n[RSS Feed 1]\nName = F\nUrl = file:///nothing\nArea = 1\n'
  '[News]\nServer = 127.0.0.1\nPort = 1\nArea = 1 alt.test\n[Email]\nDomain = bbs.test\nMailArea = 1\nRelay = 127.0.0.1:1\n')
w('req.srif', 'RequestList %s/req.txt\nResponseList %s/rsp.txt\nAKA 2:250/2\n' % (B, B)); w('req.txt', 'FILES\n'); w('msg.txt', 'Hello\n')
RUNS = (('pbxtoss', 'toss'), ('pbxtoss', 'scan', '-all'), ('pbxtoss', 'nodelists'), ('pbxtoss', 'netmail', 'list'), ('pbxfreq', 'req.srif'), ('pbxqwk',), ('pbxrss',), ('pbxnews',), ('pbxmail', 'users'),
        ('pbxpost', 'text', '1', 'Joe', 'All', 'Hi', 'msg.txt'), ('pbxmaint', 'messages'))
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def run(r):
    p = subprocess.run([P[r[0]], *r[1:]], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60); return p.returncode, p.stdout.decode('latin-1')
def bsy(): return [f for f in glob.glob('**/*', recursive=True) if f.lower().endswith('.bsy')]
def all_runs(what, runs, says):
    for r in runs:
        rc, out = run(r); left = bsy(); check(rc == 2 and says in out and not left, '%s, %s: code %d, locks %s: %s' % (' '.join(r), what, rc, left, out.strip()[-150:]))
        for f in left: os.remove(f)
good = {}
for r in RUNS: good[r] = run(r); check(good[r][0] in (0, 1) and not bsy(), '%s, all there: code %d: %s' % (' '.join(r), good[r][0], good[r][1].strip()[-90:]))
os.rename('CONFIG.PRO', D + '/c'); all_runs('no CONFIG.PRO', RUNS, 'CONFIG.PRO')
# a caller whose board has no settings: the line is closed, no crash
a, b = socket.socketpair()
p = subprocess.Popen([P['pbx'], '-D' + B, '-N1', '-H%d' % b.fileno(), '-B38400', '-RAWraw'], pass_fds=[b.fileno()], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); b.close()
try: rc = p.wait(30)
except subprocess.TimeoutExpired: p.kill(); rc = 'hangs'
a.close(); check(rc != 'hangs' and rc >= 0, 'pbx, no CONFIG.PRO: code %s' % rc)
os.rename(D + '/c', 'CONFIG.PRO')
# the Hudson base of an area can't be opened, in the middle of the work
m = bytearray(open('MESSAGES.PB', 'rb').read()); keep = bytes(m); n = len(m) // 2; m[n + 87] = 0; struct.pack_into('<H', m, n + 2, 2); open('MESSAGES.PB', 'wb').write(m)
for f in glob.glob('**/MSGHDR.BBS', recursive=True): os.remove(f)
os.makedirs('MSGHDR.BBS'); all_runs('no MSGHDR.BBS', (('pbxtoss', 'scan', '-all'), ('pbxpost', 'text', '2', 'Joe', 'All', 'Hi', 'msg.txt')), 'MSGHDR.BBS')
os.rmdir('MSGHDR.BBS'); open('MESSAGES.PB', 'wb').write(keep)
for r in RUNS: rc, out = run(r); check(rc == good[r][0] and 'already' not in out and 'another' not in out, '%s: the next run works again: code %d' % (' '.join(r), rc))
print('%d failed' % fails); sys.exit(fails != 0)
