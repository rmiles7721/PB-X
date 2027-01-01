/*
 * fedicore.cpp - see fedicore.hpp
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "fedicore.hpp"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include "ftnarc.hpp"
#include "mbedtls/base64.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/pk.h"
#include "mbedtls/rsa.h"
#include "mbedtls/sha256.h"
#include "pbx_rssfeed.hpp"
#include "pbx_settings.hpp"

typedef std::string S;
static S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static S trim(const S& s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == S::npos ? S() : s.substr(a, b - a + 1); }
static const char *PUBLIC = "https://www.w3.org/ns/activitystreams#Public";

bool fedi_test() { static const bool t = [] { const char *e = getenv("PBXFEDI_TEST"); return e && !strcmp(e, "1"); }(); return t; }

/* ------------------------------------------------------------------ */
/* settings and files                                                  */
/* ------------------------------------------------------------------ */

static bool goodHost(const S& h)
{
   if(h.empty() || h.size() > 253) return false;
   if(fedi_test()) { for(char c : h) if(!isalnum((unsigned char)c) && !strchr(".-:", c)) return false; return true; }
   bool letter = false;
   if(h.find('.') == S::npos || h[0] == '.' || h.back() == '.' || h.find("..") != S::npos) return false;
   for(char c : h.substr(h.rfind('.') + 1)) if(isalpha((unsigned char)c)) letter = true;       /* a number: an IP address */
   for(char c : h) if(!isalnum((unsigned char)c) && c != '.' && c != '-') return false;
   return letter;
}

static bool goodName(const S& n)
{
   if(n.empty() || n.size() > 64) return false;
   for(char c : n) if(!isalnum((unsigned char)c) && !strchr("_-.", c)) return false;
   return true;
}

bool fedi_handle(S s, S& name, S& host)
{
   s = low(trim(s));
   if(!s.empty() && (s[0] == '!' || s[0] == '@')) s.erase(0, 1);
   size_t a = s.find('@');
   if(a == S::npos) return false;
   name = s.substr(0, a); host = s.substr(a + 1);
   return goodName(name) && goodHost(host);
}

S FediCfg::base() const { return (fedi_test() ? "http://" : "https://") + host; }

FediCfg fedi_config(const PbxSettings& st, const S& boardName)
{
   FediCfg c;
   S on = st.get("Fediverse", "Enabled", "No");
   c.on = !on.empty() && strchr("YyTt1", on[0]);
   c.host = low(trim(st.get("Fediverse", "HostName", "")));
   if(c.host.empty()) c.host = low(trim(st.get("Web", "HostName", "")));
   c.name = low(trim(st.get("Fediverse", "Name", "")));
   if(c.name.empty()) for(char ch : boardName) if(isalnum((unsigned char)ch) && !(ch & 0x80) && c.name.size() < 30) c.name += char(tolower((unsigned char)ch));
   c.title = trim(st.get("Fediverse", "Title", ""));
   if(c.title.empty()) c.title = boardName;
   c.first = std::max(0, std::min(50, atoi(st.get("Fediverse", "FirstPosts", "10").c_str())));
   if(!goodHost(c.host)) c.wrong = "HostName must be the board's name on the web, like bbs.example.com, without a port";
   else if(!goodName(c.name)) c.wrong = "Name must be letters and digits";
   for(const S& l0 : st.getAll("Fediverse", "Follow"))
   {
      S l = trim(l0), n, h;
      if(l.empty()) continue;
      FediFollow f;
      f.area = atoi(l.c_str());
      size_t sp = l.find_first_of(" \t");
      S who = sp == S::npos ? S() : trim(l.substr(sp)), more;
      size_t s2 = who.find_first_of(" \t");
      if(s2 != S::npos) { more = low(trim(who.substr(s2))); who.erase(s2); }
      if(f.area < 1 || !fedi_handle(who, n, h) || (!more.empty() && more != "post" && more != "bridge")) { c.wrong = "Follow = " + l.substr(0, 80) + ": it is <area number> <name@host>, and the word post when callers may write there, or bridge for an echo"; continue; }
      f.handle = n + "@" + h;
      f.post = !more.empty();
      f.bridge = more == "bridge";
      for(const FediFollow& x : c.follow) if(x.handle == f.handle) c.wrong = f.handle + " is there twice";
      c.follow.push_back(f);
   }
   /* or one message would go to two places */
   for(const FediFollow& a : c.follow)
      for(const FediFollow& b : c.follow)
         if(a.post && a.handle != b.handle && a.area == b.area) c.wrong = "area " + std::to_string(a.area) + " is there twice: an area with the word post or bridge can only have one line";
   return c;
}

bool fedi_read(const S& path, S& s)
{
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return false;
   s.clear();
   char b[16384]; size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
   bool ok = !ferror(f);
   fclose(f);
   return ok;
}

bool fedi_write(const S& path, const S& s)
{
   S t = path + "$";
   FILE *f = fopen(t.c_str(), "wb");
   if(!f) return false;
   bool ok = fwrite(s.data(), 1, s.size(), f) == s.size();
   ok = fclose(f) == 0 && ok;
#ifdef _WIN32
   if(ok) remove(path.c_str());
#endif
   ok = ok && rename(t.c_str(), path.c_str()) == 0;
   if(!ok) remove(t.c_str());
   return ok;
}

bool fedi_same_name(FediCfg& c, const S& dir)
{
   S who;
   if(!fedi_read(dir + "ACTOR.TXT", who)) return true;
   who = trim(who);
   if(who == c.name + "@" + c.host) return true;
   c.wrong = "the board is " + who + " on the fediverse and that can't change, other servers know it by that name: put HostName and Name back";
   return false;
}

bool fedi_parse(const S& t, mj::Value& v)
{
   int depth = 0;
   bool in = false;
   for(size_t i = 0; i < t.size(); i++)
   {
      if(in) { if(t[i] == '\\') i++; else if(t[i] == '"') in = false; continue; }
      if(t[i] == '"') in = true;
      else if((t[i] == '[' || t[i] == '{') && ++depth > 200) return false;
      else if(t[i] == ']' || t[i] == '}') depth--;
   }
   return mj::parse(t, v);
}

static S field(S s) { for(char& c : s) if((unsigned char)c < 32) c = ' '; return s; }

bool fedi_load(const S& dir, std::vector<FediState>& v)
{
   v.clear();
   S t;
   if(!fedi_read(dir + "FOLLOWS.TXT", t)) return !ftn_exists(dir + "FOLLOWS.TXT") && !ftn_exists(dir + "FOLLOWS.TXT$");
   size_t p = 0;
   while(p < t.size())
   {
      size_t e = t.find('\n', p); if(e == S::npos) e = t.size();
      std::vector<S> f;
      S l = t.substr(p, e - p);
      p = e + 1;
      for(size_t a = 0;;) { size_t b = l.find('\t', a); f.push_back(l.substr(a, b == S::npos ? b : b - a)); if(b == S::npos) break; a = b + 1; }
      if(f.size() < 11 || f[0].empty()) continue;
      FediState s;
      s.handle = f[0]; s.area = atoi(f[1].c_str()); s.state = f[2]; s.asked = atoll(f[3].c_str()); s.first = f[4] == "1";
      s.actor = f[5]; s.inbox = f[6]; s.outbox = f[7]; s.followId = f[8]; s.keyId = f[9]; s.key = f[10];
      if(f.size() > 11) s.since = atoll(f[11].c_str());
      if(f.size() > 12) s.again = atoi(f[12].c_str());
      v.push_back(s);
   }
   return true;
}

bool fedi_save(const S& dir, const std::vector<FediState>& v)
{
   S t;
   for(const FediState& s : v)
      t += field(s.handle) + "\t" + std::to_string(s.area) + "\t" + s.state + "\t" + std::to_string(s.asked) + "\t" + (s.first ? "1" : "0") + "\t" +
           field(s.actor) + "\t" + field(s.inbox) + "\t" + field(s.outbox) + "\t" + field(s.followId) + "\t" + field(s.keyId) + "\t" + field(s.key) + "\t" + std::to_string(s.since) + "\t" + std::to_string(s.again) + "\n";
   return fedi_write(dir + "FOLLOWS.TXT", t);
}

/* ------------------------------------------------------------------ */
/* addresses                                                           */
/* ------------------------------------------------------------------ */

S fedi_url_host(const S& u)
{
   const S scheme = fedi_test() ? "http://" : "https://";
   if(u.compare(0, scheme.size(), scheme) != 0 || u.size() > 1000) return "";
   for(char c : u) if((unsigned char)c <= 32 || (unsigned char)c > 126 || strchr("\"<>\\^`{|}", c)) return "";
   S h = u.substr(scheme.size());
   h = low(h.substr(0, h.find_first_of("/?#")));
   return goodHost(h) ? h : "";
}

bool fedi_same_host(const S& url, const S& host)
{
   S h = fedi_url_host(url);
   return !h.empty() && !host.empty() && (h == host || (h.size() > host.size() + 1 && h.compare(h.size() - host.size() - 1, S::npos, "." + host) == 0));
}

/* ------------------------------------------------------------------ */
/* keys and signatures                                                 */
/* ------------------------------------------------------------------ */

static S b64(const unsigned char *d, size_t n)
{
   size_t l = 0;
   std::vector<unsigned char> o(n * 4 / 3 + 8);
   mbedtls_base64_encode(o.data(), o.size(), &l, d, n);
   return S((char *)o.data(), l);
}

struct Rng
{
   mbedtls_entropy_context e; mbedtls_ctr_drbg_context d; bool ok;
   Rng() { mbedtls_entropy_init(&e); mbedtls_ctr_drbg_init(&d); ok = mbedtls_ctr_drbg_seed(&d, mbedtls_entropy_func, &e, (const unsigned char *)"pbxfedi", 7) == 0; }
   ~Rng() { mbedtls_ctr_drbg_free(&d); mbedtls_entropy_free(&e); }
};
struct Key { mbedtls_pk_context k; Key() { mbedtls_pk_init(&k); } ~Key() { mbedtls_pk_free(&k); } };

static void sha(const S& s, unsigned char *o) { mbedtls_sha256((const unsigned char *)s.data(), s.size(), o, 0); }

S fedi_sha256_hex(const S& s)
{
   unsigned char h[32]; char x[3]; S o;
   sha(s, h);
   for(unsigned char c : h) { snprintf(x, sizeof x, "%02x", c); o += x; }
   return o;
}

S fedi_digest(const S& body) { unsigned char h[32]; sha(body, h); return "SHA-256=" + b64(h, 32); }

bool fedi_make_key(const S& dir, S& why)
{
   if(ftn_exists(dir + "BOARD.KEY")) return true;             /* never a second one: the first is known elsewhere */
   Rng r; Key k;
   std::vector<unsigned char> pem(8192);
   if(!r.ok || mbedtls_pk_setup(&k.k, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA)) ||
      mbedtls_rsa_gen_key(mbedtls_pk_rsa(k.k), mbedtls_ctr_drbg_random, &r.d, 2048, 65537) ||
      mbedtls_pk_write_key_pem(&k.k, pem.data(), pem.size())) { why = "can't make a key"; return false; }
   if(!fedi_write(dir + "BOARD.KEY", (const char *)pem.data())) { why = "can't write BOARD.KEY"; return false; }
   return true;
}

static bool ownKey(const S& dir, Key& k, Rng& r)
{
   S t;
   return r.ok && fedi_read(dir + "BOARD.KEY", t) &&
          mbedtls_pk_parse_key(&k.k, (const unsigned char *)t.c_str(), t.size() + 1, NULL, 0, mbedtls_ctr_drbg_random, &r.d) == 0;
}

S fedi_public_pem(const S& dir)
{
   Rng r; Key k;
   std::vector<unsigned char> pem(4096);
   if(!ownKey(dir, k, r) || mbedtls_pk_write_pubkey_pem(&k.k, pem.data(), pem.size())) return "";
   return (const char *)pem.data();
}

S fedi_pem_key(const S& pem)
{
   Key k;
   if(pem.size() > 8000 || mbedtls_pk_parse_public_key(&k.k, (const unsigned char *)pem.c_str(), pem.size() + 1)) return "";
   size_t bits = mbedtls_pk_get_bitlen(&k.k);
   if(!mbedtls_pk_can_do(&k.k, MBEDTLS_PK_RSA) || bits < 2048 || bits > 8192) return "";
   std::vector<unsigned char> d(4096);
   int n = mbedtls_pk_write_pubkey_der(&k.k, d.data(), d.size());                  /* at the end of the buffer */
   return n > 0 ? b64(d.data() + d.size() - n, size_t(n)) : S();
}

static const char *DAYS[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char *MONTHS[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

static long long utc(int y, int m, int d, int h, int mi, int s)
{
   if(y < 1970 || y > 9999 || m < 1 || m > 12 || d < 1 || d > 31) return 0;
   y -= m <= 2;
   long long era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
   return (era * 146097 + doe - 719468) * 86400 + h * 3600LL + mi * 60 + s;
}

S fedi_http_date(long long t)
{
   time_t x = time_t(t);
   struct tm g = *gmtime(&x);
   char b[64];
   snprintf(b, sizeof b, "%s, %02d %s %04d %02d:%02d:%02d GMT", DAYS[g.tm_wday], g.tm_mday, MONTHS[g.tm_mon], g.tm_year + 1900, g.tm_hour, g.tm_min, g.tm_sec);
   return b;
}

long long fedi_date(const S& s)
{
   int d, y, h, mi, se; char m[4];
   size_t c = s.find(',');
   if(c == S::npos || sscanf(s.c_str() + c + 1, " %2d %3s %4d %2d:%2d:%2d", &d, m, &y, &h, &mi, &se) != 6) return 0;
   for(int i = 0; i < 12; i++) if(!strcmp(m, MONTHS[i])) return utc(y, i + 1, d, h, mi, se);
   return 0;
}

bool fedi_sign(const FediCfg& c, const S& dir, const S& url, const S& body, std::vector<S>& hd, S& why)
{
   S host = fedi_url_host(url);
   if(host.empty()) { why = "not a secure address: " + url.substr(0, 100); return false; }
   size_t p = url.find('/', url.find("://") + 3);
   S target = p == S::npos ? "/" : url.substr(p, url.find('#') == S::npos ? S::npos : url.find('#') - p);
   S date = fedi_http_date(time(nullptr)), dig = body.empty() ? S() : fedi_digest(body);
   S text = S("(request-target): ") + (body.empty() ? "get " : "post ") + target + "\nhost: " + host + "\ndate: " + date;
   if(!body.empty()) text += "\ndigest: " + dig;
   Rng r; Key k;
   if(!ownKey(dir, k, r)) { why = "no key (BOARD.KEY)"; return false; }
   unsigned char h[32], sig[1024]; size_t n = 0;
   sha(text, h);
   if(mbedtls_pk_sign(&k.k, MBEDTLS_MD_SHA256, h, 32, sig, sizeof sig, &n, mbedtls_ctr_drbg_random, &r.d)) { why = "can't sign"; return false; }
   hd.push_back("Date: " + date);
   if(!body.empty()) { hd.push_back("Digest: " + dig); hd.push_back("Content-Type: application/activity+json"); }
   hd.push_back("Accept: application/activity+json");
   hd.push_back("Signature: keyId=\"" + c.keyId() + "\",algorithm=\"rsa-sha256\",headers=\"(request-target) host date" + (body.empty() ? "" : " digest") +
                "\",signature=\"" + b64(sig, n) + "\"");
   return true;
}

bool fedi_sig_parse(const S& h, FediSig& s)
{
   size_t i = 0;
   while(i < h.size())
   {
      while(i < h.size() && (h[i] == ' ' || h[i] == ',')) i++;
      size_t e = h.find('=', i);
      if(e == S::npos) break;
      S k = low(trim(h.substr(i, e - i))), v;
      i = e + 1;
      if(i < h.size() && h[i] == '"') { size_t q = h.find('"', i + 1); if(q == S::npos) return false; v = h.substr(i + 1, q - i - 1); i = q + 1; }
      else { size_t q = h.find(',', i); if(q == S::npos) q = h.size(); v = trim(h.substr(i, q - i)); i = q; }
      if(k == "keyid") s.keyId = v;
      else if(k == "algorithm") s.algorithm = low(v);
      else if(k == "headers") s.headers = low(v);
      else if(k == "signature") s.signature = v;
      else if(k == "created") s.created = atoll(v.c_str());
      else if(k == "expires") s.expires = atoll(v.c_str());
   }
   return !s.keyId.empty() && !s.signature.empty();
}

bool fedi_verify(const FediSig& s, const S& key, const S& method, const S& target, std::map<S, S>& h, const S& body, long long now, S& why)
{
   if(!s.algorithm.empty() && s.algorithm != "rsa-sha256" && s.algorithm != "hs2019") { why = "a signature of another kind"; return false; }
   S text;
   bool rt = false, host = false, dig = false, when = false;
   const long long early = 3600, late = 12 * 3600;
   auto inTime = [&](long long t) { return t > now - late && t < now + early; };
   size_t p = 0;
   while(p < s.headers.size())
   {
      size_t e = s.headers.find(' ', p); if(e == S::npos) e = s.headers.size();
      S n = s.headers.substr(p, e - p), v;
      p = e + 1;
      if(n.empty()) continue;
      if(n == "(request-target)") { v = low(method) + " " + target; rt = true; }
      else if(n == "(created)") { v = std::to_string(s.created); if(!inTime(s.created)) { why = "too old"; return false; } when = true; }
      else if(n == "(expires)") { v = std::to_string(s.expires); if(s.expires < now) { why = "too old"; return false; } }
      else
      {
         auto it = h.find(n);
         if(it == h.end()) { why = "a signed header is missing: " + n.substr(0, 40); return false; }
         v = it->second;
         if(n == "host") host = true;
         if(n == "digest") dig = true;
         if(n == "date") { if(!inTime(fedi_date(v))) { why = "too old"; return false; } when = true; }
      }
      text += (text.empty() ? "" : "\n") + n + ": " + v;
   }
   if(!rt || !host || !dig || !when) { why = "the signature doesn't cover enough"; return false; }
   {
      S d = h["digest"], want = fedi_digest(body);
      bool same = false;
      for(size_t a = 0; a < d.size();)                        /* there can be more than one */
      {
         size_t b = d.find(',', a); if(b == S::npos) b = d.size();
         S x = trim(d.substr(a, b - a));
         if(x.size() > 8 && low(x.substr(0, 8)) == "sha-256=" && x.substr(8) == want.substr(8)) same = true;
         a = b + 1;
      }
      if(!same) { why = "the text isn't what was signed"; return false; }
   }
   std::vector<unsigned char> der(key.size() + 4), sig(s.signature.size() + 4);
   size_t dn = 0, sn = 0;
   Key k;
   if(mbedtls_base64_decode(der.data(), der.size(), &dn, (const unsigned char *)key.data(), key.size()) ||
      mbedtls_pk_parse_public_key(&k.k, der.data(), dn)) { why = "no key for it"; return false; }
   if(mbedtls_base64_decode(sig.data(), sig.size(), &sn, (const unsigned char *)s.signature.data(), s.signature.size())) { why = "a broken signature"; return false; }
   unsigned char hash[32];
   sha(text, hash);
   if(mbedtls_pk_verify(&k.k, MBEDTLS_MD_SHA256, hash, 32, sig.data(), sn)) { why = "the signature is wrong"; return false; }
   return true;
}

/* ------------------------------------------------------------------ */
/* what pbxweb answers                                                 */
/* ------------------------------------------------------------------ */

S fedi_actor_json(const FediCfg& c, const S& dir)
{
   S pem = fedi_public_pem(dir);
   if(pem.empty()) return "";
   auto q = mj::quote;
   return "{\"@context\":[\"https://www.w3.org/ns/activitystreams\",\"https://w3id.org/security/v1\"],"
          "\"id\":" + q(c.actor()) + ",\"type\":\"Service\",\"preferredUsername\":" + q(c.name) + ",\"name\":" + q(c.title) +
          ",\"summary\":" + q("A bulletin board system") + ",\"url\":" + q(c.base() + "/") + ",\"inbox\":" + q(c.inbox()) +
          ",\"outbox\":" + q(c.base() + "/fedi/outbox") + ",\"followers\":" + q(c.base() + "/fedi/followers") +
          ",\"manuallyApprovesFollowers\":true,\"discoverable\":false,\"endpoints\":{\"sharedInbox\":" + q(c.inbox()) + "}"
          ",\"publicKey\":{\"id\":" + q(c.keyId()) + ",\"owner\":" + q(c.actor()) + ",\"publicKeyPem\":" + q(pem) + "}}";
}

S fedi_webfinger(const FediCfg& c, const S& resource)
{
   S r = low(resource), acct = c.name + "@" + c.host;
   if(r != "acct:" + acct && r != "acct:@" + acct && resource != c.actor()) return "";
   auto q = mj::quote;
   return "{\"subject\":" + q("acct:" + acct) + ",\"aliases\":[" + q(c.actor()) + "],\"links\":[{\"rel\":\"self\",\"type\":\"application/activity+json\",\"href\":" + q(c.actor()) + "}]}";
}

int fedi_inbox(const FediCfg&, const S& dir, const S& target, std::map<S, S>& h, const S& body, S& why)
{
   FediSig s;
   auto it = h.find("signature");
   if(it == h.end() || !fedi_sig_parse(it->second, s)) { why = "not signed"; return 401; }
   std::vector<FediState> v;
   if(!fedi_load(dir, v)) { why = "FOLLOWS.TXT is being written"; return 503; }
   const FediState *who = nullptr;
   for(const FediState& f : v) if(f.keyId == s.keyId) who = &f;
   if(!who) { why = "from somebody we don't follow"; return 403; }
   if(!fedi_verify(s, who->key, "POST", target, h, body, time(nullptr), why))
   {
      if(why == "the signature is wrong") fedi_write(dir + "NEWKEY.TXT", who->handle + "\n");       /* pbxfedi looks whether they have a new key */
      why = who->handle + ": " + why;
      return 401;
   }
   mj::Value a;
   if(!fedi_parse(body, a) || a["actor"].str() != who->actor) { why = who->handle + ": not something we understand"; return 400; }
   const S type = a["type"].str();
   FediPost p;
   /* votes and the like: most of what a busy community sends */
   if(type != "Accept" && type != "Reject" && !(type == "Announce" && fedi_announced(a, who->actor, p) != FEDI_NOTHING)) return 202;
   if(ftn_list_dir(dir + "IN").size() > 5000) { why = "too much is waiting: does pbxfedi run?"; return 503; }
   static std::atomic<unsigned> count(0);
   char n[60];
   snprintf(n, sizeof n, "%012lld%05u", (long long)time(nullptr), count++ % 100000);
   S sep(1, dir.back());
   if(!fedi_write(dir + "IN" + sep + n + ".AP", who->actor + "\n" + body)) { why = "can't write in DATA\\FEDI\\IN"; return 503; }
   return 202;
}

/* ------------------------------------------------------------------ */
/* posts                                                               */
/* ------------------------------------------------------------------ */

/* an address in the text only shows in a browser: put it behind the words.  A line
   end inside the words is one on a bulletin board (bbs-rs sends them so) */
static S words(const S& h)
{
   S o, href, seen;
   bool in = false;
   auto attr = [](const S& t, const char *k) {
      S l = low(t), n = S(" ") + k + "=";
      for(char& c : l) if(c == '\n' || c == '\t' || c == '\r') c = ' ';
      size_t a = l.find(n);
      if(a == S::npos) return S();
      a += n.size();
      if(a < t.size() && (t[a] == '"' || t[a] == '\'')) { size_t e = t.find(t[a], a + 1); return e == S::npos ? S() : t.substr(a + 1, e - a - 1); }
      return t.substr(a, t.find_first_of(" \t\r\n/>", a) - a);
   };
   for(size_t i = 0; i < h.size(); i++)
   {
      if(h[i] != '<')
      {
         if(h[i] == '\n')
         {
            size_t a = o.find_last_not_of(" \r\n"), b = h.find_first_not_of(" \r\n", i);
            bool afterTag = a == S::npos || o[a] == '>', beforeTag = b == S::npos || h[b] == '<';
            o += afterTag || beforeTag ? ' ' : '\1';
            continue;
         }
         o += h[i] == '\1' ? ' ' : h[i];
         if(in) seen += h[i];
         continue;
      }
      size_t e = h.find('>', i);
      if(e == S::npos) break;
      S t = h.substr(i, e - i + 1), n = low(t.substr(1, t.find_first_of(" \t\r\n/>", 2) - 1));
      i = e;
      if(n == "a") { href = attr(t, "href"); in = true; seen.clear(); continue; }
      if(n == "/a")
      {
         S bare = href.substr(0, href.find("://") == S::npos ? 0 : href.find("://") + 3), s2 = trim(seen);
         bool web = low(href).compare(0, 4, "http") == 0;
         bool same = s2 == href || bare + s2 == href || s2 + "/" == href || (!s2.empty() && (s2[0] == '@' || s2[0] == '#' || s2[0] == '!'));
         if(in && web && !same) o += " (" + href + ")";
         in = false;
         continue;
      }
      if(n == "img") { S alt = attr(t, "alt"), src = attr(t, "src"); o += " [picture: " + (alt.empty() ? S() : alt + " ") + src + "] "; continue; }
      o += t;
   }
   for(size_t p = 0; (p = o.find('\1', p)) != S::npos;) o.replace(p, 1, "<br>");
   return pbx_html_text(o);
}

static bool isPublic(const mj::Value& v)
{
   auto one = [](const S& s) { return s == PUBLIC || s == "as:Public" || s == "Public"; };
   for(const char *k : { "to", "cc" })
   {
      const mj::Value& x = v[k];
      if(x.type == mj::Value::String && one(x.s)) return true;
      for(const mj::Value& y : x.a) if(one(y.str())) return true;
   }
   return false;
}

static S idOf(const mj::Value& v)                    /* an address, a thing with one, or the first of a list */
{
   if(v.type == mj::Value::String) return v.s;
   if(v.type == mj::Value::Array) { for(const mj::Value& x : v.a) if(!idOf(x).empty()) return idOf(x); return ""; }
   return v["id"].type == mj::Value::String ? v["id"].s : v["href"].str();
}

/* https://host/u/alice, /users/alice, /@alice: alice@host.  Some servers have a number there (NodeBB: /uid/2): see number() */
static S person(const S& uri)
{
   S h = fedi_url_host(uri);
   if(h.empty()) return "";
   S n = uri.substr(0, uri.find_first_of("?#"));
   while(!n.empty() && n.back() == '/') n.pop_back();
   n = n.substr(n.rfind('/') + 1);
   if(!n.empty() && n[0] == '@') n.erase(0, 1);
   return goodName(n) ? n + "@" + h : h;
}

/* the address has no name in it, only a number */
static bool number(const S& from)
{
   const size_t at = from.find('@');
   return at == S::npos || from.find_first_not_of("0123456789") == at;
}

S fedi_actor_name(const mj::Value& a, const S& url)
{
   const S n = a["preferredUsername"].str(), h = fedi_url_host(url);
   return a["id"].str() == url && goodName(n) && !h.empty() ? n + "@" + h : S();
}

static S line(const S& s, size_t most)               /* one line, cut between letters */
{
   S o;
   for(char c : s) o += (unsigned char)c < 32 ? ' ' : c;
   o = trim(o);
   if(o.size() > most) { o.resize(most); while(!o.empty() && ((unsigned char)o.back() & 0xC0) == 0x80) o.pop_back(); if(!o.empty() && (unsigned char)o.back() >= 0xC0) o.pop_back(); }
   return o;
}

int fedi_announced(const mj::Value& a, const S& group, FediPost& p)
{
   if(a["type"].str() != "Announce" || idOf(a["actor"]) != group) return FEDI_NOTHING;
   const mj::Value *o = &a["object"], *outer = &a;
   S type = (*o)["type"].str();
   if(type == "Delete")
   {
      p.id = idOf((*o)["object"]);
      return fedi_url_host(p.id).empty() ? FEDI_NOTHING : FEDI_DELETE;
   }
   if(type == "Create") { outer = o; o = &(*o)["object"]; type = (*o)["type"].str(); }
   if(type != "Page" && type != "Note" && type != "Article" && type != "Question") return FEDI_NOTHING;
   if(!isPublic(*o) && !isPublic(*outer)) return FEDI_NOTHING;
   p.id = idOf((*o)["id"]);
   if(fedi_url_host(p.id).empty()) return FEDI_NOTHING;
   p.from = person(idOf((*o)["attributedTo"]));
   if(p.from.empty()) return FEDI_NOTHING;
   if(number(p.from)) p.actor = idOf((*o)["attributedTo"]);
   p.subject = line(pbx_html_text((*o)["name"].str()), 200);
   p.reply = idOf((*o)["inReplyTo"]);
   S html = (*o)["content"].str();
   if(html.size() > 200000) html.resize(200000);
   p.text = words(html);
   S warn = line(pbx_html_text((*o)["summary"].str()), 200);
   if((*o)["sensitive"].truthy()) p.text = "[Marked as sensitive" + (warn.empty() ? S() : ": " + warn) + "]\n\n" + p.text;
   const mj::Value& at = (*o)["attachment"];
   int n = 0;
   auto attached = [&](const mj::Value& x) {
      S u = x["href"].type == mj::Value::String ? x["href"].s : idOf(x["url"]);
      if(u.compare(0, 8, "https://") != 0 && u.compare(0, 7, "http://") != 0) return;
      if(n++ < 10 && u.size() < 500 && p.text.find(u) == S::npos) p.text += (p.text.empty() ? "" : "\n\n") + line(u, 500);
   };
   if(at.type == mj::Value::Object) attached(at);
   for(const mj::Value& x : at.a) attached(x);
   if(trim(p.text).empty() && p.subject.empty()) return FEDI_NOTHING;
   p.link = p.id;
   int y, mo, d, h, mi, se;
   if(sscanf((*o)["published"].str().c_str(), "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &se) == 6) p.when = utc(y, mo, d, h, mi, se);
   long long now = time(nullptr);
   if(p.when <= 0 || p.when > now) p.when = now;
   return FEDI_POST;
}

/* ------------------------------------------------------------------ */
/* what goes out                                                       */
/* ------------------------------------------------------------------ */

static bool goodId(const S& id) { return id.size() == 24 && id.find_first_not_of("0123456789abcdef") == S::npos; }

S fedi_post_url(const FediCfg& c, const S& id) { return c.base() + "/fedi/p/" + id; }

S fedi_post_id(const FediCfg& c, const S& url)
{
   const S b = c.base() + "/fedi/p/";
   return url.compare(0, b.size(), b) == 0 && goodId(url.substr(b.size())) ? url.substr(b.size()) : S();
}

S fedi_object_file(const S& dir, const S& id) { return goodId(id) ? dir + "P" + S(1, dir.back()) + id + ".AP" : S(); }

static S html(const S& s)
{
   S o;
   for(char c : s)
   {
      if(c == '&') o += "&amp;";
      else if(c == '<') o += "&lt;";
      else if(c == '>') o += "&gt;";
      else if(c == '\n') o += "<br>";
      else if((unsigned char)c >= 32) o += c;
   }
   return o;
}

static S isoTime(long long t)
{
   time_t x = time_t(t);
   struct tm g = *gmtime(&x);
   char b[40];
   strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &g);
   return b;
}

static S toWhom(const S& group) { return ",\"to\":[" + mj::quote(group) + "," + mj::quote(PUBLIC) + "],\"cc\":[],\"audience\":" + mj::quote(group); }
static const char *CONTEXT = "\"@context\":\"https://www.w3.org/ns/activitystreams\",";

/* one account for everybody here: the text says who wrote it */
static S object(const FediCfg& c, const FediOut& p)
{
   auto q = mj::quote;
   S o = "\"id\":" + q(fedi_post_url(c, p.id)) + ",\"type\":" + (p.reply.empty() ? "\"Page\"" : "\"Note\"") + ",\"attributedTo\":" + q(c.actor()) + toWhom(p.group);
   if(!p.reply.empty()) o += ",\"inReplyTo\":" + q(p.reply);
   if(!p.subject.empty()) o += ",\"name\":" + q(p.subject);
   return o + ",\"content\":" + q("<p>" + html(p.handle + " wrote on " + p.board) + ":</p><p>" + html(p.text) + "</p>") +
          ",\"mediaType\":\"text/html\",\"attachment\":[],\"sensitive\":false,\"published\":" + q(isoTime(p.when)) + "}";
}

S fedi_object_json(const FediCfg& c, const FediOut& p) { return S("{") + CONTEXT + object(c, p); }

S fedi_create_json(const FediCfg& c, const FediOut& p)
{
   return S("{") + CONTEXT + "\"id\":" + mj::quote(fedi_post_url(c, p.id) + "#create") + ",\"type\":\"Create\",\"actor\":" + mj::quote(c.actor()) + toWhom(p.group) +
          ",\"published\":" + mj::quote(isoTime(p.when)) + ",\"object\":{" + object(c, p) + "}";
}

S fedi_delete_json(const FediCfg& c, const S& id, const S& group)
{
   return S("{") + CONTEXT + "\"id\":" + mj::quote(fedi_post_url(c, id) + "#delete") + ",\"type\":\"Delete\",\"actor\":" + mj::quote(c.actor()) + toWhom(group) +
          ",\"object\":" + mj::quote(fedi_post_url(c, id)) + "}";
}

S fedi_tombstone_json(const FediCfg& c, const S& id)
{
   return S("{") + CONTEXT + "\"id\":" + mj::quote(fedi_post_url(c, id)) + ",\"type\":\"Tombstone\"}";
}
