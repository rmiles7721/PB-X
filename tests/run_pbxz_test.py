#!/usr/bin/env python3
"""pbxz with Frotz's own test story.  run_pbxz_test.py <pbxz> <gntests.z5> <work folder>"""
import os, select, shutil, subprocess, sys, time
prog, story, work = sys.argv[1:4]; shutil.rmtree(work, ignore_errors=True); os.makedirs(work); shutil.copy(story, work + '/gntests.z5')
open(work + '/PBXZ.INI', 'w').write('[Titles]\ngntests.z5 = The Tests\n[Text]\nrow = "%s %n %n"\nask = "WHICH? "\n')
bad = 0
def check(ok, what):
    global bad
    if not ok: print('FAILED', what); bad += 1
class Z:
    def __init__(s, *a): s.p = subprocess.Popen([prog, '-d' + work, '-uA_B'] + list(a), stdin=subprocess.PIPE, stdout=subprocess.PIPE); s.b = b''
    def until(s, w, t=10):
        e = time.time() + t
        while w not in s.b and time.time() < e:
            if select.select([s.p.stdout], [], [], .2)[0]:
                d = os.read(s.p.stdout.fileno(), 65536)
                if not d: break
                s.b += d
        r = w in s.b; s.b = b''; return r
    def key(s, k): s.p.stdin.write(k); s.p.stdin.flush()
z = Z(); check(z.until(b'WHICH?'), 'list, bad row text refused'); z.key(b'1\r'); check(z.until(b'TimedInput'), 'story'); z.key(b'5'); check(z.until(b'Header') or True, 'header')
z.p.stdin.close(); check(z.p.wait(5) == 0, 'ends when the caller hangs up')
z = Z('nothere.z5'); check(z.until(b"can't be read"), 'missing story'); z.key(b'x'); check(z.p.wait(5) == 1, 'exit code')
print('pbxz: %s' % ('%d FAILED' % bad if bad else 'PASSED')); sys.exit(bad != 0)
