#!/usr/bin/env python3
"""dkim.cpp's signatures checked by dkimpy.  run_dkim_test.py <dkim_sign program> <work folder>"""
import base64, subprocess, sys, os
try: import dkim
except ImportError: print("dkimpy not installed: skipped"); sys.exit(77)
prog, work = sys.argv[1:]; os.makedirs(work, exist_ok=True); key = os.path.join(work, 'k.pem')
subprocess.run(['openssl', 'genrsa', '-out', key, '2048'], check=True, capture_output=True)
pub = subprocess.run(['openssl', 'rsa', '-in', key, '-pubout', '-outform', 'DER'], check=True, capture_output=True).stdout
rec = b'v=DKIM1; k=rsa; p=' + base64.b64encode(pub)
H = b'From: "A  B" <a@x.org>\r\nTo: c@d.org\r\nSubject: long\r\n\tfolded   subject \r\nDate: Thu, 24 Dec 2026 05:00:00 -0500\r\nMessage-ID: <1@x.org>\r\nX-Other: 1\r\n'
cases = { 'plain': H + b'\r\nHello\r\n', 'no body': H, 'empty body': H + b'\r\n', 'only blanks': H + b'\r\n \t \r\n\r\n',
  'blank lines': H + b'\r\n\r\n\r\nA  b \t c  \r\n\r\n   lead\r\n\r\n\r\n', 'no last newline': H + b'\r\nabc', 'LF lines': (H + b'\r\nx\r\n\r\ny\r\n').replace(b'\r\n', b'\n'),
  '8-bit': H + b'\r\n\xc3\xa9t\xc3\xa9\r\n' + b'x' * 900 + b'\r\n', 'two To': b'To: z@z.org\r\n' + H + b'\r\nx\r\n' }
bad = 0
for n, m in cases.items():
    s = subprocess.run([prog, 'x.org', 'pbx', key], input=m, capture_output=True)
    ok = s.returncode == 0 and dkim.verify(s.stdout, dnsfunc=lambda name, timeout=5: rec if name == b'pbx._domainkey.x.org.' else None)
    refold = ok and dkim.verify(s.stdout.replace(b'folded   subject', b'folded\r\n subject'), dnsfunc=lambda *a, **k: rec)
    tamper = dkim.verify(s.stdout.replace(b'Subject: long', b'Subject: song'), dnsfunc=lambda *a, **k: rec)
    second = dkim.verify(b'From: evil@y.org\r\n' + s.stdout, dnsfunc=lambda *a, **k: rec)
    good = ok and refold and not tamper and not second
    print('%-16s %s' % (n, 'ok' if good else 'FAILED %s %s %s %s' % (ok, refold, tamper, second))); bad += not good
sys.exit(bad != 0)
