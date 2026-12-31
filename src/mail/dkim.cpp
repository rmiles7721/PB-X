/*
 * dkim.cpp - PB-X mail: DKIM signatures (RFC 6376; rsa-sha256, RFC 8301)
 *
 * Mail that leaves for the Internet is signed with the board's own key; the
 * other side finds the public half in DNS at <selector>._domainkey.<domain>.
 * relaxed/relaxed: survives servers that refold headers or trim blanks.
 *
 *   pbxmail dkimkey     makes the key and shows the DNS record
 *   pbxmail dkimcheck   compares the record in DNS with the key
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "mailcore.hpp"
#include "dns.hpp"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/pk.h"
#include "mbedtls/rsa.h"
#include "mbedtls/sha256.h"
#include "mbedtls/base64.h"
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <algorithm>

typedef std::string S;
static S lower(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }

static S b64(const unsigned char *d, size_t n)
{
   size_t l = 0;
   std::vector<unsigned char> o(n * 4 / 3 + 8);
   mbedtls_base64_encode(o.data(), o.size(), &l, d, n);
   return S((char *)o.data(), l);
}

/* RFC 6376 3.4.4: runs of blanks become one, none at a line's end, no empty lines at the end */
S
dkim_body(const S& body)
{
   S o;
   size_t end = 0;                                         /* where the last line with text ends */
   for(size_t p = 0; p < body.size(); )
   {
      size_t e = body.find('\n', p);
      if(e == S::npos) e = body.size();
      size_t start = o.size();
      bool sp = false;
      for(size_t i = p; i < e; i++)
      {
         char c = body[i];
         if(c == '\r' && i + 1 == e) continue;
         if(c == ' ' || c == '\t') { sp = true; continue; }
         if(sp) o += ' ';
         sp = false;
         o += c;
      }
      bool text = o.size() > start;
      o += "\r\n";
      if(text) end = o.size();
      p = e + 1;
   }
   o.resize(end);
   return o;
}

/* RFC 6376 3.4.2: name in lower case, unfolded, single blanks */
static S
relaxHeader(const S& h)
{
   size_t c = h.find(':');
   if(c == S::npos) return "";
   S n = lower(h.substr(0, c)), v;
   while(!n.empty() && (n.back() == ' ' || n.back() == '\t')) n.pop_back();
   bool sp = false;
   for(size_t i = c + 1; i < h.size(); i++)
   {
      char x = h[i];
      if(x == '\r' || x == '\n') continue;
      if(x == ' ' || x == '\t') { sp = true; continue; }
      if(sp && !v.empty()) v += ' ';
      sp = false;
      v += x;
   }
   return n + ":" + v;
}

namespace {
struct Rng
{
   mbedtls_entropy_context e;
   mbedtls_ctr_drbg_context d;
   bool ok;
   Rng() { mbedtls_entropy_init(&e); mbedtls_ctr_drbg_init(&d); ok = mbedtls_ctr_drbg_seed(&d, mbedtls_entropy_func, &e, (const unsigned char *)"pbxdkim", 7) == 0; }
   ~Rng() { mbedtls_ctr_drbg_free(&d); mbedtls_entropy_free(&e); }
};
struct Key
{
   mbedtls_pk_context k;
   Key() { mbedtls_pk_init(&k); }
   ~Key() { mbedtls_pk_free(&k); }
};
}

S dkim_header(const S& h) { return relaxHeader(h); }                   /* for netmailgate.cpp */

/* the message with its signature in front; unchanged when it can't be signed */
S
dkim_sign(const S& msg, const S& domain, const S& selector, const S& keyFile, S& err)
{
   Rng rng;
   Key key;
   int r;
   if(!rng.ok) { err = "no random numbers"; return msg; }
   if((r = mbedtls_pk_parse_keyfile(&key.k, keyFile.c_str(), NULL, mbedtls_ctr_drbg_random, &rng.d)) != 0)
   { err = "can't read the key " + keyFile; return msg; }
   if(!mbedtls_pk_can_do(&key.k, MBEDTLS_PK_RSA)) { err = "the key " + keyFile + " isn't an RSA key"; return msg; }

   /* CRLF lines, as they go over the wire */
   S m;
   for(size_t i = 0; i < msg.size(); i++)
   {
      if(msg[i] == '\n' && (m.empty() || m.back() != '\r')) m += '\r';
      m += msg[i];
   }
   size_t cut = m.find("\r\n\r\n");
   S head = cut == S::npos ? m : m.substr(0, cut + 2), body = cut == S::npos ? "" : m.substr(cut + 4);
   std::vector<S> h;
   for(size_t p = 0; p < head.size(); )
   {
      size_t e = head.find("\r\n", p);
      if(e == S::npos) e = head.size();
      S l = head.substr(p, e - p);
      if(!h.empty() && !l.empty() && (l[0] == ' ' || l[0] == '\t')) h.back() += "\r\n" + l;
      else if(!l.empty()) h.push_back(l);
      p = e + 2;
   }
   static const char *const want[] = { "from", "to", "cc", "subject", "date", "message-id", "reply-to", "in-reply-to", "references",
                                       "mime-version", "content-type", "content-transfer-encoding" };
   S names, data;
   bool from = false;
   for(const char *w : want)
      for(size_t i = h.size(); i-- > 0; )                  /* the last of a name first (5.4.2) */
         if(lower(h[i].substr(0, h[i].find_first_of(": \t"))) == w)
         {
            names += (names.empty() ? "" : ":") + S(w);
            data += relaxHeader(h[i]) + "\r\n";
            if(!strcmp(w, "from")) from = true;
         }
   if(!from) { err = "no From: line"; return msg; }
   names += ":from";                                       /* one more than there are: nobody can add a second From: */

   unsigned char bh[32], hh[32], sig[MBEDTLS_PK_SIGNATURE_MAX_SIZE];
   S cb = dkim_body(body);
   mbedtls_sha256((const unsigned char *)cb.data(), cb.size(), bh, 0);
   S f = "DKIM-Signature: v=1; a=rsa-sha256; c=relaxed/relaxed; d=" + domain + "; s=" + selector + ";\r\n"
         "\tt=" + std::to_string((long long)time(NULL)) + "; bh=" + b64(bh, 32) + ";\r\n"
         "\th=";
   size_t col = 11;
   for(size_t p = 0; p < names.size(); )
   {
      size_t e = names.find(':', p);
      if(e == S::npos) e = names.size(); else e++;
      if(col + e - p > 76) { f += "\r\n\t "; col = 9; }
      f += names.substr(p, e - p);
      col += e - p;
      p = e;
   }
   f += ";\r\n\tb=";
   data += relaxHeader(f);
   mbedtls_sha256((const unsigned char *)data.data(), data.size(), hh, 0);
   size_t n = 0;
   if((r = mbedtls_pk_sign(&key.k, MBEDTLS_MD_SHA256, hh, 32, sig, sizeof sig, &n, mbedtls_ctr_drbg_random, &rng.d)) != 0)
   { err = "signing failed (" + std::to_string(r) + ")"; return msg; }
   S b = b64(sig, n);
   for(size_t p = 0; p < b.size(); p += 72) f += (p ? "\r\n\t " : "") + b.substr(p, 72);
   return f + "\r\n" + m;
}

/* the message as it leaves; how = "Direct" / "Relay" */
S
dkim_outgoing(const S& msg, bool direct)
{
   if(g_mail().dkim == "No" || (g_mail().dkim == "Direct" && !direct) || g_mail().dkimSelector.empty()) return msg;
   struct stat sb;
   if(stat(g_mail().dkimKey.c_str(), &sb) != 0) return msg;  /* no key made yet */
   S err, o = dkim_sign(msg, g_mail().domain, g_mail().dkimSelector, g_mail().dkimKey, err);
   if(!err.empty()) mail_log("!DKIM: not signed: %s", err.c_str());
   return o;
}

static S
publicKey(S& err)
{
   Rng rng;
   Key key;
   unsigned char der[2000];
   if(mbedtls_pk_parse_keyfile(&key.k, g_mail().dkimKey.c_str(), NULL, mbedtls_ctr_drbg_random, &rng.d) != 0) { err = "no key in " + g_mail().dkimKey + " (run: pbxmail dkimkey)"; return ""; }
   int n = mbedtls_pk_write_pubkey_der(&key.k, der, sizeof der);
   if(n <= 0) { err = "can't get the public key"; return ""; }
   return b64(der + sizeof der - n, size_t(n));
}

int
dkim_make_key()
{
   struct stat sb;
   S err;
   if(stat(g_mail().dkimKey.c_str(), &sb) != 0)
   {
      printf("Making a 2048-bit key...\n");
      fflush(stdout);
      Rng rng;
      Key key;
      unsigned char pem[4000];
      if(!rng.ok || mbedtls_pk_setup(&key.k, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA)) != 0 ||
         mbedtls_rsa_gen_key(mbedtls_pk_rsa(key.k), mbedtls_ctr_drbg_random, &rng.d, 2048, 65537) != 0 ||
         mbedtls_pk_write_key_pem(&key.k, pem, sizeof pem) != 0) { fprintf(stderr, "Can't make a key\n"); return 1; }
      FILE *f = fopen(g_mail().dkimKey.c_str(), "wb");
      if(!f) { fprintf(stderr, "Can't write %s\n", g_mail().dkimKey.c_str()); return 1; }
#ifndef _WIN32
      chmod(g_mail().dkimKey.c_str(), 0600);
#endif
      fputs((char *)pem, f);
      fclose(f);
      memset(pem, 0, sizeof pem);
   }
   S p = publicKey(err);
   if(p.empty()) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
   printf("The private key is %s - keep it to yourself.\n\n"
          "Add this TXT record to the DNS of %s:\n\n"
          "Name:  %s._domainkey\n"
          "Value: v=DKIM1; k=rsa; p=%s\n\n"
          "Then run: pbxmail dkimcheck\n", g_mail().dkimKey.c_str(), g_mail().domain.c_str(), g_mail().dkimSelector.c_str(), p.c_str());
   S out = g_mail().workDir + "/DKIM.TXT";
   if(FILE *f = fopen(out.c_str(), "wt"))
   {
      fprintf(f, "%s._domainkey.%s  TXT  v=DKIM1; k=rsa; p=%s\n", g_mail().dkimSelector.c_str(), g_mail().domain.c_str(), p.c_str());
      fclose(f);
      printf("(The record is also in %s.)\n", out.c_str());
   }
   return 0;
}

int
dkim_check()
{
   S err, p = publicKey(err), name = g_mail().dkimSelector + "._domainkey." + g_mail().domain;
   if(p.empty()) { fprintf(stderr, "%s\n", err.c_str()); return 1; }
   dns_set_servers(g_mail().dnsServers);
   DnsAnswer a;
   if(!dns_query(name, DNS_TXT, a, err)) { printf("%s: %s\n", name.c_str(), err.c_str()); return 1; }
   for(DnsRR& rr : a.rr)
   {
      S t = rr.text;
      t.erase(std::remove_if(t.begin(), t.end(), [](char c) { return c == ' ' || c == '\t'; }), t.end());
      size_t at = t.find(";p=");
      if(at == S::npos) continue;
      S q = t.substr(at + 3);
      q = q.substr(0, q.find(';'));
      if(q == p) { printf("%s: the record matches the key.\n", name.c_str()); return 0; }
      printf("%s: the record holds another key.\n", name.c_str());
      return 1;
   }
   printf("%s: no DKIM record there yet.\n", name.c_str());
   return 1;
}
