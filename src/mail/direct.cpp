/*
 * direct.cpp - PB-X mail: delivering straight to the other system's mail
 * server (PBX.INI [Email] Delivery = Direct) instead of through a relay.
 *
 *   - the mail servers: MX records (RFC 5321 5.1), or the domain itself when
 *     it has none; a "null MX" (RFC 7505) means the domain takes no mail
 *   - DANE (RFC 7672): when the MX lookup and the server's TLSA records are
 *     DNSSEC-checked by the resolver, TLS is required and the server's
 *     certificate must match a TLSA record
 *   - MTA-STS (RFC 8461): when the domain publishes a policy in "enforce"
 *     mode, only its listed servers are used, with TLS and a certificate a
 *     trusted CA (CaFile) signed for that name
 *   - otherwise: STARTTLS when the server offers it, without checks
 *     (RFC 7435 opportunistic security), plain SMTP when it doesn't
 *
 * GPLv3, part of PB-X.
 */
#include "pbx_dbglog.hpp"
#include "mailcore.hpp"
#include "article.hpp"
#include "netconn.hpp"
#include "dns.hpp"
#include "proboard.hpp"
#include "pbx_platform.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
#include <cstdlib>

/* ------------------------------------------------------------ helpers */
/* the tests run the other side on other ports */
static int port_of(const char *env, int def) { const char *v = getenv(env); return v && atoi(v) > 0 ? atoi(v) : def; }

static std::string
domain_of(const std::string& addr)
{
   size_t at = addr.rfind('@');
   std::string d = at == std::string::npos ? "" : lower(trim(addr.substr(at + 1)));
   while(!d.empty() && (d.back() == '>' || d.back() == '.')) d.pop_back();
   return d;
}

static int
smtp_reply(NetConn& c, std::string& text)
{
   text.clear();
   std::string l;
   for(;;)
   {
      if(!c.readLine(l)) return -1;
      text += l + "\n";
      if(l.size() < 4 || l[3] != '-') break;
   }
   return atoi(l.c_str());
}

/* --------------------------------------------------------------- MX */
struct Mx { int pref; std::string host; };

/* false: couldn't look it up (try later); mx empty + nullMx: takes no mail */
static bool
find_mx(const std::string& domain, std::vector<Mx>& mx, bool& secure, bool& nullMx, std::string& err)
{
   mx.clear();
   nullMx = false;
   DnsAnswer a;
   if(!dns_query(domain, DNS_MX, a, err)) return false;
   secure = a.secure;
   if(a.rcode == 3) { err = domain + " doesn't exist"; nullMx = true; return true; }
   for(const DnsRR& r : a.rr)
   {
      std::string h = lower(r.text);
      if(h.empty() || h == ".") { if(a.rr.size() == 1) nullMx = true; continue; }
      mx.push_back({ r.pref, h });
   }
   if(nullMx) { err = domain + " takes no mail (null MX)"; return true; }
   std::stable_sort(mx.begin(), mx.end(), [](const Mx& x, const Mx& y) { return x.pref < y.pref; });
   if(mx.empty()) mx.push_back({ 0, domain });           /* no MX: the domain itself (RFC 5321 5.1) */
   return true;
}

/* ------------------------------------------------------------- DANE */
struct Tlsa { int usage, selector, mtype; std::vector<uint8_t> data; };

/* usable TLSA records for <mx>:25; secure = the resolver DNSSEC-checked them */
static bool
find_tlsa(const std::string& mx, std::vector<Tlsa>& out, bool& secure, std::string& err)
{
   out.clear();
   secure = false;
   DnsAnswer a;
   if(!dns_query("_25._tcp." + mx, DNS_TLSA, a, err)) return false;
   secure = a.secure;
   for(const DnsRR& r : a.rr)
   {
      if(r.rdata.size() < 4) continue;
      Tlsa t { r.rdata[0], r.rdata[1], r.rdata[2], std::vector<uint8_t>(r.rdata.begin() + 3, r.rdata.end()) };
      if((t.usage == 2 || t.usage == 3) && t.selector <= 1 && t.mtype <= 2) out.push_back(t);   /* RFC 7672 3.1 */
   }
   return true;
}

/* ---------------------------------------------------------- MTA-STS */
struct StsPolicy
{
   std::string mode;                 // enforce / testing / none ("" = no policy)
   std::vector<std::string> mx;      // patterns (*.example.com)
   long maxAge = 0;
   std::string id;
   time_t fetched = 0;
};

static std::string
sts_cache_path(const std::string& domain)
{
   std::string d = g_mail().workDir + "/MTASTS";
   pbx_mkdir(d.c_str());
   return d + "/" + domain + ".TXT";
}

static bool
parse_policy(const std::string& body, StsPolicy& p)
{
   p = StsPolicy();
   bool v = false;
   size_t i = 0;
   while(i < body.size())
   {
      size_t e = body.find('\n', i);
      std::string l = trim(body.substr(i, e == std::string::npos ? std::string::npos : e - i));
      i = e == std::string::npos ? body.size() : e + 1;
      size_t c = l.find(':');
      if(c == std::string::npos) continue;
      std::string k = lower(trim(l.substr(0, c))), val = trim(l.substr(c + 1));
      if(k == "version") v = val == "STSv1";
      else if(k == "mode") p.mode = lower(val);
      else if(k == "mx") p.mx.push_back(lower(val));
      else if(k == "max_age") p.maxAge = atol(val.c_str());
   }
   return v && (p.mode == "enforce" || p.mode == "testing" || p.mode == "none");
}

static bool
load_cached(const std::string& domain, StsPolicy& p)
{
   FILE *f = fopen(sts_cache_path(domain).c_str(), "rb");
   if(!f) return false;
   std::string d;
   char b[4096];
   size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0) d.append(b, n);
   fclose(f);
   /* first line: "<id> <fetched>" then the policy */
   size_t e = d.find('\n');
   if(e == std::string::npos) return false;
   char id[256] = "";
   long t = 0;
   if(sscanf(d.substr(0, e).c_str(), "%255s %ld", id, &t) != 2) return false;
   if(!parse_policy(d.substr(e + 1), p)) return false;
   p.id = id;
   p.fetched = time_t(t);
   return true;
}

static void
save_cached(const std::string& domain, const StsPolicy& p, const std::string& body)
{
   if(FILE *f = fopen(sts_cache_path(domain).c_str(), "wb"))
   {
      fprintf(f, "%s %ld\n", p.id.c_str(), long(p.fetched));
      fwrite(body.data(), 1, body.size(), f);
      fclose(f);
   }
}

/* GET https://mta-sts.<domain>/.well-known/mta-sts.txt; no redirects (RFC 8461 3.3) */
static bool
fetch_policy(const std::string& domain, std::string& body, std::string& err)
{
   std::string host = "mta-sts." + domain;
   FILE *ca = fopen(g_mail().caFile.c_str(), "rb");
   if(!ca) { err = "no CA list (" + g_mail().caFile + ") to check " + host; return false; }
   fclose(ca);
   NetConn c;
   if(!c.open(host, port_of("PBX_TEST_HTTPS_PORT", 443), true, 30, true, g_mail().caFile)) { err = c.error(); return false; }
   if(!c.writeAll("GET /.well-known/mta-sts.txt HTTP/1.0\r\nHost: " + host + "\r\nUser-Agent: PB-X pbxmail\r\nConnection: close\r\n\r\n"))
   { err = c.error(); return false; }
   std::string all;
   c.readAll(all);
   size_t h = all.find("\r\n\r\n");
   if(h == std::string::npos) { err = host + ": no HTTP reply"; return false; }
   std::string status = all.substr(0, all.find("\r\n"));
   if(status.find(" 200") == std::string::npos) { err = host + ": " + status; return false; }
   body = all.substr(h + 4);
   if(body.size() > 64 * 1024) { err = host + ": policy too big"; return false; }
   return true;
}

/* the domain's policy (mode "" when it has none); false: it has one but it
   couldn't be read, and no cached copy (RFC 8461 5: then treat as none) */
static void
find_policy(const std::string& domain, StsPolicy& p, std::string& note)
{
   p = StsPolicy();
   StsPolicy cached;
   bool haveCache = load_cached(domain, cached);
   bool cacheValid = haveCache && time(NULL) - cached.fetched < cached.maxAge;

   std::string err;
   DnsAnswer a;
   std::string id;
   if(dns_query("_mta-sts." + domain, DNS_TXT, a, err))
      for(const DnsRR& r : a.rr)
         if(r.text.compare(0, 7, "v=STSv1") == 0)
         {
            size_t i = r.text.find("id=");
            if(i != std::string::npos) { id = r.text.substr(i + 3); id = trim(id.substr(0, id.find(';'))); }
         }

   if(id.empty())
   {
      /* no TXT record: a cached policy still counts until it runs out (RFC 8461 3.3) */
      if(cacheValid) { p = cached; note = "MTA-STS (cached)"; }
      return;
   }
   if(cacheValid && cached.id == id) { p = cached; note = "MTA-STS"; return; }
   std::string body;
   if(fetch_policy(domain, body, err))
   {
      StsPolicy np;
      if(parse_policy(body, np))
      {
         np.id = id;
         np.fetched = time(NULL);
         if(np.maxAge > 31557600) np.maxAge = 31557600;
         save_cached(domain, np, body);
         p = np;
         note = "MTA-STS";
         return;
      }
      err = "mta-sts." + domain + ": the policy isn't valid";
   }
   mail_log("MTA-STS %s: %s", domain.c_str(), err.c_str());
   if(cacheValid) { p = cached; note = "MTA-STS (cached)"; }
}

static bool
sts_mx_ok(const StsPolicy& p, const std::string& mx)
{
   for(const std::string& pat : p.mx)
   {
      if(pat.compare(0, 2, "*.") == 0)
      {
         /* "*." matches exactly one label (RFC 8461 4.1) */
         std::string tail = pat.substr(1);
         if(mx.size() > tail.size() && mx.compare(mx.size() - tail.size(), tail.size(), tail) == 0
            && mx.find('.') == mx.size() - tail.size()) return true;
      }
      else if(pat == mx) return true;
   }
   return false;
}

/* ------------------------------------------------------- one server */
enum TlsNeed { TLS_TRY, TLS_DANE, TLS_PKIX };

/* 1 = sent, 0 = try the next server / later, -1 = refused for good (5xx) */
static int
try_server(const std::string& mx, TlsNeed need, const std::vector<Tlsa>& tlsa,
           const std::string& from, const std::string& to, const std::string& data, std::string& err, bool& unsure)
{
   NetConn c;
   if(!c.open(mx, port_of("PBX_TEST_SMTP_PORT", 25), false, 60)) { err = mx + ": " + c.error(); return 0; }
   std::string t, helo = g_mail().heloName.empty() ? g_mail().domain : g_mail().heloName;
   int perm = 0;
   auto cmd = [&](const std::string& s, int want) -> bool
   {
      if(!s.empty() && !c.writeLine(s)) { err = mx + ": " + c.error(); if(s == ".") unsure = true; return false; }
      int r = smtp_reply(c, t);
      if(s == "." && r < 200) unsure = true;
      if(r / 100 != want / 100)
      {
         err = mx + ": " + (s.empty() ? std::string("greeting") : s.substr(0, 40)) + ": " + (r < 0 ? c.error() : trim(t));
         if(r >= 500) perm = 1;
         return false;
      }
      return true;
   };
   if(!cmd("", 220)) return 0;          /* a 5xx greeting: another server may take it */
   if(!cmd("EHLO " + helo, 250))
   {
      perm = 0;
      if(!cmd("HELO " + helo, 250)) return 0;
      t.clear();
   }
   bool offers = lower(t).find("starttls") != std::string::npos;
   if(offers)
   {
      if(cmd("STARTTLS", 220))
      {
         bool verify = need == TLS_PKIX;
         if(!c.startTls(mx, verify, g_mail().caFile))
         {
            err = mx + ": " + c.error();
            return 0;
         }
         if(need == TLS_DANE)
         {
            bool ok = false;
            for(const Tlsa& x : tlsa) if(c.daneMatch(x.usage, x.selector, x.mtype, x.data, mx)) { ok = true; break; }
            if(!ok) { err = mx + ": certificate doesn't match its DANE (TLSA) records"; c.writeLine("QUIT"); return 0; }
         }
         if(!cmd("EHLO " + helo, 250)) return 0;
      }
      else if(need != TLS_TRY) return 0;   /* STARTTLS refused: go on without it when TLS isn't required */
   }
   else if(need != TLS_TRY)
   {
      err = mx + ": no STARTTLS, but " + (need == TLS_DANE ? "DANE" : "MTA-STS") + " requires TLS";
      c.writeLine("QUIT");
      return 0;
   }
   perm = 0;
   if(!cmd("MAIL FROM:<" + from + ">", 250)) return perm ? -1 : 0;
   if(!cmd("RCPT TO:<" + to + ">", 250)) return perm ? -1 : 0;
   if(!cmd("DATA", 354)) return perm ? -1 : 0;
   std::string body;
   size_t i = 0;
   while(i < data.size())
   {
      size_t e = data.find("\r\n", i);
      std::string l = data.substr(i, e == std::string::npos ? std::string::npos : e - i);
      if(!l.empty() && l[0] == '.') l = "." + l;
      body += l + "\r\n";
      if(e == std::string::npos) break;
      i = e + 2;
   }
   c.setDebugQuiet(true);
   bool w = c.writeAll(body);
   c.setDebugQuiet(false);
   if(!w || !cmd(".", 250)) return perm ? -1 : 0;
   c.writeLine("QUIT");
   return 1;
}

/* ------------------------------------------------------------ public */
static std::atomic<bool> g_dnsSet(false);
void direct_new_settings() { g_dnsSet = false; }

bool
direct_send(const std::string& from, const std::string& to, const std::string& data,
            std::string& err, bool& permanent, bool *unsure)
{
   permanent = false;
   if(!g_dnsSet) { dns_set_servers(g_mail().dnsServers); g_dnsSet = true; }
   std::string domain = domain_of(to);
   if(domain.empty()) { err = "bad address " + to; permanent = true; return false; }

   std::vector<Mx> mx;
   bool mxSecure = false, nullMx = false;
   if(!find_mx(domain, mx, mxSecure, nullMx, err)) return false;
   if(nullMx) { permanent = true; return false; }

   StsPolicy sts;
   std::string stsNote;
   if(g_mail().mtaSts) find_policy(domain, sts, stsNote);
   bool enforce = sts.mode == "enforce";

   std::string lastErr;
   bool anyTried = false;
   for(const Mx& m : mx)
   {
      TlsNeed need = TLS_TRY;
      std::vector<Tlsa> tlsa;
      if(g_mail().dane && mxSecure)
      {
         bool tsec = false;
         std::string e;
         if(!find_tlsa(m.host, tlsa, tsec, e)) { lastErr = m.host + ": TLSA lookup: " + e; continue; }
         if(tsec && !tlsa.empty()) need = TLS_DANE;      /* DANE takes priority over MTA-STS (RFC 8461 2) */
      }
      if(need != TLS_DANE && enforce)
      {
         if(!sts_mx_ok(sts, m.host)) { lastErr = m.host + " isn't in " + domain + "'s MTA-STS policy"; mail_log("MTA-STS %s: skipping %s", domain.c_str(), m.host.c_str()); continue; }
         need = TLS_PKIX;
      }
      anyTried = true;
      std::string e;
      bool maybe = false;
      int r = try_server(m.host, need, tlsa, from, to, data, e, maybe);
      const char *how = need == TLS_DANE ? "DANE" : need == TLS_PKIX ? "MTA-STS" : "opportunistic TLS";
      if(r == 1) { mail_log("direct: %s via %s (%s)", to.c_str(), m.host.c_str(), how); return true; }
      lastErr = e;
      if(r < 0) { permanent = true; err = e; return false; }
      if(maybe && unsure) { *unsure = true; err = e; return false; }
      mail_log("direct: %s via %s (%s): %s", to.c_str(), m.host.c_str(), how, e.c_str());
   }
   err = lastErr.empty() ? "no mail server for " + domain : lastErr;
   (void)anyTried;
   return false;
}

int
direct_check(const std::string& domainIn)
{
   dns_set_servers(g_mail().dnsServers);
   g_dnsSet = true;
   std::string domain = lower(trim(domainIn));
   if(domain.find('@') != std::string::npos) domain = domain_of(domain);
   printf("DNS servers:");
   for(auto& s : dns_servers()) printf(" %s", s.c_str());
   printf("\n");
   std::vector<Mx> mx;
   bool sec = false, nullMx = false;
   std::string err;
   if(!find_mx(domain, mx, sec, nullMx, err)) { printf("MX lookup failed: %s\n", err.c_str()); return 1; }
   if(nullMx) { printf("%s\n", err.c_str()); return 1; }
   printf("MX for %s (%s):\n", domain.c_str(), sec ? "DNSSEC-checked" : "not DNSSEC-checked");
   for(auto& m : mx)
   {
      printf("  %3d %s", m.pref, m.host.c_str());
      if(sec)
      {
         std::vector<Tlsa> t;
         bool ts = false;
         std::string e;
         if(find_tlsa(m.host, t, ts, e)) printf("   TLSA: %zu usable%s", t.size(), t.empty() ? "" : ts ? " (DNSSEC-checked: DANE applies)" : " (not checked: ignored)");
         else printf("   TLSA lookup failed: %s", e.c_str());
      }
      printf("\n");
   }
   StsPolicy p;
   std::string note;
   find_policy(domain, p, note);
   if(p.mode.empty()) printf("MTA-STS: no policy\n");
   else
   {
      printf("MTA-STS: mode %s, max_age %ld, id %s, servers:", p.mode.c_str(), p.maxAge, p.id.c_str());
      for(auto& x : p.mx) printf(" %s", x.c_str());
      printf("\n");
   }
   return 0;
}

/* ------------------------------------------------- the CA list's age */
void
direct_check_ca()
{
   if(!g_mail().direct || !g_mail().mtaSts) return;
   std::string problem;
   struct stat sb;
   if(stat(g_mail().caFile.c_str(), &sb) != 0) problem = "the CA list " + g_mail().caFile + " is missing";
   else
   {
      long days = long((time(NULL) - sb.st_mtime) / 86400);
      if(g_mail().caWarnDays > 0 && days > g_mail().caWarnDays)
         problem = "the CA list " + g_mail().caFile + " is " + std::to_string(days) + " days old";
   }
   /* what the updater (tools/pbxcaupd.py) said last: <CaFile>.STATUS "OK <time>" / "FAIL <time> <why>" */
   std::string status = g_mail().caFile + ".STATUS";
   if(FILE *f = fopen(status.c_str(), "rt"))
   {
      char l[512] = "";
      if(fgets(l, sizeof l, f) && strncmp(l, "FAIL", 4) == 0)
      {
         std::string why = trim(l);
         if(!problem.empty()) problem += "; ";
         problem += "the last update failed (" + why + ")";
      }
      fclose(f);
   }
   if(problem.empty()) return;
   mail_log("!CA list: %s", problem.c_str());

   /* tell the sysop, at most once a day */
   std::string stamp = g_mail().workDir + "/CAWARN.TXT";
   long last = 0;
   if(FILE *f = fopen(stamp.c_str(), "rt")) { if(fscanf(f, "%ld", &last) != 1) last = 0; fclose(f); }
   if(time(NULL) - last < 86400) return;
   std::string sysop = mail_find_user(cfg.sysopname);
   if(sysop.empty()) return;
   char date[64];
   time_t now = time(NULL);
   strftime(date, sizeof date, "%a, %d %b %Y %H:%M:%S +0000", gmtime(&now));
   std::vector<std::string> msg = {
      "From: PB-X pbxmail <postmaster@" + g_mail().domain + ">",
      "To: " + mail_address_of(sysop),
      "Subject: pbxmail: the CA list needs updating",
      std::string("Date: ") + date,
      "",
      "pbxmail delivers mail directly and checks MTA-STS certificates with the",
      "CA list in " + g_mail().caFile + ".",
      "",
      "Problem: " + problem + ".",
      "",
      "Run tools\\pbxcaupd.py (or the event that runs it) to update it. Until it",
      "is fixed, mail to domains with an MTA-STS policy may wait in the queue.",
   };
   std::string err;
   if(mail_deliver(msg, sysop, err))
   {
      if(FILE *f = fopen(stamp.c_str(), "wt")) { fprintf(f, "%ld\n", long(now)); fclose(f); }
   }
   else mail_log("!CA warning to %s: %s", sysop.c_str(), err.c_str());
}
