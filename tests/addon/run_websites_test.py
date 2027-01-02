#!/usr/bin/env python3
"""The WEBSITES add-on with a pretend board and terminal: sites as HTTrack and wget leave them, old HTML, links that
try to get out of the site's folder, 40 / 80 / 132 columns.  run_websites_test.py <websites.so> <src/addons> <work folder>"""
import ctypes as C, os, re, shutil, sys, time
so, src, work = [os.path.abspath(a) for a in sys.argv[1:4]]
s = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../bbs/run_msgart_test.py')).read(); exec(s[s.index('class Term:'):s.index('def same(')])   # the same terminal
shutil.rmtree(work, ignore_errors=True); os.makedirs(work + '/DATA'); os.makedirs(work + '/ADDONS/WEBSITES'); W = work + '/sites/'
for f in os.listdir(src + '/websites'):
    if f.endswith(('.LNG', '.INI')): shutil.copy(src + '/websites/' + f, work + '/ADDONS/WEBSITES')
fails = 0
def check(ok, what):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what[:700]); fails += not ok
def put(name, text):
    os.makedirs(os.path.dirname(W + name), exist_ok=True); open(W + name, 'wb').write(text if isinstance(text, bytes) else text.encode())
def ini(folder, numbers='Yes'): open(work + '/ADDONS/WEBSITES/WEBSITES.INI', 'w').write('[WebSites]\nFolder = %s\nNumbers = %s\n' % (folder, numbers))
# ---- the sites
put('secret.txt', 'TOP SECRET'); put('../outside.htm', 'TOP SECRET')
H = 'hthost/127.0.0.1_8099/'                                         # HTTrack
put('hthost/index.html', '<HTML><HEAD><!-- Mirror and index made by HTTrack Website Copier/3.49-5 --><TITLE>Local index</TITLE><meta HTTP-EQUIV="Refresh" CONTENT="0; URL=127.0.0.1_8099/index.html"></HEAD><BODY><A HREF="127.0.0.1_8099/index.html">x</A></BODY></HTML>')
put('hthost/hts-log.txt', 'log'); put('hthost/hts-cache/new.txt', 'cache'); put('hthost/cookies.txt', 'cookies')
put(H + 'index.html', '<!DOCTYPE html><html><head><title>Old &amp; Home</title><script>var a="<p>CODE";</script><style>p{x:y}</style></head><body><h1>Welcome</h1><!-- hidden > note --><p>See <a href="sub/Page%20One.html">page <b>one</b></a>, '
    '<a href="viewd708.html?id=3">item 3</a>, <a href="http://example.org/">elsewhere</a>, <a href="caf%c3%a9.html">caf&eacute;</a>, <a href="../hts-log.txt">log</a>,<a href="pic.jpg"><img src="pic.jpg"></a> <a href="sub/"><img src="b.gif"></a>.</p></body></html>')
put(H + 'viewd708.html', '<title>V</title>Item three'); put(H + 'café.html', '<title>Cafe</title>cafe page'); put(H + 'pic.jpg', b'\xff\xd8\0'); put(H + 'sub/index.html', '<title>Sub</title>Sub index')
put(H + 'sub/Page One.html', '<title>One</title><p>One. <a href="../index.html">home</a> <a href="/index.html">root</a>')
G = 'wget/the.site/'                                                 # wget for Windows
put(G + 'index.html', '<title>Wget</title><a href="view.php@id=3.html">a</a> <a href="/view.php?id=3">b</a> <a href="http://the.site/view.php?id=3#x">c</a> <a href="view.php?id=9">GONE</a> <a href="http://www.the.site/plain">d</a> <a href="old.html?v=2">e</a>')
put(G + 'view.php@id=3.html', '<title>Item</title>item three'); put(G + 'view.php.html', 'other'); put(G + 'plain.html', 'plain one'); put(G + 'old.html', 'old one')
bad = ['../secret.txt', '../../secret.txt', '/../secret.txt', '..%2fsecret.txt', '..%2f..%2foutside.htm', '%2e%2e/secret.txt', '..\\secret.txt', '..%5csecret.txt', '....//secret.txt', work + '/sites/secret.txt', 'file://' + work + '/outside.htm', '//127.0.0.1/../secret.txt',
       'C:\\secret.txt', 'c%3a%5csecret.txt', 'link.txt', 'linkdir/secret.txt', 'secret.txt%00.html', 'hts-log.txt', '.git/config.txt', 'javascript:alert(1)', 'http://evil/../../secret.txt', '\\\\host\\share\\x.txt', 'NUL', 'index.html/../../secret.txt']
put('evil/index.html', '<title>Evil</title>' + ''.join('<p><a href="%s">L%d</a>' % (b, i) for i, b in enumerate(bad)) + '<base href="http://evil/../../"><p><a href="secret.txt">BASE</a><p><a href="ok.html">FINE</a>')
put('evil/ok.html', '|12|CL^1@&lt;NAME&gt;@ ~F \x1b[31mred\x07 &#27;[2J %%OK'); put('evil/hts-log.txt', 'x'); put('evil/.git/config.txt', 'x'); os.symlink(W + 'secret.txt', W + 'evil/link.txt'); os.symlink(W, W + 'evil/linkdir')
put('layout/index.html', '''<TITLE>Layout</TITLE><A NAME=top></A><CENTER><H2>A heading</H2></CENTER><UL><LI>first<LI>second, which is long enough that it goes on to another line on a narrow screen, and on a wide one too, when there is more<UL><LI>inner</UL></UL>
<OL START=3><LI>three<LI>four</OL><TABLE><TR><TD>a1<TD>b1</TR><TR><TD>a2</TD><TD></TD><TD>c2</TD></TR></TABLE><PRE>
  col1   col2
\tx   y</PRE><BLOCKQUOTE>quoted</BLOCKQUOTE>&ldquo;smart&rdquo; &#8212; &#150; &copy 1997 a&amp;b AT&T x&sum=3 Łódź 日<HR><P><A HREF="#end">to the end</A> <a href="#nowhere">no place</a>''' + '<P>filler text' * 60 + '<H3 ID="end">The End</H3><p>last words')
put('layout/latin.htm', b'<title>L</title>caf\xe9 \x93q\x94')
put('frames/index.htm', '<html><frameset cols="20,80"><frame src="menu.htm" name="Menu"><frame src="body.htm"><noframes>No frames here</noframes></frameset></html>'); put('frames/menu.htm', '<map><area href="body.htm" alt="The body"></map><a href="body.htm"><img src="x.gif"></a>'); put('frames/body.htm', 'the body')
put('files/readme.txt', b'line one\r\n\xc9\xcd\xbb box\r\nlong ' + b'x' * 100 + b'\r\n\x1aSAUCE'); put('files/b/two.txt', 'two'); put('files/prog.exe', b'MZ\0'); put('files/noext', b'\0\1\2'); put('files/big.htm', '<p>word ' * 700000)
put('empty/index.html', '<script>x</script>'); put('loop/index.html', '<meta http-equiv=refresh content="0;url=b.html">loop a'); put('loop/b.html', '<meta http-equiv=refresh content="0;url=index.html">loop b')
put('broken/index.html', '<title>B</title><p <a href="x>unclosed <b>bold <a href=\'ok.html>quote</a> < 5 <!-- never closed <p>after'); put('SITES.TXT', 'hthost = The Old Home Page\r\nwget = Another One\r\n')
# ---- the board
P, I, V, F = C.c_char_p, C.c_int, C.c_void_p, C.CFUNCTYPE
class T: theme = 'OZ'; cols = 80; rows = 25; real = 25; ansi = 1; keys = []; term = None; gone = False; out = ''; status = []; logs = []; answer = True
def give(p, size, s): b = s.encode('cp437')[:size - 1] + b'\0'; C.memmove(p, b, len(b)); return len(s)
def key(ms):
    if ms == 50 and not T.answer: time.sleep(.05); return -1          # it asks for the height, and nobody says anything
    while T.keys:
        k = T.keys.pop(0)
        if callable(k): k(); continue
        return k
    if ms >= 0 and ms < 1000: return -1                              # nothing typed yet: an answer, the rest of an arrow key
    T.gone = True; return -2
def link(p, n):
    d = C.string_at(p, n)
    if b'\x1b[6n' in d and T.answer: T.keys[:0] = list(b'\x1b[%d;%dR' % (T.real, T.cols))
    T.term.feed(d); return -2 if T.gone else n
def screen(c, r): c[0] = T.cols; r[0] = T.rows; return T.ansi
def write(t): T.out += t.decode('cp437')
def prompt(n, f, c): T.out += '<%d>' % n; return 0
def status(t): T.status.append(t.decode('cp437')); return 0
fields = [('api', C.c_uint), ('size', C.c_uint), ('sys', P), ('data', P), ('addon', P), ('node', I), ('program', P), ('log', F(None, P)), ('setting', V), ('write', F(None, P)), ('get_key', F(I, I)), ('get_line', V), ('user_name', V), ('user_level', V),
 ('user_record', V), ('user_theme', F(I, V, I)), ('user_screen', F(I, C.POINTER(I), C.POINTER(I))), ('run_function', V), ('send_file', V), ('set_status', F(I, P)), ('prompt', F(I, I, V, I)), ('ask', V), ('config', V), ('user_text', V), ('user_get', V), ('user_set', V),
 ('link_write', F(I, V, I)), ('link_read', V), ('area_count', V), ('area_get', V), ('set_last_read', V), ('msg_read', V), ('msg_post', V)]
class Host(C.Structure): _fields_ = fields
class Addon(C.Structure): _fields_ = [('api', C.c_uint), ('size', C.c_uint), ('name', P), ('version', P), ('desc', P), ('load', F(I, C.POINTER(Host))), ('unload', V), ('start', V), ('stop', V), ('event', V), ('run', F(I, P))]
b = work.encode(); h = Host(1, C.sizeof(Host), b + b'/', b + b'/DATA/', b + b'/ADDONS/', 1, b'pbx'); ty = dict(fields)
for k, f in dict(log=lambda t: T.logs.append(t.decode('cp437')), write=write, get_key=key, user_theme=lambda p, n: give(p, n, T.theme), user_screen=screen, set_status=status, prompt=prompt, link_write=link).items(): setattr(h, k, ty[k](f))
h.msg_post = 1
d = C.CDLL(so); d.pbx_addon_entry.restype = C.POINTER(Addon); A = d.pbx_addon_entry().contents
h.size = 200; check(A.load(C.byref(h)) != 0, 'an older PB-X: it does not load'); h.size = C.sizeof(Host); check(A.load(C.byref(h)) == 0, 'loads')
UP, DOWN, ENTER, ESC = b'\x1b[A', b'\x1b[B', b'\r', b'\x1b'
def run(args, *keys, **k):
    """keys: bytes, or a list that gets the screen's lines at that moment.  Returns what the board itself wrote"""
    for x, y in dict(dict(cols=80, rows=25, real=0, theme='OZ', ansi=1, answer=True), **k).items(): setattr(T, x, y)
    T.real = T.real or T.rows; T.term = Term(T.real, True, T.cols); T.gone = False; T.out = ''; T.keys = []; T.status = []; T.logs = []
    for x in keys: T.keys += list(x) if isinstance(x, bytes) else [lambda x=x: x.append([T.term.text(y) for y in range(T.term.h)])]
    T.code = A.run(args.encode()); check(not T.term.odd, 'no strange codes: %r' % T.term.odd[:3]) if T.term.odd else None
    return T.out
def shot(args, *keys, **k): a = []; run(args, *(keys + (a, b'q')), **k); return '\n'.join(a[0]) if a else '(ended)'
# ---- the list
ini(W); t = shot(''); print(t)
check('The Old Home Page' in t and 'Another One' in t and ' evil' in t and 'secret' not in t and 'SITES' not in t, 'the list, with names from SITES.TXT'); check(T.status[0] == 'Reading saved web sites' and T.status[-1] == '', "who's online")
check('Saved Web Sites' in t and not any(T.term.text(y) for y in range(25)), 'an empty screen at the end')
# ---- HTTrack
t = shot('hthost'); print(t)
check('Old & Home' in t and 'page one' in t and 'CODE' not in t and 'hidden' not in t and '<' not in t, 'HTTrack: the first page behind its index')
check('[1]page one' in t and '[2]item 3' in t and ', elsewhere,' in t and '[3]café' in t and ', log,' in t, 'numbers for the links that are in the copy only')
check('[4]index.html.' in t, 'a picture that is a link has a name')
t = shot('hthost', ENTER); check('\nOne. [1]home [2]root' in t, 'Enter opens: a file name with a space: %r' % t[:200])
t = shot('hthost', ENTER, DOWN, ENTER); check('Old & Home' in t, 'an address from the top of the site')
t = shot('hthost', DOWN, ENTER); check('Item three' in t, 'Down, Enter: a name with a query'); t = shot('hthost', DOWN, DOWN, ENTER); check('cafe page' in t, 'a name with an accent')
t = shot('hthost', b'2\r'); check('Item three' in t, 'by number'); t = shot('hthost', b'77\r'); check('no such number' in t, 'a number that is not there')
t = shot('hthost', DOWN, ENTER, b'g'); check('Old & Home' in t and '127.0.0.1_8099/viewd708.html' in t, 'back, and the bar where it was'); t = shot('hthost', b'g'); check('where you started' in t, 'nothing to go back to')
t = shot('', b'l'); n = [l for l in t.split('\n') if 'Old Home' in l][0].split()[0]; t = shot('', n.encode() + b'\r', b'2\r', b'l'); check('Saved Web Sites' in t, 'from the list by number, and back with L')
# ---- wget
for k, w in ((b'', 'item three'), (DOWN, 'item three'), (DOWN * 2, 'item three'), (DOWN * 3, 'plain one'), (DOWN * 4, 'old one')): t = shot('wget', k, ENTER); check(w in t, 'wget, link %d: %s' % (len(k) // 3 + 1, w))
t = shot('wget'); check('] GONE' not in t and ' GONE ' in t, 'a page of a program that is not there is not another one')
# ---- getting out
t = shot('evil') + shot('evil', b' ') + shot('evil', b'  '); nums = re.findall(r'\[\d+\](\S+)', t); print('     links:', nums)
for i, x in enumerate(nums):
    u = shot('evil', b'%d\r' % (i + 1)); check('SECRET' not in u, 'link %s stays inside' % x)
check('FINE' in nums and not {'L%d' % bad.index(b) for b in ('link.txt', 'linkdir/secret.txt', 'hts-log.txt', '.git/config.txt', 'javascript:alert(1)', 'C:\\secret.txt')} & set(nums), 'links out of the site, and hidden files, are no links')
for a in ('../sites/hthost', '..', '../outside.htm', 'secret.txt', '/etc', 'evil/linkdir'): t = run(a, b'q'); check('no saved web sites' in t, 'a menu item for %s: nothing' % a)
n = nums.index('FINE') + 1; t = shot('evil', b'%d\r' % n); check('|12|CL^1@<NAME>@ ~F [31mred [2J %%OK' in t, 'codes in a page are only text: %r' % t[:200])
# ---- how a page looks
t = shot('layout'); print(t)
check('\n∙ first\n∙ second' in t and '\n  ∙ inner' in t and '\n3. three\n4. four' in t, 'lists'); check('a1 │ b1' in t and 'a2 │ c2' in t, 'a table'); check('\n  col1   col2\n        x   y' in t, 'preformatted text')
check('"smart" - - (c) 1997 a&b AT&T x&sum=3 Lódz ?' in t, 'characters CP437 has not got'); check('\n  quoted' in t, 'a quotation')
t = shot('layout', b' ', ENTER); check(t.split('\n')[2] == 'The End' and 'last words' in t, 'a link to a place in the page: %r' % t.split('\n')[2]); t = shot('layout', b' ', DOWN, ENTER); check("isn't there" in t, 'a place that is not there')
t = shot('layout', b'fLAST words\r'); check('last words' == t.split('\n')[2], 'find'); t = shot('layout', b'fzebra\r'); check('Not on this page' in t, 'not found')
t = shot('layout', b' '); check(' 2/' in '\n' + t.split('\n')[-1].rjust(99), 'the next screen: %r' % t.split('\n')[-1]); t = shot('layout', b'\x1b[F'); check('last words' in t, 'End'); t = shot('layout', b'\x1b[F', b'\x1b[5~' * 9); check('A heading' in t, 'Page Up to the top')
t = shot('frames'); check('[1]Menu' in t and '[2]body.htm' in t, 'frames are links: %r' % t[:200]); t = shot('frames', ENTER); check('[1]The body' in t and '[2]body.htm' in t, 'a picture map: %r' % t[:200])
# ---- files without HTML
t = shot('files'); print(t); check('[1]b/' in t and 'readme.txt' in t and 'prog' not in t, 'a folder without a first page'); n = int(re.search(r'\[(\d+)\]readme', t)[1]); m = int(re.search(r'\[(\d+)\]noext', t)[1]); g = int(re.search(r'\[(\d+)\]big', t)[1])
t = shot('files', b'%d\r' % n); check('line one\n╔═╗ box\nlong xxx' in t and 'SAUCE' not in t and '\nxxxx' in t, 'a text file, CP437'); t = shot('files', b'%d\r' % m); check("can't be shown" in t, 'a program')
t = shot('files', ENTER); check('[1]..' in t and '[2]two.txt' in t, 'a folder in it'); t = shot('files', ENTER, ENTER); check('[1]b/' in t, '.. = back up')
t0 = time.time(); t = shot('files', b'%d\r' % g); check('too long' in t and time.time() - t0 < 5, 'a page of 4 MB: %.1f seconds' % (time.time() - t0))
t = shot('empty'); check('This page has no text' in t, 'a page without text'); t = shot('loop'); check('loop' in t, 'two pages that send to each other'); t = shot('broken'); check('after' in t or 'bold' in t or 'quote' in t, 'broken HTML: %r' % t[:160])
# ---- screens
for cols, rows in ((40, 25), (80, 25), (132, 37)):
    for a in ('hthost', 'layout', 'evil', 'files', ''):
        for k in (b'', b' ', DOWN * 3):
            s = []; run(a, k, s, b'q', cols=cols, rows=rows); l = s[0]; full = [x for x in l if len(x) >= cols]
            if full or not l[rows - 1] or not l[0]: check(False, '%d columns, %s: %r' % (cols, a, full or l))
    check(True, '%d columns: nothing in the last one, title and keys in their places' % cols)
t = shot('layout', cols=40); print(t); check('on a narrow\n  screen, and' in t, 'lines broken for 40 columns'); t = shot('layout', cols=132, rows=37); check(max(map(len, t.split('\n')[2:-2])) > 100, '132 columns are used')
t = shot('layout', rows=24, real=50); check(len([x for x in t.split('\n') if 'filler' in x]) > 10 and 'Arrows' in t.split('\n')[49], 'a window of 50 rows, and a user record that says 24')
t0 = time.time(); t = shot('layout', answer=False); check('A heading' in t and time.time() - t0 < 4, 'a terminal that does not say how high it is')
ini(W, 'No'); t = shot('hthost'); check('See page one, item 3' in t, 'without numbers'); ini(W)
def barred(*k):
    a = []; run('hthost', *k, type('L', (list,), {'append': lambda s, x: a.append(''.join(chr(c) for l in T.term.c for c, k in l if k and k[1] == '4'))})(), b'q'); return a[0]
check(barred() == '[1]page one' and barred(DOWN) == '[2]item 3' and barred(DOWN, UP) == '[1]page one', 'the bar moves: %r %r' % (barred(), barred(DOWN)))
for l, w in (('DEUTSCH', 'zurück'), ('SPANISH', 'atrás')): t = shot('layout', theme=l); check(w in t and max(map(len, t.split('\n'))) < 80, l); t = shot('layout', theme=l, cols=40); check(len(t.split('\n')[-1]) < 40 and t.split('\n')[-1], l + ' 40')
def words(l): return dict(re.findall(r'(?m)^(\w+) = (.*?)\s*$', open('%s/ADDONS/WEBSITES/%s.LNG' % (work, l), encoding='cp437').read()))
for l in ('DEUTSCH', 'SPANISH'): e, x = words('ENGLISH'), words(l); check(not [k for k in x if k not in e], l + ': no words the program does not know'); check(len(x['Status']) <= 26 and all(len(re.sub(r'\|\d\d', '', re.sub(r'\|&\d', '999', x[k])).strip('"')) < (40 if k.endswith('40') else 80) for k in x), l + ': they fit')
# ---- nothing to show
t = run('hthost', b'q', ansi=0); check('needs ANSI' in t and '<6>' in t, 'no ANSI'); ini(work + '/nothere'); t = run(''); check('no saved web sites' in t and any('nothere' in x for x in T.logs), 'no such folder: in the log'); ini(''); t = run(''); check('no saved web sites' in t and any("isn't set" in x for x in T.logs), 'not set up')
ini(W); run('layout', DOWN); check(T.gone, 'the caller hangs up while reading'); run(''); check(T.gone, 'and in the list')
sys.exit(1 if fails else 0)
