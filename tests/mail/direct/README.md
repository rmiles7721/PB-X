# Direct delivery test rig (manual, needs root on Linux)

`rig.py` runs a fake DNS server (127.0.0.1:5353, sets the AD flag for the
"secure" names), SMTP servers mx1/mx2/mx3/mx1b on 127.0.0.1-4 port 2525 and an
HTTPS MTA-STS policy server on 127.0.0.1:8443. It needs `pip install dnslib
aiosmtpd`, certificates in `certs/` (a test CA, mx1, mx2 and mta-sts signed by
it) and these /etc/hosts lines:

    127.0.0.1 mx1.t.test mta-sts.sts.test mta-sts.stsbad.test mta-sts.stsname.test
    127.0.0.2 mx2.t.test
    127.0.0.3 mx3.t.test
    127.0.0.4 mx1b.t.test

Then a board with `Delivery = Direct`, `DnsServers = 127.0.0.1:5353`,
`CaFile = <the test CA>`, mail to user@<plain|opp|dane|dane2|danebad|danenotls|sts|stsbad|stsname|nullmx>.test,
and `PBX_TEST_SMTP_PORT=2525 PBX_TEST_HTTPS_PORT=8443 pbxmail send`.
Expected: plain (no TLS), opp (TLS), dane, dane2 (DANE-TA), sts sent;
danebad, danenotls, stsbad, stsname wait; nullmx is returned.
