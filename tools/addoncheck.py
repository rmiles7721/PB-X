#!/usr/bin/env python3
"""addoncheck.py - are the add-on packages in addons/ numbered right?

    tools/addoncheck.py [<repository>]

  * the number in a package's file name is the one in its FILE_ID.DIZ (1.2 = ...12.ZIP)
  * addons/INDEX.TXT and addons/README.md have every package, and no other
  * a package that isn't the same as in the last release has another number
  * the package has the add-on's files as they are in the repository
Exit code 1 and a line for each fault.  Run by ctest (addoncheck) and before a release."""
import glob, io, os, re, subprocess, sys, zipfile
R = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
bad = []
def git(*a):
    try: r = subprocess.run(['git', '-C', R] + list(a), capture_output=True)
    except OSError: return None
    return r.stdout if r.returncode == 0 else None
def files(data): z = zipfile.ZipFile(io.BytesIO(data)); return {n: z.read(n) for n in z.namelist()}
def text(d): return d.replace(b'\r\n', b'\n')

last = git('describe', '--tags', '--abbrev=0', '--match', 'v[0-9]*')
last = last.decode().strip() if last else ''
zips = {os.path.basename(f): open(f, 'rb').read() for f in sorted(glob.glob(R + '/addons/*.ZIP'))}
if not zips: bad.append('no packages in addons/')
names = {}
for z, data in zips.items():
    f = files(data)
    m = re.match(rb'(\S+) (\d+)\.(\d+) - ', f.get('FILE_ID.DIZ', b''))
    if not m: bad.append('%s: FILE_ID.DIZ must start with "NAME 1.0 - "' % z); continue
    name, number = m[1].decode(), m[2].decode() + m[3].decode()
    if name in names: bad.append('%s and %s are both %s' % (names[name], z, name))
    names[name] = z
    if not z[:-4].endswith(number): bad.append('%s: FILE_ID.DIZ says %s.%s' % (z, m[2].decode(), m[3].decode()))
    old = git('show', '%s:addons/%s' % (last, z)) if last else None
    if old and files(old) != f: bad.append('%s: changed since %s but still has the same number' % (z, last))
    # what the repository has of it: the package's own texts, its settings and words, and its program's source
    n = name.lower()
    own = {'': 'src/addons/pkg/' + name, name + '/': 'src/addons/%s' % n, 'SRC/': 'src/addons/%s' % n}
    own[name + '/ '] = 'src/addons/%s/%s' % (n, name)
    for k, d in f.items():
        folder, base = k.rpartition('/')[0], k.rpartition('/')[2]
        for p, d2 in own.items():
            q = '%s/%s/%s' % (R, d2, base)
            if p.strip() == (folder + '/' if folder else '') and os.path.isfile(q) and text(open(q, 'rb').read()) != text(d):
                bad.append('%s: %s is not the one in %s' % (z, k, d2))
        q = '%s/tools/pexsdk/shadowscope/%s' % (R, base)
        if folder == 'SRC' and os.path.isfile(q) and text(open(q, 'rb').read()) != text(d): bad.append('%s: %s is not the one in tools/pexsdk/shadowscope' % (z, k))
index = {l.split()[0] for l in open(R + '/addons/INDEX.TXT', encoding='ascii') if l.strip()}
readme = set(re.findall(r'\]\(([A-Z0-9]+\.ZIP)\)', open(R + '/addons/README.md', encoding='utf-8').read()))
for what, have in (('INDEX.TXT', index), ('README.md', readme)):
    bad += ['addons/%s: %s is missing' % (what, z) for z in sorted(set(zips) - have)] + ['addons/%s: there is no %s' % (what, z) for z in sorted(have - set(zips))]
for b in bad: print('FAILED', b)
if not bad: print('%d packages, numbers are right%s' % (len(zips), ', compared with ' + last if last else ''))
sys.exit(1 if bad else 0)
