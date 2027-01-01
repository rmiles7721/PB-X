#!/usr/bin/env python3
"""The wiki of the web site: run_wiki_test.py pbxweb smoke_wiki smoke_news web-folder scratch"""
import html.parser, http.client, os, random, re, shutil, socket, subprocess, sys, time, urllib.parse
WEB, SW, SN, SRC, D = [os.path.abspath(a) for a in sys.argv[1:6]]
shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)

# ---- Markdown: nothing but the tags, attributes and addresses of the wiki comes out
TAGS = {'a': {'href', 'rel', 'target', 'class'}, 'img': {'src', 'alt', 'loading'}, 'ol': {'start'}, 'pre': {'class'}, 'th': {'class'}, 'td': {'class'}}
TAGS.update({t: set() for t in 'p br hr ul li em strong del code blockquote table tr'.split()}); TAGS.update({'h%d' % n: {'id'} for n in range(2, 7)})
class Look(html.parser.HTMLParser):
    def __init__(self): super().__init__(convert_charrefs=True); self.bad = []; self.open = []; self.links = []
    def handle_starttag(self, t, at):
        if t not in TAGS: self.bad.append('<%s>' % t); return
        for k, v in at:
            if k not in TAGS[t]: self.bad.append('%s %s' % (t, k))
            if k in ('href', 'src'):
                self.links.append(v)
                if not re.match(r'(https?://|(mailto|telnet|ssh|ftp|gopher|gemini|ircs?):|/(?![/\\])|#)', v, re.I) or re.search(r'[\x00-\x20\\]', v): self.bad.append('address ' + v)
            if k == 'src' and not re.match(r'/[^?#%]*\.(png|gif|jpe?g|webp)$', v, re.I): self.bad.append('picture ' + v)
            if k == 'id' and not v.startswith('s-'): self.bad.append('id ' + v)
        if t == 'a' and 'a' in self.open: self.bad.append('a link in a link')
        if t not in ('br', 'hr', 'img'): self.open.append(t)
    def handle_endtag(self, t):
        if not self.open or self.open[-1] != t: self.bad.append('</%s>' % t)
        else: self.open.pop()
    def handle_comment(self, d): self.bad.append('comment')
    def handle_decl(self, d): self.bad.append('decl')
    def handle_pi(self, d): self.bad.append('pi')
def md(t):
    r = subprocess.run([SW, 'html'], input=t if isinstance(t, bytes) else t.encode(), stdout=subprocess.PIPE, timeout=20); check(r.returncode == 0, 'crash on ' + repr(t[:80]))
    h = r.stdout.decode('utf-8', 'strict'); l = Look(); l.feed(h); l.close()
    check(not l.bad and not l.open, 'unsafe: %r -> %s %s' % (t[:120], l.bad[:3], l.open[:3])); return h, l.links
for t in ('<script>alert(1)</script>', '<img src=x onerror=alert(1)>', '<div>\n<script>x</script>\n</div>', '<!-- x -->', '<?php x ?>', '<svg/onload=x>', '</article></main><h1>x'):
    check('&lt;' in md(t)[0], 'html shown as text: ' + t)
for u in ('javascript:alert(1)', 'JaVaScRiPt:alert(1)', 'javascript&colon;alert(1)', 'javascript&#58;alert(1)', '&#106;avascript:alert(1)', 'java\\script:x', 'data:text/html,x', 'vbscript:x', '//evil.test/x', '/\\evil.test', '\\\\evil.test', 'file:///c:/x', 'blob:x', ' javascript:x', '<java\tscript:x>', 'http:evil'):
    for f in ('[x](%s)', '![x](%s)', '[x][r]\n\n[r]: %s', '<%s>'):
        check(not md(f % u)[1], 'address refused: ' + f % u)
for u in ('https://a.test/?q=1&r=2', 'mailto:a@b.test', 'telnet://bbs.test:23', '/files/1', '#s-x'): check(md('[x](%s)' % u)[1] == [u], 'address kept: ' + u)
check(md('[x](https://a.test/" onmouseover="x)')[1] == [] , 'quotes'); check('&quot;' in md('[x](<https://a.test/"onmouseover="x>)')[0], 'a quote in an address')
check(md('![Callers](/pictures/a.png)')[0].count('<img') == 1, 'a picture of this site')
for u in ('https://a.test/x.png', '/logout', '/logout?x=.png', '/a/../b.png', '/x%2epng'): check('<img' not in md('![x](%s)' % u)[0], 'no picture: ' + u)
check(md('![a **b** [[c]] "d"](/p/a.png)')[0].count('<') == 3, 'marks in the text of a picture'); md('[![x](https://a.test/a)](https://b.test/)'); md('[a [[there]] b](https://b.test/)'); md('# a [[there]] ![x](https://a.test)')
h = md('[[There]] [[Not yet|soon]] [[there#Big Part]] [[#Here]] `[[there]]`\n\n```\n[[there]] <b>\n```\n# Big Part\n# Big Part\nhttps://a.test/x. www.b.test')[0]
check('<a href="/wiki/there">There</a>' in h and '<a href="/wiki/not-yet?title=Not%20yet" class="missing">soon</a>' in h and 'href="/wiki/there#s-big-part"' in h and 'href="#s-here"' in h, 'wiki links ' + h)
check(h.count('[[there]]') == 2 and '<h2 id="s-big-part">' in h and '<h2 id="s-big-part-2">' in h, 'code and headings'); check('href="https://a.test/x"' in h and 'href="http://www.b.test"' in h, 'plain addresses ' + h)
h = md('| a | b |\n|:-:|--:|\n| 1 | <b> |\n\n- [x] done\n- one\n  - two\n\n> q\n\nl1\nl2 ~~x~~')[0]
check('<td class="center">1</td><td class="right">&lt;b&gt;</td>' in h and '<blockquote>' in h and 'l1<br>' in h and '<del>x</del>' in h and h.count('<ul>') == 2, 'table, lists, quote ' + h)
r = random.Random(5); bits = ['[', ']', '(', ')', '[[', ']]', '|', '!', '*', '**', '_', '`', '```\n', '\n', '\n\n', '> ', '- ', '1. ', '#', ' ', '<', '>', '&', '&colon;', '"', "'", 'javascript:', 'https://a.b', '/x.png', '\\', '~~', '|-|-|\n', 'a', '\t', '    ', '\x00', '\x1b[2J', '\u202e', 'www.a.bc', '<a href="x">', '<!--', '\xff']
for k in range(400): md(''.join(r.choice(bits) for _ in range(r.randint(1, 60))).encode('latin-1', 'replace') if k % 2 else ''.join(r.choice(bits) for _ in range(r.randint(1, 60))))
for t in ('[' * 60000, '[[' * 30000, '![' * 30000, '*a_' * 20000, '> ' * 30000, '`' + '`a' * 30000, '[a](' * 15000, '<' * 60000, '- ' * 30000, '# a\n' * 15000, '|' * 30000 + '\n' + '|-' * 15000 + '\n' + 'a\n' * 10, '[a]: b\n' * 8000 + '[a]' * 1000, '&' * 60000, '**a' * 20000, '[[a]]' * 12000, '![[[a]](b)' * 6000, 'a|' * 100 + '\n' + '-|' * 100 + '\n' + 'a\n' * 29000):
    a = time.time(); n = len(subprocess.run([SW, 'html'], input=t.encode(), stdout=subprocess.PIPE, timeout=20).stdout); a = time.time() - a; check(a < 2 and n < 3000000, 'slow or big: %r %.1fs %d' % (t[:10], a, n))
slug = lambda t: subprocess.check_output([SW, 'slug', t]).decode().strip()
for t, s in (('Door Games', 'door-games'), ("Joe's C++ page!", 'joes-cplusplus-page'), ('Caf\u00e9 \u00d1and\u00fa', 'cafe-nandu'), ('../../PBX.INI', 'pbx-ini'), ('Search', 'search-page'), ('\u65e5\u672c', 'x65e5x672c'), ('!!!', ''), ('A' * 300, 'a' * 79)): check(slug(t) == s, 'address of %s: %s' % (t, slug(t)))
# ---- the comparison: put on the old text it gives the new one
def patched(a, d):
    out = []; i = 0; hs = 0
    for l in d:
        if l[:2] == '@@':
            hs += 1; at, n = map(int, re.match(r'@@ -(\d+),(\d+) ', l).groups()); at -= n > 0; out += a[i:at]; i = at
        elif l[0] == '+': out.append(l[1:])
        else:
            if a[i] != l[1:]: return None
            if l[0] == ' ': out.append(l[1:])
            i += 1
    return out + a[i:]
for k in range(120):
    a = [r.choice('abcdefgh') * 3 for _ in range(r.randint(0, 40))]; b = [x for x in a if r.random() > .1]
    for _ in range(r.randint(0, 4)): b.insert(r.randint(0, len(b)), 'new%d' % r.randint(0, 9))
    for n, x in (('a', a), ('b', b)): open(D + '/' + n, 'w').write('\n'.join(x))
    d = subprocess.check_output([SW, 'diff', D + '/a', D + '/b']).decode().splitlines(); check(patched(a, d) == b, 'comparison %s %s %s' % (a, b, d))
open(D + '/a', 'w').write('\n' * 60000); open(D + '/b', 'w').write('x\n' * 30000); a = time.time(); subprocess.check_call([SW, 'diff', D + '/a', D + '/b'], stdout=subprocess.DEVNULL); check(time.time() - a < 2, 'a slow comparison')

# ---- the site
B = D + '/pb'
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
for n, pw, lv, al in (('Joe Caller', 'secret', '50', 'Road Runner'), ('Ann Other', 'pw2', '25', 'Annie'), ('Low Level', 'pw3', '20', 'Newbie'), ('Joe Sysop', 'pw4', '255', 'Boss')):
    subprocess.check_call([SN, 'adduser', B, n, pw, lv, al], stdout=subprocess.DEVNULL)
os.makedirs(B + '/WEB'); shutil.copytree(SRC + '/pages', B + '/WEB/PAGES'); shutil.copytree(SRC + '/www', B + '/WEB/WWW')
INI = open(B + '/PBX.INI').read() if os.path.exists(B + '/PBX.INI') else ''
port = p = None
def start(more='Wiki = Yes\n'):
    global port, p
    if p: p.terminate(); p.wait(10)
    open(B + '/PBX.INI', 'w').write(INI + '\n[Web]\nEnabled = Yes\nTitle = Test\n' + more)
    s = socket.socket(); s.bind(('127.0.0.1', 0)); port = s.getsockname()[1]; s.close()
    p = subprocess.Popen([WEB, '-D' + B, '-P%d' % port], env=dict(os.environ, PBXWEB_KEY='k3y'))
    for _ in range(100):
        try: socket.create_connection(('127.0.0.1', port), 1).close(); return
        except OSError: time.sleep(.1)
class Who:
    def __init__(s, name=None, pw=None):
        s.c = {}; s.k = ''
        if name:
            check(s.req('POST', '/login', {'name': name, 'password': pw})[0] == 303, 'login ' + name); s.k = re.search(r'name="csrf" value="(\w+)"', s.req('GET', '/')[1]).group(1)
    def req(s, m, path, form=None):
        c = http.client.HTTPConnection('127.0.0.1', port, timeout=20)
        h = {'X-PBX-Key': 'k3y', 'X-PBX-Peer': '10.1.1.1', 'X-PBX-TLS': '1', 'Host': 'bbs.test', 'Cookie': '; '.join('%s=%s' % i for i in s.c.items())}; b = None
        if form is not None: b = urllib.parse.urlencode(form); h['Content-Type'] = 'application/x-www-form-urlencoded'
        c.request(m, path, b, h); r = c.getresponse(); d = r.read().decode('utf-8', 'strict')
        for v in r.headers.get_all('Set-Cookie') or []: k, x = v.split(';')[0].split('=', 1); s.c[k] = x
        return r.status, d, r.headers['Location']
    def get(s, path): return s.req('GET', path)
    def post(s, path, **f): return s.req('POST', path, dict({'csrf': s.k}, **f))
    def save(s, slug, body, title=None, base=0, **f): return s.post('/wiki/%s/edit' % slug, title=title or slug, body=body, base=base, **f)
try:
    start('')
    g = Who(); check(g.get('/wiki')[0] == 404 and 'href="/wiki"' not in g.get('/')[1], 'off unless turned on')
    start()
    g = Who(); joe = Who('Joe Caller', 'secret'); ann = Who('Ann Other', 'pw2'); low = Who('Low Level', 'pw3'); boss = Who('Joe Sysop', 'pw4')
    st, t, l = g.get('/wiki/'); check(st == 200 and 'no first page yet' in t and 'Log in to write it' in t and 'href="/wiki" class="here"' in t, 'the empty wiki')
    for a in ('recent', 'all', 'wanted', 'orphans', 'search', 'search?q=x'): check(g.get('/wiki/' + a)[0] == 200, a)
    # who may write
    check(g.get('/wiki/home/edit')[2] == '/login?back=%2Fwiki%2Fhome%2Fedit' and g.save('home', 'x')[0] == 403, 'visitors only read')
    check(low.get('/wiki/home/edit')[0] == 403 and low.save('home', 'x')[0] == 403 and 'Edit' not in low.get('/wiki')[1], 'level 20 only reads')
    check(joe.req('POST', '/wiki/home/edit', {'title': 'x', 'body': 'x', 'base': 0, 'csrf': 'bad'})[0] == 403, 'without the form key')
    check(joe.save('home', '# Hi\n[[Door games]] and [[Door games|again]] and [[LORD]] <script>x</script> {{user}} {{{csrf}}}', 'Welcome <b>', note='first <i>')[2] == '/wiki/home', 'the first page')
    st, t, l = g.get('/wiki'); check('Welcome &lt;b&gt;</h1>' in t and '<title>Welcome &lt;b&gt; - Test</title>' in t and '<script>x' not in t and '{{user}} {{{csrf}}}' in t and 'by Road Runner' in t and 'Joe Caller' not in t, 'the page')
    check('href="/wiki/door-games?title=Door%20games" class="missing"' in t, 'a red link')
    t = g.get('/wiki/wanted')[1]; check(t.index('door-games') < t.index('>lord<') and 'Welcome &lt;b&gt;' in t, 'wanted')
    st, t, l = joe.get('/wiki/door-games?title=Door%20games'); check(st == 404 and '/wiki/door-games/edit?title=Door%20games' in t, 'a page that is not there')
    check('value="Door games"' in joe.get('/wiki/door-games/edit?title=Door%20games')[1], 'the title is filled in')
    check(joe.get('/wiki/new?title=Door+games')[2] == '/wiki/door-games/edit?title=Door%20games' and joe.get('/wiki/new?title=HOME')[2] == '/wiki/home', 'new page')
    T = 'line 1\nline 2\nCaf\u00e9 \u2588\u2592\nline 4'
    check(ann.save('door-games', T, 'Door games')[0] == 303, 'a second page'); t = g.get('/wiki')[1]; check('<a href="/wiki/door-games">Door games</a>' in t, 'the link is good now')
    check('Door games' not in g.get('/wiki/orphans')[1] and 'nothing links here' not in g.get('/wiki/orphans')[1], 'no orphan')
    joe.save('alone', 'nothing links here [[alone]]', 'Alone'); check('Alone' in g.get('/wiki/orphans')[1], 'an orphan')
    check(g.get('/wiki/Door Games'.replace(' ', '%20'))[2] == '/wiki/door-games', 'another way to write the address')
    # history, compare, two at a time, bringing back
    check(joe.save('door-games', T.replace('line 2', 'line two'), 'Door games', 1, note='words')[0] == 303, 'version 2')
    st, t, l = ann.save('door-games', T + '\nannie was here', 'Door games', 1)
    check(st == 409 and 'annie was here' in t and '-line 2' in t and '+line two' in t and 'name="base" value="2"' in t and 'line two' in g.get('/wiki/door-games')[1], 'two callers at once')
    st, t, l = g.get('/wiki/door-games/diff?a=1&b=2'); check('<div class="diff del">-line 2</div>' in t and '<div class="diff add">+line two</div>' in t and '@@ -1,4 +1,4 @@' in t, 'compare')
    check('+line 1' in g.get('/wiki/door-games/diff?a=0&b=1')[1] and g.get('/wiki/door-games/diff?a=1&b=9')[0] == 404, 'compare with nothing')
    st, t, l = g.get('/wiki/door-games/history'); check('Annie' in t and 'Road Runner' in t and 'words' in t and 'Bring back' not in t and 'Ann Other' not in t, 'history')
    st, t, l = g.get('/wiki/door-games?rev=1'); check('line 2' in t and 'This is version 1' in t and '\u2588\u2592' in t, 'an old version')
    check(g.post('/wiki/door-games/revert', rev=1)[0] == 403 and low.post('/wiki/door-games/revert', rev=1)[0] == 403, 'who may bring back')
    check(ann.post('/wiki/door-games/revert', rev=1)[0] == 303 and 'line 2' in g.get('/wiki/door-games')[1] and 'Brought back version 1' in g.get('/wiki/door-games/history')[1], 'bring back')
    check(joe.save('door-games', T, 'Door games', 3)[0] == 303 and 'value="4"' not in g.get('/wiki/door-games/history')[1], 'nothing changed, no new version')
    t = g.get('/wiki/recent')[1]; check(t.index('Brought back') < t.index('words') and t.count('class="new"') == 3, 'recent changes')
    # preview and refusals
    st, t, l = joe.save('door-games', '**new** <b>', 'Door games', 3, preview=1); check('<strong>new</strong> &lt;b&gt;' in t and '**new**' in t and 'new' not in g.get('/wiki/door-games?rev=3')[1].split('<article')[1].split('</article')[0], 'preview')
    for f in (dict(body='x' * 60001), dict(body='  \n'), dict(body='x', title=' ')): check(joe.save('door-games', f['body'], f.get('title', 'D'), 3)[0] == 400, 'refused ' + str(f)[:40])
    # searching
    find = lambda q: re.findall(r'class="hit"><a href="/wiki/([\w-]+)"', g.get('/wiki/search?q=' + urllib.parse.quote(q))[1])
    check(find('LINE') == ['door-games'] and find('caf\u00c9') == ['door-games'] and find('door') == ['door-games', 'home'] and find('"line 2" caf\u00e9') == ['door-games'] and find('door -line') == ['home'] and find('zzz') == [], 'search')
    check('<mark>script</mark>' in g.get('/wiki/search?q=script')[1] and '<script>' not in g.get('/wiki/search?q=%3Cscript%3E')[1], 'search shows text')
    # the sysop
    for a in ('lock', 'delete', 'restore', 'erase', 'rename', 'hide'): check(joe.post('/wiki/alone/' + a, rev=1, to='x', sure=1)[0] == 403, 'only the sysop: ' + a)
    check(joe.get('/wiki/deleted')[0] == 303 or joe.get('/wiki/deleted')[0] == 404, 'the list of deleted pages')
    check(boss.post('/wiki/home/lock')[0] == 303 and joe.save('home', 'x', 'x', 1)[0] == 403 and joe.post('/wiki/home/revert', rev=1)[0] == 403 and 'href="/wiki/home/edit"' not in joe.get('/wiki')[1] and boss.save('home', 'by [[Door games]] boss', 'Home', 1)[0] == 303, 'lock')
    check(boss.post('/wiki/home/unlock')[0] == 303 and joe.get('/wiki/home/edit')[0] == 200, 'unlock')
    joe.save('door-games', 'SECRETWORD', 'Door games', 3, note='SECRETNOTE'); check(boss.post('/wiki/door-games/hide', rev=4)[0] == 400, 'the newest version is not hidden')
    boss.post('/wiki/door-games/revert', rev=3); check(boss.post('/wiki/door-games/hide', rev=4)[0] == 303, 'hide a version')
    def seen(w, x): return [u for u in ('/wiki/door-games?rev=4', '/wiki/door-games/history', '/wiki/recent', '/wiki/door-games/diff?a=3&b=4', '/wiki/door-games/diff?a=4&b=5', '/wiki/search?q=secretword', '/wiki/search?q=x') if x in w.get(u)[1].split('<main>')[1].replace('SECRETWORD"', '')]
    check(not seen(g, 'SECRET') and not seen(joe, 'SECRET') and seen(boss, 'SECRET') and joe.post('/wiki/door-games/revert', rev=4)[0] == 404, 'a hidden version stays hidden %s' % seen(joe, 'SECRET'))
    check(boss.post('/wiki/alone/rename', to='Door games')[0] == 400 and boss.post('/wiki/alone/rename', to='Lonely Place')[2] == '/wiki/lonely-place' and g.get('/wiki/alone')[2] == '/wiki/lonely-place' and os.listdir(B + '/WIKI' if os.path.isdir(B + '/WIKI') else B + '/DATA/WIKI').count('lonely-place.WIK') == 1, 'another address')
    check(boss.post('/wiki/lonely-place/erase', sure=1)[0] == 400 and boss.post('/wiki/lonely-place/delete')[0] == 303, 'delete')
    for u in ('/wiki/lonely-place', '/wiki/lonely-place?rev=1', '/wiki/lonely-place/history', '/wiki/lonely-place/diff?a=0&b=1'): check('nothing links' not in g.get(u)[1] and joe.get(u)[0] == 404, 'deleted: ' + u)
    check('Alone' not in g.get('/wiki/all')[1] + g.get('/wiki/recent')[1] + g.get('/wiki/search?q=nothing')[1] and joe.save('lonely-place', 'again', 'x')[0] == 404 and 'Alone' in boss.get('/wiki/deleted')[1], 'a deleted page is nowhere')
    # everything is still there after a restart, also after a power cut
    F = B + ('/WIKI' if os.path.isdir(B + '/WIKI') else '/DATA/WIKI')
    with open(F + '/door-games.WIK', 'ab') as f: f.write(b'@rev 6 1 500 1234\r\ntitle: half')
    open(F + '/con_.WIK', 'wb').write(b'junk'); start('Wiki = Yes\nWikiLevel = 50\nWikiChangesPerHour = 2\n')
    g = Who(); joe = Who('Joe Caller', 'secret'); ann = Who('Ann Other', 'pw2'); boss = Who('Joe Sysop', 'pw4')
    check('line 2' in g.get('/wiki/door-games')[1] and g.get('/wiki/alone')[0] in (303, 404) and not seen(g, 'SECRET') and 'Alone' in boss.get('/wiki/deleted')[1] and os.path.exists(F + '/door-games.WIK.BAD'), 'after a restart')
    check(ann.save('door-games', 'x', 'x', 5)[0] == 403, 'WikiLevel')
    check(joe.save('door-games', 'a', 'Door games', 5)[0] == 303 and joe.save('con', 'a device', 'Con')[0] == 303 and joe.save('door-games', 'b', 'Door games', 6)[0] == 400 and joe.post('/wiki/door-games/revert', rev=1)[0] == 429 and boss.save('door-games', 'b', 'Door games', 6)[0] == 303, 'changes in an hour')
    check(boss.post('/wiki/lonely-place/restore')[0] == 303 and 'nothing links' in g.get('/wiki/lonely-place')[1], 'restore')
    boss.post('/wiki/lonely-place/delete'); check(boss.post('/wiki/lonely-place/erase')[0] == 400 and boss.post('/wiki/lonely-place/erase', sure=1)[0] == 303 and not os.path.exists(F + '/lonely-place.WIK') and boss.get('/wiki/lonely-place')[0] == 404 and boss.get('/wiki/alone')[0] == 404, 'erase')
    for bad in ('', 'abc'): start('Wiki = Yes\nWikiLevel = %s\n' % bad); low = Who('Low Level', 'pw3'); check(low.save('a-slip', 'x', 'A slip')[0] == 403, 'WikiLevel = "%s" is 25' % bad)
    start(); g = Who(); check('<p>b</p>' in g.get('/wiki/door-games')[1] and 'a device' in g.get('/wiki/con')[1], 'and after another restart')
    os.chmod(F + '/door-games.WIK', 0o444)
    for u in ('/wiki/../PBX.INI', '/wiki/%2e%2e/%2e%2e/PBX.INI', '/wiki/door-games/x', '/wiki/door-games/edit/x', '/wiki/%00', '/wiki/!!!', '/wiki/door-games/diff?a=-1&b=x', '/wiki/door-games?rev=99'): check(g.get(u)[0] in (303, 404) and 'Joe Caller' not in g.get(u)[1], u)
    t = ''.join(g.get(u)[1] for u in ('/wiki', '/wiki/recent', '/wiki/all', '/wiki/door-games/history', '/wiki/door-games/diff?a=1&b=2')); check(not [n for n in ('Joe Caller', 'Ann Other', 'Joe Sysop') if n in t], 'handles only')
finally:
    p.terminate(); p.wait(10)
sys.exit(1 if fails else 0)
