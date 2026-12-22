#!/usr/bin/env python3
"""Mystic BBS 1.12 file bases -> PB-X (ProBoard 2.x) file areas.

Usage: fbases2pbx.py <mystic data dir> <out dir> [--lists C:\\PB\\FILES\\LISTS\\]

Reads  fbases.dat, groups_f.dat and each base's <file>.DIR / .DES
Writes <out>/FILECFG.PRO       one 266-byte area per Mystic base, same order
       <out>/FGROUPS.PB        the Mystic file groups (100 bytes each)
       <out>/LISTS/<file>.BBS  ProBoard file lists (FILES.BBS format)
       <out>/FILESIDX.PB       8.3 names (15-byte FilesIdx records)
       <out>/FILESIDX.PBX      PB-X long names: "area<TAB>name" lines
       <out>/FBASES-REPORT.txt

FILES.BBS lines carry date and size, so listing a big area doesn't have
to look at every file on disk:
    NAME.ZIP  MM-DD-YYYY  12345 [3] First description line
                                   | more lines
A name that isn't 8.3 (long, spaces, several dots) is written in quotes -
PB-X reads "Long Name (1990).zip"; ProBoard 2.30 would not.
The paths are kept as Mystic has them (c:\\bbs\\files\\...); on a machine
where they live elsewhere, run pbx/pbxd with -MC:\\BBS=<where they are>.
"""
import os, re, struct, sys, argparse, datetime, collections

AREA = 266
GROUP = 100

# Mystic security level -> ProBoard level (same as mystic2pbx.py)
LEVELS = {10: 10, 20: 35, 25: 45, 255: 100}
def map_level(v):
    if v <= 0: return 0
    for m in sorted(LEVELS):
        if v <= m: return LEVELS[m]
    return LEVELS[max(LEVELS)]

def pstr(b, o, maxl):
    l = min(b[o], maxl)
    return b[o + 1:o + 1 + l].decode('cp437'), o + 1 + maxl

def cfix(s, n):
    b = s.encode('cp437', 'replace')[:n - 1]
    return b + b'\0' * (n - len(b))

def read_bases(path):
    d = open(path, 'rb').read(); R = 640
    out = []
    for i in range(len(d) // R):
        r = d[i * R:(i + 1) * R]; o = 2
        f = {'index': struct.unpack_from('<H', r, 0)[0]}
        for k, m in [('name', 60), ('ftp', 60), ('file', 40), ('disp', 20), ('tpl', 20), ('list', 30),
                     ('ftpacs', 30), ('dl', 30), ('ul', 30), ('hatch', 30), ('sysop', 30), ('passe', 30),
                     ('path', 80)]:
            f[k], o = pstr(r, o, m)
        f['defscan'] = r[o]
        f['flags'], f['created'] = struct.unpack_from('<iI', r, o + 1)
        out.append(f)
    return out

def read_groups(path):
    if not os.path.exists(path): return []
    g = open(path, 'rb').read(); R = 206; out = []
    for i in range(len(g) // R):
        r = g[i * R:(i + 1) * R]
        uid = struct.unpack_from('<i', r, 0)[0]
        name, o = pstr(r, 4, 80)
        short, o = pstr(r, o, 40)
        info, o = pstr(r, o, 40)
        acs, o = pstr(r, o, 30)
        out.append(dict(uid=uid, name=name, acs=acs))
    return out

def acs_level(acs):
    lv = [int(v) for v in re.findall(r'(?<![!A-Za-z])s(\d+)', acs or '')]
    return map_level(max(lv)) if lv else 0

def acs_groups(acs):
    return [int(v) for v in re.findall(r'(?<![!A-Za-z])z(\d+)', acs or '')]

REC = 256          # RecFileList
def read_dir(dirpath, despath):
    d = open(dirpath, 'rb').read()
    des = open(despath, 'rb').read() if os.path.exists(despath) else b''
    if len(d) % REC: return None
    out = []
    for i in range(0, len(d), REC):
        r = d[i:i + REC]
        name = r[1:1 + min(r[0], 160)].decode('cp437')
        size, upl, ftime, lastdl = struct.unpack_from('<QQQQ', r, 161)
        uploader, o = pstr(r, 193, 30)
        flags, dls = struct.unpack_from('<ii', r, o)
        ptr, = struct.unpack_from('<Q', r, o + 8)
        lines = r[o + 16]
        desc = []; p = ptr
        for _ in range(lines):
            if p >= len(des): break
            l = des[p]; desc.append(des[p + 1:p + 1 + l].decode('cp437')); p += 1 + l
        out.append(dict(name=name, size=size, time=ftime or upl, flags=flags, dls=dls, desc=desc))
    return out

def is83(n):
    if len(n) > 12 or ' ' in n or n.count('.') > 1 or '"' in n: return False
    b, _, e = n.partition('.')
    return 0 < len(b) <= 8 and len(e) <= 3 and re.match(r'^[A-Za-z0-9_#$][A-Za-z0-9_#$!%&\'()@^`{}~\-]*$', b) is not None

def clean(t):
    t = re.sub(r'\x1b\[[0-9;]*[A-Za-z]', '', t)          # ANSI in descriptions
    t = re.sub(r'\|\d\d|\|[A-Z]{2}|\|\[[XY]\d\d', '', t)          # Mystic pipe colours / MCI codes
    return t.replace('\t', ' ').rstrip()

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('data'); ap.add_argument('out')
    ap.add_argument('--lists', default='C:\\PB\\FILES\\LISTS\\')
    a = ap.parse_args()
    os.makedirs(os.path.join(a.out, 'LISTS'), exist_ok=True)
    rep = []; stats = collections.Counter()

    groups = read_groups(os.path.join(a.data, 'groups_f.dat'))
    with open(os.path.join(a.out, 'FGROUPS.PB'), 'wb') as f:
        for g in groups:
            rec = cfix(g['name'], 80) + struct.pack('<HII', acs_level(g['acs']), 0, 0) + b'\0' * 10
            assert len(rec) == GROUP
            f.write(rec)
    rep.append(f'{len(groups)} file groups -> FGROUPS.PB')

    bases = read_bases(os.path.join(a.data, 'fbases.dat'))
    files_in = {f.lower(): f for f in os.listdir(a.data)}
    area_out = bytearray(); idx = bytearray(); lidx = []
    used_lists = set()
    for n, b in enumerate(bases, 1):
        stem = b['file'] or f'AREA{n}'
        lst = stem.upper()
        k = 1
        while lst in used_lists: k += 1; lst = f'{stem.upper()}{k}'
        used_lists.add(lst)
        lvl = max(acs_level(b['list']), acs_level(b['dl']))
        grps = [g for g in acs_groups(b['list'] + '|' + b['dl']) if 0 < g < 256][:4]
        rec = cfix(b['name'], 80) + cfix(a.lists + lst + '.BBS', 80) + cfix(b['path'], 80)
        rec += struct.pack('<HI', lvl, 0)              # level, flags
        rec += bytes([1 if b['flags'] & 2 else 0])      # cdrom = Mystic "slow media"
        rec += struct.pack('<hh', 0, 0)                 # maxfiles, maxkb
        rec += bytes([0, 1 if b['flags'] & 4 else 0])   # notops, free
        rec += bytes(grps + [0] * (4 - len(grps)))
        rec += bytes([0, 0]) + struct.pack('<I', 0)     # allGroups, minAge, flagsNot
        rec += bytes([0]) + b'\0\0'                     # dateFormat MM/DD/YY, extra
        assert len(rec) == AREA, len(rec)
        area_out += rec

        dirp = files_in.get(stem.lower() + '.dir'); desp = files_in.get(stem.lower() + '.des')
        files = read_dir(os.path.join(a.data, dirp), os.path.join(a.data, desp or '-')) if dirp else []
        if files is None:
            rep.append(f'  area {n} {b["name"]}: {stem}.DIR has a bad size - list left empty'); files = []; stats['bad lists'] += 1
        lines = []
        for fl in files:
            if fl['flags'] & 4: stats['deleted skipped'] += 1; continue      # FDirDeleted
            name = fl['name']
            nm = name if is83(name) else '"' + name.replace('"', "'") + '"'
            try: dt = datetime.datetime.fromtimestamp(fl['time'], datetime.timezone.utc) if fl['time'] else None
            except (OverflowError, OSError, ValueError): dt = None
            ds = dt.strftime('%m-%d-%Y') if dt and 1980 <= dt.year <= 2155 else ''
            desc = [clean(x) for x in fl['desc']] or ['']
            while len(desc) > 1 and not desc[-1].strip(): desc.pop()
            first = desc[0].strip() or 'No description'
            if fl['flags'] & 1: first = '(offline) ' + first; stats['offline'] += 1
            lines.append(f'{nm}  {ds}  {fl["size"]} [{fl["dls"]}] {first}' if ds else
                         f'{nm}  {fl["size"]} [{fl["dls"]}] {first}')
            for d in desc[1:]:
                lines.append(' ' * 31 + '| ' + d.strip())
            stats['files'] += 1
            if is83(name):
                idx += cfix(name.upper(), 13) + struct.pack('<H', n)
            else:
                lidx.append(f'{n}\t{name}'); stats['long names'] += 1
        with open(os.path.join(a.out, 'LISTS', lst + '.BBS'), 'wb') as f:
            f.write(('\r\n'.join(lines) + ('\r\n' if lines else '')).encode('cp437', 'replace'))
    open(os.path.join(a.out, 'FILECFG.PRO'), 'wb').write(area_out)
    open(os.path.join(a.out, 'FILESIDX.PB'), 'wb').write(idx)
    open(os.path.join(a.out, 'FILESIDX.PBX'), 'wb').write(('\n'.join(lidx) + '\n').encode('cp437', 'replace'))
    rep.insert(0, f'{len(bases)} file bases -> FILECFG.PRO; ' + ', '.join(f'{k}={v}' for k, v in sorted(stats.items())))
    open(os.path.join(a.out, 'FBASES-REPORT.txt'), 'wb').write(('\r\n'.join(rep) + '\r\n').encode('cp437', 'replace'))
    print(rep[0])

if __name__ == '__main__':
    main()
