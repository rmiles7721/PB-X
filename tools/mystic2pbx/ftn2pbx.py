#!/usr/bin/env python3
"""ftn2pbx.py - bring Mystic BBS 1.12 A49 FidoNet settings over to PB-X.

    python3 ftn2pbx.py <mystic dir> <pb-x dir> [--areas] [--dos C:\\PB\\] [--mystic-dos C:\\MYSTIC\\]

Reads (never writes) Mystic's mystic.dat, data/echonode.dat, data/mbases.dat
and msgs/*.lnk, and writes into the PB-X system's DATA folder:

  FTN.INI    [FTN] paths, [Domains], one [Link <address>] per echomail node
             (passwords copied - the file is private, keep it out of Git)
  AREAS.BBS  #<area> TAG <links>  for every networked Mystic base
  AKA.PRO    Mystic's addresses, primary first (ProBoard's AKA list)
  --areas    also adds a PB-X JAM message area (MESSAGES.PB) for each
             networked base that has none yet: empty bases in <pb-x>\\MSGBASE\\
             (the messages themselves are not copied)

Every file it replaces is kept as <name>.pre-ftnimport first.  Nothing is
printed that holds a password.
"""
import os, sys, struct, shutil, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pasrec as P

def addr_s(a, dom=None, point0=False):
    s = f"{a['Zone']}:{a['Net']}/{a['Node']}"
    if a['Point'] or point0: s += f".{a['Point']}"
    if dom: s += '@' + dom.lower()
    return s

def find(base, *names):
    for n in names:
        p = os.path.join(base, n)
        if os.path.exists(p): return p
        d = os.path.dirname(p) or '.'
        if os.path.isdir(d):
            for f in os.listdir(d):
                if f.lower() == os.path.basename(n).lower(): return os.path.join(d, f)
    return None

def backup(path):
    if os.path.exists(path):
        b = path + '.pre-ftnimport'
        if not os.path.exists(b): shutil.copy2(path, b)

# ---- PB-X MESSAGES.PB (pb_lib.hpp _MsgArea, 500 bytes) ----
MSGAREA = [('areaNum','<H'),('hudsonBase','<H'),('name','81s'),('msgType','B'),('msgKind','B'),
 ('msgBaseType','B'),('path','81s'),('flags','B'),('readLevel','<H'),('readFlags','4s'),('readFlagsNot','4s'),
 ('writeLevel','<H'),('writeFlags','4s'),('writeFlagsNot','4s'),('sysopLevel','<H'),('sysopFlags','4s'),
 ('sysopFlagsNot','4s'),('origin','62s'),('aka','<H'),('rcvKillDays','<H'),('msgKillDays','<H'),
 ('maxMsgs','<H'),('sysop','36s'),('replyBoard','<H'),('tag','61s'),('qwkname','13s'),('groups','4s'),
 ('allGroups','B'),('minAge','B'),('extra','112s')]
MA_FMT = '<' + ''.join(f.lstrip('<') for _, f in MSGAREA)
MA_SIZE = struct.calcsize(MA_FMT)
assert MA_SIZE == 500, MA_SIZE

def cstr(b): return b.split(b'\0')[0].decode('cp437', 'replace')
def bstr(s, n): return s.encode('cp437', 'replace')[:n-1].ljust(n, b'\0')

def acs_level(acs, default):
    """Mystic ACS 's20' -> 20 (only the plain security-level form)"""
    import re
    m = re.search(r'(?<![!a-z])s(\d+)', acs.lower())
    return int(m.group(1)) if m else default

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('mystic'); ap.add_argument('pbx')
    ap.add_argument('--areas', action='store_true', help='add PB-X JAM areas for networked bases')
    ap.add_argument('--dos', default='C:\\PB\\', help="PB-X system path as Windows sees it")
    ap.add_argument('--mystic-dos', default='C:\\MYSTIC\\', help="Mystic's path as Windows sees it")
    ap.add_argument('--network', default='', help='only this domain (e.g. sstest): its address, links and echoes')
    ap.add_argument('--address', default='', help="PB-X's own address on --network (e.g. 7777:1/2) instead of Mystic's")
    ap.add_argument('--host', default='', help='binkp host[:port] of the --network hub as PB-X reaches it')
    ap.add_argument('--redact', action='store_true', help='write "secret" instead of passwords (test data)')
    o = ap.parse_args()
    dos = o.dos if o.dos.endswith('\\') else o.dos + '\\'

    cfgb = open(find(o.mystic, 'mystic.dat', 'data/mystic.dat'), 'rb').read()
    cfg = P.read(P.CONFIG_HEAD, cfgb)
    nodes_b = open(find(o.mystic, 'data/echonode.dat'), 'rb').read()
    mb_b = open(find(o.mystic, 'data/mbases.dat'), 'rb').read()
    msgs_dir = find(o.mystic, 'msgs') or os.path.join(o.mystic, 'msgs')

    # ---- addresses: primary first ----
    addrs = []          # (mystic index 1.., addr dict, domain, desc)
    for i, a in enumerate(cfg['NetAddress']):
        if a['Zone']:
            addrs.append((i + 1, a, cfg['NetDomain'][i].lower(), cfg['NetDesc'][i], cfg['NetPrimary'][i]))
    net = o.network.lower()
    if net: addrs = [t for t in addrs if t[2] == net]
    addrs.sort(key=lambda t: (not t[4], t[0]))
    if o.address:
        if not net or len(addrs) != 1: sys.exit('--address needs --network with one address')
        import re
        m = re.match(r'^(\d+):(\d+)/(\d+)(?:\.(\d+))?$', o.address)
        if not m: sys.exit('--address: zone:net/node[.point]')
        i, _, d, desc, pr = addrs[0]
        addrs[0] = (i, {'Zone': int(m[1]), 'Net': int(m[2]), 'Node': int(m[3]), 'Point': int(m[4] or 0)}, d, desc, pr)
    aka_index = {t[0]: n for n, t in enumerate(addrs)}
    domains = {}
    for _, a, d, _, _ in addrs:
        if d: domains.setdefault(d, set()).add(a['Zone'])

    # ---- echomail nodes ----
    sz = P.size(P.ECHONODE)
    nodes = [P.read(P.ECHONODE, nodes_b[i*sz:]) for i in range(len(nodes_b) // sz)]
    if net: nodes = [n for n in nodes if n['Domain'].lower() == net]
    # with --address, Mystic's echomail node for that address is PB-X itself, not a link
    if o.address:
        me = addrs[0][1]
        nodes = [n for n in nodes if (n['Address']['Zone'], n['Address']['Net'], n['Address']['Node'], n['Address']['Point'])
                 != (me['Zone'], me['Net'], me['Node'], me['Point'])]
    for n in nodes:
        if n['Domain']: domains.setdefault(n['Domain'].lower(), set()).add(n['Address']['Zone'])
    by_index = {n['Index']: n for n in nodes}

    # ---- message bases ----
    sz = P.size(P.MBASE)
    bases = [P.read(P.MBASE, mb_b[i*sz:]) for i in range(len(mb_b) // sz)]
    if net:
        keep = {i for i, _, d, _, _ in addrs}
        bases = [b for b in bases if b['NetAddr'] in keep]

    data = os.path.join(o.pbx, 'DATA')
    if not os.path.isdir(data): data = o.pbx
    def out(name):
        return find(data, name) or os.path.join(data, name)

    # ---- PB-X areas (optional) ----
    areas_path = out('MESSAGES.PB')
    recs = []
    if os.path.exists(areas_path):
        b = open(areas_path, 'rb').read()
        recs = [dict(zip([f for f, _ in MSGAREA], struct.unpack_from(MA_FMT, b, i*MA_SIZE))) for i in range(len(b)//MA_SIZE)]
    by_tag = {cstr(r['tag']).upper(): i + 1 for i, r in enumerate(recs) if cstr(r['name'])}
    added = []
    tag_area = {}
    for bs in bases:
        if bs['NetType'] not in (1, 3): continue
        tag = (bs['EchoTag'] or ('NETMAIL' if bs['NetType'] == 3 else '')).upper()
        if not tag: continue
        if tag in by_tag: tag_area[tag] = by_tag[tag]; continue
        if not o.areas: continue
        # first free record (empty name) or a new one
        idx = next((i for i, r in enumerate(recs) if not cstr(r['name'])), len(recs))
        r = {f: (b'' if 's' in t else 0) for f, t in MSGAREA}
        r['areaNum'] = idx + 1
        r['name'] = bstr(bs['Name'], 81)
        r['msgType'] = 1 if bs['NetType'] == 3 else 2            # netmail private, echo public
        r['msgKind'] = 1 if bs['NetType'] == 3 else 2            # MSG_NET / MSG_ECHO
        r['msgBaseType'] = 3                                     # JAM
        r['path'] = bstr(dos + 'MSGBASE\\' + (bs['FileName'] or tag).upper()[:8], 81)
        r['readLevel'] = acs_level(bs['ReadACS'], 10)
        r['writeLevel'] = acs_level(bs['PostACS'], 20)
        r['sysopLevel'] = acs_level(bs['SysopACS'], 255)
        r['origin'] = bstr(bs['Origin'] or cfg['Origin'], 62)
        r['aka'] = aka_index.get(bs['NetAddr'], 0)
        r['msgKillDays'] = min(bs['MaxAge'], 65535)
        r['maxMsgs'] = min(max(bs['MaxMsgs'], 0), 65535)
        r['tag'] = bstr(tag, 61)
        r['qwkname'] = bstr(bs['QWKName'], 13)
        r['allGroups'] = 1
        for k in ('readFlags','readFlagsNot','writeFlags','writeFlagsNot','sysopFlags','sysopFlagsNot','groups'): r[k] = b'\0'*4
        r['sysop'] = b'\0'*36; r['extra'] = b'\0'*112
        if idx == len(recs): recs.append(r)
        else: recs[idx] = r
        tag_area[tag] = idx + 1
        added.append((idx + 1, tag))
    if added:
        backup(areas_path)
        with open(areas_path, 'wb') as f:
            for r in recs: f.write(struct.pack(MA_FMT, *[r[k] for k, _ in MSGAREA]))
        os.makedirs(os.path.join(o.pbx, 'MSGBASE'), exist_ok=True)

    # ---- AKA.PRO ----
    p = out('AKA.PRO'); backup(p)
    with open(p, 'wb') as f:
        for _, a, _, _, _ in addrs:
            f.write(struct.pack('<4h', a['Zone'], a['Net'], a['Node'], a['Point']))

    # ---- FTN.INI ----
    def pw(v): return ('secret' if v else '') if o.redact else v
    L = []
    L.append('; FTN.INI - PB-X FidoNet settings (pbxtoss, pbxbink).  See docs/FTN.md.')
    L.append('; HOLDS PASSWORDS: keep this file private and out of Git.')
    L.append('; Made by ftn2pbx.py from Mystic (%s).' % o.mystic_dos)
    L.append('')
    L.append('[FTN]')
    L.append('SysopName   = ' + cfg['SysopName'])
    L.append('BBSName     = ' + cfg['BBSName'])
    L.append('Inbound     = FTN\\IN')
    L.append('Unsecure    = FTN\\IN\\UNSECURE')
    L.append('Outbound    = FTN\\OUT          ; BSO: <Outbound>\\<domain>\\ (FTS-5005)')
    L.append('FileBoxes   = FTN\\FILEBOX')
    L.append('Temp        = FTN\\TEMP')
    L.append('Log         = FTN\\PBXFTN.LOG')
    L.append('NetmailArea = %d' % tag_area.get('NETMAIL', 0))
    L.append('BadArea     =')
    L.append('DupeArea    =')
    L.append('DupeDays    = 30')
    L.append('Packer      = ZIP')
    L.append('')
    L.append('[Domains]')
    for d in sorted(domains): L.append('Domain = %-8s %s' % (d, ' '.join(str(z) for z in sorted(domains[d]))))
    L.append('')
    for n in nodes:
        if not n['Address']['Zone']: continue
        a = n['Address']; dom = n['Domain'].lower()
        L.append('[Link %s]' % addr_s(a, dom))
        L.append('Address         = ' + addr_s(a) + '          ; the link\'s node number')
        L.append('Domain          = ' + dom)
        L.append('Name            = ' + n['Description'])
        L.append('Active          = ' + ('Yes' if n['Active'] else 'No'))
        # Mystic's MailType: records.112 says 0=BINKP 1=FTP 2=Dir, but every binkp hub on the
        # live system has 1, so the session type goes by what is filled in instead
        ses = 'Binkp'
        if not n['BinkHost'] and n['FtpOutHost']: ses = 'FTP'
        elif not n['BinkHost'] and not n['FtpOutHost'] and (n['DirInDir'] or n['DirOutDir']): ses = 'Directory'
        L.append('Session         = ' + ses)
        L.append('Host            = ' + (o.host or n['BinkHost']))
        # with --address PB-X is a new node: Mystic's passwords belong to Mystic's node
        if o.address: L.append('SessionPassword =                ; set to what the hub has for PB-X')
        else: L.append('SessionPassword = ' + pw(n['BinkPass']))
        for k, f in (('PacketPassword  = ', 'PKTPass'), ('AreaFixPassword = ', 'AreaFixPass'), ('TicPassword     = ', 'TICPass')):
            L.append(k + ('' if o.address else pw(n[f])))
        L.append('CramMD5         = ' + {0: 'No', 1: 'Yes', 2: 'Required'}.get(n['BinkMD5'], 'Yes'))
        L.append('Packer          = ' + (n['ArcType'] or 'None'))
        L.append('FileBox         = ' + {0: 'No', 1: 'Hold', 2: 'Crash'}.get(n['UseFileBox'], 'No'))
        if n['UseFileBox'] and n['OutFileBox']:
            fb = n['OutFileBox'].rstrip('\\')
            name = fb.split('\\')[-1]
            L.append('FileBoxDir      = FTN\\FILEBOX\\' + name + '   ; Mystic: ' + n['OutFileBox'])
        for r in n['RouteInfo'].split():
            L.append('Route           = ' + r)
        L.append('Uplink          = ' + ('Yes' if n['Flags'] & 1 else 'No'))
        if n['MaxPKTSize']: L.append('MaxPktKB        = %d' % n['MaxPKTSize'])
        if n['MaxARCSize']: L.append('MaxArcKB        = %d' % n['MaxARCSize'])
        L.append('IP              = ' + {1: '6'}.get(n['BinkIPType'], 'Any'))
        # Mystic's binkp options
        L.append('HideAkas        = ' + ('Yes' if n['BinkHideAKA'] else 'No'))
        if n['BinkTimeout']: L.append('Timeout         = %d              ; seconds' % n['BinkTimeout'])
        if n['BinkBlock']: L.append('BlockSize       = %d' % min(max(n['BinkBlock'], 128), 32767))
        L.append('Escape          = ' + {1: 'Legacy', 2: 'Modern'}.get(n['BinkPEscape'], 'Auto'))
        if n['BinkULLimit']: L.append('UploadLimitKB   = %d' % n['BinkULLimit'])
        if n['BinkDLLimit']: L.append('DownloadLimitKB = %d' % n['BinkDLLimit'])
        if n['FileBoxHold'] > 0: L.append('CrashLimitKB    = %d' % n['FileBoxHold'])
        # FTP / Directory sessions
        if n['FtpOutHost']:
            L.append('FtpHost         = ' + n['FtpOutHost'])
            L.append('FtpUser         = ' + ('' if o.address else n['FtpOutLogin']))
            L.append('FtpPassword     = ' + ('' if o.address else pw(n['FtpOutPass'])))
            L.append('FtpInDir        = ' + n['FtpInDir'])
            L.append('FtpOutDir       = ' + n['FtpOutDir'])
            L.append('FtpPassive      = ' + ('Yes' if n['FtpPassive'] else 'No'))
        if n['DirInDir'] or n['DirOutDir']:
            L.append('DirIn           = ' + n['DirInDir'] + ('   ; Mystic\'s path - check it' if n['DirInDir'] else ''))
            L.append('DirOut          = ' + n['DirOutDir'] + ('   ; Mystic\'s path - check it' if n['DirOutDir'] else ''))
        L.append('')
    p = out('FTN.INI'); backup(p)
    open(p, 'w', newline='\r\n').write('\n'.join(L) + '\n')

    # ---- AREAS.BBS ----
    A = ['%s ! %s' % (cfg['BBSName'], cfg['SysopName']),
         '; PB-X echomail areas: #<message area> TAG <links>   (#0 = no area yet)']
    nlinks = 0
    for bs in bases:
        if bs['NetType'] not in (1, 3): continue
        tag = (bs['EchoTag'] or ('NETMAIL' if bs['NetType'] == 3 else '')).upper()
        if not tag or bs['NetType'] == 3: continue           # netmail isn't an echo
        lnk = find(msgs_dir, bs['FileName'] + '.lnk')
        links = []
        if lnk:
            b = open(lnk, 'rb').read()
            for i in range(len(b) // 4):
                n = by_index.get(struct.unpack_from('<i', b, i*4)[0])
                if n and n['Address']['Zone']: links.append(addr_s(n['Address']))
        nlinks += len(links)
        A.append('#%-4d %-30s %s' % (tag_area.get(tag, 0), tag, ' '.join(links)))
    p = out('AREAS.BBS'); backup(p)
    open(p, 'w', newline='\r\n').write('\n'.join(A) + '\n')

    print('addresses: %d   links: %d   echoes: %d (%d subscriptions)   PB-X areas added: %d'
          % (len(addrs), sum(1 for n in nodes if n['Address']['Zone']), len(A) - 2, nlinks, len(added)))
    print('written to', data)

if __name__ == '__main__':
    main()
