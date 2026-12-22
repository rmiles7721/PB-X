#!/usr/bin/env python3
"""pbxbats - make PB-X copies of a Mystic BBS's door batch files

  pbxbats.py --doors-dat doors.dat --doors <copy of C:\\BBS\\doors with the .bat files>
             --out <folder for BATS> --pb C:\\PB [--dosbox D:\\DOSBox-X\\dosbox-x.exe]

The doors themselves are not touched.  Every batch file a door command uses
is copied into <PB>\\BATS and its paths are changed for PB-X:

  * The PB-X "virtual C:" is <PB>\\DOSC.  Inside it, BBS -> the BBS's
    C:\\BBS folder (a link to Q:\\), MYSTIC\\DOORS -> the doors (a link),
    MYSTIC\\TEMP<n> -> C:\\MYSTIC\\TEMP<n>, the drop files (pbxd -UC:\\MYSTIC\\TEMP#),
    APPS = BNU.COM etc.  So C:\\BBS\\..., C:\\MYSTIC\\TEMPn\\... and
    C:\\APPS\\... in a door's own files keep working without changing them.
  * Native lines: c:\\... -> <PB>\\DOSC\\..., "c:" / "cd\\dosbox" /
    "cd\\mystic" dropped, "cd\\x" -> "cd /d <PB>\\DOSC\\x".
  * DOSBox -> DOSBox-X with <PB>\\BATS\\DOORBOX.CONF (socket as COM1, as
    the BBS's DOSBox).  "mount c c:\\mystic" -> <PB>\\DOSC\\MYSTIC, any
    other "mount x c:\\y" -> <PB>\\DOSC\\y; no mount -> C: = <PB>\\DOSC.
  * NetFoss doors (c:\\apps\\nf.bat /N.. /H.. door.bat): the door's own DOS
    batch file is copied (8.3 name) to <PB>\\BATS\\DOS and run by
    <PB>\\BATS\\PBXNF.BAT in DOSBox-X with BNU as the FOSSIL (no NTVDM on
    64-bit Windows).

Writes DOORMAP.TXT: Mystic command -> PB-X command (used to fix the menus),
and PBXBATS-REPORT.txt.
"""
import argparse, os, re, sys, collections

def win(p): return p.replace('/', '\\')

class Conv:
    def __init__(self, a):
        self.a = a
        self.pb = a.pb.rstrip('\\')
        self.dosc = self.pb + '\\DOSC'
        self.bbs = a.bbs_root.rstrip('\\')     # where the BBS PC's C:\\BBS is: Q: or a local copy
        self.bats = self.pb + '\\BATS'
        self.dosbox = a.dosbox
        self.out = a.out
        os.makedirs(os.path.join(self.out, 'DOS'), exist_ok=True)
        self.done = {}            # source bat (lower) -> PB-X name
        self.dosnames = {}        # source bat (lower) -> 8.3 name in BATS\DOS
        self.used = set()
        self.report = collections.defaultdict(list)
        self.map = []

    # ---- files -----------------------------------------------------------
    def find(self, dospath):
        """c:\\bbs\\doors\\x\\y.bat -> path in the local copy (case-insensitive)"""
        p = dospath.replace('/', '\\')
        low = p.lower()
        for pre, root in (('c:\\bbs\\doors\\', self.a.doors), ('c:\\mystic\\doors\\', self.a.doors),
                          ('\\bbs\\doors\\', self.a.doors), ('c:\\mystic\\', self.a.mystic)):
            if low.startswith(pre) and root:
                rel = p[len(pre):].split('\\')
                cur = root
                for part in rel:
                    try: names = os.listdir(cur)
                    except OSError: return None
                    m = [n for n in names if n.lower() == part.lower()]
                    if not m: return None
                    cur = os.path.join(cur, m[0])
                return cur
        return None

    def read(self, path):
        return open(path, 'rb').read().decode('cp437').replace('\r\n', '\n').replace('\r', '\n')

    def write(self, name, text):
        with open(os.path.join(self.out, name), 'wb') as f:
            f.write(text.replace('\n', '\r\n').encode('cp437', 'replace'))

    def uniq(self, folder, stem):
        base = folder.upper() if stem.lower() == folder.lower() else (folder + '_' + stem).upper()
        base = re.sub(r'[^A-Z0-9_!-]', '_', base)
        n, name = 1, base
        while name.lower() in self.used:
            n += 1; name = f'{base}{n}'
        self.used.add(name.lower())
        return name + '.BAT'

    def dosname(self, folder, stem):
        base = re.sub(r'[^A-Z0-9]', '', (stem if len(stem) <= 8 else folder).upper())[:8] or 'DOOR'
        name, n = base, 1
        while name.lower() + '.bat' in {v.lower() for v in self.dosnames.values()}:
            n += 1; name = base[:8 - len(str(n))] + str(n)
        return name + '.BAT'

    # ---- line rewriting ----------------------------------------------------
    NATIVE_C = re.compile(r'(?i)(?<![\w\\:])c:\\(?!dosbox\\)')
    BARE = re.compile(r'(?i)(?<![\w:\\%])\\(mystic|bbs|apps)\\')

    def native(self, s):
        s = self.NATIVE_C.sub(lambda m: self.dosc + '\\', s)
        s = self.BARE.sub(lambda m: self.dosc + '\\' + m.group(1) + '\\', s)
        return s

    def dosbox_args(self, args):
        """the -c "..." part of a DOSBox line"""
        out, has_mount = [], False
        for q in re.findall(r'-c\s+"([^"]*)"', args):
            m = re.match(r'(?i)\s*mount\s+([a-z])\s+"?([^"]*?)"?\s*$', q)
            if m:
                drive, path = m.group(1), m.group(2).strip()
                pl = path.lower().rstrip('\\')
                if drive.lower() == 'c': has_mount = True
                if pl == 'c:\\mystic': path = self.dosc + '\\MYSTIC'
                elif pl in ('c:', 'c:\\', 'c:\\\\'): path = self.dosc
                elif pl.startswith('c:\\'): path = self.dosc + path[2:]
                q = f'mount {drive} {path}'
            out.append(q)
        if not has_mount:
            out.insert(0, f'mount c {self.dosc}')
        rest = re.sub(r'-c\s+"[^"]*"', '', args)
        rest = re.sub(r'\s+', ' ', rest).strip()
        return ' '.join(f'-c "{q}"' for q in out), rest

    def convert_native(self, text, src):
        lines = []
        for raw in text.split('\n'):
            s = raw.rstrip()
            t = s.strip()
            low = t.lower()
            if low in ('c:', 'c:\\', '@c:'):
                continue
            if re.match(r'(?i)^cd\s*\\?(dosbox|mystic)\\?$', t) or re.match(r'(?i)^cd\s*c:\\(dosbox|mystic)\\?$', t):
                continue
            m = re.match(r'(?i)^(\s*)cd\s*(c:)?\\(.*)$', s)
            if m and not low.startswith('cd..'):
                lines.append(f'{m.group(1)}cd /d {self.dosc}\\{m.group(3)}')
                continue
            s = re.sub(r'(?i)(eq\s+)dosbox\.exe', r'\1dosbox-x.exe', s)
            m = re.search(r'(?i)(c:\\dosbox\\)?(?<![\w-])dosbox\.exe', s)
            if m and not low.startswith(('rem', '@rem', '::')):
                head = s[:m.start()]
                tail = s[m.end():]
                cargs, rest = self.dosbox_args(tail)
                rest = self.native(rest)
                lines.append(f'{self.native(head)}"{self.dosbox}" -conf "{self.bats}\\DOORBOX.CONF" {cargs} {rest}'.rstrip())
                continue
            if low.startswith(('rem', '@rem', '::')):
                lines.append(s); continue
            lines.append(self.native(s))
        hdr = [f'@rem PB-X copy of {src} (made by tools/doors/pbxbats.py; the door\'s own files are not changed)',
               f'@rem C:\\ paths -> {self.dosc} (BBS = link to {self.bbs}\\, MYSTIC\\TEMPn = drop files)']
        body = '\n'.join(lines)
        if body.lower().lstrip().startswith('@echo off'):
            first, _, rest = body.partition('\n')
            return first + '\n' + '\n'.join(hdr) + '\n' + rest + '\n'
        return '\n'.join(hdr) + '\n' + body + '\n'

    # ---- door commands -------------------------------------------------------
    @staticmethod
    def codes(s):
        s = s.replace('%P', '*U').replace('%3', '*#').replace('%N', '*#').replace('%0', '*K').replace('%H', '*K').replace('%T', '*T')
        return s

    def native_args(self, s):
        s = re.sub(r'(?i)c:\\mystic\\temp%3\\?', '*U', s)
        return self.native(s)

    def bat(self, dospath):
        key = dospath.lower()
        if key in self.done: return self.done[key]
        src = self.find(dospath)
        if not src:
            self.report['bat not found'].append(dospath); self.done[key] = None; return None
        parts = dospath.replace('/', '\\').split('\\')
        folder, stem = parts[-2], os.path.splitext(parts[-1])[0]
        name = self.uniq(folder, stem)
        text = self.read(src)
        # native bats this one calls
        for m in re.finditer(r'(?i)\bcall\s+(c:\\[^\s]+\.bat)', text):
            self.bat(m.group(1))
        self.write(name, self.convert_native(text, dospath))
        self.done[key] = name
        return name

    def nf(self, inner, args):
        if '%' in inner:                                  # e.g. cata%3.bat: one per node
            d, _, pat = inner.rpartition('\\')
            rx = re.compile('^' + re.escape(pat).replace('%3', r'(\d+)').replace('%N', r'(\d+)') + '$', re.I)
            folder = self.find(d)
            got = None
            if folder:
                for n in os.listdir(folder):
                    if rx.match(n):
                        dn = n.upper()
                        text = self.read(os.path.join(folder, n))
                        with open(os.path.join(self.out, 'DOS', dn), 'wb') as f:
                            f.write((f'@rem PB-X: DOS copy of {d}\\{n}\n' + text).replace('\n', '\r\n').encode('cp437', 'replace'))
                        got = pat.upper().replace('%3', '*#').replace('%N', '*#')
            if not got: self.report['NetFoss door bat not found'].append(inner)
            return got
        key = inner.lower()
        src = self.find(inner)
        if not src:
            self.report['NetFoss door bat not found'].append(inner); return None
        if key not in self.dosnames:
            parts = inner.split('\\')
            dn = self.dosname(parts[-2], os.path.splitext(parts[-1])[0])
            self.dosnames[key] = dn
            text = self.read(src)
            hdr = f'@rem PB-X: DOS copy of {inner}, run in DOSBox-X by PBXNF.BAT (C: = {self.dosc})\n'
            with open(os.path.join(self.out, 'DOS', dn), 'wb') as f:
                f.write((hdr + text).replace('\n', '\r\n').encode('cp437', 'replace'))
        return self.dosnames[key]

    def command(self, code, cmd):
        w = cmd.split()
        if not w: return None
        first = w[0].lower()
        if code == 'GX':                                   # Mystic MPL: through PBXMPL.BAT
            return f'*J {self.bats}\\PBXMPL.BAT *# *K {self.native(w[0])} *$'
        if code == 'GY':                                   # Mystic Python: pbxmpy.py
            return f'python {self.pb}\\SCRIPTS\\pbxmpy.py *U {self.native(w[0])} ' + ' '.join(w[1:])
        if first.endswith('nf.bat'):
            # nf.bat /N%3 /H%0 door.bat args
            rest = [x for x in w[1:] if not re.match(r'(?i)/[nh]', x)]
            if not rest: return None
            dn = self.nf(rest[0], rest[1:])
            if not dn: return None
            args = ' '.join(self.codes(x) for x in rest[1:])
            return f'{self.bats}\\PBXNF.BAT *# *K {dn} {args}'.rstrip()
        if first.endswith('.bat'):
            name = self.bat(w[0])
            if not name: return None
            args = ' '.join(self.codes(self.native_args(x)) for x in w[1:])
            j = '*J ' if code == 'D3' else ''
            return f'{j}{self.bats}\\{name} {args}'.rstrip()
        if first.endswith(('.exe', '.com')) and first.startswith(('c:\\bbs', 'c:\\mystic')):
            exe = self.native(w[0])
            args = ' '.join(self.codes(self.native_args(x)) for x in w[1:])
            j = '*J ' if code == 'D3' else ''
            return f'{j}{exe} {args}'.rstrip()
        if first in ('python', 'python3', 'py'):
            args = ' '.join(self.codes(self.native_args(x)) for x in w[1:])
            j = '*J ' if code == 'D3' else ''
            return f'{j}python {args}'.rstrip()
        self.report['not converted'].append(f'{code} {cmd}')
        return None

    def run(self):
        seen = set()
        for line in open(self.a.doors_dat, encoding='cp437', errors='replace'):
            p = line.rstrip('\r\n').split('\t')
            if len(p) < 4 or p[0] != 'X' or p[1] not in ('DD', 'D3', 'DS', 'GX', 'GY'): continue
            code, cmd = p[1], p[3]
            if 'doorlog' in cmd.lower(): continue
            if (code, cmd) in seen: continue
            seen.add((code, cmd))
            new = self.command(code, cmd)
            if new:
                self.map.append((code, cmd, new))
        with open(os.path.join(self.out, 'DOORMAP.TXT'), 'w', encoding='cp437', errors='replace', newline='\r\n') as f:
            f.write('; Mystic door command (type<TAB>data) -> PB-X menu data (function 7)\n')
            for c, o, n in self.map:
                f.write(f'{c}\t{o}\t{n}\n')
        with open(os.path.join(self.out, 'PBXBATS-REPORT.txt'), 'w', newline='\r\n') as f:
            f.write(f'{len(self.map)} door commands converted, {len([v for v in self.done.values() if v])} batch files, '
                    f'{len(self.dosnames)} NetFoss DOS batch files\n')
            for k, v in self.report.items():
                f.write(f'\n{k} ({len(v)}):\n')
                for x in sorted(set(v)): f.write(f'  {x}\n')
        self.support()
        print(open(os.path.join(self.out, 'PBXBATS-REPORT.txt')).read()[:3000])

    def support(self):
        pb, dosc, bats, box, bbs = self.pb, self.dosc, self.bats, self.dosbox, self.bbs
        bbslink = '' if bbs.upper() == 'C:\\BBS' else f'rem C:\\BBS on this PC = the BBS PC\'s C:\\BBS ({bbs}\\), for PPE configs and other\nrem programs that hold C:\\BBS paths.\nif not exist C:\\BBS mklink /D C:\\BBS {bbs}\\\n'
        files = {
'DOORBOX.CONF': f'''# PB-X: DOSBox-X settings for doors (pbxbats.py).  The caller's socket is
# COM1 (nullmodem inhsocket), as on the Mystic BBS's DOSBox.
[sdl]
autolock=false
showmenu=false
[dosbox]
title=PB-X door
machine=svga_s3
memsize=16
quit warning=false
[cpu]
core=normal
cputype=auto
cycles=auto
[serial]
serial1=nullmodem inhsocket:1
serial2=dummy
[dos]
xms=true
ems=true
umb=true
[autoexec]
''',
'PBXNF.BAT': f'''@echo off
rem PB-X: a door that ran through NetFoss on the Mystic BBS (NTVDM).
rem First PB-X's own DOS emulator (pbxdos: FOSSIL to the caller, no
rem DOSBox needed).  If the door needs more than it has (a 386, a DOS
rem extender, its own serial port code) pbxdos stops with errorlevel 255
rem and the door runs in DOSBox-X instead (socket = COM1, BNU = FOSSIL).
rem C: in DOS = {dosc} (BBS = the BBS's C:\\BBS, MYSTIC\\TEMPn = drop files),
rem D: = {bats}\\DOS (the door's own batch file, copied there by pbxbats.py).
rem   %1 = node  %2 = socket  %3 = batch file in {bats}\\DOS  %4... = its arguments
set PBXARGS=%4 %5 %6 %7 %8 %9
rem doors listed in DOSBOX.LST go straight to DOSBox-X (they need a real
rem FPU, or misbehave under pbxdos without stopping)
findstr /i /x /c:"%3" "{bats}\\DOSBOX.LST" >nul 2>nul && goto dosbox
"{pb}\\pbxdos.exe" -H%2 -MC={dosc} -MC:\\BBS={bbs}\\ -MC:\\MYSTIC=C:\\MYSTIC -MC:\\MYSTIC\\DOORS={bbs}\\doors -MD={bats}\\DOS -DC:\\ D:\\%3 %PBXARGS%
if not errorlevel 255 goto end
:dosbox
"{box}" -conf "{bats}\\DOORBOX.CONF" -c "mount c {dosc}" -c "mount d {bats}\\DOS" -c "c:" -c "c:\\apps\\bnu.com /f" -c "call d:\\%3 %PBXARGS%" -c "exit" -securemode -socket %2
:end
''',
'DOSBOX.LST': '''; PB-X: door batch files (in BATS\\DOS) that PBXNF.BAT / PBXDX.BAT run in
; DOSBox-X straight away instead of trying pbxdos first.  One name per line.
; TW2002: needs a real maths coprocessor (exits with a message under pbxdos).
TW2002.BAT
; BRONXNF: "Out of stack space" under pbxdos (22 Dec 2026).
BRONXNF.BAT
; D.D.O. F/X (Locatha) doors: under pbxdos they rewrite their .KEY file wrongly
; and quit without a word (22 Dec 2026).
BJACK2.BAT
BQUEST.BAT
CONC.BAT
DHARVEST.BAT
DLORDS.BAT
FOB.BAT
GFLEET.BAT
GLOCK.BAT
GOLEM.BAT
GSHIP.BAT
HANGMAN.BAT
JOUST.BAT
MILO.BAT
MWORLD.BAT
NMARE.BAT
PEYES.BAT
POKER2.BAT
SLAYER.BAT
SLOTRIS.BAT
SYND.BAT
TOAG.BAT
VWARS.BAT
WITCH.BAT
YAHTZEE2.BAT
''',
'PBXMPL.BAT': f'''@echo off
rem PB-X: a Mystic MPL script (.mpx).  Only Mystic itself runs MPL, so this
rem starts the Mystic on this PC (C:\\MYSTIC) for the caller, the way
rem ANetBBS does: "mystic -TID<socket> -u<user> -p<password> -x<script>"
rem (mystic.txt: -X runs an MPL program and exits).  The caller needs an
rem account in that Mystic: it is made/updated first with -newuser update
rem (password PBXMPL) - this changes that Mystic's copy of the user.
rem   %1 = node  %2 = socket  %3 = script (scripts folder name or full path)  %4 = user (_ for spaces)
cd /d C:\\MYSTIC
mystic.exe -newuser update handle=%4 pass=PBXMPL >nul
mystic.exe -TID%2 -u%4 -pPBXMPL -x%3
''',
'PBXDX.BAT': f'''@echo off
rem PB-X: a door that ran through DOSXTRN / RGFOSSIL /V on the Mystic BBS (it
rem talks to the serial port itself).  First pbxdos, whose COM1/COM2 (a 16550
rem UART) are wired to the caller.  If the door needs more than pbxdos has
rem (x87, a DOS extender) it stops with errorlevel 255 and the door runs in
rem DOSBox-X with the caller's socket as COM1.  C: = {dosc}, D: = {bats}\\DOS.
rem   %1 = node  %2 = socket  %3 = batch file in {bats}\\DOS  %4... = its arguments
set PBXARGS=%4 %5 %6 %7 %8 %9
rem doors listed in DOSBOX.LST go straight to DOSBox-X (they need a real
rem FPU, or misbehave under pbxdos without stopping)
findstr /i /x /c:"%3" "{bats}\\DOSBOX.LST" >nul 2>nul && goto dosbox
"{pb}\\pbxdos.exe" -H%2 -MC={dosc} -MC:\\BBS={bbs}\\ -MC:\\MYSTIC=C:\\MYSTIC -MC:\\MYSTIC\\DOORS={bbs}\\doors -MD={bats}\\DOS -DC:\\ D:\\%3 %PBXARGS%
if not errorlevel 255 goto end
:dosbox
"{box}" -conf "{bats}\\DOORBOX.CONF" -c "mount c {dosc}" -c "mount d {bats}\\DOS" -c "c:" -c "call d:\\%3 %PBXARGS%" -c "exit" -securemode -socket %2
:end
''',
'SETUP-DOSC.BAT': f'''@echo off
rem PB-X: makes {dosc}, the "C:" the doors see (run once, as Administrator:
rem links need that).  Nothing on Q:\\ is changed.
rem   {dosc}\\BBS            -> {bbs}\\          (the BBS PC's C:\\BBS: doors, files)
rem   {dosc}\\MYSTIC\\DOORS    -> {bbs}\\doors     (C:\\MYSTIC\\DOORS on the BBS PC is a link to it too)
rem   {dosc}\\MYSTIC\\TEMPn    -> C:\\MYSTIC\\TEMPn (drop files: pbxd -UC:\\MYSTIC\\TEMP#)
rem   {dosc}\\APPS           BNU.COM (FOSSIL) and friends
mkdir "{dosc}" 2>nul
mkdir "{dosc}\\MYSTIC" 2>nul
mkdir "{dosc}\\APPS" 2>nul
rem Drop files: pbx writes them to C:\\MYSTIC\\TEMPn (pbxd -UC:\\MYSTIC\\TEMP#), where
rem doors set up for Mystic (DARKNESS.CFG and the like) look.  DOSBox-X sees
rem them through these links.
for %%n in (0 1 2 3 4 5 6 7 8 9 10) do mkdir "C:\\MYSTIC\\TEMP%%n" 2>nul
for %%n in (0 1 2 3 4 5 6 7 8 9 10) do rmdir "{dosc}\\MYSTIC\\TEMP%%n" 2>nul
for %%n in (0 1 2 3 4 5 6 7 8 9 10) do mklink /D "{dosc}\\MYSTIC\\TEMP%%n" C:\\MYSTIC\\TEMP%%n >nul
rmdir "{dosc}\\BBS" 2>nul
mklink /D "{dosc}\\BBS" {bbs}\\
rmdir "{dosc}\\MYSTIC\\DOORS" 2>nul
mklink /D "{dosc}\\MYSTIC\\DOORS" {bbs}\\doors
{bbslink}copy /y {bbs}\\doors\\doorway\\BNU.COM "{dosc}\\APPS\\" >nul
copy /y {bbs}\\doors\\doorway\\BNU.SYS "{dosc}\\APPS\\" >nul
dir "{dosc}"
echo.
echo If BBS and MYSTIC\\DOORS show as ^<SYMLINKD^>, the doors can run.
pause
''',
        }
        for n, t in files.items():
            with open(os.path.join(self.out, n), 'wb') as f:
                f.write(t.replace('\n', '\r\n').encode('cp437'))

if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--doors-dat', required=True)
    ap.add_argument('--doors', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--mystic', help='copy of the C:\\MYSTIC batch files (bat\\, bbsfoss\\ ...)')
    ap.add_argument('--pb', default='C:\\PB')
    ap.add_argument('--bbs-root', default='Q:', help='the BBS PC\'s C:\\BBS here: Q: (the share) or a local copy such as C:\\BBS')
    ap.add_argument('--dosbox', default='D:\\DOSBox-X\\dosbox-x.exe')
    Conv(ap.parse_args()).run()
