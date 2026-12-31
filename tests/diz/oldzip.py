"""ZIP files as PKZIP 0.9 and 1.x made them: Shrink (1), Reduce (2-5), Implode (6).  Packs simply, not well."""
import struct, zlib
class Bits:
    def __init__(s): s.v = s.n = 0; s.o = bytearray()
    def put(s, v, n):
        s.v |= v << s.n; s.n += n
        while s.n >= 8: s.o.append(s.v & 255); s.v >>= 8; s.n -= 8
    def end(s):
        if s.n: s.o.append(s.v & 255)
        return bytes(s.o)
def shrink(d, codes=8192):
    b = Bits(); t = {}; used = {}; w = 9; last = 256
    if not d: return b''
    cur = d[0]
    def emit(c):
        nonlocal w
        while c >= 1 << w: b.put(256, w); b.put(1, w); w += 1
        b.put(c, w)
    def slot():
        k = last + 1
        while k in used: k += 1
        return k
    for c in d[1:]:
        if (cur, c) in t: cur = t[cur, c]; continue
        emit(cur); k = slot()
        if k >= codes:                                   # full: free the codes nothing is built on
            b.put(256, w); b.put(2, w)
            par = {p for p, _ in used.values()}
            for k in [k for k in used if k not in par]:
                x = used.pop(k)
                if t.get(x) == k: del t[x]
            last = 256; k = slot()
        if cur < 256 or cur in used: t[cur, c] = k       # else the unpacker makes a code that can't be used
        used[k] = (cur, c); last = k; cur = c
    emit(cur)
    return b.end()
def matches(d, window, lo, hi):
    """(None, letter) or (distance, length)"""
    i = 0; seen = {}
    while i < len(d):
        k = d[i:i + 3]; j = seen.get(k); n = 0
        if j is not None and len(k) == 3 and i - j <= window:
            while n < hi and i + n < len(d) and d[j + n] == d[i + n]: n += 1
        if n >= lo: yield i - j, n
        else: n = 1; yield None, d[i]
        for q in range(i, i + n): seen[d[q:q + 3]] = q
        i += n
def reduce(d, f):
    o = bytearray(); lens = 0xFF >> f
    for dist, x in matches(d, 256 << f, 4, lens + 255 + 3):
        if dist is None: o += bytes([144, 0]) if x == 144 else bytes([x]); continue
        n = x - 3; hi, lo = divmod(dist - 1, 256)
        o += bytes([144, hi << (8 - f) | min(n, lens)]) + (bytes([n - lens]) if n >= lens else b'') + bytes([lo])
    fol = [{} for _ in range(256)]; p = 0
    for c in o: fol[p][c] = fol[p].get(c, 0) + 1; p = c
    fol = [sorted(x, key=lambda c: (-x[c], c))[:32 if i % 3 else 5] for i, x in enumerate(fol)]
    b = Bits()
    for i in range(255, -1, -1):
        b.put(len(fol[i]), 6)
        for c in fol[i]: b.put(c, 8)
    p = 0
    for c in o:
        s = fol[p]
        if s:
            if c in s: b.put(0, 1); b.put(s.index(c), max(1, (len(s) - 1).bit_length()))
            else: b.put(1, 1); b.put(c, 8)
        else: b.put(c, 8)
        p = c
    return b.end()
def tree(lens):
    """the tree as it is in the file, and {value: (code, length)} with the first bit lowest"""
    o = bytearray(); i = 0
    while i < len(lens):
        n = 1
        while n < 16 and i + n < len(lens) and lens[i + n] == lens[i]: n += 1
        o.append((n - 1) << 4 | lens[i] - 1); i += n
    s = sorted(range(len(lens)), key=lambda v: (lens[v], v)); codes = {}; code = inc = last = 0
    for v in reversed(s):
        code += inc
        if lens[v] != last: last = lens[v]; inc = 1 << (16 - last)
        codes[v] = (int(format(code, '016b')[::-1], 2), lens[v])
    return bytes([len(o) - 1]) + bytes(o), codes
def implode(d, flags, shortest=None):
    """flags: 2 = window of 8 KB, 4 = a tree for the letters too"""
    lo = shortest or (3 if flags & 4 else 2); low = 7 if flags & 2 else 6
    b = Bits(); L = tree([5] * 16 + [6] * 16 + [7] * 32); D = tree([3] * 2 + [5] * 8 + [6] * 20 + [7] * 14 + [8] * 20)
    C = tree([7 if 32 <= i < 128 else 9 if i < 192 and i >= 128 or i < 32 else 10 for i in range(256)])
    for t in ([C] if flags & 4 else []) + [L, D]:
        for x in t[0]: b.put(x, 8)
    for dist, x in matches(d, 64 << low, 3, 63 + 255 + lo):
        if dist is None: b.put(1, 1); b.put(*(C[1][x] if flags & 4 else (x, 8))); continue
        b.put(0, 1); hi, l = divmod(dist - 1, 1 << low); b.put(l, low); b.put(*D[1][hi]); n = x - lo; b.put(*L[1][min(n, 63)])
        if n >= 63: b.put(n - 63, 8)
    return b.end()
def zipped(files):
    """[(name, method, flags, packed, plain)] -> a ZIP"""
    o = c = b''
    for n, m, f, p, d in files:
        h = struct.pack('<HHHIIIIHH', 10, f, m, 0x15000000, zlib.crc32(d), len(p), len(d), len(n), 0)
        c += b'PK\1\2\x0a\0' + h + struct.pack('<HHHII', 0, 0, 0, 0, len(o)) + n.encode()
        o += b'PK\3\4' + h + n.encode() + p
    return o + c + b'PK\5\6' + struct.pack('<HHHHIIH', 0, 0, len(files), len(files), len(c), len(o), 0)
