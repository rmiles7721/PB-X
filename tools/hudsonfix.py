#!/usr/bin/env python3
"""
hudsonfix.py - turn Hudson message base files written by PB-X before the
2026-12-23 fix (commit after 00af12c) into real Hudson files.

Before the fix PB-X wrote MSGINFO.BBS, MSGIDX.BBS and MSGHDR.BBS with
4-byte numbers and C padding (records of 812, 8 and 212 bytes) instead of
Hudson's 16-bit packed records (406, 3 and 187 bytes).  MSGTOIDX.BBS and
MSGTXT.BBS were already right and are left alone.

Usage:  python hudsonfix.py <folder with the MSG*.BBS files>
Each changed file is first copied to <name>.pre-hudsonfix.  A folder that
is already in Hudson format is left as it is.
"""
import os
import shutil
import struct
import sys


def conv_info(d):
    v = struct.unpack('<203i', d[:812])
    return struct.pack('<203h', *[x if -32768 <= x < 32768 else 0 for x in v])


def conv_idx(d):
    out = bytearray()
    for i in range(len(d) // 8):
        num, area = struct.unpack('<iB', d[i * 8:i * 8 + 5])
        out += struct.pack('<hB', num, area)
    return bytes(out)


# old layout (offsets of the 4-byte-int, padded struct)
def conv_hdr(d):
    out = bytearray()
    for i in range(len(d) // 212):
        r = d[i * 212:(i + 1) * 212]
        ints = struct.unpack('<iiii', r[0:16])
        start, = struct.unpack('<H', r[16:18])
        rest = struct.unpack('<iiiii', r[20:40])
        dz, oz = struct.unpack('<bb', r[40:42])
        cost, = struct.unpack('<i', r[44:48])
        attrs = r[48:51]
        strings = r[51:205]                 # postTime 6, postDate 9, to 36, from 36, subj 67
        dates = r[205:211]                  # recvDate 3, recvTime 3
        rec = struct.pack('<hhhhHhhhhhbbh', ints[0], ints[1], ints[2], ints[3], start,
                          rest[0], rest[1], rest[2], rest[3], rest[4], dz, oz, cost)
        rec += attrs + strings + dates
        assert len(rec) == 187
        out += rec
    return bytes(out)


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 1
    folder = sys.argv[1]
    def path(n):
        for c in (n, n.lower()):
            p = os.path.join(folder, c)
            if os.path.exists(p):
                return p
        return None
    info = path('MSGINFO.BBS')
    if not info:
        print('no MSGINFO.BBS in', folder)
        return 1
    size = os.path.getsize(info)
    if size == 406:
        print('already Hudson format:', folder)
        return 0
    if size != 812:
        print('MSGINFO.BBS is %d bytes - not the old PB-X layout, nothing changed' % size)
        return 1
    hdr, idx = path('MSGHDR.BBS'), path('MSGIDX.BBS')
    for p in (hdr, idx):
        if p and os.path.getsize(p) % (212 if p == hdr else 8):
            print(p, 'has an odd size - nothing changed')
            return 1
    for p, fn in ((info, conv_info), (idx, conv_idx), (hdr, conv_hdr)):
        if not p:
            continue
        d = open(p, 'rb').read()
        shutil.copy2(p, p + '.pre-hudsonfix')
        open(p, 'wb').write(fn(d))
        print('converted', p, len(d), '->', os.path.getsize(p))
    return 0


if __name__ == '__main__':
    sys.exit(main())
