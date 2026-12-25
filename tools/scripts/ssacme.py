# ssacme.py - tiny Let's Encrypt (ACME v2, http-01) client, Python stdlib only
# Shadowscope BBS, 11-2026.  Used by ssweb.py; works on Windows 7 + Python 3.8+.
#
# No openssl.exe, no pip packages: RSA keys, the CSR and the request
# signatures are made here in plain Python.
#
#   get_certificate(domain, email, acme_dir, cert_dir, staging=False, log=print)
#
# acme_dir  - folder ssweb serves at http://<domain>/.well-known/acme-challenge/
# cert_dir  - gets account.key, domain.key, fullchain.pem
import base64, hashlib, json, os, secrets, ssl, time, urllib.request, urllib.error

LE_LIVE = 'https://acme-v02.api.letsencrypt.org/directory'
LE_STAGING = 'https://acme-staging-v02.api.letsencrypt.org/directory'


# ------------------------------------------------------------------ RSA
def _is_probable_prime(n, rounds=40):
    if n < 2:
        return False
    small = (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71)
    for p in small:
        if n % p == 0:
            return n == p
    d, r = n - 1, 0
    while d % 2 == 0:
        d //= 2
        r += 1
    for _ in range(rounds):
        a = secrets.randbelow(n - 3) + 2
        x = pow(a, d, n)
        if x in (1, n - 1):
            continue
        for _ in range(r - 1):
            x = pow(x, 2, n)
            if x == n - 1:
                break
        else:
            return False
    return True


def _prime(bits):
    while True:
        c = secrets.randbits(bits) | (1 << (bits - 1)) | (1 << (bits - 2)) | 1
        if _is_probable_prime(c):
            return c


def rsa_generate(bits=2048):
    e = 65537
    while True:
        p, q = _prime(bits // 2), _prime(bits // 2)
        if p == q:
            continue
        phi = (p - 1) * (q - 1)
        if phi % e == 0:
            continue
        n = p * q
        if n.bit_length() != bits:
            continue
        d = pow(e, -1, phi)
        return dict(n=n, e=e, d=d, p=p, q=q,
                    dp=d % (p - 1), dq=d % (q - 1), qi=pow(q, -1, p))


def _i2b(i, length=None):
    b = i.to_bytes((i.bit_length() + 7) // 8 or 1, 'big')
    if length:
        b = b.rjust(length, b'\0')
    return b


def rsa_sign_sha256(key, data):
    """RSASSA-PKCS1-v1_5 with SHA-256."""
    k = (key['n'].bit_length() + 7) // 8
    prefix = bytes.fromhex('3031300d060960864801650304020105000420')
    t = prefix + hashlib.sha256(data).digest()
    em = b'\x00\x01' + b'\xff' * (k - len(t) - 3) + b'\x00' + t
    m = int.from_bytes(em, 'big')
    # CRT
    m1 = pow(m, key['dp'], key['p'])
    m2 = pow(m, key['dq'], key['q'])
    h = (key['qi'] * (m1 - m2)) % key['p']
    s = m2 + h * key['q']
    return _i2b(s, k)


# ------------------------------------------------------------------ DER
def _len(n):
    if n < 0x80:
        return bytes([n])
    b = _i2b(n)
    return bytes([0x80 | len(b)]) + b


def _tlv(tag, body):
    return bytes([tag]) + _len(len(body)) + body


def _int(i):
    b = _i2b(i)
    if b[0] & 0x80:
        b = b'\0' + b
    return _tlv(0x02, b)


def _seq(*parts):
    return _tlv(0x30, b''.join(parts))


def _set(*parts):
    return _tlv(0x31, b''.join(parts))


def _oid(dotted):
    nums = [int(x) for x in dotted.split('.')]
    body = bytes([40 * nums[0] + nums[1]])
    for n in nums[2:]:
        enc = [n & 0x7f]
        n >>= 7
        while n:
            enc.insert(0, 0x80 | (n & 0x7f))
            n >>= 7
        body += bytes(enc)
    return _tlv(0x06, body)


def _utf8(s):
    return _tlv(0x0c, s.encode('utf-8'))


def _bits(b):
    return _tlv(0x03, b'\0' + b)


def _octets(b):
    return _tlv(0x04, b)


def _parse_tlv(b, i):
    tag = b[i]
    i += 1
    ln = b[i]
    i += 1
    if ln & 0x80:
        n = ln & 0x7f
        ln = int.from_bytes(b[i:i + n], 'big')
        i += n
    return tag, b[i:i + ln], i + ln


RSA_ALG = _seq(_oid('1.2.840.113549.1.1.1'), b'\x05\x00')
SHA256_RSA = _seq(_oid('1.2.840.113549.1.1.11'), b'\x05\x00')


def key_to_pem(key):
    der = _seq(_int(0), _int(key['n']), _int(key['e']), _int(key['d']),
               _int(key['p']), _int(key['q']), _int(key['dp']), _int(key['dq']),
               _int(key['qi']))
    b64 = base64.encodebytes(der).decode().replace('\n', '')
    lines = [b64[i:i + 64] for i in range(0, len(b64), 64)]
    return '-----BEGIN RSA PRIVATE KEY-----\n' + '\n'.join(lines) + '\n-----END RSA PRIVATE KEY-----\n'


def key_from_pem(text):
    b64 = ''.join(l for l in text.splitlines() if l and not l.startswith('-----'))
    der = base64.b64decode(b64)
    tag, body, _ = _parse_tlv(der, 0)
    vals, i = [], 0
    while i < len(body):
        t, v, i = _parse_tlv(body, i)
        vals.append(int.from_bytes(v, 'big'))
    names = ['ver', 'n', 'e', 'd', 'p', 'q', 'dp', 'dq', 'qi']
    k = dict(zip(names, vals))
    k.pop('ver', None)
    return k


def make_csr(key, domains):
    spki = _seq(RSA_ALG, _bits(_seq(_int(key['n']), _int(key['e']))))
    subject = _seq(_set(_seq(_oid('2.5.4.3'), _utf8(domains[0]))))
    san = _seq(*[_tlv(0x82, d.encode('ascii')) for d in domains])
    ext = _seq(_seq(_oid('2.5.29.17'), _octets(san)))
    attrs = _tlv(0xa0, _seq(_oid('1.2.840.113549.1.9.14'), _set(ext)))
    info = _seq(_int(0), subject, spki, attrs)
    sig = rsa_sign_sha256(key, info)
    return _seq(info, SHA256_RSA, _bits(sig))


# ------------------------------------------------------------------ ACME
def _b64u(b):
    if isinstance(b, str):
        b = b.encode()
    return base64.urlsafe_b64encode(b).decode().rstrip('=')


def _ssl_context():
    ctx = ssl.create_default_context()
    try:                                   # Windows 7 may lack the ISRG root
        import certifi
        ctx.load_verify_locations(certifi.where())
    except Exception:
        pass
    return ctx


class Acme:
    def __init__(self, directory, account_key, log=print):
        self.ctx = _ssl_context()
        self.log = log
        self.dir = self._get(directory)[0]
        self.key = account_key
        self.jwk = {'e': _b64u(_i2b(account_key['e'])), 'kty': 'RSA',
                    'n': _b64u(_i2b(account_key['n']))}
        thumb = json.dumps(self.jwk, sort_keys=True, separators=(',', ':'))
        self.thumbprint = _b64u(hashlib.sha256(thumb.encode()).digest())
        self.kid = None
        self.nonce = None

    def _req(self, url, data=None, headers=None, method=None):
        req = urllib.request.Request(url, data=data, headers=headers or {}, method=method)
        req.add_header('User-Agent', 'ssacme/1.0 (Shadowscope BBS)')
        try:
            r = urllib.request.urlopen(req, context=self.ctx, timeout=30)
            body, code, hdrs = r.read(), r.status, r.headers
        except urllib.error.HTTPError as e:
            body, code, hdrs = e.read(), e.code, e.headers
        if hdrs.get('Replay-Nonce'):
            self.nonce = hdrs['Replay-Nonce']
        ctype = hdrs.get('Content-Type', '')
        out = json.loads(body.decode()) if ('json' in ctype and body) else body
        return out, code, hdrs

    def _get(self, url):
        return self._req(url)

    def _new_nonce(self):
        self._req(self.dir['newNonce'], method='HEAD')

    def post(self, url, payload):
        """JWS-signed POST; payload None = POST-as-GET."""
        for attempt in range(3):
            if not self.nonce:
                self._new_nonce()
            prot = {'alg': 'RS256', 'nonce': self.nonce, 'url': url}
            if self.kid:
                prot['kid'] = self.kid
            else:
                prot['jwk'] = self.jwk
            p64 = _b64u(json.dumps(prot))
            pl64 = '' if payload is None else _b64u(json.dumps(payload))
            sig = rsa_sign_sha256(self.key, (p64 + '.' + pl64).encode())
            body = json.dumps({'protected': p64, 'payload': pl64, 'signature': _b64u(sig)}).encode()
            self.nonce = None
            out, code, hdrs = self._req(url, body, {'Content-Type': 'application/jose+json'})
            if code == 400 and isinstance(out, dict) and out.get('type', '').endswith('badNonce'):
                continue
            return out, code, hdrs
        return out, code, hdrs

    def account(self, email):
        payload = {'termsOfServiceAgreed': True}
        if email:
            payload['contact'] = ['mailto:' + email]
        out, code, hdrs = self.post(self.dir['newAccount'], payload)
        if code not in (200, 201):
            raise RuntimeError('account: %s %s' % (code, out))
        self.kid = hdrs['Location']

    def wait(self, url, until=('valid',), fail=('invalid',), tries=40):
        for _ in range(tries):
            out, code, _ = self.post(url, None)
            st = out.get('status') if isinstance(out, dict) else None
            if st in until:
                return out
            if st in fail:
                raise RuntimeError('ACME %s: %s' % (st, json.dumps(out)[:600]))
            time.sleep(3)
        raise RuntimeError('ACME timed out waiting for %s' % url)


def get_certificate(domain, email, acme_dir, cert_dir, staging=False, log=print):
    """Gets (or renews) a certificate.  Returns the fullchain path."""
    os.makedirs(acme_dir, exist_ok=True)
    os.makedirs(cert_dir, exist_ok=True)
    akf = os.path.join(cert_dir, 'account.key')
    dkf = os.path.join(cert_dir, 'domain.key')
    if not os.path.isfile(akf):
        log('Making account key (takes a few seconds)...')
        open(akf, 'w').write(key_to_pem(rsa_generate()))
    if not os.path.isfile(dkf):
        log('Making domain key (takes a few seconds)...')
        open(dkf, 'w').write(key_to_pem(rsa_generate()))
    akey = key_from_pem(open(akf).read())
    dkey = key_from_pem(open(dkf).read())

    acme = Acme(LE_STAGING if staging else LE_LIVE, akey, log)
    acme.account(email)
    order, code, hdrs = acme.post(acme.dir['newOrder'],
                                  {'identifiers': [{'type': 'dns', 'value': domain}]})
    if code != 201:
        raise RuntimeError('newOrder: %s %s' % (code, order))
    order_url = hdrs['Location']

    for az_url in order['authorizations']:
        az, _, _ = acme.post(az_url, None)
        if az.get('status') == 'valid':
            continue
        ch = [c for c in az['challenges'] if c['type'] == 'http-01'][0]
        token = ch['token']
        path = os.path.join(acme_dir, token)
        open(path, 'w').write(token + '.' + acme.thumbprint)
        log('Challenge file written: %s' % token)
        try:
            acme.post(ch['url'], {})
            acme.wait(az_url, until=('valid',), fail=('invalid',))
        finally:
            try:
                os.remove(path)
            except OSError:
                pass
        log('Domain %s verified' % domain)

    csr = make_csr(dkey, [domain])
    order, code, _ = acme.post(order['finalize'], {'csr': _b64u(csr)})
    order = acme.wait(order_url, until=('valid',), fail=('invalid',))
    pem, code, _ = acme.post(order['certificate'], None)
    if code != 200:
        raise RuntimeError('download cert: %s' % code)
    if isinstance(pem, bytes):
        pem = pem.decode()
    out = os.path.join(cert_dir, 'fullchain.pem')
    tmp = out + '.new'
    open(tmp, 'w').write(pem)
    os.replace(tmp, out)
    log('Certificate saved: %s' % out)
    return out


def cert_days_left(path):
    """Days until the certificate in path expires (None if unreadable)."""
    try:
        info = ssl._ssl._test_decode_cert(path)
        exp = ssl.cert_time_to_seconds(info['notAfter'])
        return (exp - time.time()) / 86400.0
    except Exception:
        return None
