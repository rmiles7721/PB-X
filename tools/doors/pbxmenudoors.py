#!/usr/bin/env python3
"""pbxmenudoors - point the door items of PB-X text menus (.MNU) at the
batch files made by pbxbats.py

  pbxmenudoors.py --map <BATS>\\DOORMAP.TXT --pb C:\\PB  <folder with .MNU files> ...

Every function 7 item whose program (or, for C:\\PB\\PBXNF.BAT, whose door
batch file) is in DOORMAP.TXT gets the new PB-X command.  Other C:\\ paths
in function 7 items are moved into <PB>\\DOSC (the PB-X "virtual C:").
Writes a list of the changes to MENUDOORS-REPORT.txt in the first folder.
"""
import argparse, os, re, sys, collections

def key_of(cmd):
    """the file a command runs, normalised, and its arguments"""
    w = cmd.split()
    if w and w[0] in ('*J', '*j'): w = w[1:]
    if not w: return None, ''
    if w[0].lower().endswith(('nf.bat', 'pbxdx.bat')):
        rest = w[1:]
        while rest and re.match(r'(?i)^(/[nh]\S*|\*#|\*k|%[0-9nh])$', rest[0]): rest = rest[1:]
        if not rest: return None, ''
        f, args = rest[0], rest[1:]
    else:
        f, args = w[0], w[1:]
    f = f.lower().replace('c:\\mystic\\doors\\', 'c:\\bbs\\doors\\')
    if f in ('python', 'python3', 'py') and args:
        f, args = 'python ' + args[0].lower().replace('c:\\mystic\\doors\\', 'c:\\bbs\\doors\\'), args[1:]
    return f, ' '.join(args).lower()

def mystic_args(s):
    return (s.replace('%P', '*U').replace('%3', '*#').replace('%N', '*#').replace('%0', '*K')
             .replace('%H', '*K').replace('%T', '*T')).lower()

def unq(s):
    return re.sub(r'\\x([0-9A-Fa-f]{2})', lambda m: chr(int(m.group(1), 16)), s)

def q(s):
    o = ''
    for i, c in enumerate(s):
        if ord(c) < 32 or c == '"' or (c == '\\' and re.match(r'(?i)x[0-9a-f]{2}', s[i+1:i+4])):
            o += '\\x%02X' % ord(c)
        else:
            o += c
    return '"' + o + '"'

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--map', required=True)
    ap.add_argument('--pb', default='C:\\PB')
    ap.add_argument('--doors', help='copy of C:\\BBS\\doors (for DOSXTRN/NetFoss doors not in the map)')
    ap.add_argument('--bats', help='the BATS folder pbxbats.py made')
    ap.add_argument('--mystic-drive', default='W:', help='where the BBS PC\'s C:\\MYSTIC is (for screens)')
    ap.add_argument('--bbs-drive', default='Q:', help='where the BBS PC\'s C:\\BBS is')
    ap.add_argument('--bbs-root', default='Q:', help='as pbxbats.py --bbs-root (the doors\' C:\\BBS)')
    ap.add_argument('dirs', nargs='+')
    a = ap.parse_args()
    conv = None
    if a.doors and a.bats:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import pbxbats
        class A: pass
        ca = A(); ca.doors = a.doors; ca.mystic = None; ca.out = a.bats; ca.pb = a.pb
        ca.bbs_root = a.bbs_root
        ca.dosbox = 'D:\\DOSBox-X\\dosbox-x.exe'; ca.doors_dat = None
        conv = pbxbats.Conv(ca)
        for n in os.listdir(os.path.join(a.bats, 'DOS')):
            conv.dosnames['existing:' + n.lower()] = n.upper()
    dosc = a.pb.rstrip('\\') + '\\DOSC'

    table = collections.defaultdict(list)
    for line in open(a.map, encoding='cp437', errors='replace'):
        if line.startswith(';'): continue
        p = line.rstrip('\r\n').split('\t')
        if len(p) != 3: continue
        f, args = key_of(p[1])
        if f: table[f].append((mystic_args(args), p[2]))

    native = re.compile(r'(?i)(?<![\w\\:])c:\\(?!pb\\|pbx64\\)')
    rep, changed, files = [], 0, 0
    item = re.compile(r'^(\S+\s+)(\d+)(\s+\d+\s+)"((?:[^"\\]|\\x[0-9A-Fa-f]{2}|\\)*)"(.*)$')
    for d in a.dirs:
        for nm in sorted(os.listdir(d)):
            if not nm.upper().endswith('.MNU'): continue
            path = os.path.join(d, nm)
            lines = open(path, 'rb').read().decode('cp437').split('\r\n')
            out, any_ = [], False
            for l in lines:
                m = item.match(l)
                if m and m.group(2) == '7':
                    data = unq(m.group(4))
                    f, args = key_of(data)
                    new = None
                    w0 = data.split()[0].lower() if data.split() else ''
                    if f not in table and conv and (w0.endswith('pbxdx.bat') or w0.endswith('pbxnf.bat')):
                        dn = conv.nf(f.replace('*#', '%3'), [])
                        if dn:
                            rest = data.split()[1:]
                            while rest and rest[0].lower() in ('*#', '*k'): rest = rest[1:]
                            args = ' '.join(rest[1:])
                            runner = 'PBXDX.BAT' if w0.endswith('pbxdx.bat') else 'PBXNF.BAT'
                            table[f] = [(args.lower(), f'{a.pb}\\BATS\\{runner} *# *K {dn} {args}'.rstrip())]
                    if f in table:
                        cands = table[f]
                        new = next((n for ar, n in cands if ar == args), None) or cands[0][1]
                    elif f and re.search(r'(?i)(?<![\w\\:])c:\\(?!pb)', data):
                        new = native.sub(dosc.replace('\\', '\\\\') + '\\\\', data)
                    if new and new != data:
                        if len(new) > 159:
                            rep.append(f'TOO LONG {nm}: {new}')
                        else:
                            rep.append(f'{nm}: {data}  ->  {new}')
                            l = m.group(1) + m.group(2) + m.group(3) + q(new) + m.group(5)
                            changed += 1; any_ = True
                elif m and re.search(r'(?i)c:\\(mystic|bbs)\\', unq(m.group(4))):
                    # screens and files shown from the BBS PC (read only): C:\MYSTIC = W:\, C:\BBS = Q:\
                    data = unq(m.group(4))
                    new = re.sub(r'(?i)c:\\mystic\\', lambda x: a.mystic_drive + '\\', data)
                    new = re.sub(r'(?i)c:\\bbs\\', lambda x: a.bbs_drive + '\\', new)
                    if new != data and len(new) < 160:
                        rep.append(f'{nm}: {data}  ->  {new}')
                        l = m.group(1) + m.group(2) + m.group(3) + q(new) + m.group(5)
                        changed += 1; any_ = True
                out.append(l)
            if any_:
                open(path, 'wb').write('\r\n'.join(out).encode('cp437'))
                files += 1
    with open(os.path.join(a.dirs[0], 'MENUDOORS-REPORT.txt'), 'w', newline='\r\n') as f:
        f.write(f'{changed} door items changed in {files} menus\n\n' + '\n'.join(rep) + '\n')
    print(f'{changed} door items changed in {files} menus')

if __name__ == '__main__':
    main()
