#!/usr/bin/env python3
"""doorlist_theme.py - a theme's own DOORLIST.DAT (DOORLIST.PEX, docs/DOORLIST.md)

  doorlist_theme.py <DATA\\DOORLIST.DAT> <MENUS folder> <theme's MENUS folder> <THEME> <out> [<other theme's MENUS folder>]
(the last: a theme that has the doors on the keys DOORLIST.DAT names, read before <MENUS folder>)

For a theme whose door menus have the doors on other keys.  Every "X KEY - MENU
KEY" line is pointed at the key of the theme's menus that runs the same thing
(or, failing that, the only key with the same play counter);
names, texts and categories stay.  A door the theme's menus don't have is
started by the same menu functions directly (X FUNC lines).
Write <out> to the theme's TXTFILES\\DOORLIST.DAT, and run this again whenever
DATA\\DOORLIST.DAT or the theme's door menus change.  Reads the .MNU text files.
"""
import collections, os, re, sys

ITEM = re.compile(r'^(\S+)\s+(\d+)\s+\d+\s+"((?:[^"\\]|\\.)*)"')

def menus(folder):
    out = {}
    for f in os.listdir(folder):
        if not f.upper().endswith('.MNU') or f.upper().startswith('LBTEST'): continue
        m = out.setdefault(f[:-4].upper(), {})
        for l in open(os.path.join(folder, f), encoding='cp437', newline='').read().splitlines():
            i = ITEM.match(l)
            if i and l[0] not in ';#': m.setdefault(i[1], []).append((int(i[2]), i[3]))
    return out

def does(items, names):
    """What a key really runs: no screens, no "doing" text, no play counter; themes' own names are alike."""
    return tuple((f, re.sub(r'\b(%s)\b' % '|'.join(names), 'THEME', d, flags=re.I)) for f, d in items
                 if f not in (5, 40) and not (f == 60 and d.startswith(('DOES ', 'DOORSTAT COUNT '))))

def counter(items):
    return [d for f, d in items if f == 60 and d.startswith('DOORSTAT COUNT ')][:1]

def main():
    if len(sys.argv) not in (6, 7): sys.exit(__doc__)
    dat, base, own, theme, out = sys.argv[1:6]
    B = menus(base)
    T = dict(B); T.update(menus(own))
    names = ['shadowscope', re.escape(theme)]
    if len(sys.argv) == 7:
        B.update(menus(sys.argv[6]))
        names.append(re.escape(os.path.basename(os.path.dirname(os.path.abspath(sys.argv[6])))))
    at = collections.defaultdict(list); counted = collections.defaultdict(list)
    for m in T:
        for k, i in T[m].items():
            at[does(i, names)].append((m, k))
            for c in counter(i): counted[c].append((m, k))
    n = collections.Counter(); res = []; name = ''
    for l in open(dat, encoding='cp437', newline='').read().split('\r\n'):
        p = l.split('\t')
        if p[0] in ('T', 'G'): name = p[1]
        if p[:2] == ['X', 'KEY']:
            menu, key = p[3].split()[:2]
            items = B.get(menu, {}).get(key)
            if not items: sys.exit('%s: %s has no key %s' % (name, menu, key))
            what = does(items, names)
            if not what: sys.exit('%s: key %s of %s starts nothing' % (name, key, menu))
            found = at.get(what, [])
            if not found:
                found = [x for c in counter(items) for x in counted[c]]
                if len(found) == 1: print('same counter, other command: %s: %s %s' % ((name,) + found[0]))
                else: found = []
            kind = [x for x in found if x[0].rstrip('0123456789') == menu.rstrip('0123456789')] or found
            if (menu, key) in found: n['same key'] += 1
            elif kind:
                l = '\t'.join(p[:3] + ['%s %s' % min(kind)]); n['other key'] += 1
            else:
                l = '\r\n'.join('\t'.join(['X', 'FUNC', p[2], '%d %s' % (f, d.replace('\\x22', '"'))])
                                for f, d in items if f not in (5, 40))
                n['not in the theme'] += 1; print('not in the menus of %s, started directly: %s' % (theme, name))
        res.append(l)
    with open(out, 'w', encoding='cp437', newline='') as f: f.write('\r\n'.join(res))
    print(dict(n))

if __name__ == '__main__': main()
