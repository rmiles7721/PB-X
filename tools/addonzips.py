#!/usr/bin/env python3
"""The repository's addons folder: tools/addonzips.py <folder with zips> [folder WIN32|WIN64 DLLs: <d>/32, <d>/64] [folder with new SRC files]
Adds PBXADDON.INI (where pbxcfg puts the files) to the packages that are made elsewhere, puts newer DLLs and
sources in, and writes addons/INDEX.TXT.  The packages of tools/mkpkg.py have their PBXADDON.INI already."""
import os, sys, zipfile
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); src = sys.argv[1]; dll = sys.argv[2] if len(sys.argv) > 2 else None; new = sys.argv[3] if len(sys.argv) > 3 else None
def dl(n, data='', art='', extra=''):
    f = [x + ' = DATA' for x in data.split()] + [x + ' = TXTFILES' for x in art.split()] + ['SSADDON.JS = JS/MODS']
    return f + [x for x in extra.split('|') if x], ['Menu item: function 60, data %s' % n]
D = {  # zip: (files, notes), one line about it
 'SS8BAL10': (dl('MAGIC8', 'MAGIC8.INI', '8BALL.ANS'), 'MAGIC8 - Magic 8 Ball'),
 'SSDCNT10': (dl('DOORSTAT', 'DOORSTAT.INI'), 'DOORSTAT - door play counter'),
 'SSFONT10': (dl('FONTVIEW', 'FONTVIEW.INI', 'TDFGAL.ANS TDFGALH.ANS'), 'FONTVIEW - TheDraw font gallery'),
 'SSNDLS10': (dl('NODELIST', 'NODELIST.INI'), 'NODELIST - node list browser'),
 'SSNEWU10': ((['NEWUSERS.INI = PBX.INI'], ['Menu item: function 60, data NEWUSERS']), 'NEWUSERS - new users list'),
 'SSRPPB10': ((['RNDPRMPT.INI = DATA', 'PROMPT1.ANS = TXTFILES', 'PROMPT2.ANS = TXTFILES'], ['How to use it in a menu: RNDPRMPT.DOC in the zip']), 'RNDPRMPT - random menu prompts'),
 'SSSATT10': (dl('SATTRACK', 'SATTRACK.INI', 'ORBITSCR.ANS'), 'SATTRACK - satellite tracker (Python)'),
 'SSTBBG10': (dl('BBSGUIDE', 'BBSGUIDE.INI', '', ''), 'BBSGUIDE - Telnet BBS Guide browser'),
 'SSTDIH10': ((['TDIH.INI = PBX.INI', 'TODAY/* = DATA/TDIH'], ['Menu item: function 60, data TDIH']), 'TDIH - this day in history'),
 'SSTOPC11': (dl('TOPCALL', '', 'RCSTOPUS.ANS RCSTOP~1.ANS', 'TOPCALL.INI = PBX.INI'), 'TOPCALL - top users screen'),
 'SSTZON10': (dl('TIMEZONE', 'TIMEZONE.DAT TIMEZONE.TDF'), 'TIMEZONE - world times'),
 'SSBOT11': ((['ANTIBOT.INI = DATA', 'BOTHDR.ANS = TXTFILES', 'BOTHDR.ASC = TXTFILES', 'PE_BOT.ANS = TXTFILES'], ['In DATA\\PBX.INI under [Login]:  BotCheck = ANTIBOT']), 'ANTIBOT - bot check before login (PEX)'),
 'SSDLST10': ((['DOORLIST.DAT = DATA', 'DOORLIST.INI = TXTFILES', 'DLGAMES.ANS = TXTFILES', 'DLCATS.ANS = TXTFILES'], ['Put your doors in DATA\\DOORLIST.DAT', 'Menu item: function 60, data DOORLIST']), 'DOORLIST - lightbar door list (PEX)'),
 'SSFSCN10': (([], ['Menu items: function 60, data FSCAN DATE, FSCAN AREAS, FSCAN SCAN']), 'FSCAN - new file scan settings (PEX)'),
 'SSLINE11': ((['ONELINER.ANS = TXTFILES', 'ONELINER.INI = TXTFILES'], ['Menu item: function 60, data ONELINER']), 'ONELINER - one-liner wall (PEX)'),
 'SSILC10': ((['ILC/* = JS/MODS/ILC'], ['Set "address" and "area" in JS\\mods\\ilc\\ilc.ini', 'Menu items: function 81, data ilc/ilc.js send  and  ilc/ilc.js']), 'ILC - InterBBS last callers (JavaScript)'),
}
M = {'SSWEPB10': 'WEATHER - weather bar and forecast', 'SSTGPB10': 'TGRELAY - Telegram relay and logon posts', 'SSNWPB12': 'NEWS - news board (PEX)', 'SSZMPB10': 'PBXZ - Z-machine games, with Zork I'}
SAT = 'SATTRACK needs Python with:  py -m pip install ephem pillow'
crlf = lambda d: d.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
out = R + '/addons'; os.makedirs(out, exist_ok=True)
for n, ((files, notes), text) in D.items():
    z = zipfile.ZipFile('%s/%s.ZIP' % (src, n)); f = {i: z.read(i) for i in z.namelist() if not i.endswith('/')}
    if n == 'SSSATT10': notes = notes + [SAT]
    if n == 'SSTBBG10': notes = notes + ['The list itself, DATA\\TBG.BBI (Mystic format), is not in the zip.']
    if n == 'SSNDLS10': notes = notes + ['Put your node lists into the NODELIST folder.']
    for rule in files:
        k = rule.split(' = ')[0]; assert [x for x in f if x == k or (k.endswith('/*') and x.startswith(k[:-1]))], (n, k)
    f['PBXADDON.INI'] = ('; Where pbxcfg puts these files (Add-ons, "Get add-ons from GitHub")\r\n' + ('[Files]\r\n' + '\r\n'.join(files) + '\r\n\r\n' if files else '') + '[Install]\r\n' + ''.join('Note = ' + x + '\r\n' for x in notes)).encode('ascii')
    for k in list(f):
        b = k.split('/')
        if dll and b[0] in ('WIN32', 'WIN64') and os.path.exists('%s/%s/%s' % (dll, b[0][3:], b[1])): f[k] = open('%s/%s/%s' % (dll, b[0][3:], b[1]), 'rb').read()
        if new and b[0] == 'SRC' and os.path.exists(new + '/' + b[1]): f[k] = crlf(open(new + '/' + b[1], 'rb').read())
        if k in ('TOPCALL.DOC', 'NEWUSERS.DOC'):
            L = f[k].split(b'\r\n'); f[k] = b'\r\n'.join(b'    UserPath =                    where USERS.BBS is, if not in DATA' if x.startswith(b'    UserPath') else x for x in L)
    o = zipfile.ZipFile('%s/%s.ZIP' % (out, n), 'w', zipfile.ZIP_DEFLATED, compresslevel=9)
    for k in sorted(f, key=lambda k: (k != 'FILE_ID.DIZ', '/' in k, k)): o.writestr(k, f[k])
    o.close()
for n in M:
    if os.path.exists('%s/%s.ZIP' % (src, n)): open('%s/%s.ZIP' % (out, n), 'wb').write(open('%s/%s.ZIP' % (src, n), 'rb').read())
T = dict({n: t for n, (_, t) in D.items()}, **M)
open(out + '/INDEX.TXT', 'w', newline='').write(''.join('%-13s %s\r\n' % (n + '.ZIP', T[n]) for n in sorted(T, key=lambda n: T[n])))
print(len(T), 'packages')
