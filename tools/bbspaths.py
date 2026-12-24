#!/usr/bin/env python3
"""bbspaths.py - PB-X: changes the paths in a copy of a board that moves to another computer

    python bbspaths.py C:\\PB                 what would change, nothing is written
    python bbspaths.py C:\\PB go              do it (old files in C:\\PB\\PATHS-BACKUP)
    python bbspaths.py C:\\PB go -rBBSPC.INI  other rules

Run it on the copy, never on the board it was copied from: it stops when the
rules' check file isn't there.

The rules (without -r: the ones below):

    [check]    a file that is only on the new computer
    [copy]     folder or file = where it goes          (copied when it isn't there yet)
    [change]   old path = new path                     (the longest one first; upper / lower case doesn't matter)
    [menus]    the same, only in menus (.MNU)
    [report]   what may not be left afterwards

"old path =" takes the old text out.  It reads menus (.MNU: PB-X makes the .PBM again by itself), language files, batch
files, scripts and settings.  Paths written with \\\\ (scripts) are changed too.
Copyright (C) 2026 PB-X contributors.  GPL 3.
"""
import os, re, shutil, sys, collections

RULES = r"""
[check]
C:\MYSTIC\MYSTIC.EXE
[copy]
C:\MYSTIC\lbdoors\info = C:\PB\DOORINFO
C:\MYSTIC\lit = C:\PB\LIT
C:\MYSTIC\themes\shadowscope\text\dpscores = C:\PB\DPSCORES
C:\MYSTIC\python\escape.ans = C:\PB\REPORTS\escape.ans
C:\MYSTIC\mysemt.rpt = C:\PB\REPORTS\mysemt.rpt
C:\MYSTIC\topcallers.ans = C:\PB\REPORTS\topcallers.ans
[change]
W:\lbdoors\info = C:\PB\DOORINFO
W:\lit = C:\PB\LIT
W:\themes\shadowscope\text\dpscores = C:\PB\DPSCORES
W:\python\escape.ans = C:\PB\REPORTS\escape.ans
W:\mysemt.rpt = C:\PB\REPORTS\mysemt.rpt
W:\topcallers.ans = C:\PB\REPORTS\topcallers.ans
 -MC:\BBS\FILES=Q:\files =
W: = C:\MYSTIC
Q: = C:\BBS
D:\DOSBox-X = C:\DOSBox-X
[menus]
[report]
W:
Q:
E:
G:
P:
"""
KINDS = {'.mnu', '.txt', '.ini', '.cfg', '.bat', '.cmd', '.py', '.js', '.json', '.lst', '.conf', '.dat', '.tpl', '.lng', '.html'}
SKIP = {'claude outputs', '_conv_src', '_mystic_import', '_to_delete', 'tests', 'backup', 'paths-backup', 'logs', 'msgbase', 'files', 'lit', 'doorinfo', 'dpscores', 'docs', 'doc', 'mplhost', 'dosc', 'sdk', 'rss', 'web'}

def rules(text):
    r, sec = collections.OrderedDict(), None
    for l in text.splitlines():
        l = l.rstrip()
        if not l.strip() or l.strip()[0] == ';': continue
        if l[0] == '[': sec = l[1:-1].lower(); r[sec] = []; continue
        if l.endswith(' ='): r[sec].append([l[:-2], '']); continue                # taken out
        r[sec].append([x.strip() for x in l.split(' = ', 1)])
    return r

def pattern(pairs):
    """one search for all of them: the longest path first, whole parts of a path only"""
    m = {}
    for old, new in pairs: m[old.lower()] = new
    alt = '|'.join(('' if o[0].isalnum() else r'(?<=.)') + re.escape(o).replace(r'\\', r'(?:\\\\|\\|/)') for o in sorted(m, key=len, reverse=True))
    rx = re.compile(r'(?:(?<![A-Za-z0-9/])|(?=[^A-Za-z0-9]))(' + alt + r')(?![A-Za-z0-9_.])' if alt else '$^', re.I)
    drive = {k for k in m if re.match('^[a-z]:$', k)}
    def sub(x, count):
        s = x.group(1); k = s.replace('\\\\', '\\').replace('/', '\\').lower()
        after = x.string[x.end():x.end() + 2]
        if k in drive and after[:1] not in ('\\', '/'): return s                 # "W: " in a text is not a path
        new = m[k]
        if '\\\\' in s or (k in drive and after == '\\\\'): new = new.replace('\\', '\\\\')
        elif '/' in s or (k in drive and after[:1] == '/'): new = new.replace('\\', '/')
        count[k] += 1
        return new
    return rx, sub

def main():
    a = [x for x in sys.argv[1:] if not x.startswith('-')]
    if not a: print(__doc__); return 2
    root, go = os.path.abspath(a[0]), 'go' in [x.lower() for x in a[1:]]
    text = RULES
    for x in sys.argv[1:]:
        if x.startswith('-r'): text = open(x[2:], encoding='utf-8').read()
    r = rules(text)
    if go:
        for c in r.get('check', []):
            if not os.path.exists(c[0]): print('Stopped: %s is not on this computer.  These rules are for another one.' % c[0]); return 1
    allx, menx = pattern(r['change']), pattern(r['change'] + r.get('menus', []))
    left = [(p[0], re.compile('(?<![A-Za-z0-9])' + re.escape(p[0]) + (r'[\\/][^\s";|<>]*' if p[0].endswith(':') else r'\d+'), re.I)) for p in r.get('report', [])]
    total, kinds, rest, changed = collections.Counter(), collections.Counter(), collections.defaultdict(collections.Counter), 0
    for d, ds, fs in os.walk(root):
        ds[:] = sorted(x for x in ds if x.lower() not in SKIP or os.path.abspath(d) != root)
        ds[:] = [x for x in ds if not os.path.islink(os.path.join(d, x))]
        for f in sorted(fs):
            ext = os.path.splitext(f)[1].lower()
            p = os.path.join(d, f)
            if ext not in KINDS or '.pre-' in f.lower() or os.path.getsize(p) > 20000000: continue
            b = open(p, 'rb').read()
            if b'\0' in b[:4096]: continue
            s = b.decode('latin-1'); n = collections.Counter()
            rx, fn = menx if ext == '.mnu' else allx
            t = rx.sub(lambda x: fn(x, n), s)
            for name, q in left:
                for hit in q.findall(t): rest[name][os.path.relpath(p, root) + '  ' + hit[:70]] += 1
            if t == s: continue
            changed += 1; total.update(n); kinds[ext] += 1
            if go:
                bk = os.path.join(root, 'PATHS-BACKUP', os.path.relpath(p, root))
                os.makedirs(os.path.dirname(bk), exist_ok=True)
                if not os.path.exists(bk): shutil.copy2(p, bk)
                open(p, 'wb').write(t.encode('latin-1'))
    for d in (root, os.path.join(root, 'DATA')):                                  # binary settings: reported, pbxcfg changes them
        for f in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            if os.path.splitext(f)[1].lower() not in ('.pro', '.pb', '.dir'): continue
            s = open(os.path.join(d, f), 'rb').read().decode('latin-1')
            for name, q in left:
                for hit in q.findall(s): rest[name][f + ' (change it in pbxcfg)  ' + hit.split('\0')[0][:70]] += 1
    print('%d files %s: %s' % (changed, 'changed' if go else 'would change', ', '.join('%d %s' % (v, k) for k, v in kinds.most_common())))
    for k, v in total.most_common(): print('  %7d  %s' % (v, k))
    for c in r.get('copy', []):
        there = os.path.exists(c[1])
        if go and not there:
            if os.path.isdir(c[0]): shutil.copytree(c[0], c[1])
            elif os.path.exists(c[0]): os.makedirs(os.path.dirname(c[1]), exist_ok=True); shutil.copy2(c[0], c[1])
        print('  copy %s -> %s%s' % (c[0], c[1], '  (is there already)' if there else '' if not go or os.path.exists(c[1]) else '  NOT FOUND'))
    print('Left over:' if any(rest.values()) else 'Nothing left over.')
    for name, c in rest.items():
        print('  %s  %d in %d places' % (name, sum(c.values()), len(c)))
        for k, v in c.most_common(25 if '-all' not in sys.argv else None): print('      %4d  %s' % (v, k))
    return 0

sys.exit(main())
