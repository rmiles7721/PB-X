#!/usr/bin/env python3
"""pclink: the server, and the MCP side as the Claude desktop app uses it: run_pclink_test.py pclink scratch"""
import json, os, re, shutil, socket, subprocess, sys, time
EXE, D = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
shutil.rmtree(D, ignore_errors=True); os.makedirs(D + '/in/sub'); os.makedirs(D + '/out')
s = socket.socket(); s.bind(('127.0.0.1', 0)); port = s.getsockname()[1]; s.close()
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)
def ini(name, key, allow='127.0.0.1', more=''):
    open(D + '/' + name, 'w').write('[Link]\nKey = %s\nPort = %d\n[Client]\nHost = 127.0.0.1\n[Server]\nAllow = %s\nFolders = %s/in; %s/nothere\nNever = %s/in/secret.ini\n%s' % (key, port, allow, D, D, D, more))
ini('a.ini', 'ab' * 32); ini('wrong.ini', 'cd' * 32); ini('ro.ini', 'ab' * 32, more='Change = No\nCommands = No\n'); ini('no.ini', 'ab' * 32, '10.9.9.9')
def server(i): p = subprocess.Popen([EXE], env=dict(os.environ, PCLINK_INI=D + '/' + i), stdout=subprocess.DEVNULL); time.sleep(.5); return p
class Mcp:
    def __init__(m, i): m.p = subprocess.Popen([EXE, 'mcp'], env=dict(os.environ, PCLINK_INI=D + '/' + i), stdin=subprocess.PIPE, stdout=subprocess.PIPE); m.n = 0
    def rpc(m, method, **p):
        m.n += 1; m.p.stdin.write((json.dumps({'jsonrpc': '2.0', 'id': m.n, 'method': method, 'params': p}) + '\n').encode()); m.p.stdin.flush()
        r = json.loads(m.p.stdout.readline()); assert r['id'] == m.n; return r
    def t(m, name, **a): r = m.rpc('tools/call', name=name, arguments=a)['result']; return ('ERR ' if r['isError'] else '') + r['content'][0]['text']
    def end(m): m.p.stdin.close(); m.p.wait(10)
p = server('a.ini'); m = Mcp('a.ini'); IN = D + '/in/'
try:
    r = m.rpc('initialize', protocolVersion='2025-06-18', capabilities={}); check(r['result']['protocolVersion'] == '2025-06-18', 'initialize')
    m.p.stdin.write(b'{"jsonrpc":"2.0","method":"notifications/initialized"}\n')
    tools = m.rpc('tools/list')['result']['tools']; check(len(tools) == 12 and all(x['inputSchema']['type'] == 'object' for x in tools), 'tools')
    check('Connected to' in m.t('about'), 'about')
    check(m.t('run_command', command='echo hi; pwd; exit 3', folder=IN).startswith('ERR [exit code 3]\nhi\n' + D + '/in'), 'a command')
    t = m.t('run_command', command='echo one; sleep 2; echo two', wait=1); j = int(re.search(r'job (\d+)', t).group(1)); at = int(re.search(r'from (\d+)', t).group(1))
    check('one' in t and 'two' not in t, 'a job ' + t); t = m.t('job_output', job=j, **{'from': at, 'wait': 10}); check('two' in t and 'one' not in t and 'exit code 0' in t, 'its output ' + t)
    t = m.t('run_command', command='sleep 60 & sleep 60', wait=0); j = int(re.search(r'job (\d+)', t).group(1)); t0 = time.time(); check('exit code' in m.t('stop_job', job=j) and time.time() - t0 < 3, 'stop')
    t0 = time.time(); check('done' in m.t('run_command', command='sleep 30 >/dev/null & echo done') and time.time() - t0 < 5, 'a program left running')
    check('exit code 0' in m.t('run_command', command='head -c 9000000 /dev/zero | tr "\\0" x') , 'a lot of output')
    check(m.t('write_file', path=IN + 'a.txt', content='Caf\u00e9 \u2588\nline 2\n').startswith('wrote'), 'write')
    check(open(IN + 'a.txt', 'rb').read() == b'Caf\x82 \xdb\r\nline 2\r\n', 'code page 437, CR LF')
    check(m.t('read_file', path=IN + 'a.txt') == 'Caf\u00e9 \u2588\nline 2\n', 'read')
    check(m.t('write_file', path=IN + 'a.txt', content='x').startswith('ERR it exists'), 'no overwriting')
    check('a.txt.bak' in m.t('write_file', path=IN + 'a.txt', content='new\n', replace=True) and open(IN + 'a.txt', 'rb').read() == b'new\r\n' and os.path.exists(IN + 'a.txt.bak'), 'replace')
    m.t('write_file', path=IN + 'a.txt', content='more\n', append=True, line_ends='lf'); check(open(IN + 'a.txt', 'rb').read() == b'new\r\nmore\n', 'append')
    check('437' in m.t('write_file', path=IN + 'b.txt', content='\u4e2d') and m.t('write_file', path=IN + 'b.txt', content='\u4e2d', encoding='utf8').startswith('wrote') and m.t('read_file', path=IN + 'b.txt') == '\u4e2d', 'utf8')
    for bad in (D + '/out/x.txt', IN + '../out/x.txt', IN + 'secret.ini', D + '/a.ini', D + '/inside.txt'): check(m.t('write_file', path=bad, content='x', replace=True).startswith('ERR'), 'write ' + bad)
    open(IN + 'secret.ini', 'w').write('hush'); os.symlink(IN + 'secret.ini', IN + 'link.ini')
    for bad in (IN + 'secret.ini', IN + 'sub/../secret.ini', IN + 'link.ini', D + '/a.ini'): check('hush' not in m.t('read_file', path=bad) and m.t('read_file', path=bad).startswith('ERR'), 'read ' + bad)
    check('hush' not in m.t('search_files', path=IN, text='hush') and 'abab' not in m.t('search_files', path=D, names='a.ini', text='ababab'), 'search shows no secrets')
    open(IN + 'sub/door.bat', 'w').write('rem\ncall W:\\old\n'); t = m.t('search_files', path=D, names='*.BAT;*.CMD', text='w:\\OLD'); check('door.bat:2: call W:\\old' in t and '1 found' in t, 'search ' + t)
    check('sub' in m.t('list_folder', path=IN) and 'a.txt' in m.t('list_folder', path=IN, names='A*.TXT'), 'list')
    big = os.urandom(9000001); open(D + '/big', 'wb').write(big)
    check('9000001 bytes' in m.t('send_file', **{'from': D + '/big', 'to': IN + 'big'}) and open(IN + 'big', 'rb').read() == big, 'send')
    check(m.t('send_file', **{'from': D + '/big', 'to': IN + 'big'}).startswith('ERR it exists') and not os.path.exists(IN + 'big.pclink'), 'send again')
    check(m.t('fetch_file', **{'from': IN + 'big', 'to': D + '/back'}).startswith('fetched') and open(D + '/back', 'rb').read() == big, 'fetch')
    import hashlib; check(hashlib.sha256(big).hexdigest() in m.t('file_info', path=IN + 'big', sha256=True), 'sha256')
    check(m.t('make_folder', path=IN + 'new').startswith('made') and m.t('make_folder', path=D + '/new').startswith('ERR'), 'folders')
    p.terminate(); p.wait(); check(m.t('about').startswith('ERR'), 'server gone'); p = server('a.ini'); check('Connected' in m.t('about'), 'server back')
    w = Mcp('wrong.ini'); check('Key' in w.t('about'), 'a wrong key'); w.end()
    s = socket.create_connection(('127.0.0.1', port)); s.sendall(b'GET / HTTP/1.0\r\n\r\n'); s.close()
    log = open(D + '/PCLINK.LOG').read(); check('run [' in log and 'write ' in log and 'wrong key' in log and 'abab' not in log, 'the log')
    p.terminate(); p.wait(); p = server('no.ini'); check(m.t('about').startswith('ERR'), 'an address that is not allowed')
    p.terminate(); p.wait(); p = server('ro.ini'); check('Commands = No' in m.t('run_command', command='id') and 'Change = No' in m.t('write_file', path=IN + 'z', content='') and 'big' in m.t('list_folder', path=IN), 'reading only')
    m.end()
finally: p.terminate(); p.wait()
sys.exit(1 if fails else 0)
