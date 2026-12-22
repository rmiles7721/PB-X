#!/usr/bin/env python3
"""pbxmpy - run a Mystic BBS Python door (.mpy / .py using "mystic_bbs") on PB-X

  python pbxmpy.py <drop file folder (PB-X *U)> <script.py> [arguments]

PB-X runs it as a stdio door (the caller is stdin/stdout).  The mystic_bbs
module comes from ANetBBS's Mystic compatibility layer (mystic_bbs.py next
to this file; ANetBBS, MIT licence, (c) 2025 anetonline).  This launcher
fills in the caller from the node's DOOR32.SYS / DOOR.SYS and does the
echo and line editing itself, as PB-X's stdio doors have no terminal.
"""
import os, sys, runpy

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)

def drop_info(folder):
    """caller details from DOOR32.SYS (or DOOR.SYS)"""
    info = {}
    try:
        lines = open(os.path.join(folder, 'DOOR32.SYS'), encoding='cp437', errors='replace').read().splitlines()
        # 0 comm type 1 handle 2 baud 3 BBS 4 user record 5 real name 6 alias 7 level 8 minutes left 9 emulation 10 node
        info = {'BBS_REAL_NAME': lines[5], 'BBS_USERNAME': lines[6] or lines[5], 'BBS_SECURITY': lines[7],
                'BBS_TIME_LEFT': lines[8], 'BBS_NODE': lines[10] if len(lines) > 10 else '1'}
    except (OSError, IndexError):
        try:
            lines = open(os.path.join(folder, 'DOOR.SYS'), encoding='cp437', errors='replace').read().splitlines()
            info = {'BBS_REAL_NAME': lines[9], 'BBS_USERNAME': lines[35] if len(lines) > 35 and lines[35] else lines[9],
                    'BBS_SECURITY': lines[14], 'BBS_TIME_LEFT': lines[18], 'BBS_NODE': lines[3]}
        except (OSError, IndexError):
            pass
    return info

def main():
    if len(sys.argv) < 3:
        print('usage: pbxmpy.py <drop file folder> <script.py> [arguments]')
        return 2
    folder, script = sys.argv[1], sys.argv[2]
    os.environ.update(drop_info(folder))

    # binary, unbuffered stdio (CP437 both ways)
    out = sys.stdout.buffer
    inp = sys.stdin.buffer
    sys.stdout = open(sys.stdout.fileno(), 'w', encoding='cp437', errors='replace', buffering=1, closefd=False, newline='')

    import mystic_bbs as mb

    def read_key():
        b = inp.read(1)
        return b.decode('cp437') if b else ''

    def read_line(maxlen=80):
        buf = ''
        while True:
            c = read_key()
            if c == '':
                return buf
            if c in '\r\n':
                if c == '\n' and not buf:
                    continue
                out.write(b'\r\n'); out.flush()
                return buf
            if c in '\x08\x7f':
                if buf:
                    buf = buf[:-1]; out.write(b'\x08 \x08'); out.flush()
                continue
            if c >= ' ' and len(buf) < maxlen:
                buf += c; out.write(c.encode('cp437', 'replace')); out.flush()

    mb._stdin_read_key = read_key
    mb._stdin_read_line = read_line

    # |PA in written text = Mystic's "press a key" pause (the compatibility
    # layer only knows |CL, |CR and colours; RDQ2's welcome screen ends in |PA)
    plain_write = mb.write
    def write_with_pause(text):
        parts = str(text).split('|PA')
        for i, part in enumerate(parts):
            if part:
                plain_write(part)
            if i < len(parts) - 1:
                mb.pause()
    mb.write = write_with_pause
    sys.modules['mystic_bbs'] = mb

    sys.argv = [script] + sys.argv[3:]
    os.chdir(os.path.dirname(os.path.abspath(script)) or '.')
    runpy.run_path(script, run_name='__main__')
    return 0

if __name__ == '__main__':
    sys.exit(main())
