#!/usr/bin/env python3
"""doorlist2pbx.py - Mystic's lightbar door list data (doors.dat) -> PB-X's
DOORLIST.DAT (DOORLIST.PEX, docs/DOORLIST.md).

  doorlist2pbx.py <doors.dat> <Mystic themes folder> <theme> <PB-X menus folder> <out> ["Name=MENU KEY" ...]
(the last ones: for games the tool can't place itself)

Names, types, authors, descriptions and categories are kept.  The commands are
not copied: each game becomes "KEY <menu> <key>", its place in the PB-X door
menus, found through the Mystic menu item with the same commands.  An old <out>
is read first: entries (T/G) already in it by category and name keep their
lines, so edits survive; new ones are added.
Reads only, apart from <out>.  Passwords in door commands are never printed.
"""
import sys, os, struct, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mnu import read_mnu
from mystic2pbx import Names

RUN = {'DD', 'DX', 'DS', 'D3', 'DG', 'IR', 'IT', 'GX', 'GY', 'GO', 'GS', 'GT', 'GA', 'MW'}

def pbm(path):
    d = open(path, 'rb').read(); out = []
    for i in range(315, len(d) - 513, 514):
        it = d[i:i + 514]
        fn = struct.unpack('<H', it[326:328])[0]
        ext = it[464:514][1:9].split(b'\0')[0].decode('cp437')
        key = ext.upper() if ext else chr(it[325]).upper()
        out.append((key, fn, struct.unpack('<H', it[344:346])[0]))
    return out

def fields(l): return [('' if f == '-' else f) for f in l.split('\t')]

def main():
    if len(sys.argv) < 6: sys.exit(__doc__)
    dat, themes, theme, pbdir, out = sys.argv[1:6]
    given = dict((a.split('=', 1)[0].lower(), a.split('=', 1)[1]) for a in sys.argv[6:])
    names = Names()
    for a, b in (('prelogin', 'TOP'), ('main', 'MAIN'), ('global', 'GLOBAL')): names.get(a, b)
    files = collections.OrderedDict()
    for t in (theme, 'default'):
        md = os.path.join(themes, t, 'menus')
        if os.path.isdir(md):
            for f in sorted(os.listdir(md)):
                if f.lower().endswith('.mnu'): files.setdefault(f[:-4].lower(), os.path.join(md, f))
    for n in files: names.get(n)
    pbfiles = {f.upper(): os.path.join(pbdir, f) for f in os.listdir(pbdir) if f.upper().endswith('.PBM')}
    pb = {}
    full, last = {}, {}
    for n, p in files.items():
        if n.startswith('lbtest'): continue
        P = names.get(n)
        if P + '.PBM' not in pbfiles: continue
        try: _, items = read_mnu(p)
        except Exception as e: print('  not read:', n, type(e).__name__); continue
        pb[P] = pbm(pbfiles[P + '.PBM'])
        for it in items:
            hk = it['hotkey'].upper()
            hk = {'ENTER': '\r', 'ESCAPE': '\x1b'}.get(hk, hk)
            cmds = [(c['code'].upper(), c['data'].strip()) for c in it['cmds'] if c['code'].upper() in RUN]
            if not cmds: continue
            for k in ([hk] if len(hk) == 1 else [hk, hk[-1]]):
                lv = [x[2] for x in pb[P] if x[0] == k and x[1]]
                if lv: break
            else: continue
            full.setdefault(tuple(cmds), (P, k, max(lv)))
            run = [c for c in cmds if 'doorlog' not in c[1].lower()]
            if run: last.setdefault(run[-1], (P, k, max(lv)))

    old = {}
    if os.path.exists(out):
        cat = ''; cur = None
        for l in open(out, encoding='cp437', newline='').read().split('\r\n'):
            f = fields(l)
            if f[0] == 'C': cat = f[1]; cur = None
            elif f[0] in 'TG' and len(f) > 2: cur = old.setdefault((cat if f[0] == 'G' else '', f[1]), [l])
            elif f[0] in ('D', 'X') and cur is not None: cur.append(l)
            else: cur = None

    blocks, cat, cur = [], '', None
    for l in open(dat, encoding='cp437', newline='').read().replace('\r', '').split('\n'):
        f = fields(l)
        if f[0] in ('T', 'G', 'C', 'P', 'S'):
            if f[0] == 'C': cat = f[1]
            cur = dict(tag=f[0], line=l, f=f, cat=cat if f[0] == 'G' else '', D=[], X=[]); blocks.append(cur)
        elif f[0] == 'D' and cur: cur['D'].append(l)
        elif f[0] == 'X' and cur: cur['X'].append(f)

    o = ['; DOORLIST.DAT - the lightbar door list (DOORLIST.PEX).  Tab separated, "-" = empty.  docs/DOORLIST.md',
         ';   T name type author access - aliases initials    the first screen',
         ';   C name access count flags(H = hidden)           a category',
         ';   G name type author access - aliases initials    a game in the category above',
         ';   D text                                          description, up to 2',
         ';   X KEY - MENU KEY   that key of that door menu   X FUNC - <n> <data>   X CATS   X CAT - <category>',
         ';   P (as X)           runs when the category is opened',
         ';   access: s<level> f<flags>, for example s25fA']
    stat = collections.Counter(); lost = []
    counts = collections.Counter()
    body = []
    for b in blocks:
        f = b['f']; tag = b['tag']
        if tag == 'S': continue                       # the door agreement: PB-X's menus ask it
        if tag == 'C': body.append(('C', f, None)); cat = f[1]; continue
        if tag == 'P':
            if len(f) > 3 and f[1] == 'GD' : body.append(('L', 'P\tFUNC\t-\t5 ' + names.get(f[3]), None))
            continue
        if f[1] in ('', '-'): body.append(('L', tag + '\t-', None)); continue
        k = (b['cat'], f[1])
        if k in old: body.append(('L', '\r\n'.join(old[k]), None)); stat['kept'] += 1; counts[b['cat']] += tag == 'G'; continue
        x = [(c[1].upper(), c[3].strip() if len(c) > 3 else '') for c in b['X'] if c[1].upper() in RUN | {'CATS', 'CAT'}]
        acc = '-'
        if f[1].lower() in given: run = 'X\tKEY\t-\t' + given[f[1].lower()]
        elif any(c[0] == 'CATS' for c in x): run = 'X\tCATS'
        elif any(c[0] == 'CAT' for c in x): run = 'X\tCAT\t-\t' + [c[1] for c in x if c[0] == 'CAT'][0]
        else:
            m = full.get(tuple(x))
            if not m:
                r = [c for c in x if 'doorlog' not in c[1].lower()]
                m = last.get(r[-1]) if r else None
            if not m: stat['not found'] += 1; lost.append((b['cat'] or 'first screen', f[1], x[-1][0] if x else '')); continue
            key = m[1] if 32 < ord(m[1][0]) < 127 and m[1] != '#' else '#%d' % ord(m[1][0])
            run = f'X\tKEY\t-\t{m[0]} {key}'
            if m[2] > 10: acc = f's{m[2]}'
        g = (f + [''] * 8)[:8]
        g[4] = acc; g[5] = ''
        body.append(('L', '\r\n'.join(['\t'.join(v or '-' for v in g)] + b['D'][:2] + [run]), None))
        stat[tag] += 1; counts[b['cat']] += tag == 'G'
    for t, v, _ in body:
        if t == 'C': o.append('\t'.join(['C', v[1], '-', str(counts[v[1]]), (v[4] if len(v) > 4 and v[4] else '-')]))
        else: o.append(v)
    open(out, 'w', encoding='cp437', newline='').write('\r\n'.join(o) + '\r\n')
    print(dict(stat))
    for c, n, x in lost: print('  no PB-X menu key found:', c, '/', n, x)

if __name__ == '__main__': main()
