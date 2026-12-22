#!/usr/bin/env python3
"""make_groups.py <folder> - test articles for mock_nntp.py"""
import base64, binascii, json, os, sys, zlib

def art(hdrs, body):
    return '\n'.join('%s: %s' % kv for kv in hdrs) + '\n\n' + body

d = sys.argv[1]
payload = bytes(range(256)) * 3
crc = '%08x' % (zlib.crc32(payload) & 0xffffffff)
yenc = []
for b in payload:
    c = (b + 42) % 256
    if c in (0, 10, 13, 61):
        yenc.append('=' + chr((c + 64) % 256))
    else:
        yenc.append(chr(c))
ylines = ''.join(yenc)
yb = '\n'.join(ylines[i:i+128] for i in range(0, len(ylines), 128))
uu = binascii.b2a_uu(b'hello uuencode\n').decode().rstrip('\n')

g = {
 'alt.test.local': [
   art([('From', '"Ann Example" <ann@example.com>'), ('Newsgroups', 'alt.test.local'), ('Subject', 'Hello =?UTF-8?Q?caf=C3=A9?='),
        ('Message-ID', '<a1@example.com>'), ('Date', 'Mon, 21 Dec 2026 10:00:00 -0500'), ('Content-Type', 'text/plain; charset=UTF-8'),
        ('Content-Transfer-Encoding', '8bit')],
       'Plain UTF-8: caf\u00e9 \u2014 \u201cquotes\u201d \u2665\n.dot line\n--- not a tear\nThe end.'),
   art([('From', 'bob@example.org (Bob Q)'), ('Newsgroups', 'alt.test.local'), ('Subject', 'Re: Hello'),
        ('Message-ID', '<a2@example.org>'), ('References', '<a1@example.com>'), ('Date', 'Mon, 21 Dec 2026 11:00:00 +0000'),
        ('Content-Type', 'text/plain; charset=ISO-8859-1'), ('Content-Transfer-Encoding', 'quoted-printable')],
       'Quoted =E9t=E9 soft=\nbreak joined.\n'),
   art([('From', 'Spammer <s@spam.example>'), ('Newsgroups', 'a,b,c,d,e,f'), ('Subject', 'BUY NOW'),
        ('Message-ID', '<spam@spam.example>'), ('Date', 'Mon, 21 Dec 2026 12:00:00 +0000')], 'spam'),
   art([('From', 'Loop <l@x>'), ('Newsgroups', 'alt.test.local'), ('Subject', 'our own'),
        ('Message-ID', '<5.1@test.bbs>'), ('Date', 'Mon, 21 Dec 2026 12:00:00 +0000')], 'looped back'),
   art([('From', 'Cara <c@example.net>'), ('Newsgroups', 'alt.test.local'), ('Subject', 'multipart'),
        ('Message-ID', '<a5@example.net>'), ('Date', 'Mon, 21 Dec 2026 13:00:00 +0000'), ('MIME-Version', '1.0'),
        ('Content-Type', 'multipart/mixed; boundary="BB"')],
       '--BB\nContent-Type: text/plain; charset=utf-8\nContent-Transfer-Encoding: base64\n\n' +
       base64.b64encode('Base64 part \u00fcber\n'.encode()).decode() + '\n--BB\nContent-Type: image/png\n\nxxxx\n--BB--\n'),
   None,
   art([('From', 'Ctl <ctl@x>'), ('Newsgroups', 'alt.test.local'), ('Subject', 'cmsg cancel <a1@example.com>'),
        ('Control', 'cancel <a1@example.com>'), ('Message-ID', '<c1@x>'), ('Date', 'Mon, 21 Dec 2026 14:00:00 +0000')], 'cancel'),
 ],
 'alt.test.echo': [
   art([('From', 'Dee <dee@example.com>'), ('Newsgroups', 'alt.test.echo'), ('Subject', 'gated'),
        ('Message-ID', '<e1@example.com>'), ('Date', 'Tue, 22 Dec 2026 09:00:00 +0000')],
       'Gate me to FTN\n * Origin: fake origin (1:1/1)\nSEEN-BY: 1/1'),
 ],
 'alt.binaries.test': [
   art([('X-Latin1', '1'), ('From', 'Bin <bin@x>'), ('Newsgroups', 'alt.binaries.test'), ('Subject', 'file.bin yEnc'),
        ('Message-ID', '<b1@x>'), ('Date', 'Tue, 22 Dec 2026 09:00:00 +0000')],
       '=ybegin line=128 size=%d name=file.bin\n%s\n=yend size=%d crc32=%s' % (len(payload), yb, len(payload), crc)),
   art([('From', 'Bin <bin@x>'), ('Newsgroups', 'alt.binaries.test'), ('Subject', 'hello.txt'),
        ('Message-ID', '<b2@x>'), ('Date', 'Tue, 22 Dec 2026 09:00:00 +0000')],
       'begin 644 hello.txt\n%s\n`\nend' % uu),
 ],
}
json.dump(g, open(os.path.join(d, 'groups.json'), 'w', encoding='utf-8'), ensure_ascii=False)
open(os.path.join(d, 'payload.bin'), 'wb').write(payload)
