import socket, subprocess, sys, time, os
bat, wait = sys.argv[1], float(sys.argv[2])
a, b = socket.socketpair()
p = subprocess.Popen([sys.argv[3], '-V', '-G3', '-H%d' % b.fileno(), '-MC=/tmp/hu/C', '-DC:\\', 'C:\\' + bat],
                     pass_fds=[b.fileno()], cwd='/tmp/hu')
b.close()
time.sleep(wait)
a.settimeout(0.5)
try: print('screen:', a.recv(4096))
except Exception as e: print('screen: none', e)
t0 = time.time(); a.close()       # hang up
try: rc = p.wait(30)
except subprocess.TimeoutExpired: p.kill(); rc = 'STILL RUNNING after 30 s'
print('exit', rc, 'after %.1f s' % (time.time() - t0))
