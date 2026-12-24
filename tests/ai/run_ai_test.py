#!/usr/bin/env python3
"""The Claude bridge (tools/claudebridge) with a stand-in for Claude Code: run_ai_test.py bridge-folder scratch"""
import json, os, shutil, subprocess, sys, time
SRC, D = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
shutil.rmtree(D, ignore_errors=True); shutil.copytree(SRC, D)
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)
open(D + '/fake', 'w').write('''#!%s
import json, sys
t = sys.stdin.read(); open(%r, 'w').write(json.dumps(sys.argv[1:]))
print(json.dumps({'result': 'said ' + t, 'session_id': 'S1'}))
''' % (sys.executable, D + '/args')); os.chmod(D + '/fake', 0o755)
open(D + '/PBXCLAUDE.INI', 'w').write('[bridge]\nclaude = %s/fake\nfolders = %s\nnever = *mine.txt\n' % (D, D))
p = subprocess.Popen([sys.executable, D + '/pbxclaude.py'], stdout=subprocess.DEVNULL)
def say(i, **m):
    f = D + '/CHAT/req/%s' % i
    for _ in range(50):
        if os.path.isdir(D + '/CHAT/req'): break
        time.sleep(.1)
    json.dump(dict(id=i, user='S', ts=m.pop('ts', time.time()), **m), open(f + '.tmp', 'w')); os.rename(f + '.tmp', f + '.json')
    r = D + '/CHAT/resp/%s.json' % i
    for _ in range(60):
        if os.path.exists(r): return json.load(open(r))['text']
        time.sleep(.1)
    return None
try:
    check(say('a', text='caf\u00e9 "x" %PATH%') == 'said caf\u00e9 "x" %PATH%', 'question')
    a = json.load(open(D + '/args')); check('--resume' not in a and a[a.index('--allowedTools') + 1] == 'Read,Glob,Grep', 'first question: %s' % a)
    say('b', text='two'); a = json.load(open(D + '/args')); check(a[a.index('--resume') + 1] == 'S1', 'goes on with the conversation')
    say('c', cmd='new'); say('d', text='three'); check('--resume' not in json.load(open(D + '/args')), '/new')
    check(say('e', text='old', ts=time.time() - 900) is None, 'an old message is not asked')
    check(os.path.exists(D + '/CHAT/bridge-heartbeat.txt'), 'heartbeat')
finally: p.kill()
def hook(tool, **ti): return subprocess.run([sys.executable, D + '/pbxclaude.py', 'hook'], input=json.dumps({'tool_name': tool, 'tool_input': ti}), text=True, capture_output=True).returncode
for tool, ti, want in (('Read', dict(file_path='C:\\PB\\DATA\\PBX.INI'), 2), ('Read', dict(file_path=D + '/PERSONA.TXT'), 0), ('Read', dict(file_path=D + '/mine.txt'), 2),
                       ('Bash', dict(command='type c:\\pb\\data\\Users.bbs'), 2), ('Bash', dict(command='dir'), 0), ('Grep', dict(path=D, pattern='x', output_mode='content'), 2),
                       ('Grep', dict(path=D, pattern='x'), 0), ('Edit', dict(file_path=D + '/PERSONA.TXT'), 0)):
    check(hook(tool, **ti) == want, 'hook %s %s' % (tool, ti))
check(any('PERSONA.TXT.pre-claude-' in n for n in os.listdir(D)), 'backup before a change')
sys.exit(1 if fails else 0)
