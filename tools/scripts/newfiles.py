#!/usr/bin/env python3
"""newfiles - which file areas are in new file scans and posts, for many areas at once.
The same as "New files" of each area in pbxcfg (Alt-W in its list).

    newfiles.py [-D<dir>]                    the areas that say No
    newfiles.py [-D<dir>] no  <areas> ...    what would change to No; with -w it does
    newfiles.py [-D<dir>] yes <areas> ...    the same for Yes

    <areas>   12         a number            40-95   numbers
              "*cdrom*"  a name, * and ?     "group:Simtel*"  the areas of a group
              @list.txt  a file with one of these in each line, or a
                         number, a tab and the name that area must have
    -D<dir>   PB-X's folder (default: the folder above this script's)
    -w        write; the old FILECFG.PRO is kept as FILECFG.BAK

Something that fits no area is an error, and then nothing is written."""
import fnmatch, os, re, shutil, sys
SIZE, GROUPS, ALL, FLAG = 266, 253, 257, 265          # a record of FILECFG.PRO, _FileArea in src/pb2/pb_lib.hpp


def text(b): return b.split(b'\0')[0].decode('cp437').strip()


def main(argv):
    root, write, a = os.path.dirname(os.path.dirname(os.path.abspath(__file__))), False, []
    for x in argv:
        if x[:2] == '-D': root = x[2:]
        elif x == '-w': write = True
        else: a.append(x)
    if a and (a[0].lower() not in ('yes', 'no') or len(a) < 2): print(__doc__); return 2
    data = os.path.join(root, 'DATA') if os.path.isfile(os.path.join(root, 'DATA', 'FILECFG.PRO')) else root
    path = os.path.join(data, 'FILECFG.PRO')
    try: cfg = open(path, 'rb').read()
    except OSError as e: print('newfiles: %s' % e); return 1
    if len(cfg) % SIZE: print('newfiles: %s has a strange size, nothing done' % path); return 1
    try: g = open(os.path.join(data, 'FGROUPS.PB'), 'rb').read()
    except OSError: g = b''
    groups = {i // 100 + 1: text(g[i:i + 80]) for i in range(0, len(g), 100)}
    areas = {i // SIZE + 1: cfg[i:i + SIZE] for i in range(0, len(cfg), SIZE) if text(cfg[i:i + 80])}
    quiet = lambda n: areas[n][FLAG] & 1
    if not a:
        off = [n for n in areas if quiet(n)]
        for n in off: print('%5d  %s' % (n, text(areas[n][:80])))
        print('%d of %d file areas say New files: No' % (len(off), len(areas)))
        return 0
    words, bad, picked = [], [], set()
    for x in a[1:]:
        if x[0] != '@': words.append(x); continue
        try: words += [l.strip() for l in open(x[1:], encoding='cp437') if l.strip()]
        except OSError as e: bad.append(str(e))
    for x in words:
        m = re.fullmatch(r'(\d+)(?:-(\d+))?', x)
        num, tab, name = x.partition('\t')
        if tab:
            n = int(num) if num.strip().isdigit() else 0
            hit = [n] if n in areas and text(areas[n][:80]).lower() == name.strip().lower() else []
        elif m: hit = [n for n in areas if int(m[1]) <= n <= int(m[2] or m[1])]
        elif x.lower().startswith('group:'):
            nums = {n for n, name in groups.items() if name and fnmatch.fnmatchcase(name.lower(), x[6:].strip().lower())}
            hit = [n for n in areas if not areas[n][ALL] and nums & set(areas[n][GROUPS:GROUPS + 4])]
        else: hit = [n for n in areas if fnmatch.fnmatchcase(text(areas[n][:80]).lower(), x.lower())]
        if not hit: bad.append('no area fits "%s"' % x.replace('\t', ' '))
        picked.update(hit)
    for x in bad: print('newfiles: ' + x)
    no = a[0].lower() == 'no'
    change = sorted(n for n in picked if bool(quiet(n)) != no)
    for n in change: print('%5d  %s' % (n, text(areas[n][:80])))
    print('%d areas, %d of them %s to %s' % (len(picked), len(change), 'change' if write and not bad else 'would change', 'No' if no else 'Yes'))
    if bad: return 1
    if write and change:
        shutil.copy2(path, os.path.join(data, 'FILECFG.BAK'))
        with open(path, 'r+b') as f:
            for n in change:
                at = (n - 1) * SIZE
                f.seek(at)
                if f.read(80) != areas[n][:80]: print('newfiles: area %d was changed just now, stopped there' % n); return 1
                f.seek(at + FLAG); old = f.read(1)[0]
                f.seek(at + FLAG); f.write(bytes([old | 1 if no else old & ~1]))
    return 0


if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
