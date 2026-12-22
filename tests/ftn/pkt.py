#!/usr/bin/env python3
"""Independent FTS-0001 / FSC-0048 packet maker and reader for the pbxtoss test.

  pkt.py make OUT.pkt FROM TO PASSWORD MSGSPEC...   MSGSPEC = echo:TAG:MSGID:subject | net:DEST:subject
  pkt.py read FILE.pkt                               prints header and messages (one line each + text)
"""
import struct, sys, time, zipfile

def addr(s):
    z, rest = s.split(':'); n, rest = rest.split('/')
    f, p = (rest.split('.') + ['0'])[:2]
    return int(z), int(n), int(f), int(p)

def header(o, d, pw):
    t = time.localtime()
    h = struct.pack('<HHHHHHHHHHHH', o[2], d[2], t.tm_year, t.tm_mon - 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, 0, 2, o[1], d[1])
    h += bytes([0xFE, 1]) + pw.encode().ljust(8, b'\0')[:8]
    h += struct.pack('<HHHH', o[0], d[0], 0, 0x0100) + bytes([0, 0]) + struct.pack('<HHHHHI', 1, o[0], d[0], o[3], d[3], 0)
    assert len(h) == 58
    return h

def message(o, d, frm, to, subj, text, attr=0):
    m = struct.pack('<HHHHHHH', 2, o[2], d[2], o[1], d[1], attr, 0)
    m += time.strftime('%d %b %y  %H:%M:%S').encode() + b'\0'
    return m + to.encode() + b'\0' + frm.encode() + b'\0' + subj.encode() + b'\0' + text.encode('cp437') + b'\0'

def make(out, frm, to, pw, specs):
    o, d = addr(frm), addr(to)
    b = header(o, d, pw)
    for s in specs:
        k = s.split(':', 1)
        if k[0] == 'echo':
            tag, mid, subj = k[1].split(':', 2)
            text = ('AREA:%s\r\x01MSGID: %d:%d/%d %s\r\x01TZUTC: -0500\rHello from %s.\r\r--- test\r'
                    ' * Origin: Sender (%d:%d/%d)\rSEEN-BY: %d/%d\r\x01PATH: %d/%d\r') % (
                    tag, o[0], o[1], o[2], mid, frm, o[0], o[1], o[2], o[1], o[2], o[1], o[2])
            b += message(o, d, 'Sender', 'All', subj, text)
        elif k[0] == 'areafix':          # areafix:DEST:password:line|line|...
            dest, pw, lines = k[1].rsplit(':', 2)
            dd = addr(dest)
            text = '\x01INTL %d:%d/%d %d:%d/%d\r\x01MSGID: %d:%d/%d 00000002\r%s\r--- test\r' % (
                dd[0], dd[1], dd[2], o[0], o[1], o[2], o[0], o[1], o[2], '\r'.join(lines.split('|')))
            b += message(o, dd, 'Down Sysop', 'AreaFix', pw, text, 1)
        else:
            dest, subj = k[1].rsplit(':', 1)
            dd = addr(dest)
            text = '\x01INTL %d:%d/%d %d:%d/%d\r\x01MSGID: %d:%d/%d 00000001\rNetmail text.\r' % (
                dd[0], dd[1], dd[2], o[0], o[1], o[2], o[0], o[1], o[2])
            if dd[3]: text = '\x01TOPT %d\r' % dd[3] + text
            b += message(o, dd, 'Sender', 'Sysop', subj, text, 1)
    b += b'\0\0'
    open(out, 'wb').write(b)

def read(data):
    h = struct.unpack_from('<HHHHHHHHHHHH', data, 0)
    pw = data[26:34].split(b'\0')[0].decode()
    cw, cwc = struct.unpack_from('<HH', data, 44)[0], struct.unpack_from('<H', data, 40)[0]
    oz, dz, op, dp = struct.unpack_from('<HHHH', data, 46)
    print('HEADER %d:%d/%d.%d -> %d:%d/%d.%d pw=%s cw=%04x/%04x' % (oz, h[10], h[0], op, dz, h[11], h[1], dp, pw, cw, cwc))
    i = 58
    while True:
        (t,) = struct.unpack_from('<H', data, i)
        if t == 0: break
        assert t == 2, t
        _, on, dn, onet, dnet, attr, cost = struct.unpack_from('<HHHHHHH', data, i); i += 14
        parts = []
        for n in range(5):
            j = data.index(b'\0', i); parts.append(data[i:j]); i = j + 1
        date, to, frm, subj, text = [p.decode('cp437') for p in parts]
        print('MSG %d/%d -> %d/%d attr=%04x date=[%s] from=[%s] to=[%s] subj=[%s]' % (onet, on, dnet, dn, attr, date, frm, to, subj))
        for line in text.split('\r'):
            if line: print('  ' + line.replace('\x01', '^A'))

if __name__ == '__main__':
    if sys.argv[1] == 'make': make(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5], sys.argv[6:])
    elif sys.argv[1] == 'read':
        for f in sys.argv[2:]:
            if zipfile.is_zipfile(f):
                for n in zipfile.ZipFile(f).namelist():
                    print('BUNDLE', f.split('/')[-1], n); read(zipfile.ZipFile(f).read(n))
            else: read(open(f, 'rb').read())
