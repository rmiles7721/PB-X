"""Render a cursor-positioned ANSI file into a plain line-by-line .ANS and .ASC."""
import re, sys
W, H = 80, 50
def render(data):
    scr = [[(' ', 7) for _ in range(W)] for _ in range(H)]
    x = y = 0; fg, bold, bg = 7, 0, 0; saved = (0, 0); maxy = 0
    i = 0
    while i < len(data):
        c = data[i]
        if c == 0x1b and i + 1 < len(data) and data[i+1] == 0x5b:
            m = re.match(rb'\x1b\[([0-9;?]*)([ -/]*)([@-~])', data[i:])
            if not m: i += 1; continue
            i += m.end(); ps = [int(p) if p.isdigit() else 0 for p in m.group(1).replace(b'?', b'').split(b';')] if m.group(1) else []
            cmd = m.group(3)
            def p(n, d=1): return ps[n] if len(ps) > n and ps[n] else d
            if cmd in b'Hf': y, x = p(0) - 1, p(1) - 1
            elif cmd == b'A': y = max(0, y - p(0))
            elif cmd == b'B': y += p(0)
            elif cmd == b'C': x = min(W - 1, x + p(0))
            elif cmd == b'D': x = max(0, x - p(0))
            elif cmd == b'J' and p(0, 0) == 2: scr = [[(' ', 7) for _ in range(W)] for _ in range(H)]; x = y = 0
            elif cmd == b'K':
                for k in range(x, W): scr[y][k] = (' ', 7)
            elif cmd == b's': saved = (x, y)
            elif cmd == b'u': x, y = saved
            elif cmd == b'm':
                for v in (ps or [0]):
                    if v == 0: fg, bold, bg = 7, 0, 0
                    elif v == 1: bold = 8
                    elif 30 <= v <= 37: fg = v - 30
                    elif 40 <= v <= 47: bg = v - 40
            continue
        i += 1
        if c == 13: x = 0
        elif c == 10: y += 1
        elif c == 26: break
        else:
            if x >= W: x = 0; y += 1
            if y < H:
                scr[y][x] = (bytes([c]).decode('cp437'), fg | bold | (bg << 4)); maxy = max(maxy, y)
            x += 1
        y = min(y, H - 1)
    return scr[:maxy + 1]
ANSI_FG = [30, 34, 32, 36, 31, 35, 33, 37]   # pc colour index -> ansi (bgr order)
def sgr(a):
    fg, bg = a & 7, (a >> 4) & 7
    # attributes stored as ansi numbering already (fg = ansi 0-7)
    return f'\x1b[0;{"1;" if a & 8 else ""}{30+fg};{40+bg}m'
def to_ans(scr):
    out = ['\x1b[0m\x1b[2J\x1b[1;1H']; cur = None
    for row in scr:
        n = len(row)
        while n and row[n-1][0] == ' ' and (row[n-1][1] >> 4) == 0: n -= 1
        for ch, a in row[:n]:
            if a != cur: out.append(sgr(a)); cur = a
        # rebuild with chars
    lines = []
    out = '\x1b[0m'; cur = None; res = []
    for row in scr:
        n = len(row)
        while n and row[n-1][0] == ' ' and (row[n-1][1] >> 4) == 0: n -= 1
        s = ''
        for ch, a in row[:n]:
            if a != cur: s += sgr(a); cur = a
            s += ch
        res.append(s)
    return ('\x1b[0m\x0c' + '\r\n'.join(res) + '\x1b[0m\r\n').encode('cp437')
def to_asc(scr):
    return ('\x0c' + '\r\n'.join(''.join(c for c, a in r).rstrip() for r in scr) + '\r\n').encode('cp437')
if __name__ == '__main__':
    src, ans, asc = sys.argv[1:4]
    scr = render(open(src, 'rb').read())
    if ans != '-': open(ans, 'wb').write(to_ans(scr))
    if asc != '-': open(asc, 'wb').write(to_asc(scr))
