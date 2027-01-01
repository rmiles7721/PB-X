/*
 * netmailgate.cpp - PB-X mail: an email becomes a netmail
 *
 *   john.doe.1-229-426@<Domain>      John Doe at 1:229/426
 *   john.doe.1-229-426-5@<Domain>    ... at the point 1:229/426.5
 *
 * Only from the senders of PBX.INI [Email] NetmailFrom (one line each):
 *   NetmailFrom = me@gmail.com; Joe Sysop       the netmail is from Joe Sysop
 *
 * A From: line can say anything, so the message must carry a DKIM signature
 * (RFC 6376) of the sender's own domain that is right and that covers From, To
 * and Message-ID; the netmail address must be in To or Cc (a copy of an old
 * message can't be sent on to somebody else), the message a week old at most,
 * and each Message-ID counts once.  Everything else is refused.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "mailcore.hpp"
#include "article.hpp"
#include "dns.hpp"
#include "ftncfg.hpp"
#include "proboard.hpp"
#include "msgbase.hpp"
#include "pbx_platform.h"
#include "mbedtls/base64.h"
#include "mbedtls/pk.h"
#include "mbedtls/rsa.h"
#include "mbedtls/sha256.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

typedef std::string S;
S dkim_body(const S& body);                                        /* dkim.cpp */
S dkim_header(const S& h);
void pbx_ftn_signal(const char *name);                             /* msg.cpp */

static S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static S strip(const S& s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == S::npos ? S() : s.substr(a, b - a + 1); }

/* NetmailFrom: the name the netmail is from; "" = not one of them */
static S
allowed(const S& addr)
{
   for(const S& l : g_mail().netmailFrom)
   {
      size_t p = l.find_first_of(";,");
      if(low(strip(l.substr(0, p))) != low(addr) || addr.empty()) continue;
      S n = p == S::npos ? S() : strip(l.substr(p + 1));
      return n.empty() ? S(cfg.sysopname) : n;
   }
   return "";
}

bool
netmail_gate_address(const S& address, S& name, FtnAddr& to)
{
   if(g_mail().netmailFrom.empty()) return false;
   size_t at = address.rfind('@');
   if(at == S::npos || low(address.substr(at + 1)) != g_mail().domain) return false;
   S l = address.substr(0, at);
   size_t dot = l.rfind('.');
   if(dot == S::npos || dot == 0) return false;
   int v[4] = { 0, 0, 0, 0 }, n = 0;
   for(size_t i = dot + 1; i <= l.size(); )
   {
      size_t e = l.find('-', i); if(e == S::npos) e = l.size();
      if(n == 4 || e == i || e - i > 5) return false;
      for(size_t k = i; k < e; k++) if(!isdigit((unsigned char)l[k])) return false;
      v[n++] = atoi(l.substr(i, e - i).c_str());
      i = e + 1;
   }
   if(n < 3 || v[0] < 1 || *std::max_element(v, v + 4) > 32767) return false;
   to = FtnAddr(); to.zone = v[0]; to.net = v[1]; to.node = v[2]; to.point = v[3];
   name = strip(l.substr(0, dot));
   for(char& c : name) if(c == '.' || c == '_') c = ' ';
   if(name == low(name)) for(size_t i = 0; i < name.size(); i++) if(!i || name[i - 1] == ' ' || name[i - 1] == '-') name[i] = char(toupper((unsigned char)name[i]));
   return !strip(name).empty();
}

/* ------------------------------------------------------- DKIM, reading side */

static S
tag(const S& v, const char *name)
{
   for(size_t p = 0; p < v.size(); )
   {
      size_t e = v.find(';', p); if(e == S::npos) e = v.size();
      S t = v.substr(p, e - p);
      size_t q = t.find('=');
      if(q != S::npos && strip(t.substr(0, q)) == name) return strip(t.substr(q + 1));
      p = e + 1;
   }
   return "";
}
static S squeeze(S s) { s.erase(std::remove_if(s.begin(), s.end(), [](char c) { return isspace((unsigned char)c); }), s.end()); return s; }
static bool
unb64(const S& t, std::vector<unsigned char>& o)
{
   S s = squeeze(t);
   size_t n = 0;
   o.resize(s.size() + 4);
   if(mbedtls_base64_decode(o.data(), o.size(), &n, (const unsigned char *)s.data(), s.size())) return false;
   o.resize(n);
   return n > 0;
}

/* a right signature of domain (or one above it) over From, To and Message-ID? */
bool
dkim_verify(const std::vector<S>& lines, const S& domain, S& err)
{
   err = "it has no DKIM signature of " + domain;
   std::vector<S> h;
   size_t i = 0;
   for(; i < lines.size() && !lines[i].empty(); i++)
   {
      if((lines[i][0] == ' ' || lines[i][0] == '\t') && !h.empty()) h.back() += "\r\n" + lines[i];
      else h.push_back(lines[i]);
   }
   S raw;
   for(size_t k = i + 1; k < lines.size(); k++) raw += lines[k] + "\r\n";
   auto nameOf = [](const S& x) { return low(strip(x.substr(0, x.find(':')))); };
   int from = 0;
   for(const S& x : h) if(nameOf(x) == "from") from++;
   if(from != 1) { err = "it has " + std::to_string(from) + " From: lines"; return false; }
   for(const S& x : h)
   {
      if(nameOf(x) != "dkim-signature") continue;
      S v = x.substr(x.find(':') + 1);
      const S d = low(tag(v, "d")), s = tag(v, "s"), c = low(tag(v, "c")), names = low(squeeze(tag(v, "h")));
      const bool own = d == domain || (d.find('.') != S::npos && domain.size() > d.size() && domain.compare(domain.size() - d.size() - 1, S::npos, "." + d) == 0);
      if(!own || s.empty() || s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") != S::npos) continue;
      if(low(tag(v, "a")) != "rsa-sha256" || c != "relaxed/relaxed" || !tag(v, "l").empty()) { err = "its DKIM signature is of a kind that isn't read here"; continue; }
      const S xt = tag(v, "x");
      if(!xt.empty() && atoll(xt.c_str()) < (long long)time(nullptr)) { err = "its DKIM signature is too old"; continue; }
      bool covers = true;
      for(const char *w : { "from", "to", "message-id", "date", "subject" }) if((":" + names + ":").find(S(":") + w + ":") == S::npos) covers = false;
      if(!covers) { err = "its DKIM signature doesn't cover the headers"; continue; }
      unsigned char bh[32], hh[32];
      const S body = dkim_body(raw);
      mbedtls_sha256((const unsigned char *)body.data(), body.size(), bh, 0);
      std::vector<unsigned char> want, sig;
      if(!unb64(tag(v, "bh"), want) || want.size() != 32 || memcmp(want.data(), bh, 32)) { err = "its text was changed on the way (DKIM)"; continue; }
      if(!unb64(tag(v, "b"), sig)) continue;
      /* the headers named, each time the next one from below; then the signature itself with an empty b= */
      S data;
      std::vector<bool> used(h.size(), false);
      for(size_t p = 0; p < names.size(); )
      {
         size_t e = names.find(':', p); if(e == S::npos) e = names.size();
         const S w = names.substr(p, e - p);
         for(size_t k = h.size(); k-- > 0; ) if(!used[k] && nameOf(h[k]) == w) { used[k] = true; data += dkim_header(h[k]) + "\r\n"; break; }
         p = e + 1;
      }
      S me = x;
      for(size_t p = me.find(':'); p != S::npos; p = me.find(';', p + 1))
      {
         size_t q = p + 1;
         while(q < me.size() && isspace((unsigned char)me[q])) q++;
         if(q < me.size() && me[q] == 'b')
         {
            size_t z = q + 1;
            while(z < me.size() && isspace((unsigned char)me[z])) z++;
            if(z < me.size() && me[z] == '=') { size_t e = me.find(';', z); me.erase(z + 1, (e == S::npos ? me.size() : e) - z - 1); break; }
         }
      }
      data += dkim_header(me);
      mbedtls_sha256((const unsigned char *)data.data(), data.size(), hh, 0);
      dns_set_servers(g_mail().dnsServers);
      DnsAnswer a;
      S de;
      if(!dns_query(s + "._domainkey." + d, DNS_TXT, a, de)) { err = "\1" + S("the key of ") + d + " can't be looked up: " + de; return false; }
      for(DnsRR& rr : a.rr)
      {
         std::vector<unsigned char> key;
         const S k = tag(rr.text, "k");
         if((!k.empty() && k != "rsa") || !unb64(tag(rr.text, "p"), key)) continue;
         mbedtls_pk_context pk;
         mbedtls_pk_init(&pk);
         bool good = mbedtls_pk_parse_public_key(&pk, key.data(), key.size()) == 0 && mbedtls_pk_can_do(&pk, MBEDTLS_PK_RSA) && mbedtls_pk_get_bitlen(&pk) >= 1024 &&
                     mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hh, 32, sig.data(), sig.size()) == 0;
         mbedtls_pk_free(&pk);
         if(good) { err.clear(); return true; }
      }
      err = "its DKIM signature isn't right";
   }
   return false;
}

/* ------------------------------------------------------------- the message */

static bool
seenBefore(const S& id)
{
   const S fn = g_mail().workDir + "/NETGATE.TXT";
   const long now = long(time(nullptr));
   std::vector<S> keep;
   bool seen = false;
   if(FILE *f = fopen(fn.c_str(), "rt"))
   {
      char b[600];
      while(fgets(b, sizeof b, f))
      {
         char *sp = strchr(b, ' ');
         if(!sp || now - atol(b) > 30L * 86400) continue;
         if(strip(sp + 1) == id) seen = true;
         keep.push_back(strip(b));
      }
      fclose(f);
   }
   if(seen) return true;
   keep.push_back(std::to_string(now) + " " + id);
   if(FILE *f = fopen(fn.c_str(), "wt")) { for(const S& l : keep) fprintf(f, "%s\n", l.c_str()); fclose(f); }
   return false;
}

static void
tellSender(const S& to, const S& subj, const S& why)
{
   S err, from = "mailer-daemon@" + g_mail().domain;
   bool perm;
   S head = "From: " + g_mail().domain + " <" + from + ">\r\nTo: <" + to + ">\r\nSubject: Netmail not sent: " + encode_words(subj) + "\r\nDate: " + format_date(time(nullptr)) +
            "\r\nMessage-ID: <gate." + std::to_string((long long)time(nullptr)) + "." + std::to_string(rand()) + "@" + g_mail().domain + ">\r\nAuto-Submitted: auto-replied\r\n";
   if(!smtp_send(from, { to }, mail_mime(head, { "Your netmail was not sent:", "", why }, {}), err, perm)) mail_log("!netmail gate: can't tell %s: %s", to.c_str(), err.c_str());
}

/* 1 = taken care of, 0 = refused, -1 = try again later */
int
netmail_gate(const std::vector<S>& lines, const S& rcpt)
{
   Article a;
   a.parse(lines);
   S fn, from, name;
   mail_name_addr(decode_words(a.get("From")), fn, from);
   from = low(strip(from));
   const S as = allowed(from);
   if(as.empty()) { mail_log("netmail gate: %s from %s refused: not in NetmailFrom", rcpt.c_str(), from.c_str()); return 0; }
   FtnAddr to;
   if(!netmail_gate_address(rcpt, name, to)) return 0;
   S err;
   if(!dkim_verify(lines, from.substr(from.rfind('@') + 1), err))
   {
      const bool later = !err.empty() && err[0] == '\1';
      mail_log("netmail gate: %s from %s %s: %s", rcpt.c_str(), from.c_str(), later ? "waits" : "refused", err.c_str() + later);
      return later ? -1 : 0;
   }
   const S id = strip(a.get("Message-ID"));
   if(low(a.get("To") + "," + a.get("Cc")).find(low(rcpt)) == S::npos) { mail_log("netmail gate: %s from %s refused: it isn't in To or Cc", rcpt.c_str(), from.c_str()); return 0; }
   const time_t sent = parse_date(a.get("Date")), now = time(nullptr);
   if(id.empty() || sent < now - 7 * 86400 || sent > now + 86400) { mail_log("netmail gate: %s from %s refused: old, or without date or Message-ID", rcpt.c_str(), from.c_str()); return 0; }

   const S subj = strip(decode_words(a.get("Subject")));
   FtnConfig c;
   std::lock_guard<std::mutex> g(g_pbLock);
   if(!c.load(syspath) || c.netmailArea < 1) { mail_log("!netmail gate: no FTN.INI, or no netmail area in it"); return 0; }
   to.domain = c.domainFor(to.zone);
   if(c.isOurs(to)) { tellSender(from, subj, to.str() + " is this BBS."); return 1; }
   if(!c.routeFor(to)) { tellSender(from, subj, "There is no link for zone " + std::to_string(to.zone) + ", so " + to.str() + " can't be reached."); return 1; }
   if(seenBefore(id + " " + low(rcpt))) { mail_log("netmail gate: %s from %s: had it already", rcpt.c_str(), from.c_str()); return 1; }
   bool other;
   std::vector<S> text = article_text(a, other);
   while(!text.empty() && strip(text.back()).empty()) text.pop_back();
   if(other) { text.push_back(""); text.push_back("(Attached files can't go with a netmail and were left out.)"); }
   S body;
   for(const S& l : text) body += utf8_to_cp437(l) + "\r";
   Message msg;
   long n = 0;
   if(msg.setArea(c.netmailArea))
   {
      const FtnAddr me = c.akaFor(to);
      snprintf(msg.from, sizeof msg.from, "%s", as.c_str());
      snprintf(msg.to, sizeof msg.to, "%s", utf8_to_cp437(name).substr(0, 35).c_str());
      snprintf(msg.subj, sizeof msg.subj, "%s", utf8_to_cp437(subj.empty() ? S("(no subject)") : subj).substr(0, 65).c_str());
      msg.postDate.today(); msg.postTime.now();
      msg.attr = MSGATTR_PRIVATE | MSGATTR_LOCAL | MSGATTR_NETMAIL;
      msg.origZone = me.zone; msg.origNet = me.net; msg.origNode = me.node; msg.origPoint = me.point;
      msg.destZone = to.zone; msg.destNet = to.net; msg.destNode = to.node; msg.destPoint = to.point;
      if(FILE *f = fopen(pbx_msgtmp.c_str(), "wb")) { fwrite(body.data(), 1, body.size(), f); fclose(f); }
      n = msg.msgBase()->appendMsg(msg);
      remove(pbx_msgtmp.c_str());
      msg.msgBase()->close();
   }
   if(n < 1) { mail_log("!netmail gate: the netmail area can't be written"); tellSender(from, subj, "The BBS could not store it.  Please send it again later."); return 1; }
   mail_log("netmail gate: %s -> netmail #%ld from %s to %s at %s", from.c_str(), n, as.c_str(), msg.to, to.str().c_str());
   pbx_ftn_signal("FTNPOST.SEM");
   return 1;
}
