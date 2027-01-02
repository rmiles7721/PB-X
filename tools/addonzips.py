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
 'SSRPPB10': ((['RNDPRMPT.INI = DATA', 'PROMPT1.ANS = TXTFILES', 'PROMPT2.ANS = TXTFILES'], ['How to use it in a menu: RNDPRMPT.DOC in the zip']), 'RNDPRMPT - random menu prompts'),
 'SSDLST11': ((['DOORLIST.DAT = DATA', 'DOORLIST.INI = TXTFILES', 'DLGAMES.ANS = TXTFILES', 'DLCATS.ANS = TXTFILES'], ['Put your doors in DATA\\DOORLIST.DAT', 'Menu item: function 60, data DOORLIST']), 'DOORLIST - lightbar door list (PEX)'),
 'SSILC10': ((['ILC/* = JS/MODS/ILC'], ['Set "address" and "area" in JS\\mods\\ilc\\ilc.ini', 'Menu items: function 81, data ilc/ilc.js send  and  ilc/ilc.js']), 'ILC - InterBBS last callers (JavaScript)'),
}
# these come with their own PBXADDON.INI and are copied as they are
M = {'SS8BAL10': 'MAGIC8 - Magic 8 Ball', 'SSDCNT10': 'DOORSTAT - door play counter', 'SSFONT10': 'FONTVIEW - TheDraw font gallery',
 'SSNDLS10': 'NODELIST - node list browser', 'SSSATT10': 'SATTRACK - satellite tracker (Python)', 'SSTBBG10': 'BBSGUIDE - Telnet BBS Guide browser',
 'SSTZON10': 'TIMEZONE - world times', 'SSAFK11': 'RCSAFK - idle timer with away screens', 'SSLOGM10': 'LOGINMSG - tells who logged on, not for invisible callers',
 'SSJSDB10': 'SSJSONDB - score database for Synchronet JavaScript doors (Python)', 'SSFSCN11': 'FSCAN - new file scan settings (PEX)', 'SSNFAN22': 'NEWFANN - new files announcer (Python)', 'SSGATE11': 'GATEKEEP - bot check with random letters (PEX)',
 'SSVOTE10': 'VOTE - Voting booth', 'SSSITE10': 'WEBSITES - Saved web sites, as pages of text', 'SSHAVW10': 'HAVIEW - Home Assistant: printers, climate, media, a camera', 'SSTBNK10': 'TIMEBANK - Time bank: save minutes for another day', 'SSQWKM10': 'QWKMENU - QWK mail packets for callers (menu function 98)', 'SSBLNK11': 'BBSLINK - BBSLink door network (menu function 86)', 'SSDPTY10': 'DOORPARTY - DoorParty door network (menu function 87)', 'SSDIAL10': 'DIALUP - callers with a modem or a serial cable', 'SSWEPB12': 'WEATHER - weather bar and forecast', 'SSTGPB12': 'TGRELAY - Telegram relay and logon posts', 'SSNWPB14': 'NEWS - news board (PEX)', 'SSZMPB10': 'PBXZ - Z-machine games, with Zork I',
 'SSBTPB11': 'ANTIBOT - bot check before login (PEX)', 'SSLIPB12': 'ONELINER - one-liner wall (PEX)', 'SSNEWU12': 'NEWUSERS - new users list',
 'SSTDIH12': 'TDIH - this day in history', 'SSTOPF10': 'TOPFILES - top downloads', 'SSTOPC12': 'TOPCALL - top users screen', 'SSNDPB12': "NODES - who's online (PEX)",
 'SSLCPB15': 'LASTCALL - last callers (PEX)', 'SSSYST10': 'SYSTOOLS - sysop tools (Python)', 'SSELKB10': 'ELSIEKB - AI chat door (Python)'}
crlf = lambda d: d.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
out = R + '/addons'; os.makedirs(out, exist_ok=True)
for n, ((files, notes), text) in D.items():
    z = zipfile.ZipFile('%s/%s.ZIP' % (src, n)); f = {i: z.read(i) for i in z.namelist() if not i.endswith('/')}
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
