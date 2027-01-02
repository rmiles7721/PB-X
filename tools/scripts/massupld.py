#!/usr/bin/env python3
"""massupld - mass upload: files that were copied into the folders of PB-X's
file areas go into the file lists.

    massupld.py [-D<dir>] [-M<dir>=<folder>] [-n] [-f] [-a<area>] [-k] [-p]
    massupld.py -u [-a<area>]     look for descriptions of files that have none
    massupld.py -u -w             put the ones it found into the lists
    massupld.py -c [-a<area>]     look for descriptions that were cut off; -c -w repairs them

    -D<dir>           PB-X's folder (default: the folder above this script's)
    -M<dir>=<folder>  as pbxd's -M; pbxd's own ones are used when it starts this
    -n                only say what would be added
    -f                look in every folder, also those that didn't change
    -a<number>        one area
    -k                also list the files an earlier run found infected (they were
                      false alarms); with -a, only those of that area
    -p                wait for a key at the end (for a menu)
    -u                no upload: look in the files whose text in the lists is "No
                      description", and show what would be put there
                      (LOGS\\NEWDESC.TXT); no list is changed
    -u -w             do what the last -u showed; the old lists are kept
    -c, -c -w         the same for files with one line in the lists that is only the
                      end of the first line of their FILE_ID.DIZ, or that line without
                      the ones after it (LOGS\\CUTDESC.TXT); with no FILE_ID.DIZ, the
                      FILES.BBS that lies in the area's own folder

For each new file: a virus scan (PBX.INI [Uploads] VirusScan, ClamAV), the
description from the archive (FILE_ID.DIZ, else DESC.SDI, an .NFO, a README,
DESCRIPT.ION or a text with the archive's name; the program pbxdiz reads it), else the file's line in a
DESCRIPT.ION of the same folder,
a line in the area's list and one in the index (FILESIDX.PB / FILESIDX.PBX).
The line has the file's own date; today's when that is in the future or before 1980.
The file is new to the callers all the same: pbxpost notes the day it was listed.
Lists are only added to.  The files themselves are never changed, moved or
deleted; an infected file is reported and stays out of the lists.
Areas with "Virus Scan" = No in pbxcfg are never scanned.
See docs/UPLOADS.md.  Part of PB-X, GPL 3.
"""
import datetime, fnmatch, json, os, re, shutil, socket, struct, subprocess, sys, tempfile, textwrap, time, zipfile

AREA = 266
WAIT = 60                       # seconds a file must be unchanged: it may still be being copied
IGNORE = ['files.bbs', 'files.pvt', 'descript.ion', 'thumbs.db', 'desktop.ini', '*.$$$', '*.tmp', '*.part',
          '*.crdownload', '*.pre-*', '*.bak']


# PB-X opens files by the bytes in the lists, so names are kept in Windows' own character set (elsewhere: DOS)
NAMES = 'mbcs' if os.name == 'nt' else 'cp437'


def cstr(b):
    return b.split(b'\0')[0].decode('cp437').strip()


class Ini:
    """PBX.INI: the first value of a key counts, names in any case"""
    def __init__(self, path):
        self.v = {}
        sec = ''
        try:
            text = open(path, 'rb').read().decode('cp437')
        except OSError:
            return
        for l in text.splitlines():
            l = l.strip()
            if not l or l[0] in ';#':
                continue
            if l[0] == '[':
                sec = l[1:].split(']')[0].strip().lower()
            elif '=' in l:
                k, x = l.split('=', 1)
                self.v.setdefault((sec, k.strip().lower()), re.split(r'\s;', x)[0].strip())

    def get(self, s, k, d=''):
        return self.v.get((s.lower(), k.lower())) or d


# ------------------------------------------------------------ description
def plain(t):
    return re.sub(r'\|(?:[01]\d|2[0-3])', '', t)


def find_pbxdiz(root):
    """the program that reads descriptions out of archives, the same one the board uses"""
    exe = 'pbxdiz.exe' if os.name == 'nt' else 'pbxdiz'
    p = os.path.join(root, exe)
    return p if os.path.isfile(p) else shutil.which(exe)


def note_listed(root, maps, say):
    """pbxpost notes the day files came into the lists (DATA\\LISTED): new files scans go by that"""
    exe = 'pbxpost.exe' if os.name == 'nt' else 'pbxpost'
    p = os.path.join(root, exe)
    p = p if os.path.isfile(p) else shutil.which(exe)
    why = "%s isn't in %s" % (exe, root)
    if p:
        try:
            r = subprocess.run([p, '-D' + root, 'listed'], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=3600,
                               env=dict(os.environ, PBX_MAP='|'.join('%s=%s' % m for m in maps)), creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
            if not r.returncode: return
            why = (r.stdout.decode('cp437').strip().splitlines() or ['error %d' % r.returncode])[0]
        except (OSError, subprocess.SubprocessError) as e: why = str(e)
    say("the day these files were listed isn't noted, so new files scans find them later or not at all: " + why)


def list_date(t, now):
    """the file's own date for the list; today's when it can't be right: in the future or before 1980"""
    today = datetime.date.fromtimestamp(now)
    try: d = datetime.date.fromtimestamp(t)
    except (OSError, OverflowError, ValueError): d = today
    return (d if datetime.date(1980, 1, 1) <= d <= today else today).strftime('%m-%d-%Y')


def run(cmd):
    try:
        r = subprocess.run(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=60,
                           creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        return r.returncode, r.stdout[:200000]
    except (OSError, subprocess.SubprocessError):
        return 2, b''


def ion_file(folder):
    """a DESCRIPT.ION in the folder: {NAME: lines}"""
    v = {}
    try: raw = open(next(e.path for e in os.scandir(folder) if e.name.lower() == 'descript.ion'), 'rb').read(5000000)
    except (OSError, StopIteration): return v
    for l in raw.split(b'\x1a')[0].decode('cp437').splitlines():
        m = re.match(r'\s*(?:"([^"]+)"|(\S+))\s+([^\x04]+)', l)
        if m:
            t = [w for p in m[3].split('\\n') for w in textwrap.wrap(plain(re.sub(r'[\x00-\x1f]', ' ', p)), 60)]
            if t: v[(m[1] or m[2]).upper()] = t
    return v


def description(path, ini, pbxdiz, ion, source=None, least=1):
    """the lines, and why there are none (when that is worth a line in the log); source: a list that gets the file they are from"""
    try: most = max(1, int(ini.get('Uploads', 'DescriptionLines', '12')))
    except ValueError: most = 12
    most = max(most, least)
    rc, raw = run([pbxdiz, '-l%d' % most] + ([] if source is None else ['-f']) + [path])
    cmd = ini.get('Uploads', 'Unpack')
    if rc == 3 and '%s' in cmd and path.lower().endswith(('.rar', '.arj')):
        raw = b''
        try:
            with tempfile.TemporaryDirectory() as t:                # its FILE_ID.DIZ, made into lines by pbxdiz too
                z = os.path.join(t, 'D.ZIP')
                with zipfile.ZipFile(z, 'w') as f: f.writestr('FILE_ID.DIZ', run(cmd.replace('%s', '"' + path + '"', 1))[1])
                raw = run([pbxdiz, '-l%d' % most, z])[1]
        except OSError: pass
    v = raw.decode('cp437').split('\n')[:-1]
    if source is not None and rc != 3 and v: source.append(v.pop(0))
    if not v:
        v = ion.get(os.path.basename(path).upper(), [])[:most]
        if source is not None: source[:] = ['DESCRIPT.ION of the folder'] if v else []
    return v, {2: "can't be read (damaged, or with a password)", 4: 'takes too long to look all through it'}.get(rc, '')


# -------------------------------------------------------------- virus scan
class Clam:
    def __init__(self, ini):
        self.on = ini.get('Uploads', 'VirusScan', 'ClamAV').lower() == 'clamav'
        self.must = ini.get('Uploads', 'WithoutScanner', 'Keep').lower() == 'reject'
        h, _, p = ini.get('Uploads', 'ClamAV', '127.0.0.1:3310').rpartition(':')
        self.at = (h or '127.0.0.1', int(p) if p.isdigit() else 3310)
        self.why = '' if self.on else 'it is off in PBX.INI'
        if self.on:
            try: socket.create_connection(self.at, 3).close()
            except OSError: self.on = False; self.why = "ClamAV at %s:%d doesn't answer" % self.at

    def scan(self, path):
        """'' clean, 'name' infected, None not scanned"""
        if not self.on:
            return None
        try:
            with socket.create_connection(self.at, 10) as s, open(path, 'rb') as f:
                s.settimeout(120)
                s.sendall(b'zINSTREAM\0')
                while b := f.read(65536):
                    s.sendall(struct.pack('>I', len(b)) + b)
                s.sendall(b'\0\0\0\0')
                a = b''
                while b'\0' not in a and (b := s.recv(1000)):
                    a += b
        except OSError:
            return None
        a = a.split(b'\0')[0].decode('latin-1')
        if a.endswith(' FOUND'):
            return a.split(': ', 1)[-1][:-6]
        return '' if a.endswith('OK') else None


# ------------------------------------------- files that say "No description"
NODESC = re.compile(rb'("[^"]+"|[^\s"]\S*)(?:\s+\d\d?[-/.]\d\d?[-/.]\d{2,4})?(?:\s+\d+)?(\s+\[\d+\])?\s+'
                    rb'((?:\|\d\d)*(?:No description|\(uploaded by FTP, no description\))\s*)', re.I)


ONELINE = re.compile(NODESC.pattern[:NODESC.pattern.rindex(rb'((?:')] + rb'(\S.*)')
DATED = re.compile(r'^\d\d?[-/]\d\d?[-/]\d\d(?:\d\d)?\s+(?=\S)')    # a date that an old FILES.BBS has before the text


def nodesc(lines, pattern=NODESC):
    """the entries of a list (its lines) without a description, or (ONELINE) with one line: [(line number, name, match)]"""
    v = []
    for i, l in enumerate(lines):
        m = pattern.fullmatch(l) if l and l[0] > 32 and l[:1] not in b'-+|!;*' else None
        if not m: continue
        j = i + 1                               # more lines with text below it: somebody wrote those
        while j < len(lines) and lines[j].strip()[:1] in (b'+', b'|') and not lines[j].strip()[1:].strip(): j += 1
        if j < len(lines) and lines[j].strip()[:1] in (b'+', b'|'): continue
        v.append((i, m[1].strip(b'"').decode(NAMES, 'replace'), m))
    return v


def words(t):
    return ' '.join(re.sub(r'[\x00-\x1f]', ' ', plain(t)).split())


def is_cut(have, lines):
    """is `have` only the end of the first of these lines, or that line without the others?"""
    v = [w for w in map(words, lines) if w]
    have = words(have)
    return bool(v) and len(have) > 2 and v[0].endswith(have) and (v[0] != have or len(v) > 1)


def own_list(folder, lst):
    """the FILES.BBS that came with the files, when the board uses another list: {NAME: lines}"""
    p = os.path.join(folder, 'FILES.BBS')
    v, cur = {}, None
    try:
        if os.path.normcase(os.path.realpath(p)) == os.path.normcase(os.path.realpath(lst)): return v
        raw = open(p, 'rb').read().split(b'\x1a')[0].splitlines()
    except OSError: return v
    for l in raw:
        m = ONELINE.fullmatch(l) if l and l[0] > 32 and l[:1] not in b'-+|!;*' else None
        if m: cur = v[m[1].strip(b'"').decode(NAMES, 'replace').upper()] = [DATED.sub('', m[3].decode('cp437').strip())]
        elif l.strip()[:1] in (b'+', b'|') and cur is not None: cur.append(re.sub(r'^\s*[+|] ?', '', re.sub(r'[\x00-\x1f]', ' ', l.decode('cp437'))).rstrip())
        elif l.strip(): cur = None
    for d in v.values():
        while len(d) > 1 and not d[-1]: d.pop()
    return {n: d for n, d in v.items() if not re.match(r'no description', words(d[0]), re.I)}


def zip_diz(path):
    """the lines of a ZIP file's FILE_ID.DIZ, [] when it has none; None: not a ZIP file this can read.
    Only to pass over most files quickly: pbxdiz reads the description itself"""
    try:
        with zipfile.ZipFile(path) as z:
            n = [i for i in z.infolist() if i.filename.replace('\\', '/').split('/')[-1].upper() == 'FILE_ID.DIZ']
            if not n: return []
            if min(i.file_size for i in n) > 100000: return None
            with z.open(min(n, key=lambda i: i.filename.count('/'))) as f: raw = f.read(100000)
            return None if b'\x1b' in raw else raw.split(b'\x1a')[0].decode('cp437').splitlines()
    except Exception: return None                                  # damaged, PKZIP 1, a password, no ZIP


def look(areas, plan, report, ini, pbxdiz, say, cut=False):
    """-u, -c: what could be put there, into the plan (for -w) and the report (to read)"""
    found = none = gone = failed = 0
    done = set()
    with open(plan + '.$$$', 'w') as out, open(report, 'w', encoding='cp437', errors='replace') as rep:
        for a, name, lst, folder in areas:
            if os.path.normcase(lst) in done: continue
            done.add(os.path.normcase(lst))
            try:
                todo = nodesc(open(lst, 'rb').read().splitlines(), ONELINE if cut else NODESC)
                if not todo: continue
                here = {e.name.upper(): e.path for e in os.scandir(folder) if e.is_file()}
            except FileNotFoundError: continue
            except OSError as e:
                say("area %d %s: can't be read (%s)" % (a, name, e.strerror)); failed += 1; continue
            if not cut: say('area %d %s: %d without a description' % (a, name, len(todo)))
            own = own_list(folder, lst) if cut else {}
            ion, new, old = {} if cut else ion_file(folder), {}, {}
            for _, n, m in todo:
                p = here.get(n.upper())
                if not p: gone += 1; continue
                src = []
                if cut:
                    have = m[3].decode('cp437').strip()
                    quick = zip_diz(p)
                    d = []
                    if quick is None or is_cut(have, quick):
                        d, why = description(p, ini, pbxdiz, ion, src, 25)         # a drawn box with its bottom
                        if not src or os.path.basename(src[0]).upper() != 'FILE_ID.DIZ' or not is_cut(have, d if quick is None else quick) \
                           or words(d[0]) == words(have) and len(d) < 2: d = []
                    if not d:
                        d, src = own.get(n.upper(), [])[:25], ["the folder's FILES.BBS"]
                        if not is_cut(have, d): continue
                    old[n.upper()] = have
                    new[n.upper()] = [l.rstrip() for l in d]
                    found += 1
                    say('area %d %s: %s  %s' % (a, name, n, d[0].strip()))
                    rep.write('Area %d %s: %s  (from %s)\n  now\n    %s\n  then\n%s\n\n' % (a, name, n, src[0], plain(have), '\n'.join('    ' + plain(l) for l in d)))
                    continue
                d, why = description(p, ini, pbxdiz, ion, src)
                if why: say('area %d %s: %s %s' % (a, name, n, why))
                while d and not plain(d[0]).strip(): d.pop(0)
                if not d: none += 1; continue
                new[n.upper()] = [l.rstrip() for l in d]
                found += 1
                say('area %d %s: %s  %s' % (a, name, n, d[0].strip()))
                rep.write('Area %d %s: %s%s\n%s\n\n' % (a, name, n, '  (from %s)' % src[0] if src else '', '\n'.join('    ' + plain(l) for l in d)))
            if new: out.write(json.dumps([a, name, lst, new] + ([old] if cut else [])) + '\n')
    os.replace(plan + '.$$$', plan)
    if cut: say('%d cut off description%s found%s. No list was changed.' % (found, '' if found == 1 else 's', ', %d areas with a problem' % failed if failed else ''))
    else: say('%d description%s found, %d files have none inside, %d are not on the disk%s. No list was changed.' % (
        found, '' if found == 1 else 's', none, gone, ', %d areas with a problem' % failed if failed else ''))
    if found: say('To read them: %s.  To put them in the lists: the same command with -w added.' % report)
    return 1 if failed else 0


def fill_in(plan, root, only, say):
    """-u -w, -c -w: what the plan says, only where the list still has the text it had"""
    try: todo = [json.loads(l) for l in open(plan)]
    except (OSError, ValueError): say('nothing to put in: run it with %s alone first, and look at what it shows' % ('-c' if plan.endswith('.PLC') else '-u')); return 1
    keep = os.path.join(root, 'before-descriptions-' + datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
    count = failed = 0
    left = []
    for job in todo:
        a, name, lst, new = job[:4]
        was_text = job[4] if len(job) > 4 else None
        if only and a != only: left.append(job); continue
        try:
            lst = os.path.realpath(lst)
            was = os.stat(lst)
            old = open(lst, 'rb').read()
            lines = old.splitlines(True)
            n = 0
            for i, f, m in nodesc([l.rstrip(b'\r\n') for l in lines], NODESC if was_text is None else ONELINE):
                d = new.get(f.upper())
                if not d or was_text is not None and m[3].decode('cp437').strip() != was_text.get(f.upper()): continue
                eol = lines[i][len(lines[i].rstrip(b'\r\n')):] or b'\r\n'
                first = d[0].strip()
                if not m[2] and first[:1] == '[': first = '[0] ' + first       # else it is taken for the download counter
                lines[i] = lines[i][:m.start(3)] + first.encode('cp437', 'replace') + eol + b''.join(
                    b' ' * 31 + b'| ' + l.encode('cp437', 'replace') + eol for l in d[1:])
                n += 1
            if not n: continue
            os.makedirs(keep, exist_ok=True)
            copy = 'AREA%d.BBS' % a
            with open(os.path.join(keep, copy), 'wb') as f: f.write(old)
            with open(os.path.join(keep, 'RESTORE.BAT'), 'ab') as f:
                f.write(('copy /y "%%~dp0%s" "%s"\r\n' % (copy, lst.replace('%', '%%'))).encode(NAMES, 'replace'))
            with open(lst + '.$$$', 'wb') as f: f.write(b''.join(lines))
            now = os.stat(lst)
            if (now.st_size, now.st_mtime_ns) != (was.st_size, was.st_mtime_ns):
                os.remove(lst + '.$$$')
                raise OSError(0, 'the board just changed it')
            os.replace(lst + '.$$$', lst)
            count += n
            say('area %d %s: %d description%s put in' % (a, name, n, '' if n == 1 else 's'))
        except OSError as e:
            say("area %d %s: the list can't be changed now (%s); run it with -w again later" % (a, name, e.strerror)); failed += 1
            left.append(job)
    with open(plan + '.$$$', 'w') as f: f.writelines(json.dumps(j) + '\n' for j in left)
    os.replace(plan + '.$$$', plan)
    say('%d description%s put in%s' % (count, '' if count == 1 else 's', '; the old lists are in ' + keep if count else ''))
    return 1 if failed else 0


# ------------------------------------------------------------------- areas
def is83(n):
    b, d, e = n.partition('.')
    return 0 < len(b) <= 8 and len(e) <= 3 and '.' not in e and not any(c <= ' ' or c == '"' for c in n)


def listed(path):
    """the names in a file list (upper case), and whether its last line is complete"""
    try: d = open(path, 'rb').read()
    except FileNotFoundError: return set(), True
    s = set()
    for l in d.split(b'\n'):
        if l[:1] == b'"': s.add(l[1:].split(b'"')[0].decode(NAMES, 'replace').upper())
        elif l and l[0] > 32 and l[:1] not in b'-+|!;*': s.add(l.split()[0].decode(NAMES, 'replace').upper())
    return s, not d or d.endswith(b'\n')


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(sys.argv[0])))
    maps, dry, full, only, pause, known, undesc, write, cut = [], False, False, 0, False, False, False, False, False
    for m in filter(None, os.environ.get('PBX_MAP', '').split('|')):
        maps.append(m)
    for a in sys.argv[1:]:
        if a[:2] == '-D' and len(a) > 2: root = a[2:]
        elif a[:2] == '-M' and '=' in a: maps.append(a[2:])
        elif a == '-n': dry = True
        elif a == '-f': full = True
        elif a == '-p': pause = True
        elif a == '-k': known = True
        elif a == '-u': undesc = True
        elif a == '-c': undesc = cut = True
        elif a == '-w': write = True
        elif a[:2] == '-a' and a[2:].isdigit(): only = int(a[2:])
        else: print(__doc__); return 2
    if write and not undesc: print(__doc__); return 2
    maps = sorted((tuple(m.split('=', 1)) for m in maps if '=' in m), key=lambda m: -len(m[0]))
    root = root.rstrip('\\/')
    data = os.path.join(root, 'DATA') if os.path.isfile(os.path.join(root, 'DATA', 'FILECFG.PRO')) else root

    def host(p):
        for a, b in maps:
            a = a.rstrip('\\')
            if len(a) == 1: a += ':'
            if p.lower().startswith(a.lower()) and p[len(a):len(a) + 1] in ('', '\\'):
                return b.rstrip('\\/') + p[len(a):]
        return p

    logdir = os.path.join(root, 'LOGS') if os.path.isdir(os.path.join(root, 'LOGS')) else root
    log = open(os.path.join(logdir, 'MASSUPLD.LOG'), 'a', encoding='cp437', errors='replace')

    def say(s):
        log.write(datetime.datetime.now().strftime('%d-%b-%y %H:%M:%S ') + s + '\n')
        log.flush()
        sys.stdout.write(plain(s)[:400] + '\r\n')
        sys.stdout.flush()

    def end(rc):
        if pause:
            sys.stdout.write('\r\nPress a key... ')
            sys.stdout.flush()
            try: sys.stdin.buffer.raw.read(1)
            except (OSError, ValueError, AttributeError): pass
        return rc

    try: cfg = open(os.path.join(data, 'FILECFG.PRO'), 'rb').read()
    except OSError: say("no file areas: can't read " + os.path.join(data, 'FILECFG.PRO')); return end(1)
    lock = open(os.path.join(data, 'MASSUPLD.LCK'), 'a+b')
    try:
        if os.name == 'nt':
            import msvcrt
            lock.seek(0)
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        say('a mass upload is running already')
        return end(1)
    ini = Ini(os.path.join(data, 'PBX.INI'))
    if undesc:
        plan, areas = os.path.join(data, 'MASSUPLD.PLC' if cut else 'MASSUPLD.PLN'), []
        if write: return end(fill_in(plan, root, only, say))
        pbxdiz = find_pbxdiz(root)
        if not pbxdiz: say("the program pbxdiz isn't in %s: nothing done" % root); return end(1)
        for a in range(1, len(cfg) // AREA + 1):
            r = cfg[(a - 1) * AREA:a * AREA]
            name, lst, path = cstr(r[:80]), cstr(r[80:160]), cstr(r[160:240])
            if name and path and (not only or a == only):
                areas.append((a, name, host(lst or path.rstrip('\\') + '\\FILES.BBS'), host(path.rstrip('\\') if len(path) > 3 else path)))
        say('looking for descriptions; nothing is changed')
        return end(look(areas, plan, os.path.join(logdir, 'CUTDESC.TXT' if cut else 'NEWDESC.TXT'), ini, pbxdiz, say, cut))
    pbxdiz = None if ini.get('Uploads', 'Description', 'Yes').lower() == 'no' else find_pbxdiz(root)
    if not pbxdiz and ini.get('Uploads', 'Description', 'Yes').lower() != 'no':      # not thousands of files without a description
        say("the program pbxdiz isn't in %s: nothing done.  (Description = No in PBX.INI [Uploads] does without it.)" % root)
        return end(1)
    ignore = IGNORE + [m.lower() for m in ini.get('Uploads', 'MassIgnore').split()]
    seenfile = os.path.join(data, 'MASSUPLD.DAT')
    try: seen = json.load(open(seenfile))
    except (OSError, ValueError): seen = {}
    infected = seen.setdefault('infected', {})
    say('mass upload' + (' (-n: nothing is changed)' if dry else ''))
    clam = Clam(ini)
    if clam.why: say('no virus scan: ' + clam.why)
    now = time.time()
    if not dry: note_listed(root, maps, say)                    # what is listed already, before the new ones come
    areas = added = looked = failed = unscanned = waiting = 0
    count = len(cfg) // AREA
    for a in range(1, count + 1):
        if only and a != only:
            continue
        r = cfg[(a - 1) * AREA:a * AREA]
        name, lst, path = cstr(r[:80]), cstr(r[80:160]), cstr(r[160:240])
        if not name or not path or r[246]:              # r[246]: CD-ROM
            continue
        areas += 1
        folder = host(path.rstrip('\\') if len(path) > 3 else path)
        lst = host(lst or path.rstrip('\\') + '\\FILES.BBS')
        if areas % 100 == 0:
            sys.stdout.write('  area %d of %d...\r\n' % (a, count)); sys.stdout.flush()
        try:
            stamp = [os.stat(folder).st_mtime_ns, folder]
            if not full and not only and seen.get(str(a)) == stamp:
                continue
            here = [e for e in os.scandir(folder) if e.is_file()]
            have, whole = listed(lst)
        except FileNotFoundError:
            say("area %d %s: there is no folder %s" % (a, name, folder)); continue
        except OSError as e:
            say("area %d %s: can't be read (%s)" % (a, name, e.strerror)); failed += 1; continue
        looked += 1
        again = False
        new = []
        for e in here:
            n = e.name
            if any(fnmatch.fnmatchcase(n.lower(), m) for m in ignore) \
               or n.encode(NAMES, 'replace').decode(NAMES, 'replace').upper() in have:
                continue
            st = e.stat()
            if getattr(st, 'st_file_attributes', 0) & 6:          # hidden, system
                continue
            came = [x for x in (st.st_mtime, getattr(st, 'st_birthtime', st.st_ctime)) if x <= now]     # a date in the future says nothing
            if came and now - max(came) < WAIT:
                waiting += 1; again = True
                say('area %d %s: %s was only just copied, next time' % (a, name, n)); continue
            if not st.st_size:
                continue
            try:
                if n.encode(NAMES).decode(NAMES) != n: raise UnicodeEncodeError(NAMES, n, 0, 1, 'other letters')
            except UnicodeEncodeError:
                say("area %d %s: %s has letters the lists can't hold: rename it" % (a, name, ascii(n))); failed += 1; again = True; continue
            new.append((n, st.st_size, list_date(st.st_mtime, now)))
        text, idx, lidx = b'', b'', b''
        done = 0
        ion = ion_file(folder) if new and pbxdiz else {}
        for n, size, date in sorted(new, key=lambda f: f[0].lower()):
            p = os.path.join(folder, n)
            try:
                with open(p, 'rb') as f: f.read(1)
            except OSError:
                waiting += 1; again = True
                say("area %d %s: %s is in use, next time" % (a, name, n)); continue
            key = '%d/%s' % (a, n.upper())
            skip = r[264] or known and infected.get(key, [0])[0] == size
            bad = '' if skip else clam.scan(p) if not dry else None
            if bad is None and not dry and infected.get(key, [0])[0] == size: bad = infected[key][1]     # found before; no scanner now
            elif bad == '': infected.pop(key, None)
            if bad:
                infected[key] = [size, bad]
                failed += 1; again = True
                say('area %d %s: %s is INFECTED (%s): not listed' % (a, name, n, bad)); continue
            if bad is None:
                unscanned += 1
                if clam.must and not dry:
                    failed += 1; again = True
                    say("area %d %s: %s couldn't be scanned: not listed" % (a, name, n)); continue
            d, why = description(p, ini, pbxdiz, ion) if pbxdiz else ([], '')
            if why: say('area %d %s: %s %s' % (a, name, n, why))
            first = d[0].strip() if d and plain(d[0]).strip() else 'No description'
            shown = n if is83(n) and n[0] not in '-+|!;*' else '"' + n + '"'
            text += shown.encode(NAMES) + ('  %s  %d [0] %s\r\n' % (date, size, first)).encode('cp437', 'replace')
            for l in d[1:]:
                text += (' ' * 31 + '| ' + l.rstrip() + '\r\n').encode('cp437', 'replace')
            if is83(n): idx += n.upper().encode(NAMES)[:12].ljust(13, b'\0') + struct.pack('<H', a)
            else: lidx += ('%d\t%s\r\n' % (a, n)).encode(NAMES)
            done += 1
            say('area %d %s: %s  %s' % (a, name, n, first))
        if text and not dry:
            try:
                with open(lst, 'ab') as f: f.write((b'' if whole else b'\r\n') + text)
                for q, b in (('FILESIDX.PB', idx), ('FILESIDX.PBX', lidx)):
                    if b:
                        with open(os.path.join(data, q), 'ab') as f: f.write(b)
            except OSError as e:
                say("area %d %s: can't write the list or the index (%s)" % (a, name, e.strerror)); failed += 1; continue
        added += done
        if not again and not dry: seen[str(a)] = stamp
    if added and not dry: note_listed(root, maps, say)
    if not dry:
        with open(seenfile + '.$$$', 'w') as f: json.dump(seen, f)
        os.replace(seenfile + '.$$$', seenfile)
    say('%d file%s %s; %d areas, %d looked in%s%s%s' % (added, '' if added == 1 else 's', 'to add' if dry else 'added', areas, looked,
        ', %d waiting' % waiting if waiting else '', ', %d with a problem' % failed if failed else '',
        ', %d not virus-scanned' % unscanned if unscanned and not dry else ''))
    return end(1 if failed else 0)


if __name__ == '__main__':
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='cp437', errors='replace', newline='')
    sys.exit(main())
