#!/usr/bin/env python3
"""pbxclaude - the bridge between PB-X and Claude Code (docs/AI.md).

Runs on the computer where Claude Code is installed and signed in.  PB-X (menu
function 100, a chat of the kind Claude) puts each message in CHAT\\req; this
program gives it to Claude Code and puts the answer in CHAT\\resp.

    python pbxclaude.py           leave it running ([Services] Run in PBX.INI can start it)
    python pbxclaude.py test      one question, the answer on the screen
    python pbxclaude.py hook      used by Claude Code itself: backups, forbidden files

Settings: PBXCLAUDE.INI next to this file, read again for every message.
What Claude is told: PERSONA.TXT.  Log: PBXCLAUDE.LOG, without the messages.
Standard library only.  Copyright (C) 2026 PB-X contributors.  GPL 3.
"""
import configparser, datetime, fnmatch, json, os, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
here = lambda n: os.path.join(HERE, n)
NEVER = ['*pbx.ini*', '*ftn.ini*', '*pclink.ini*', '*pbxclaude.ini*', '*users*.bbs*', '*userx*', '*aichat.cfg*', '*.pem', '*.key', '*.jks',
         '*emailgw.ini*', '*\\.ssh\\*', '*credentials*', '*secret*', '*claude_desktop_config*']


def log(t):
    line = time.strftime('%Y-%m-%d %H:%M:%S  ') + t
    print(line, flush=True)
    try:
        with open(here('PBXCLAUDE.LOG'), 'a', encoding='utf-8') as f: f.write(line + '\n')
    except OSError: pass


def find_claude():
    """Claude Code where its installer puts it, else in the PATH.  Never from this folder: Windows looks
    in the current folder first, and a CLAUDE.BAT here was once taken for Claude Code."""
    p = os.path.join(os.path.expanduser('~'), '.local', 'bin', 'claude.exe' if os.name == 'nt' else 'claude')
    if os.path.isfile(p): return p
    os.environ['NoDefaultCurrentDirectoryInExePath'] = '1'
    w = shutil.which('claude')
    return w if w and os.path.dirname(os.path.abspath(w)).lower() != HERE.lower() else p


def cfg():
    cp = configparser.ConfigParser(interpolation=None)
    cp.read(here('PBXCLAUDE.INI'), encoding='utf-8-sig')
    g = lambda k, d='': (cp.get('bridge', k, fallback='') or d).strip()
    l = lambda k, d='': [x.strip() for x in g(k, d).split(';') if x.strip()]
    return dict(claude=g('claude') or find_claude(),
                work=g('work', HERE), model=g('model'), mode=g('permission_mode', 'default'), tools=g('tools', 'Read,Glob,Grep'),
                folders=l('folders'), never=l('never'), timeout=int(g('timeout', '600')), turns=g('max_turns', '40'))


def write_json(path, v):
    with open(path + '.tmp', 'w', encoding='utf-8') as f: json.dump(v, f, ensure_ascii=False)
    os.replace(path + '.tmp', path)


def ask(c, text, session):
    hook = '"%s" "%s" hook' % (sys.executable, os.path.abspath(__file__))
    write_json(here('SETTINGS.JSON'), {'hooks': {'PreToolUse': [{'matcher': '*', 'hooks': [{'type': 'command', 'command': hook}]}]}})
    # the message goes in through the input, not the command line: length and quotes don't matter
    cmd = [c['claude'], '-p', '--output-format', 'json', '--append-system-prompt-file', here('PERSONA.TXT'), '--settings', here('SETTINGS.JSON'),
           '--strict-mcp-config', '--permission-mode', c['mode'], '--max-turns', c['turns'], '--allowedTools', c['tools']]
    for d in c['folders']: cmd += ['--add-dir', d]
    if c['model']: cmd += ['--model', c['model']]
    if session: cmd += ['--resume', session]
    p = subprocess.Popen(cmd, cwd=c['work'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    try:
        out, err = p.communicate(text.encode('utf-8'), timeout=c['timeout'])
    except subprocess.TimeoutExpired:
        if os.name == 'nt': subprocess.call(['taskkill', '/T', '/F', '/PID', str(p.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        else: p.kill()
        raise
    try: v = json.loads(out.decode('utf-8', 'replace').strip().splitlines()[-1])
    except (ValueError, IndexError):
        raise RuntimeError('Claude Code ended with %s: %s' % (p.returncode, (err or out).decode('utf-8', 'replace').strip()[-300:] or 'no output'))
    return v.get('result') or '(no answer: %s)' % v.get('subtype', 'unknown'), v.get('session_id') or session


def hook():
    """before a tool runs: exit code 2 stops it"""
    try: d = json.load(sys.stdin)
    except ValueError: return 0
    ti, tool, never = d.get('tool_input') or {}, d.get('tool_name') or '', NEVER + cfg()['never']
    if tool in ('Bash', 'PowerShell'):
        s = str(ti.get('command') or '').lower()
        for w in never:
            if fnmatch.fnmatch(s, '*' + w.lower().strip('*') + '*'): sys.stderr.write('Not allowed: %s holds passwords or keys.\n' % w); return 2
        return 0
    p = ti.get('file_path') or ti.get('notebook_path') or ti.get('path')
    if tool == 'Grep' and ti.get('output_mode') == 'content' and not (p and os.path.isfile(p)):      # would show lines of the forbidden files too
        sys.stderr.write('Search a folder for file names only (output_mode files_with_matches), then read or search the file.\n'); return 2
    if not p: return 0
    low = os.path.realpath(p).lower().replace('/', '\\')
    for w in never:
        if fnmatch.fnmatch(low, w.lower().replace('/', '\\')): sys.stderr.write('Not allowed: %s holds passwords or keys.\n' % p); return 2
    if tool in ('Edit', 'Write', 'MultiEdit', 'NotebookEdit') and os.path.isfile(p):
        b = p + datetime.datetime.now().strftime('.pre-claude-%Y%m%d-%H%M%S-%f')
        try: shutil.copy2(p, b); log('backup ' + b)
        except OSError as e: sys.stderr.write('No backup of %s possible (%s), so it stays as it is.\n' % (p, e)); return 2
    return 0


def main():
    req, resp, state = here('CHAT/req'), here('CHAT/resp'), here('STATE.JSON')
    for d in (req, resp): os.makedirs(d, exist_ok=True)
    try:
        with open(state, encoding='utf-8') as f: session = json.load(f).get('session')
    except (OSError, ValueError): session = None
    def stamp():
        try: return os.path.getmtime(here('CHAT/bridge-heartbeat.txt'))
        except OSError: return 0
    t = stamp()
    if abs(time.time() - t) < 30:                             # another one, or this one a moment ago?
        for _ in range(13):
            time.sleep(1)
            if stamp() != t: log('not started: another bridge is running already'); return
    c = cfg()
    log('started.  Claude Code: %s%s' % (c['claude'], '' if os.path.isfile(c['claude']) else '  NOT FOUND'))
    import threading
    def beat():
        while True:
            try:
                with open(here('CHAT/bridge-heartbeat.txt'), 'w') as f: f.write(time.strftime('%Y-%m-%d %H:%M:%S'))
            except OSError: pass
            time.sleep(10)
    threading.Thread(target=beat, daemon=True).start()        # also while Claude is thinking
    while True:
        for n in sorted(x for x in os.listdir(req) if x.endswith('.json')):
            p = os.path.join(req, n)
            try:
                with open(p, encoding='utf-8') as f: r = json.load(f)
                os.remove(p)
            except (OSError, ValueError): continue
            rid = os.path.basename(str(r.get('id') or n[:-5]))
            if time.time() - float(r.get('ts', 0)) > 600: log('too old, not asked: ' + rid); continue
            t0 = time.time()
            if r.get('cmd') == 'new': session, text = None, 'Started over.'
            else:
                try: text, session = ask(cfg(), str(r.get('text', '')), session)
                except subprocess.TimeoutExpired: text = 'That took too long and was stopped.'
                except Exception as e: text = 'The bridge could not ask Claude: %s' % e; log('error: %s' % e)
            log('%s: %s, %d s' % (r.get('user', '?'), 'new conversation' if r.get('cmd') == 'new' else 'answered', time.time() - t0))
            write_json(state, {'session': session})
            write_json(os.path.join(resp, rid + '.json'), {'id': rid, 'text': text})
        time.sleep(0.5)


if __name__ == '__main__':
    a = sys.argv[1:2]
    if a == ['hook']: sys.exit(hook())
    if a and a not in (['hook'], ['test']): sys.exit('pbxclaude.py            the bridge\npbxclaude.py test       one question')
    if a == ['test']: c = cfg(); print('Asking %s ...' % c['claude'], flush=True); print(ask(c, 'Say in one short sentence that you can hear me.', None)[0]); sys.exit(0)
    try: main()
    except KeyboardInterrupt: pass
