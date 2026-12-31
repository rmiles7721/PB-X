#!/usr/bin/env python3
"""pbxdiz: which file of an archive describes it, how a README is made shorter, and archives made to hurt an unpacker

   run_diz_test.py <pbxdiz> <work dir>     ($WINE pbxdiz.exe works too)"""
import sys; sys.dont_write_bytecode = True
import oldzip
import base64, bz2, gzip, io, lzma, os, shlex, struct, subprocess, sys, tarfile, time, zipfile, zlib
EXE = shlex.split(os.environ.get('WINE', '')) + [os.path.abspath(sys.argv[1])]
os.makedirs(sys.argv[2], exist_ok=True); os.chdir(sys.argv[2])
fails = 0
def check(ok, what, got=''):
    global fails
    print(('ok   ' if ok else 'FAIL ') + what + ('' if ok else '  got: %r' % (got,))); fails += not ok
def diz(name, data, *opt):
    open(name, 'wb').write(data)
    for _ in range(3):                                   # Wine itself crashes now and then when a program with two threads ends
        r = subprocess.run([*EXE, *opt, name], stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
        if r.returncode != -11 or 'WINE' not in os.environ: break
    return r.returncode, r.stdout.decode('cp437').split('\n')[:-1]
def tar(files, fmt=tarfile.USTAR_FORMAT):
    b = io.BytesIO()
    with tarfile.open(fileobj=b, mode='w', format=fmt) as t:
        for n, d in files:
            i = tarfile.TarInfo(n); i.size = len(d); t.addfile(i, io.BytesIO(d))
    return b.getvalue()
def zp(files):
    b = io.BytesIO()
    with zipfile.ZipFile(b, 'w', zipfile.ZIP_DEFLATED) as z:
        for n, d in files: z.writestr(n, d)
    return b.getvalue()
def lha(files):                                          # level 0 headers, not packed
    o = b''
    for n, d in files:
        crc = 0
        for c in d:
            crc ^= c
            for _ in range(8): crc = crc >> 1 ^ (0xA001 if crc & 1 else 0)
        h = b'-lh0-' + struct.pack('<IIIBBB', len(d), len(d), 0x5A8A6000, 32, 0, len(n)) + n.encode() + struct.pack('<H', crc)
        o += bytes([len(h), sum(h) & 255]) + h + d
    return o + b'\0'

DOOR = [('Space Door 2.1'), ('For 1-10 players')]
D = b'Space Door 2.1\r\nFor 1-10 players\r\n'
files = [('door/README.md', b'# Not this one\n\nText.\n'), ('door/DOOR.EXE', os.urandom(100000)), ('door/File_Id.Diz', D)]
t = tar(files)
for n, d in (('a.tar', t), ('a.tgz', gzip.compress(t)), ('a.tar.bz2', bz2.compress(t)), ('a.tar.xz', lzma.compress(t)), ('a.zip', zp(files)), ('a.lzh', lha(files)),
             ('pax.tar', tar(files, tarfile.PAX_FORMAT)), ('gnu.tar', tar(files, tarfile.GNU_FORMAT))):
    r = diz(n, d); check(r == (0, DOOR), n, r)
r = diz('wrongname.zip', lzma.compress(t)); check(r == (0, DOOR), 'the kind comes from the contents, not the name', r)
SEVEN = {
    'lzma2': '''
N3q8ryccAATejqDgewEAAAAAAAAjAAAAAAAAADnfqe3gAQwA210APBTKBkRxkONdq6B8pW7EXlWEP3Sg+XrInTEeScY4XbyP0FQRGmKlq8snOmQvY1K1TWgjdtAImWsx3+sNvdiUctiUmY/DbAZ8m+
64wQjdaMUjMzEGqlD6uaM8Bkvm0+iv0rB2lzES3Ohc4DMdrX4qYCkwNYV6z0wTIlaLoa6C3Gy/SM3hAAOMhTNHizJ1RaVdyzHZCB3FB/4yNYSmsH2mI/PIyJAY6iN+SU4/G0UXDFfBSHLUpYISOiLy
Hf4nfQ98YCv/MLj2PJr9IltpGZl1YExMI1qkOgmvuE4AAAAAgTMHrg/VMdkOByVHVwXTHKNYIiQRVauZW8lIHgQ/MdqJQwWCQhcdTwHxI6f13fIGtVdWCU+6F0OOAbIaIiocIAUyJmxDPBqS/2AQ2t
XQWDgV0JaceVDnBjQCsfknakosyGFv1QbwlYupOCL9ZC0wTR6LwI3cTvpbFcboOd/b6I4dyX8CJlF65RrKz0kbMPyqQbRrAAAAFwaA4wEJgJgABwsBAAEjAwEBBV0AEAAADIDmCgF2eXnJAAA=''',
    'ppmd': '''
N3q8ryccAARUCZpQXAEAAAAAAAAjAAAAAAAAAIaCR4MAd9n9OotMzzKSHADDsbPPvUwwTn0hvjkkDfcb2rnCcsQ2WiD37b2rNMDEsUodXR+CJlSnXjO4UwNdXSDdMHOi8yG7zZVFJOJbbmI70AfNz0
wT+saViXqQ8ApRGl1/t7n2RTNM3R4hqKzfDrXdjI+7+aPr2IldhF9advi87Y6GAG78ZutamBj2bHa2BABW/KnaOwlY9pXrMFFwiqvuHN+fOlN6Lh2GLBigYy3u2QB8F4wITPc9DvyD4Nl1QCYtQE29
MCQAAIEzB64P1TEjhdck0/6zfi+YMngntVnQpMyqMih7XsaOZhcMa4vLAwVCD5jPqrcRop1bcEUMLfcc2zLRja1ftc4n/D7l29u73sOetaJier8rbihk0SJpQFAvPi+kX04LKq5wCIN4OCei6R8lpZ
4tBJMEDECJosDqb6uDXZiLDAuZZ/KQDME9A/IXHdeN2HnZzC/GyAkAAAAXBoDDAQmAmQAHCwEAASMDAQEFXQAQAAAMgOYKAVHxzE4AAA==''',
    'pw': '''
N3q8ryccAATKCGTkoAEAAAAAAAA/AAAAAAAAADdNbQJm04JTpfCeS8IvjuXzyA30mVB7QyX7js8qIAVV8PjN0rkEjhm0tD4486c2I4KPxAbOVJFCsHGPRzvFIfTtovYDAKKWvEGhz7/pRz5/31EisP
KvLqMxqRaoe7HyyZCzyeE1YojW56ZbKThUXt1jna/RGGxg4OX2v8rfnRvAZ0AVFWGQgUNCIm4yz4xqmN4V/ulskOK8EbOH9qKx+rEW+w/J9yACh5QREbMRgJ36Me3NwCZZS/ZhXtKjVQAbaM2Z1WSj
yDrZiWPbw+hByPeJZLtCGwP3an8XJbSc78xMI8cYDOh8fnTJtwSZxKE/pNH8cgThhzg66s3K4X6ouZL6NnWc4T3GgPeEUc3YhEAPwYo9lviKGds0oqAuC5U5eisPNuZF2Gl4x0MLEMO6LmB+P8sdF8
/iAiW6MW7h6ISWvlVy3wAgSueYHBbOmJ124H7pUbqrr5viU7GD1SS8tIpRWI119bQllRKMxZ89wWSt7gqpeAcJwgDxgzTzOLKQdTqrAgLpXj854TtOag3ogtE5CcyxCo0jlULhQNJuy6ENcK53ahcG
gPABCYCwAAcLAQACJAbxBwESUw+KHIsIKJbsmqXt8sNNenrTIwMBAQVdABAAAAEADICvgPYKAYRlvIcAAA==''',
}
SEVEN = {k: base64.b64decode(v) for k, v in SEVEN.items()}
for k in ('lzma2', 'ppmd'): r = diz(k + '.7z', SEVEN[k]); check(r == (0, DOOR), '7z ' + k, r)
r = diz('pw.7z', SEVEN['pw']); check(r == (2, []), '7z with a password', r)

# ---- which file
def pick(*f): return diz('p.zip', zp(f)), diz('p.tar.gz', gzip.compress(tar(f)))
def same(what, want, *f):
    a, b = pick(*f); check(a == b and a[1] == want, what, (a, b))
N, MD, TX, OT, IO = ('X.NFO', b'Some info'), ('README.md', b'markdown'), ('ReadMe.TXT', b'text'), ('README.1ST', b'first'), ('DESCRIPT.ION', b'p.zip About zip\r\np.tar.gz About zip\r\n')
same('.NFO before README', ['Some info'], IO, OT, TX, MD, N)
same('README.md before README.txt', ['markdown'], IO, OT, TX, MD)
same('README.txt before other READMEs', ['text'], IO, OT, TX)
same('README before DESCRIPT.ION', ['first'], IO, OT)
same('DESCRIPT.ION: the line about the archive', ['About zip'], ('A.EXE', b'x'), IO)
same('DESCRIPT.ION: all files', ['A.EXE: The game', 'long name.txt: How to play it'], ('descript.ion', b'A.EXE The game\x04\xc2more\r\n"long name.txt" How to play it\r\n'))
same('DESCRIPT.ION: only one file', ['The game', 'and more'], ('descript.ion', b'A.EXE The game\\nand more\r\n'))
same('README at the top before a FILE_ID.DIZ further down', ['text'], ('sub/FILE_ID.DIZ', b'part'), TX)
same('README of the project before the ones of its parts', ['top'], ('p/lib/x/README.md', b'part'), ('p/README.md', b'top'), ('p/z/README.md', b'part'))
same('README.COM, a Word README.DOC and an empty FILE_ID.DIZ are passed over', ['text'], ('README.COM', b'MZ text'), ('FILE_ID.DIZ', b' \r\n'), ('README.MD', b'\xd0\xcf\0\0'), TX)
r = diz('n.zip', zp([('A.EXE', b'x')])); check(r == (1, []), 'nothing in it', r)
r = diz('n.gif', b'GIF89a' + bytes(600)); check(r == (3, []), 'not an archive', r)
r = diz('n.gz', gzip.compress(b'one file, no tar')); check(r[0] in (1, 2) and not r[1], 'a .gz that is no tar', r)

# ---- README
md = """---
layout: x
---
<!-- hidden
text -->
<p align="center"><img src="logo.png"></p>

# \U0001f680 Star\u00e9 *Trader*
[![Build](https://x/y.svg)](https://x) ![pic](a.png)

A **trading** game \u2014 for [BBSes](https://example.com/a_b), written in `C`. It has a very long first paragraph that goes on
and on, over more than one line of the file &amp; more.

* One thing
* Another

| a | b |
|---|---|

## Installation
Unpack it.
"""
r = diz('m.zip', zp([('README.md', md.encode())]))
check(r[1] == ['Star\u00e9 Trader', '', 'A trading game - for BBSes, written in C. It has a very long', 'first paragraph that goes on and on, over more than one line', 'of the file & more.', '', '- One thing', '- Another'], 'Markdown: title and introduction', r)
long = '# Big\n\n' + 'This is a sentence of some words that repeats. ' * 80
r = diz('m.zip', zp([('README.md', long.encode())]))[1]
check(5 <= len(r) <= 10 and r[-1].endswith('.') and max(map(len, r)) <= 60, 'a long README ends with a sentence', r)
r = diz('m.zip', zp([('README.md', long.encode())]), '-l3')[1]; check(len(r) <= 3, '-l3', r)
r = diz('m.zip', zp([('README.TXT', b'=======\r\n  STAR TRADER 1.0\r\n=======\r\n\r\nBy Joe\r\n\x1aSAUCE')]))[1]
check(r == ['STAR TRADER 1.0', '', 'By Joe'], 'a plain README stays as it is, without its lines of signs', r)
r = diz('m.zip', zp([('README.TXT', b'word ' * 30000)]))[1]; check(r and len(r) == 10 and r[-1].endswith('...') and len(r[-1]) <= 60, 'one endless line', r)
r = diz('m.zip', zp([('README.TXT', b'xy' * 100000)]))[1]; check(len(r) == 10 and max(map(len, r)) <= 60, 'one endless word', r)
r = diz('m.zip', zp([('README.md', b'\x1b[2J\x1b]0;x\x07|PX|04Hello \x1b[5mthere')]))[1]; check(len(r) == 1 and '\x1b' not in r[0] and '|04' not in r[0] and 'Hello there' in r[0], 'no codes get through', r)

# ---- a text that wasn't written as a description
def text(d, name='README.TXT', arc='m.zip', *opt): return diz(arc, zp([(name, d if isinstance(d, bytes) else d.encode('cp437'))]), '-l200', *opt)[1]
r = text('Big Tool 1.0\r\n\r\n' + 'It does this and that, and a lot more of it. \r\n' * 150); check(4 < len(r) <= 10 and r[0] == 'Big Tool 1.0', 'ten lines at most, also with -l200', r)
r = diz('m.zip', zp([('FILE_ID.DIZ', '\r\n'.join('Line %d' % i for i in range(15)))]), '-l200')[1]; check(len(r) == 15, 'a FILE_ID.DIZ of 15 lines stays', r)
r = diz('m.zip', zp([('FILE_ID.DIZ', '\r\n'.join('\x1b[1;3%dmLine %d' % (i % 7 + 1, i) for i in range(40)))]), '-l200')[1]; check(len(r) == 40, 'one in colour is as long as -l says', r)
for n in ('FILE_ID.DIZ', 'DESCRIBE.DOC', 'DESC.SDI'):
    r = diz('m.zip', zp([(n, '     Big Tool 1.0\r\n\r\n' + '   It does this and that, and a lot more of it, on every line of it. \r\n' * 90)]), '-l99')[1]; check(4 < len(r) <= 10 and r[0] == 'Big Tool 1.0' and all(' ' + x.split()[-1].rstrip('.') + ' ' in ' It does this and that, and a lot more of it, on every line of it ' for x in r[2:]), 'one with spaces in front in ' + n, r)
    r = diz('m.zip', zp([(n, 'Big Tool 1.0\r\n\r\n' + 'It does this and that, and a lot more of it. \r\n' * 90)]), '-l99')[1]; check(4 < len(r) <= 10 and r[0] == 'Big Tool 1.0', 'a manual named ' + n, r)
r = text('\u250c' + '\u2500' * 16 + '\u2510\r\n\u2502  INTRODUCTION  \u2502\r\n\u2514' + '\u2500' * 16 + '\u2518\r\n\r\n  This text describes how to program a sound card by its\r\nregisters. Ask John Doe, 12 Elm Street, Springfield, IL 62704,\r\nor call (217) 555-0100. It has the timers too.\r\n')
check(r == ['This text describes how to program a sound card by its', 'registers. It has the timers too.'], 'a frame, a heading, an address and a phone number in the text', r)
who = 'Contact:\r\n    Joe Example\r\n    %s\r\n    %s\r\n    %s\r\n\r\n%s\r\n\r\nIt draws pictures.\r\n'
for a in (('704 23rd Ave. North, Suite 12', 'St. Cloud, MN 56303', 'USA', 'Phone: (612) 555-0100 after 6 pm'), ('P.O. Box 12', 'Toronto, Ontario M5V 2T6', 'Canada', 'BBS: 416-555-0100'),
          ('Hauptstrasse 5', 'D-8000 Muenchen', 'Germany', 'Tel. 089/5550100'), ('5 High Street', 'London SW1A 1AA', 'England', '+44 171 555 0100'), ('1200 N. Oak Tree Road', 'Reno, Nevada 89501', 'U.S.A.', 'CompuServe 71234,567 or joe@example.com')):
    r = text('Draw 1.0\r\n\r\n' + who % a); check(r == ['Draw 1.0', '', 'It draws pictures.'], 'address: ' + a[1], r)
keep = 'Runs on a 386-40 with 640 KB, 1200 to 57600 baud, since 12-10-1994.\r\nFidoNet 1:234/567, version 1.2.3, 1024 x 768 x 256, 12,345 files.\r\n'
r = ' '.join(text('Modem Tool 2.0\r\n\r\n' + keep)); check('57600' in r and '12-10-1994' in r and '1:234/567' in r and '12,345' in r, 'numbers that are no phone numbers stay', r)
r = text('***************\r\n* S T A R   W A R *\r\n***************\r\nBy Joe\r\n'); check(r == ['STAR WAR', '', 'By Joe'], 's p a c e d letters in a frame of stars', r)
r = text('                 TOP40\r\n              Version 4.0\r\n\r\nLists the best callers.\r\n\r\nINSTALLATION\r\nCopy it.\r\n', 'TOP40.DOC', 'top40.zip'); check(r == ['TOP40 - Version 4.0', '', 'Lists the best callers.'], 'NAME.DOC in NAME.ZIP, up to INSTALLATION', r)
r = text('Smart Door - a door\r\n', 'SMRT.TXT', 'smrt12.zip', '-f'); check(r == ['SMRT.TXT', 'Smart Door - a door'], '-f says which file; nearly the same name', r)
A, B, SM = ('ALPHA.DOC', b'Alpha text here'), ('BETA.DOC', b'Beta text here'), b'Smart Door - a door'
r = diz('smrt12.zip', zp([A, B]))[1]; check(r == [], 'two .DOCs with other names are not used', r)
r = diz('smrt12.zip', zp([A]))[1]; check(r == ['Alpha text here'], 'the only .DOC is', r)
r = diz('smrt12.zip', zp([A, B, ('TS.DOC', SM), ('TS.EXE', b'MZ')]))[1]; check(r == [SM.decode()], 'and the one named like the program', r)
r = diz('smrt12.zip', zp([('ORDER.DOC', b'Order this tool'), ('LICENSE.TXT', b'License of this tool')]))[1]; check(r == [], 'an order form is not', r)
check(text('and then press a key\r\n', 'TOP40.DOC', 'top40.zip') == [], 'NAME.DOC without a title: nothing')
check(text('To install, copy the files.\r\n') == [], 'only how to install it: nothing')
check(text(b'\xd0\xcf\x11\xe0' + bytes(600) + b'Top Tool 1.0', 'TOP40.DOC', 'top40.zip') == [] and text(b'{\\rtf1 Top Tool 1.0}', 'TOP40.DOC', 'top40.zip') == [], 'Word and RTF files are not used')
r = text(b'.PL66\r\n\x02Magic Fonts 1.0\x02\r\n\r\nThi\xf3 progra\xed load\xf3 font\xf3 int\xef you\xf2 \x8d\ncard.\r\n', 'MAGIC.DOC', 'magic.zip'); check(r == ['Magic Fonts 1.0', '', 'This program loads fonts into your card.'], 'a WordStar file', r)
for n in ('SMRT.DIZ', 'DESC.TXT', 'DESCRIPT.TXT', 'FILE_ID.TXT', 'FILEID.DIZ'):
    r = diz('m.zip', zp([('README.TXT', b'Not this'), (n, b'This one')]))[1]; check(r == ['This one'], n + ' is a description too', r)
r = diz('m.zip', zp([('M.DOC', b'Mighty Tool 1.0'), ('README', b'The tool')]))[1]; check(r == ['The tool'], 'NAME.DOC comes last', r)
r = diz('m.zip', zp([('M.EXE', b'MZ'), ('pmode/file_id.diz', b'A library')]))[1]; check(r == [], 'the FILE_ID.DIZ of a library packed along', r)
r = diz('m.zip', zp([('M.DOC', b'Mighty Tool 1.0'), ('pmode/file_id.diz', b'A library'), ('M.EXE', b'MZ')]))[1]; check(r == ['Mighty Tool 1.0'], 'then the .DOC at the top', r)
r = diz('m.zip', zp([('one/file_id.diz', b'Part one'), ('two/x.exe', b'MZ')]))[1]; check(r == [], 'one part of a collection', r)
r = diz('m.zip', zp([('M.EXE', b'MZ'), ('docs/README.TXT', b'The tool')]))[1]; check(r == ['The tool'], 'a README in DOCS', r)
r = diz('m.zip', zp([('m-1/lib/FILE_ID.DIZ', b'A library'), ('m-1/README', b'The tool'), ('m-1/lib/x', b'x')]))[1]; check(r == ['The tool'], 'everything in one folder', r)
r = diz('m.zip', zp([('FILE_ID.DIZ', b''), ('FILE_ID.CLR', b'\x1b[1;31mIn colour')]))[1]; check(r == ['|12In colour'], 'FILE_ID.CLR beside an empty FILE_ID.DIZ', r)
r = text('Copyright (c) 1990 Joe Example\r\nAll rights reserved\r\n\r\nDraw Kit 1.5   (C) 1990 Joe Example\r\n\r\nIt draws.\r\n'); check(r == ['Draw Kit 1.5', '', 'It draws.'], 'copyright lines', r)
check(text('SMODEM [port] [speed]\r\n', 'SMODEM.TXT', 'smodem.zip') == [] and text('Usage: SMODEM port speed\r\n', 'SMODEM.TXT', 'smodem.zip') == [], 'only a usage line: nothing')
r = text('Stra\xdfenliste f\xfcr K\xf6ln \x96 Gr\xf6\xdfe'.encode('latin1')); check(r == ['Stra\u00dfenliste f\u00fcr K\u00f6ln - Gr\u00f6\u00dfe'], 'Windows letters', r)
r = text('Stra\u00dfenliste f\u00fcr K\u00f6ln, Gr\u00f6\u00dfe'); check(r == ['Stra\u00dfenliste f\u00fcr K\u00f6ln, Gr\u00f6\u00dfe'], 'DOS letters', r)
r = text('Thank you for using this library. Parts of it are\r\nCopyright (c) 1990 by Joe Example, who made it. WINDOW10.LIB\r\nconsists of 5 window functions for C. They are essent-\r\nially fast.\r\n')
check(r == ['WINDOW10.LIB consists of 5 window functions for C. They are', 'essentially fast.'], 'whole sentences, after the thanks and the copyright', r)
r = text('\u2554' + '\u2550' * 20 + '\u2557\r\n\u2551 Sign Out 2.0       \u2551\r\n\u255a' + '\u2550' * 20 + '\u255d\r\nmmmmmmmmmm\r\nIt says goodbye.\r\n'); check(r == ['Sign Out 2.0', '', 'It says goodbye.'], 'a DOS frame is no Windows text', r)
r = text('Many thanks go to James H. Example for it. Please read the notice. WINDOW10.LIB consists of\r\n5 window functions and 21 others for the compiler.\r\n'); check(r[:1] == ['WINDOW10.LIB consists of 5 window functions and 21 others'], 'thanks first', r)
r = text('To install, change your board\r\n\r\nover to the new one.\r\n\r\nTampa, FL\r\n\r\nA converter for boards.\r\n'); check(r == ['A converter for boards.'], 'not from the middle', r)
r = text('Star Map 1.0\r\n\r\nKlingon     .    *      Rigel\r\n   Vulcan        Earth     x\r\nRomulus   .     Orion\r\n\r\nPRICE LIST\r\nDisk ........ $5\r\nBook ........ $9\r\n\r\nA map for the game.\r\n'); check(r[0] == 'Star Map 1.0' and r[-1] == 'A map for the game.' and not any('Rigel' in x or '$' in x for x in r), 'no tables', r)
r = text('Scan 1.0\r\n\r\nTable of Contents\r\n\r\nWhat it is\r\nHow to start it\r\n\r\nIt scans your disk.\r\n'); check(r == ['Scan 1.0', '', 'It scans your disk.'], 'no contents', r)
for d in ('John Q. Public', 'Example Software Inc.', 'REGISTRATION FORM\r\nTop Tool 2.0\r\nName: ____', 'Call the Big Fun BBS\r\n(612) 555-0100, 2400 baud', 'ALWAYS BACKUP YOUR DISKS', 'From: joe\r\nPath: a!b\r\nNewsgroups: c.d\r\nSubject: x\r\n\r\nTop Tool is here now',
          '\r\n'.join('Board Number %d   (612) 555-01%02d' % (i, i) for i in range(20))):
    r = text(d + '\r\n', 'TOP.DOC', 'top.zip'); check(r == [], 'no description: ' + d[:16].split('\r')[0], r)
r = diz('m.zip', zp([('VALIDATE.DOC', b'Mighty Validate Program')]))[1]; check(r == [], 'VALIDATE.DOC', r)
r = text('Sound Docs 1.0\r\n\r\nAll about the card.\r\n\r\nThe files in this package:\r\n\r\nADLIB.DOC   the text\r\nADLIB.C     an example\r\n'); check(r == ['Sound Docs 1.0', '', 'All about the card.'], 'without the list of files', r)
r = diz('cap.ps', gzip.compress(b'%!PS' + b'x' * 2000)); check(r == (1, []), 'one packed file, no archive: nothing in it, but not damaged', r)

# ---- PKZIP before 2.0
doc = b'Old Tool 1.0\r\n\r\nIt works on every PC.\r\n\r\nINSTALLATION\r\n' + b''.join(b'%d lines of text about %d things.\r\n' % (i, i * i) for i in range(900))
old = [('Shrink', 1, 0, oldzip.shrink)] + [('Reduce %d' % k, 1 + k, 0, lambda d, k=k: oldzip.reduce(d, k)) for k in range(1, 5)] + [('Implode %d' % f, 6, f, lambda d, f=f: oldzip.implode(d, f)) for f in (0, 2, 4, 6)]
old += [('Implode 2, PKZIP 1.01', 6, 2, lambda d: oldzip.implode(d, 2, 3))]
for n, m, f, p in old:
    q = p(doc); z = oldzip.zipped([('TOOL.EXE', 0, 0, b'MZ', b'MZ'), ('README.TXT', m, f, q, doc)])
    r = diz('old.zip', z); check(r == (0, ['Old Tool 1.0', '', 'It works on every PC.']), n, r)
    rc = set(); bad = 0
    for k in range(6):
        c = bytearray(q)
        for j in range(3): c[(k * 7919 + j * 104729) % (len(c) if k % 2 else 200)] ^= 0x55
        x, l = diz('oldbad.zip', oldzip.zipped([('README.TXT', m, f, bytes(c[:len(c) // 2] if k == 5 else c), doc)])); rc.add(x); bad += l != []
    check(rc <= {0, 1} and not bad, n + ', damaged: no description', (rc, bad))

# ---- archives made to hurt
def timed(*a, **k): t0 = time.time(); r = diz(*a, **k); return r, time.time() - t0
size = 3 << 30
h = tarfile.TarInfo('ZEROS'); h.size = size
zeros = bz2.compress(bytes(16 << 20))
bomb = bz2.compress(tar([('README', b'Seen before the bomb')])[:1024] + h.tobuf(tarfile.USTAR_FORMAT)) + zeros * (size >> 24) + bz2.compress(tar([('FILE_ID.DIZ', b'too late')]))
r, s = timed('bomb.tar.bz2', bomb, '-t1'); check(r == (4, ['Seen before the bomb']) and s < 5, 'a %d-byte file that unpacks to 3 GB: stopped by the clock, keeps what it had' % len(bomb), (r, s))
r, s = timed('bomb.zip', zp([('FILE_ID.DIZ', b'A' * (50 << 20))])); check(r[0] == 0 and s < 5, 'ZIP with a 50 MB FILE_ID.DIZ', (r[0], s))
x = bytearray(lzma.compress(t)); n = (x[12] + 1) * 4; x[16] = 40; x[12 + n - 4:12 + n] = struct.pack('<I', zlib.crc32(x[12:12 + n - 4]))
r, s = timed('mem.tar.xz', bytes(x)); check(r[0] in (2, 4) and not r[1] or 'WINE' in os.environ, 'xz that asks for 4 GB of memory', r)     # Wine's job objects don't limit memory
for n, d in (('a.tgz', gzip.compress(t)), ('a.tar.xz', lzma.compress(t)), ('a.tar.bz2', bz2.compress(t)), ('a.7z', SEVEN['lzma2']), ('b.7z', SEVEN['ppmd']), ('a.lzh', lha(files)), ('a.tar', t), ('a.zip', zp(files))):
    rc = set()
    for k in range(8):
        c = bytearray(d[:len(d) * (k + 1) // 9] if k % 2 else d)
        if not k % 2:
            for j in range(4): c[(k * 7919 + j * 104729 + 6) % len(c)] ^= 0x55
        rc.add(diz('bad_' + n, bytes(c), '-t5')[0])
    check(rc <= {0, 1, 2, 3, 4}, 'damaged ' + n, rc)
r = diz('evil.tar', tar([('../../../../tmp/FILE_ID.DIZ', b'Up'), ('/etc/README', b'No')])); check(r[0] in (0, 1) and r[1] in (['Up'], ['No'], []), 'names with .. only name', r)
left = set(os.listdir('.')); check(not left & {'FILE_ID.DIZ', 'README', 'ZEROS', 'door'}, 'nothing is unpacked to the disk')
sys.exit(1 if fails else 0)
