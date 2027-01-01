#!/usr/bin/env python3
"""A broker that keeps Home Assistant's "online": run_mqtt_retained_test.py pbxd smoke_import smoke_news scratch
A real pbxd with a pretend MQTT broker that, as real ones do, sends its kept messages again after every SUBSCRIBE.
pbxd must announce itself once, not all the time, and again when Home Assistant really restarts."""
import os, shutil, socket, struct, subprocess, sys, threading, time
PBXD, SI, SN, D = [os.path.abspath(a) for a in sys.argv[1:5]]
shutil.rmtree(D, ignore_errors=True); B = D + '/PB'
os.makedirs(D); subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL); subprocess.check_call([SI, 'board', B]); os.makedirs(B + '/DATA', exist_ok=True)
STATUS, OTHER = b'homeassistant/status', b'home/away'
KEPT = {STATUS: b'online', OTHER: b'on'}
t = socket.socket(); t.bind(('127.0.0.1', 0)); TEL = t.getsockname()[1]; t.close()
broker = socket.socket(); broker.bind(('127.0.0.1', 0)); broker.listen(2)
lock = threading.Lock(); published = []; subscribed = []; conns = []
def publish(topic, payload, kept):
    body = struct.pack('>H', len(topic)) + topic + payload
    return bytes([0x31 if kept else 0x30, len(body)]) + body
def serve():
    while True:
        try: s, _ = broker.accept()
        except OSError: return
        with lock: conns.append(s)
        buf = b''
        while True:
            try: x = s.recv(65536)
            except OSError: break
            if not x: break
            buf += x
            while len(buf) > 1:                                     # packets: type, length, rest
                n = i = 0
                while True:
                    if 1 + i >= len(buf): n = None; break
                    n |= (buf[1 + i] & 127) << (7 * i); i += 1
                    if not buf[i] & 128: break
                if n is None or len(buf) < 1 + i + n: break
                t, body = buf[0], buf[1 + i:1 + i + n]; buf = buf[1 + i + n:]
                if t >> 4 == 1: s.sendall(b'\x20\x02\0\0')
                elif t >> 4 == 3:
                    k = struct.unpack('>H', body[:2])[0]
                    with lock: published.append(body[2:2 + k])
                elif t >> 4 == 8:
                    k = struct.unpack('>H', body[2:4])[0]; topic = body[4:4 + k]
                    with lock: subscribed.append(topic)
                    s.sendall(b'\x90\x03' + body[:2] + b'\0')
                    if topic in KEPT: s.sendall(publish(topic, KEPT[topic], True))
                elif t >> 4 == 12: s.sendall(b'\xd0\0')
threading.Thread(target=serve, daemon=True).start()
open(B + '/DATA/PBX.INI', 'a').write('\n[MQTT]\nEnabled = Yes\nBroker = 127.0.0.1\nPort = %d\nPublishQoS = 0\n[MQTT Sub 1]\nTopic = home/away\nAction = run\nCommand = echo {value} >> "%s/ran.txt"\n' % (broker.getsockname()[1], D))
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what); fails += not ok
def count(topic):
    with lock: return published.count(topic)
def until(f):
    end = time.time() + 15
    while not f() and time.time() < end: time.sleep(.1)
    return f()
SERVER, STATS = b'homeassistant/sensor/pbx-bbs/server/config', b'pbx/bbs/stats/total_files'
log = open(D + '/pbxd.out', 'wb')
p = subprocess.Popen([PBXD, '-D' + B, '-p%d' % TEL, '-n2', '-q'], cwd=B, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
try:
    check(until(lambda: count(STATS)), 'pbxd connected and sent its statistics')
    time.sleep(4)
    print('     in 4 s: %d x discovery, %d x statistics, %d x subscribe' % (count(SERVER), count(STATS), len(subscribed)))
    check(count(SERVER) == 1, 'a kept "online": discovery went out once')
    check(count(STATS) == 1, 'a kept "online": statistics were counted once')
    check(sorted(subscribed) == sorted(KEPT), 'each topic was subscribed to once')
    check(until(lambda: os.path.exists(D + '/ran.txt')) and open(D + '/ran.txt').read().split() == ['on'], "a kept message ran the sysop's command once")
    conns[-1].sendall(publish(STATUS, b'offline', False)); time.sleep(1)
    check(count(SERVER) == 1, 'Home Assistant goes down: nothing')
    conns[-1].sendall(publish(STATUS, b'online', False))
    check(until(lambda: count(SERVER) == 2), 'Home Assistant restarts: discovery again')
    check(until(lambda: count(STATS) == 2), 'Home Assistant restarts: statistics again')
    for _ in range(5): conns[-1].sendall(publish(STATUS, b'online', False)); time.sleep(.4)
    check(count(SERVER) == 2, 'five more within a minute: not each time')
    check(sorted(subscribed) == sorted(KEPT), 'still subscribed only once')
    conns[-1].shutdown(socket.SHUT_RDWR)                            # pbxd tries again after 30 s
    end = time.time() + 45
    while len(subscribed) < 4 and time.time() < end: time.sleep(.2)
    check(sorted(subscribed) == sorted(list(KEPT) * 2) and until(lambda: count(SERVER) == 3), 'connection lost: subscribed and announced again')
    # settings changed in pbxcfg: one new connection each, and no more than one announcement
    ini = open(B + '/DATA/PBX.INI').read()
    for i, (what, a, b) in enumerate((('[MQTT]', 'PublishQoS = 0', 'PublishQoS = 0\nRetain = Yes'), ('[Nodes]', '[MQTT]', '[Nodes]\nCount = 3\n[MQTT]'))):
        ini = ini.replace(a, b, 1); before, calls = count(SERVER), len(conns); open(B + '/DATA/PBX.INI', 'w').write(ini)
        check(until(lambda: count(SERVER) > before), what + ' changed: announced again'); time.sleep(6)
        print('     in 6 s: %d x connection, %d x discovery, %d x subscribe' % (len(conns) - calls, count(SERVER) - before, len(subscribed) - 4 - 2 * i))
        check(len(conns) == calls + 1 and count(SERVER) == before + 1 and len(subscribed) == 4 + 2 * (i + 1), '... once, not over and over')
finally:
    p.terminate()
    try: p.wait(10)
    except subprocess.TimeoutExpired: p.kill()
print('%d failed' % fails); sys.exit(1 if fails else 0)
