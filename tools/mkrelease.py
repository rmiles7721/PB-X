#!/usr/bin/env python3
"""mkrelease.py - PB-X's release packages (docs/RELEASES.md)

    tools/mkrelease.py state                       "0.3.0 ready" or "0.3.0 open", from CHANGELOG.md
    tools/mkrelease.py notes                       the text of the release
    tools/mkrelease.py zip win32|win64 <build folder> <out folder>

A package has the programs of that build and files that are in git, nothing
else: never run it against a board.  Its files have the layout of a board, but
everything a sysop may have changed (theme, web pages, scripts) is under NEW,
so unpacking it over a board only replaces programs and documents."""
import glob, os, re, subprocess, sys, zipfile
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROGRAMS = ('pbx pbxd pbxcfg pbxmail pbxweb pbxftp pbxpng pbxnews pbxtoss pbxbink pbxbinkd pbxfreq pbxqwk pbxrss pbxfedi pbxsky pbxface pbxpost '
            'pbxmaint pbximport pbxtext pbxjs pbxipcheck pbxadduser pbxdraw pbxz pbxdos pbxdiz sexyz').split()
SCRIPTS = ('tools/scripts/massupld.py', 'tools/scripts/newfiles.py', 'tools/scripts/pbxmpy.py', 'tools/scripts/mystic_bbs.py', 'tools/pbxcaupd.py', 'tools/pbxusage.py')
FORBIDDEN = re.compile(r'(?i)(^|/)(pbx\.ini|ftn\.ini|config\.pro|users.*\.bbs|.*\.pb|.*\.log|.*\.key|.*\.pem|telegram\.cfg|.*\.pre-.*|.*\.dll|.*\.pex)$')
TEXT = ('.md', '.txt', '.ini', '.py', '.asc', '.mnu', '.html', '.css', '.js', '.diz')

def read(f): return open(R + '/' + f, encoding='utf-8').read()
def version():
    return re.search(r'^#define PBX_VERSION "(\d+\.\d+\.\d+)"', read('src/pb2/pbx_version.h'), re.M)[1]
def section():
    """the top part of CHANGELOG.md: (its date or None, its text)"""
    m = re.search(r'^## (\d+\.\d+\.\d+) - (.+?)\n(.*?)(?=^## |\Z)', read('CHANGELOG.md'), re.M | re.S)
    if not m: sys.exit('CHANGELOG.md: no "## 0.3.0 - ..." line')
    if m[1] != version(): sys.exit('CHANGELOG.md starts with %s, src/pb2/pbx_version.h says %s' % (m[1], version()))
    if m[2] == 'not released yet': return None, m[3].strip()
    if not re.fullmatch(r'20\d\d-\d\d-\d\d', m[2]): sys.exit('CHANGELOG.md: "%s" is no date (2027-01-02) and not "not released yet"' % m[2])
    return m[2], m[3].strip()
def notes():
    v = version()
    # links to files of the repository work on a release's page only with the whole address
    t = re.sub(r'\]\((?!https?:|#)', '](https://github.com/rmiles7721/PB-X/blob/v%s/' % v, section()[1]) + '\n\n## Downloads\n\n'
    t += '* `PBX-%s-win32.zip`: for every PC: runs on 32-bit and 64-bit Windows\n* `PBX-%s-win64.zip`: for 64-bit Windows only\n' % (v, v)
    t += '* Linux: build it from the source, or use Docker ([docs/DOCKER.md](https://github.com/rmiles7721/PB-X/blob/v%s/docs/DOCKER.md))\n\n' % v
    t += 'How to install or update: `README.TXT` in the zip.\n\n## Add-ons with this release\n\n'
    t += 'Install them from pbxcfg (Shift-F6, "Get add-ons from GitHub") or from [addons](https://github.com/rmiles7721/PB-X/tree/v%s/addons).\n\n' % v
    for f in sorted(glob.glob(R + '/addons/*.ZIP')):
        t += '* ' + zipfile.ZipFile(f).read('FILE_ID.DIZ').decode('cp437').split('\n')[0].strip() + '\n'
    return t
def tracked(folder):
    f = subprocess.run(['git', '-C', R, 'ls-files', '-z', '--', folder], capture_output=True, check=True).stdout.decode().split('\0')
    return [x for x in f if x]
def make(kind, build, out):
    v = version(); files = {}
    def put(name, data):
        if FORBIDDEN.search(name): sys.exit('%s must not be in a release' % name)
        if name.lower().endswith(TEXT): data = data.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
        files[name] = data
    strip = {'win32': 'i686', 'win64': 'x86_64'}[kind] + '-w64-mingw32-strip'
    machine = {'win32': 0x14c, 'win64': 0x8664}[kind]
    os.makedirs(out, exist_ok=True)
    for p in PROGRAMS:
        f = glob.glob('%s/src/**/%s.exe' % (build, p), recursive=True)
        if len(f) != 1: sys.exit('%s: %d of it in %s' % (p + '.exe', len(f), build))
        t = '%s/strip-%s.tmp' % (out, kind); subprocess.run([strip, '-o', t, f[0]], check=True); d = open(t, 'rb').read(); os.remove(t)
        pe = int.from_bytes(d[60:64], 'little')
        if int.from_bytes(d[pe + 4:pe + 6], 'little') != machine: sys.exit('%s is not a %s program' % (f[0], kind))
        if v.encode('utf-16le') not in d: sys.exit('%s has no version %s in it: build it again' % (f[0], v))
        put(p + '.exe', d)
    rd = lambda f: open(R + '/' + f, 'rb').read()
    for f in ('README.TXT', 'FILE_ID.DIZ'):
        put(f, rd('tools/release/' + f).replace(b'@VERSION@', v.encode()).replace(b'@KIND@', {'win32': b'32-bit', 'win64': b'64-bit'}[kind]))
    put('LICENSE.TXT', rd('LICENSE')); put('WHATSNEW.TXT', rd('CHANGELOG.md'))
    for f in tracked('docs'):
        if f.count('/') == 1: put('DOCS/' + f.split('/')[1], rd(f))
    for f in tracked('themes/ENGLISH'): put('NEW/LANG/' + f.split('/', 1)[1], rd(f))
    for f in tracked('web'): put('NEW/WEB/' + f.split('/', 1)[1], rd(f))
    for f in SCRIPTS: put('NEW/SYSTOOLS/' + f.rsplit('/', 1)[1].upper() if 'mystic_bbs' not in f else 'NEW/SYSTOOLS/mystic_bbs.py', rd(f))
    put('NEW/DATA/PROTOCOL.PRO', rd('tools/protocol/PROTOCOL.PRO'))
    name = '%s/PBX-%s-%s.zip' % (out, v, kind)
    with zipfile.ZipFile(name, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for n in sorted(files, key=lambda n: ('/' in n, n.lower())):
            z.writestr(n, files[n])
    print(name, len(files), 'files,', os.path.getsize(name) // 1024, 'KB')

if __name__ == '__main__':
    a = sys.argv[1:]
    if a == ['state']: print(version(), 'ready' if section()[0] else 'open')
    elif a == ['notes']: print(notes())
    elif len(a) == 4 and a[0] == 'zip' and a[1] in ('win32', 'win64'): make(*a[1:])
    else: sys.exit(__doc__)
