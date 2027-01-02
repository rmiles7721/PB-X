#!/usr/bin/env python3
"""One [MQTT Sub] with a wildcard and {topic} in File: run_mqtt_files_test.py pbxd smoke_import smoke_news scratch
Each topic gets its own file, also a long value; a topic can't get out of the folder, and values aren't in the log."""
import os
s = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'run_mqtt_retained_test.py')).read(); exec(s[s.index('import os'):s.index("open(B + '/DATA/PBX.INI', 'a')")])   # the same pretend broker
def send(topic, payload, kept=True):
    body = struct.pack('>H', len(topic)) + topic + payload; n = len(body); l = b''
    while True:
        l += bytes([n & 127 | (128 if n > 127 else 0)]); n >>= 7
        if not n: break
    conns[-1].sendall(bytes([0x31 if kept else 0x30]) + l + body)
H = D + '/ha/'; os.makedirs(H)
open(B + '/DATA/PBX.INI', 'a').write('\n[MQTT]\nEnabled = Yes\nBroker = 127.0.0.1\nPort = %d\nPublishQoS = 0\n[MQTT Sub 1]\nTopic = pbx/bbs/ha/+\nAction = file\nFile = %s{topic}.JSN\n[MQTT Sub 2]\nTopic = one/value\nAction = file\nFile = %s/one.txt\n' % (broker.getsockname()[1], H, D))
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def until(f):
    end = time.time() + 15
    while not f() and time.time() < end: time.sleep(.1)
    return f()
def has(name, v): return os.path.exists(name) and open(name, 'rb').read().rstrip(b'\r\n') == v
log = open(D + '/pbxd.out', 'wb')
p = subprocess.Popen([PBXD, '-D' + B, '-p%d' % TEL, '-n2', '-q'], cwd=B, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
try:
    check(until(lambda: b'pbx/bbs/ha/+' in subscribed and b'one/value' in subscribed), 'subscribed')
    send(b'pbx/bbs/ha/climate', b'{"title":"SECRETVALUE"}'); check(until(lambda: has(H + 'CLIMATE.JSN', b'{"title":"SECRETVALUE"}') or has(H + 'climate.JSN', b'{"title":"SECRETVALUE"}')), 'a topic has its own file: %r' % os.listdir(H))
    big = '{"t":"ü°"}'.encode() + b' ' * 30000 + b'.'; send(b'pbx/bbs/ha/k2', big); check(until(lambda: has(H + 'k2.JSN', big)), 'a value of 30 KB, UTF-8, unchanged')
    send(b'pbx/bbs/ha/climate', b'{value}'); check(until(lambda: has(H + 'climate.JSN', b'{value}')), 'a newer value replaces it')
    for t in (b'pbx/bbs/ha/..', b'pbx/bbs/ha/..\\x', b'pbx/bbs/ha/con', b'pbx/bbs/ha/a b', b'pbx/bbs/ha/', b'pbx/bbs/ha/c:x', b'pbx/bbs/ha/' + b'a' * 200): send(t, b'bad')
    send(b'one/value', b'42'); check(until(lambda: has(D + '/one.txt', b'42')), 'a file without {topic}, as before'); time.sleep(.5)
    check(sorted(os.listdir(H)) == ['climate.JSN', 'k2.JSN'] and not [f for f in os.listdir(D) if 'JSN' in f], 'names that are no file names are left out, no temporary files: %r' % sorted(os.listdir(H)))
    logs = b''.join(open(os.path.join(r, f), 'rb').read() for r, _, fs in os.walk(D) for f in fs if f.lower().endswith(('.log', '.out')))
    check(b'SECRETVALUE' not in logs, 'the value is not in the log')
finally:
    p.terminate()
    try: p.wait(10)
    except subprocess.TimeoutExpired: p.kill()
print('%d failed' % fails); sys.exit(1 if fails else 0)
