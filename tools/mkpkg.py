#!/usr/bin/env python3
"""The add-on packages for the file base: tools/mkpkg.py <out folder> [folder with NEWS.PEX, NEWSBG.ANS, DOORLIST.PEX, FSCAN.PEX, zork1.z3, zork1.lic; what is missing there is left out]
Windows programs come from build/win32 and build/win64.  DOS line ends, sorted names, no paths of this PC."""
import glob, os, sys, zipfile
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); out = sys.argv[1]; ext = sys.argv[2] if len(sys.argv) > 2 else ''
P = R + '/src/addons/pkg/'; os.makedirs(out, exist_ok=True)
TEXT = ('.dat', '.diz', '.bat', '.py', '.doc', '.ini', '.set', '.lng', '.tpl', '.cfg', '.txt', '.lic', '.c', '.h', '.cpp', '.hpp')
def rd(f):
    d = open(f, 'rb').read()
    if f.lower().endswith(TEXT): d = d.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
    return d
def exe(n):
    r = {}
    for w in ('32', '64'):
        f = [x for x in glob.glob(R + '/build/win' + w + '/src/**/' + n, recursive=True)][0]; t = '/tmp/mkpkg.bin'
        os.system('x86_64-w64-mingw32-strip -o %s "%s"' % (t, f)); r['WIN%s/%s' % (w, n.upper())] = open(t, 'rb').read()
    return r
def pack(name, files):
    v = files['FILE_ID.DIZ'].split()[1].decode(); name += v.replace('.', '')      # the number is in FILE_ID.DIZ only
    for l in files['FILE_ID.DIZ'].split(b'\r\n'): assert len(l) <= 45, l
    z = zipfile.ZipFile(out + '/' + name + '.ZIP', 'w', zipfile.ZIP_DEFLATED, compresslevel=9)
    for n in sorted(files, key=lambda n: (n != 'FILE_ID.DIZ', '/' in n, n)): z.writestr(n, files[n])
    z.close(); print(name, os.path.getsize(out + '/' + name + '.ZIP'), len(files), 'files')
def base(d): return {f.upper(): rd(P + d + '/' + f) for f in os.listdir(P + d) if os.path.isfile(P + d + '/' + f)}
A = R + '/src/addons/'
f = base('WEATHER'); f.update(exe('WEATHER.DLL')); f['WEATHER.SET'] = rd(A + 'weather/WEATHER.SET')
for x in os.listdir(A + 'weather/WEATHER'): f['WEATHER/' + x] = rd(A + 'weather/WEATHER/' + x)
src = {'SRC/' + os.path.basename(x): rd(x) for x in (A + 'weather/weather.cpp', A + 'tgrelay/http.cpp', A + 'tgrelay/http.hpp', A + 'tgrelay/minijson.hpp', R + '/src/addon/pbx_addon.h')}
f.update(src); f['SRC/BUILD.TXT'] = b'The files as in github.com/rmiles7721/PB-X, where the build files are.\r\n'; pack('SSWEPB', f)
f = base('TGRELAY'); f.update(exe('TGRELAY.DLL')); f['TGRELAY.SET'] = rd(A + 'tgrelay/TGRELAY.SET'); del src['SRC/weather.cpp']; f.update(src); f['SRC/tgrelay.cpp'] = rd(A + 'tgrelay/tgrelay.cpp')
f['SRC/BUILD.TXT'] = b'The files as in github.com/rmiles7721/PB-X, where the build files are.\r\n'; pack('SSTGPB', f)
f = base('DIALUP'); f.update(exe('DIALUP.DLL')); f['DIALUP.SET'] = rd(A + 'dialup/DIALUP.SET'); f['DIALUP/DIALUP.INI'] = rd(A + 'dialup/DIALUP.INI'); f['SRC/dialup.cpp'] = rd(A + 'dialup/dialup.cpp'); f['SRC/pbx_addon.h'] = src['SRC/pbx_addon.h']
f['SRC/BUILD.TXT'] = b'The files as in github.com/rmiles7721/PB-X, where the build files are.\r\n'; pack('SSDIAL', f)
def addon(n, z, files=(), more=()):
    d = A + n.lower() + '/'; f = base(n); f.update(exe(n + '.DLL'))
    if os.path.exists(d + n + '.SET'): f[n + '.SET'] = rd(d + n + '.SET')
    for x in files: f[n + '/' + x] = rd(d + x)
    for x in [d + y for y in os.listdir(d) if y.endswith(('.cpp', '.hpp'))] + [R + '/src/addon/pbx_addon.h', A + 'common/addontext.hpp'] + [R + '/src/' + y for y in more]: f['SRC/' + os.path.basename(x)] = rd(x)
    f['SRC/BUILD.TXT'] = b'The files as in github.com/rmiles7721/PB-X, where the build files are.\r\n'; pack(z, f)
W3 = ('ENGLISH.LNG', 'DEUTSCH.LNG', 'SPANISH.LNG')
addon('VOTE', 'SSVOTE', ('VOTE.INI',) + W3); addon('TIMEBANK', 'SSTBNK', ('TIMEBANK.INI',) + W3); addon('WEBSITES', 'SSSITE', ('WEBSITES.INI',) + W3); addon('HAVIEW', 'SSHAVW', ('HAVIEW.INI',) + W3, ('addons/tgrelay/http.cpp', 'addons/tgrelay/http.hpp', 'addons/tgrelay/minijson.hpp', 'addons/websites/webpage.hpp', 'addons/websites/webpage.cpp', 'addons/websites/webtables.hpp', 'ext/stb/stb_image.h')); addon('QWKMENU', 'SSQWKM', (), ('qwk/qwkpack.hpp',))
addon('BBSLINK', 'SSBLNK', (), ('bbs/pbx_net.cpp', 'bbs/pbx_net.hpp', 'compat/pbx_dial.hpp')); addon('DOORPARTY', 'SSDPTY')
def has(*n): return ext and all(os.path.exists(ext + '/' + x) for x in n)
if has('DOORLIST.PEX'):
    f = base('DOORLIST'); f['DOORLIST.PEX'] = rd(ext + '/DOORLIST.PEX'); f['SRC/DOORLIST.C'] = rd(R + '/tools/pexsdk/shadowscope/DOORLIST.C'); pack('SSDLST', f)
if has('FSCAN.PEX'):
    f = base('FSCAN'); f['FSCAN.PEX'] = rd(ext + '/FSCAN.PEX'); f['SRC/FSCAN.C'] = rd(R + '/tools/pexsdk/shadowscope/FSCAN.C'); pack('SSFSCN', f)
if has('NEWS.PEX', 'NEWSBG.ANS'):
    f = base('NEWS'); f['NEWS.PEX'] = rd(ext + '/NEWS.PEX'); f['NEWSBG.ANS'] = rd(ext + '/NEWSBG.ANS'); f['SRC/NEWS.C'] = rd(R + '/tools/pexsdk/shadowscope/NEWS.C')
    f['NEWS.TXT'] = b'|15Welcome\r\n|07This is the news board. Replace this text with your own.\r\n'; f['EXAMPLE/NEWS.INI'] = rd(P + 'NEWS/EXAMPLE/NEWS.INI'); pack('SSNWPB', f)
if has('zork1.z3', 'zork1.lic'):
    f = base('PBXZ'); f.update(exe('pbxz.exe')); f['ZGAMES/PBXZ.INI'] = rd(R + '/src/pbxz/ZGAMES/PBXZ.INI'); f['ZGAMES/ZORK1.Z3'] = rd(ext + '/zork1.z3'); f['ZGAMES/ZORK1.LIC'] = rd(ext + '/zork1.lic')
    f['COPYING'] = rd(R + '/src/ext/frotz/COPYING'); pack('SSZMPB', f)
# the new files announcer (Python) and pclink (one 32-bit program for both computers)
f = {x.upper(): rd(P + 'NEWFANN/' + x) for x in ('FILE_ID.DIZ', 'PBXADDON.INI', 'NEWFANN.INI', 'NEWFANN.DOC')}; f['NEWFANN.PY'] = rd(R + '/tools/scripts/newfann.py').replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
f.update({'newfann/' + x: rd(P + 'NEWFANN/newfann/' + x) for x in os.listdir(P + 'NEWFANN/newfann')}); pack('SSNFAN', f)
f = base('PCLINK'); f['PCLINK.EXE'] = exe('pclink.exe')['WIN32/PCLINK.EXE']; f['PCLINK.TXT'] = rd(R + '/docs/PCLINK.md').replace(b'\r\n', b'\n').replace(b'\n', b'\r\n'); f['LICENSE.TXT'] = rd(R + '/LICENSE').replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
f.update({'SRC/' + x.split('/')[-1]: rd(R + '/src/' + x) for x in ('pclink/pclink.cpp', 'addons/tgrelay/minijson.hpp')}); f['SRC/BUILD.TXT'] = b'The files as in github.com/rmiles7721/PB-X, where the build files are.\r\n'; pack('SSPCLK', f)
