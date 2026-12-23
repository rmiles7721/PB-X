#!/usr/bin/env python3
"""pbxcaupd.py - keeps PB-X's list of trusted certificate authorities up to date.

pbxmail uses this list (PBX.INI [Email] CaFile, default DATA\\CACERT.PEM) to
check the certificates of mail systems that publish an MTA-STS policy, when it
delivers mail directly.  This script downloads the current list (curl's copy
of Mozilla's trusted CAs, https://curl.se/docs/caextract.html), checks it
against its published SHA-256, and replaces the file only when it is good.

It writes <CaFile>.STATUS:  "OK <date>"  or  "FAIL <date> <why>".  pbxmail
reads that and the file's age, and emails the sysop when the list is missing,
too old (CaWarnDays) or the last update failed.

usage:  python pbxcaupd.py [CaFile]
        (default: DATA\\CACERT.PEM in the PB-X folder above this script's)
Run it from an event every week or so.  Standard Python 3 only.  GPLv3, PB-X.
"""
import hashlib, os, ssl, sys, time, urllib.request

URL = "https://curl.se/ca/cacert.pem"
SHA_URL = URL + ".sha256"
MIN_CERTS = 50


def now():
    return time.strftime("%Y-%m-%d %H:%M:%S")


def status(path, text):
    with open(path + ".STATUS", "w") as f:
        f.write(text + "\n")


def get(url):
    # the download itself is checked with this computer's own trusted list
    ctx = ssl.create_default_context()
    req = urllib.request.Request(url, headers={"User-Agent": "PB-X pbxcaupd"})
    with urllib.request.urlopen(req, context=ctx, timeout=60) as r:
        return r.read()


def main():
    if len(sys.argv) > 1:
        target = sys.argv[1]
    else:
        here = os.path.dirname(os.path.abspath(__file__))
        target = os.path.join(os.path.dirname(here), "DATA", "CACERT.PEM")
    try:
        pem = get(URL)
        want = get(SHA_URL).decode("ascii", "replace").split()[0].lower()
        got = hashlib.sha256(pem).hexdigest()
        if got != want:
            raise RuntimeError("checksum doesn't match (%s, expected %s)" % (got[:16], want[:16]))
        n = pem.count(b"-----BEGIN CERTIFICATE-----")
        if n < MIN_CERTS:
            raise RuntimeError("only %d certificates in the download" % n)
        tmp = target + ".new"
        with open(tmp, "wb") as f:
            f.write(pem)
        os.replace(tmp, target)
        status(target, "OK %s %d certificates" % (now(), n))
        print("pbxcaupd: %s updated, %d certificates" % (target, n))
        return 0
    except Exception as e:
        why = str(e).replace("\n", " ")[:300]
        try:
            status(target, "FAIL %s %s" % (now(), why))
        except OSError:
            pass
        print("pbxcaupd: update failed: %s" % why, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
