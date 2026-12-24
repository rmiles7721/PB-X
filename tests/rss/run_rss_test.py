#!/usr/bin/env python3
"""pbxrss and what it keeps: run_rss_test.py pbxrss smoke_news scratch"""
import os, shutil, subprocess, sys
RSS, SN, D = [os.path.abspath(a) for a in sys.argv[1:4]]
shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
B = D + '/pb'
subprocess.check_call([SN, 'setup', B], stdout=subprocess.DEVNULL)
fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)
rss = lambda items: '<?xml version="1.0"?>\n<rss version="2.0" xmlns:dc="x" xmlns:content="y"><channel><title>T</title><link>https://a.test</link>' + items + '</channel></rss>'
one = '<item><title><![CDATA[First &amp; best \u2019s - CNN]]></title><link>https://a.test/1</link><guid isPermaLink="false">id 1</guid><pubDate>Tue, 08 Dec 2026 01:42:04 +0000</pubDate><description>short</description><content:encoded><![CDATA[<p>Hello <b>you</b></p><script>bad()</script><ul><li>a</li><li>b</li></ul>]]></content:encoded></item>'
two = '<item><title>Second &lt;b&gt;x&lt;/b&gt;</title><link>javascript:alert(1)</link><pubDate>Wed, 09 Dec 2026 10:00:00 EST</pubDate><description>&lt;p&gt;Text&lt;/p&gt;</description></item>'
atom = '<?xml version="1.0"?><feed xmlns="http://www.w3.org/2005/Atom"><entry><title type="html">Atom one</title><link rel="self" href="https://b.test/s"/><link href="https://b.test/1?a=1&amp;b=2"/><id>urn:1</id><updated>2026-12-08T01:42:04-05:00</updated><summary>Sum</summary></entry></feed>'
rdf = b'<?xml version="1.0" encoding="iso-8859-1"?><rdf:RDF><channel><items/></channel><item rdf:about="x"><title>Caf\xe9</title><link>http://c.test/1</link><dc:date>2026-12-01</dc:date></item></rdf:RDF>'
w = lambda n, t: open(B + '/' + n, 'wb').write(t if isinstance(t, bytes) else t.encode())
w('A.XML', rss(one)); w('B.XML', atom); w('C.XML', rdf); w('D.XML', '<html>no</html>')
with open(B + '/PBX.INI', 'a') as f:
    f.write('''
[RSS Feed 1]
Name = One
Url = file:C:\\PB\\NONE.XML file:C:\\PB\\A.XML
StripTitle = - CNN
Area = 1
[RSS Feed 2]
Name = Atom
Url = file:C:\\PB\\B.XML
[RSS Feed 3]
Name = Old
Url = file:C:\\PB\\C.XML
[RSS Feed 4]
Name = Off
Enabled = No
Url = file:C:\\PB\\A.XML
''')
run = lambda *a: subprocess.run([RSS, '-D' + B, *a], capture_output=True, text=True)
def kept(n):
    for d in (B + '/DATA/RSS', B + '/RSS'):
        if os.path.exists(d + '/FEED%d.TXT' % n): return open(d + '/FEED%d.TXT' % n, encoding='utf-8').read()
    return ''
r = run('test'); check(r.returncode == 0 and 'Atom one' in r.stdout and not kept(1), 'test keeps nothing ' + r.stdout + r.stderr)
r = run(); check(r.returncode == 0 and 'One: 1 new, 1 posted in area 1' in r.stdout, 'first run ' + r.stdout)
t = kept(1)
check('TFirst & best \u2019s\n' in t and 'BHello you\n' in t and 'B- a\nB- b\n' in t and 'bad' not in t and 'D1796694124\n' in t, 'rss item\n' + t)
t = kept(2); check('Lhttps://b.test/1?a=1&b=2\n' in t and 'D1796712124\n' in t and 'BSum\n' in t, 'atom item\n' + t)
check('TCaf\u00e9\n' in kept(3), 'latin-1 feed')
check(not kept(4), 'a feed that is off')
w('A.XML', rss(two)); r = run('1'); t = kept(1)
check('1 new, 1 posted' in r.stdout and t.index('TSecond x') < t.index('TFirst'), 'second run ' + r.stdout + t)
check('javascript' not in t.split('TFirst')[0].replace('Ijavascript', ''), 'only web links')
check('0 new' in run('1').stdout, 'nothing new')
w('A.XML', '<html>no</html>'); check(run('1').returncode == 1 and 'TSecond' in kept(1), 'a broken feed keeps the old items')
sys.exit(1 if fails else 0)
