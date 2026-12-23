#!/usr/bin/env python3
# test rig for pbxmail direct delivery: DNS (127.0.0.1:5353), SMTP mx1/mx2/mx3 (:2525), HTTPS policy (:8443)
import sys, os, ssl, threading, socketserver, http.server, subprocess, time, asyncio
from dnslib import DNSRecord, RR, QTYPE, MX, TXT, A, RD
from dnslib.server import DNSServer, BaseResolver
from aiosmtpd.controller import Controller

D = os.path.dirname(os.path.abspath(__file__))
C = D + "/certs/"
OUT = D + "/got"
os.makedirs(OUT, exist_ok=True)

def sh(cmd): return subprocess.check_output(cmd, shell=True).decode().split()[0]
SPKI_MX1 = sh(f"openssl x509 -in {C}mx1.pem -noout -pubkey | openssl pkey -pubin -outform DER | sha256sum")
CA_DER = sh(f"openssl x509 -in {C}ca.pem -outform DER | sha256sum")

class TLSA(RD):
    def __init__(self, u, s, m, data): self.u, self.s, self.m, self.data = u, s, m, data
    def pack(self, buffer): buffer.append(bytes([self.u, self.s, self.m]) + self.data)

ZONE = {  # name: (secure, [records])
 "plain.test":      (False, [("MX", 10, "mx3.t.test")]),
 "opp.test":        (False, [("MX", 10, "mx1.t.test")]),
 "dane.test":       (True,  [("MX", 10, "mx1.t.test")]),
 "dane2.test":      (True,  [("MX", 10, "mx2.t.test")]),
 "danebad.test":    (True,  [("MX", 10, "mx1b.t.test")]),
 "danenotls.test":  (True,  [("MX", 10, "mx3.t.test")]),
 "sts.test":        (False, [("MX", 10, "mx1.t.test")]),
 "stsbad.test":     (False, [("MX", 10, "mx2.t.test")]),
 "stsname.test":    (False, [("MX", 10, "mx1b.t.test")]),
 "_mta-sts.stsname.test": (False, [("TXT", "v=STSv1; id=7")]),
 "nullmx.test":     (False, [("MX", 0, ".")]),
 "_mta-sts.sts.test":    (False, [("TXT", "v=STSv1; id=20261223")]),
 "_mta-sts.stsbad.test": (False, [("TXT", "v=STSv1; id=1")]),
 "_25._tcp.mx1.t.test":  (True,  [("TLSA", 3, 1, 1, SPKI_MX1)]),
 "_25._tcp.mx1b.t.test": (True,  [("TLSA", 3, 1, 1, "00" * 32)]),
 "_25._tcp.mx2.t.test":  (True,  [("TLSA", 2, 0, 1, CA_DER)]),
 "_25._tcp.mx3.t.test":  (True,  [("TLSA", 3, 1, 1, SPKI_MX1)]),
}

class Res(BaseResolver):
    def resolve(self, req, handler):
        q = req.q; name = str(q.qname).rstrip(".").lower(); t = QTYPE[q.qtype]
        rep = req.reply()
        if name not in ZONE:
            rep.header.rcode = 3 if not any(k.endswith("." + name) for k in ZONE) else 0
            return rep
        sec, recs = ZONE[name]
        rep.header.ad = 1 if sec else 0
        for r in recs:
            if r[0] != t: continue
            if t == "MX": rep.add_answer(RR(q.qname, QTYPE.MX, rdata=MX(r[2], r[1]), ttl=60))
            if t == "TXT": rep.add_answer(RR(q.qname, QTYPE.TXT, rdata=TXT(r[1]), ttl=60))
            if t == "TLSA": rep.add_answer(RR(q.qname, 52, rdata=TLSA(r[1], r[2], r[3], bytes.fromhex(r[4])), ttl=60))
        return rep

for proto in (False, True):
    DNSServer(Res(), port=5353, address="127.0.0.1", tcp=proto).start_thread()

class Handler:
    def __init__(self, tag): self.tag = tag
    async def handle_DATA(self, server, session, envelope):
        tls = "TLS" if session.ssl else "PLAIN"
        with open(f"{OUT}/{self.tag}-{int(time.time()*1000)}.eml", "w") as f:
            f.write(f"X-MX: {self.tag} {tls}\nX-To: {envelope.rcpt_tos}\n")
            f.write(envelope.content.decode("utf8", "replace"))
        return "250 OK"

ctrls = []
for tag, ip, cert in (("mx1", "127.0.0.1", "mx1"), ("mx2", "127.0.0.2", "mx2"), ("mx3", "127.0.0.3", None), ("mx1b", "127.0.0.4", "mx1")):
    ctx = None
    if cert:
        ctx = ssl.create_default_context(ssl.Purpose.CLIENT_AUTH)
        ctx.load_cert_chain(C + cert + ".chain.pem", C + cert + ".key")
    c = Controller(Handler(tag), hostname=ip, port=2525, tls_context=ctx, require_starttls=False, server_hostname=tag)
    c.start(); ctrls.append(c)

POL = {
 "mta-sts.sts.test":    "version: STSv1\nmode: enforce\nmx: mx1.t.test\nmax_age: 86400\n",
 "mta-sts.stsname.test": "version: STSv1\nmode: enforce\nmx: mx1b.t.test\nmax_age: 86400\n",
 "mta-sts.stsbad.test": "version: STSv1\nmode: enforce\nmx: mx1.t.test\nmax_age: 86400\n",
}
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        host = (self.headers.get("Host") or "").split(":")[0]
        body = POL.get(host)
        if self.path != "/.well-known/mta-sts.txt" or body is None:
            self.send_response(404); self.end_headers(); return
        self.send_response(200); self.send_header("Content-Type", "text/plain"); self.end_headers()
        self.wfile.write(body.encode())
    def log_message(self, *a): pass
httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 8443), H)
sctx = ssl.create_default_context(ssl.Purpose.CLIENT_AUTH); sctx.load_cert_chain(C + "sts.chain.pem", C + "sts.key")
httpd.socket = sctx.wrap_socket(httpd.socket, server_side=True)
threading.Thread(target=httpd.serve_forever, daemon=True).start()
print("rig up", flush=True)
while True: time.sleep(60)
