# newfann.py - New Files Announcer for PB-X (from the Mystic one, Shadowscope BBS)
#
# Looks through the file areas for files that weren't there before and posts a
# message that lists them, by area, in one or more message areas.  What to scan,
# where to post and how it looks: newfann.ini and the templates in newfann\
# (the same settings and templates as the Mystic version; the numbers in
# MsgBase are PB-X message areas now).
#
#   python newfann.py                 every enabled job
#   python newfann.py local           one job by name
#   python newfann.py --dry-run       write LOGS\newfann_<job>.txt, post nothing
#   python newfann.py --list-bases    the file and message areas with their numbers
#
# A file is new when it wasn't in the area's list the last time this script
# looked; NEWFANN.IDX remembers that.  The first run, and an area it sees for the
# first time, go by the day PB-X noted that the files were listed (pbxpost listed).
# NotBefore in newfann.ini: files listed before that day never count as new.
# Run it from an event in pbxcfg (Shift-F1, type Command).  Python 3 only, no
# extra packages.  It needs pbxpost.exe.
#
# Template layout modelled on the Latest Files Announcement mod for ENiGMA 1/2
# by NuSkooler (ACD-LFA1.ZIP, Acidic).
import configparser, datetime, fnmatch, gzip, json, os, re, subprocess, sys, textwrap, time

HERE = os.path.dirname(os.path.abspath(__file__))
LISTED = None                                                           # {(area number, name): day it was first listed, yyyymmdd}; None: pbxpost can't tell
LISTDATE = {}                                                           # (list, name) -> upload date in the list, yyyymmdd
INI = next((p for p in (os.path.join(HERE, n) for n in ('newfann.ini', 'NEWFANN.INI')) if os.path.exists(p)), os.path.join(HERE, 'newfann.ini'))
LOGF = None


def yes(v): return str(v).strip().lower() in ('1', 'yes', 'y', 'true', 'on')


def log(s):
    print(s)
    if LOGF:
        try:
            with open(LOGF, 'a', encoding='cp437', errors='replace') as f: f.write('%s %s\n' % (time.strftime('%Y-%m-%d %H:%M:%S'), s))
        except OSError: pass


def load_config():
    cp = configparser.ConfigParser(inline_comment_prefixes=(';',), interpolation=None)
    cp.optionxform = str.lower
    if not cp.read(INI): sys.exit('newfann: %s not found' % INI)
    g = cp['General'] if cp.has_section('General') else {}
    pbx = g.get('pbx', r'C:\PB')
    cfg = {'pbx': pbx, 'pbxpost': g.get('pbxpost', os.path.join(pbx, 'pbxpost.exe')), 'bbsname': g.get('bbsname', 'My BBS'),
           'templates': g.get('templates', os.path.join(HERE, 'newfann')), 'state': g.get('statefile', os.path.join(HERE, 'newfann.dat')),
           'index': g.get('indexfile', os.path.join(HERE, 'NEWFANN.IDX')), 'dateformat': g.get('dateformat', '%m/%d/%Y'), 'jobs': [],
           'notbefore': re.sub(r'\D', '', g.get('notbefore', ''))}
    if g.get('notbefore', '').strip() and not re.fullmatch(r'\d{4}-?\d\d-?\d\d', g['notbefore'].strip()): sys.exit('newfann: NotBefore must be a day such as 2027-01-31, not "%s"' % g['notbefore'])
    for sec in cp.sections():
        m = re.match(r'job\s*[:\s]\s*(\S+)$', sec, re.I)
        if m: cfg['jobs'].append(dict(cp[sec], name=m.group(1)))
    return cfg


def pbxpost(cfg, *args):
    return subprocess.run([cfg['pbxpost'], '-D' + cfg['pbx']] + list(args), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600)


def areas(cfg):
    r = pbxpost(cfg, 'areas')
    if r.returncode: raise OSError('pbxpost areas: %s' % r.stdout.decode('cp437', 'replace').strip())
    files, msgs = [], []
    for l in r.stdout.decode('cp437', 'replace').splitlines():
        p = l.split('|')
        if p[0] == 'file' and len(p) >= 5: files.append({'num': int(p[1]), 'name': p[2], 'list': p[3], 'path': p[4], 'quiet': p[5:6] == ['quiet']})
        if p[0] == 'msg' and len(p) >= 4: msgs.append({'index': int(p[1]), 'name': p[2], 'kind': p[3]})
    for a in files: a['file'] = os.path.basename(a['path'].rstrip('\\/')) or str(a['num'])
    return files, msgs


def listed(cfg, now):
    """the days PB-X noted that files came into the lists, whatever date the files have"""
    global LISTED
    r = pbxpost(cfg, 'listed', cfg['notbefore'] or time.strftime('%Y%m%d', time.localtime(now - 60 * 86400)))
    t = r.stdout.decode('cp437', 'replace')
    if r.returncode == 2: log('this pbxpost is too old to say when files were listed: going by the dates in the lists'); return
    if r.returncode: raise OSError('pbxpost listed: %s' % t.strip())
    LISTED = {(int(p[1]), p[3].lower()): p[2] for p in (l.split('|', 3) for l in t.splitlines()) if p[0] == 'listed' and len(p) == 4}
    for l in t.splitlines():
        if l.startswith('area '): log(l)


def files_bbs(path):
    """[(name, [description lines])] of a FILES.BBS"""
    try: d = open(path, encoding='cp437', errors='replace').read()
    except OSError: return []
    out = []
    for l in d.split('\x1a')[0].splitlines():
        if not l.strip(): continue
        s = l.lstrip()
        if s[0] in '+|!' :
            if out: out[-1][1].append(s[1:])
            continue
        if l[0] in ' \t-;*': continue
        m = re.match(r'"([^"]+)"\s*(.*)|(\S+)\s*(.*)', l)
        u = re.match(r'(\d\d)-(\d\d)-(\d{4})\s', m.group(2) or m.group(4) or '')
        if u: LISTDATE[path, (m.group(1) or m.group(3)).lower()] = u.group(3) + u.group(1) + u.group(2)
        out.append((m.group(1) or m.group(3), [re.sub(r'^(?:\d\d-\d\d-\d{4}\s+)?(?:\d+\s+)?\[\d+\]\s*', '', m.group(2) or m.group(4) or '')]))
    return out


def too_old(cfg, b, name, now):
    """added before NotBefore?  By the day it was first listed.  With an old pbxpost by the
    date in the list; without one, by when the file was put in its folder, and a date in
    the future is an old file too."""
    if not cfg['notbefore']: return False
    if LISTED is not None: return LISTED.get((b['num'], name.lower()), '') < cfg['notbefore']
    day = lambda t: time.strftime('%Y%m%d', time.localtime(t))
    d = LISTDATE.get((b['list'], name.lower()))
    if not d:
        try: d = day(os.path.getctime(os.path.join(b['path'], name)))
        except OSError: return True
    return not cfg['notbefore'] <= d <= day(now + 86400)


def look(cfg, bases, index, now):
    """index[area number][name] = when it was first seen; new ones are added"""
    for b in bases:
        first = str(b['num']) not in index
        seen = index.setdefault(str(b['num']), {})
        there = set()
        b['files'] = files_bbs(b['list'])
        for name, desc in b['files']:
            k = name.lower()
            there.add(k)
            if k in seen: continue
            t = now
            if first:
                try: t = os.path.getmtime(os.path.join(b['path'], name))
                except OSError: t = 0
                if t > now: t = 0                                # a date in the future is an old file with a wrong date
                day = (LISTED or {}).get((b['num'], name.lower()))
                if day: t = min(now, time.mktime(time.strptime(day + '235959', '%Y%m%d%H%M%S')))   # only the day is known: its end, or a run later that day would miss it
            seen[k] = 0 if too_old(cfg, b, name, now) else int(t)
        for k in [k for k in seen if k not in there]: del seen[k]


def new_files(b, index, since, until):
    out = []
    for name, desc in b['files']:
        t = index[str(b['num'])].get(name.lower(), 0)
        if not (since < t <= until): continue
        try: size = os.path.getsize(os.path.join(b['path'], name))
        except OSError: continue                                        # offline
        up, d = '', []
        for l in desc:
            m = re.match(r'\s*\[Uploader: (.*)\]\s*$', l)
            if m: up = m.group(1)
            else: d.append(l.rstrip())
        out.append({'name': name, 'size': size, 'when': datetime.datetime.fromtimestamp(t), 'uploader': up, 'desc': [x for x in d if x] or []})
    return sorted(out, key=lambda f: (f['when'], f['name'].lower()))


# -------------------------------------------------------------- templates --
def size_str(n):
    for unit, div in (('GB', 1 << 30), ('MB', 1 << 20), ('kB', 1 << 10)):
        if n >= div:
            v = n / float(div)
            return ('%.1f%s' if v < 10 else '%d%s') % (v, unit)
    return '%dB' % n


_VAR = re.compile(r'\{(\w+)(:[^{}]*)?\}')


def fill(template, values):
    """{name} / {name:format}.  Unknown names stay as typed; a line that held only
    slots and came out blank is dropped."""
    out = []
    for line in template.split('\n'):
        def rep(m):
            if m.group(1) not in values: return m.group(0)
            v = values[m.group(1)]
            try: return format(v, m.group(2)[1:]) if m.group(2) else str(v)
            except (ValueError, TypeError): return str(v)
        new = _VAR.sub(rep, line)
        if _VAR.search(line) and not new.strip() and not _VAR.sub('', line).strip(): continue
        out.append(new)
    return '\n'.join(out)


def read_template(cfg, name, area=None):
    for p in ([os.path.join(cfg['templates'], 'areas', '%s.%s' % (area, name))] if area else []) + [os.path.join(cfg['templates'], name)]:
        if os.path.isfile(p): return open(p, encoding='cp437', errors='replace').read().replace('\r\n', '\n')
    return ''


# colour and control codes in descriptions: pipe colours, PCBoard @X codes, ANSI
_CODES = re.compile(r'\|\d\d|\|CN|\|LC|\|CR|@X[0-9A-Fa-f]{2}|\x1b\[[0-9;]*[A-Za-z]|\\[0-7]')


def wrap_desc(lines, width=78):
    out = []
    for l in lines:
        l = _CODES.sub('', l).rstrip()
        out += textwrap.wrap(l, width, break_long_words=True, replace_whitespace=False) if len(l) > width else [l]
    return '\n'.join(out) if out else '(no description)'


# ------------------------------------------------------------------- jobs --
def match_any(b, patterns):
    keys = [str(b['num']), b['file'].lower(), b['name'].lower()]
    return any(fnmatch.fnmatch(k, p) for p in patterns for k in keys)


def wanted(b, job):
    """in Areas, not in Exclude; an area with "New files" = No in pbxcfg only when its number is in Areas"""
    only = patterns(job.get('areas', '*'))
    return match_any(b, only) and not match_any(b, patterns(job.get('exclude', ''))) and (not b['quiet'] or str(b['num']) in only)


def patterns(s): return [p.strip().lower() for p in (s or '').split(',') if p.strip()]


def window(job, state, now):
    period = job.get('period', 'lastrun').strip().lower()
    period = {'day': '1', 'week': '7'}.get(period, period)
    m = re.match(r'(\d+)\s*d?$', period)
    if m: return now - int(m.group(1)) * 86400
    if job['name'] in state: return state[job['name']]
    m = re.match(r'(\d+)\s*d?$', job.get('firstrun', '1').strip().lower())
    return now - (int(m.group(1)) if m else 1) * 86400


def build(cfg, job, found, since, now):
    d = lambda t: datetime.datetime.fromtimestamp(t).strftime(cfg['dateformat'])
    showup, maxper = yes(job.get('showuploader', 'yes')), int(job.get('maxfilesperarea', '0') or 0)
    common = {'bbsName': cfg['bbsname'], 'fromDate': d(since), 'toDate': d(now), 'date': d(now),
              'totalFiles': sum(len(f) for b, f in found), 'totalBytes': size_str(sum(x['size'] for b, f in found for x in f)), 'totalAreas': len(found)}
    blocks = []
    for b, files in found:
        shown = files[-maxper:] if maxper else files
        av = dict(common, areaName=b['name'], areaTag=b['file'], areaFiles=len(files), areaBytes=size_str(sum(x['size'] for x in files)),
                  areaMore='  ... and %d more file(s) not listed here' % (len(files) - len(shown)) if len(shown) < len(files) else '')
        text = fill(read_template(cfg, 'area_header.txt', b['file']), av)
        for x in shown:
            when = x['when'].strftime(cfg['dateformat'])
            text += fill(read_template(cfg, 'entry.txt', b['file']), dict(av, fileName=x['name'], fileSize=size_str(x['size']), fileDate=when, uploader=x['uploader'],
                         uploaderLine='  Uploaded by %s on %s' % (x['uploader'], when) if showup and x['uploader'] else '', fileDesc=wrap_desc(x['desc'])))
        blocks.append(text + fill(read_template(cfg, 'area_footer.txt', b['file']), av))
    header, footer = fill(read_template(cfg, 'header.txt'), common), fill(read_template(cfg, 'footer.txt'), common)
    most = int(job.get('maxlines', '600') or 600)
    msgs, cur = [], ''
    for b in blocks:
        if cur and (header + cur + b).count('\n') > most: msgs.append(cur); cur = ''
        cur += b
    if cur: msgs.append(cur)
    out = []
    for n, body in enumerate(msgs, 1):
        part = {'part': n, 'parts': len(msgs)}
        out.append(fill(header, part) + body + fill(footer, part) + ('\n(part %d of %d)\n' % (n, len(msgs)) if len(msgs) > 1 else ''))
    return out, common


def run_job(cfg, job, state, now, dry, bases, msgs, index):
    name = job['name']
    try: idxs = [int(x) for x in job.get('msgbase', '').split(',') if x.strip()]
    except ValueError: idxs = []
    into = [next((m for m in msgs if m['index'] == i), None) for i in idxs]
    if not into or None in into: log('[%s] MsgBase must be numbers of message areas (--list-bases)' % name); return False
    since = window(job, state, now)
    found = []
    for b in bases:
        if wanted(b, job):
            f = new_files(b, index, since, now)
            if f: found.append((b, f))
    log('[%s] %d new file(s) in %d area(s) since %s' % (name, sum(len(f) for b, f in found), len(found), time.strftime('%Y-%m-%d %H:%M', time.localtime(since))))
    if not found:
        if not dry: state[name] = int(now)
        return True
    texts, common = build(cfg, job, found, since, now)
    ok, subj_t = True, job.get('subject', 'New files at {bbsName} - {date}')
    for n, t in enumerate(texts, 1):
        subj = fill(subj_t, dict(common, part=n, parts=len(texts)))
        if len(texts) > 1 and '{part' not in subj_t: subj += ' (%d/%d)' % (n, len(texts))
        p = os.path.join(cfg['pbx'], 'LOGS', 'newfann_%s%s.txt' % (name, '' if n == 1 else '_%d' % n))
        with open(p, 'w', encoding='cp437', errors='replace', newline='\r\n') as f: f.write(t)
        if dry: log('[%s] dry run: %s' % (name, p)); continue
        r = pbxpost(cfg, 'text', ','.join(map(str, idxs)), job.get('from', 'File Announcer'), job.get('to', 'All'), subj, p, job.get('address', ''))
        log('[%s] %s' % (name, r.stdout.decode('cp437', 'replace').strip().replace('\r\n', '; ').replace('\n', '; ')))
        ok = ok and r.returncode == 0
    if ok and not dry: state[name] = int(now)
    return ok


def main(argv):
    global LOGF
    cfg = load_config()
    os.makedirs(os.path.join(cfg['pbx'], 'LOGS'), exist_ok=True)
    LOGF = os.path.join(cfg['pbx'], 'LOGS', 'NEWFANN.LOG')
    bases, msgs = areas(cfg)
    if '--list-bases' in argv:
        print('File areas (Areas= matches the number, the folder or the name):')
        for b in bases: print('  %5d  %-20s %s%s' % (b['num'], b['file'], b['name'], '  (New files: No)' if b['quiet'] else ''))
        print('\nMessage areas (MsgBase= number):')
        for m in msgs: print('  %5d  %-6s %s' % (m['index'], m['kind'], m['name']))
        return 0
    dry, names = '--dry-run' in argv, [a.lower() for a in argv if not a.startswith('--')]
    lock = os.path.join(cfg['pbx'], 'LOGS', 'newfann.lock')
    if os.path.exists(lock) and time.time() - os.path.getmtime(lock) < 1800: log('another copy is running: stopped'); return 1
    open(lock, 'w').close()
    try:
        try: state = json.load(open(cfg['state']))
        except (OSError, ValueError): state = {}
        try: index = json.load(gzip.open(cfg['index'], 'rt', encoding='utf-8'))
        except (OSError, ValueError, EOFError): index = {}
        now, ok = time.time(), True
        listed(cfg, now)
        look(cfg, bases, index, now)
        for job in cfg['jobs']:
            if job['name'].lower() not in names if names else not yes(job.get('enabled', 'yes')): continue
            try: ok = run_job(cfg, job, state, now, dry, bases, msgs, index) and ok
            except Exception as e: log('[%s] error: %r' % (job['name'], e)); ok = False
        if not dry:
            with gzip.open(cfg['index'] + '.new', 'wt', encoding='utf-8') as f: json.dump(index, f)
            os.replace(cfg['index'] + '.new', cfg['index'])
            with open(cfg['state'], 'w') as f: json.dump(state, f, indent=1)
        return 0 if ok else 1
    finally:
        try: os.remove(lock)
        except OSError: pass


if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
