/*
 * pbx_2fa.cpp - PB-X: two-factor login with an authenticator app (TOTP,
 * RFC 6238: 6 digits, 30 seconds, HMAC-SHA1), built in
 *
 *   PBX.INI [Login] TwoFactor = Off       (default: nobody is asked)
 *                             = Optional  (callers turn it on with 85)
 *                             = Required  (callers at TwoFactorLevel and up
 *                                          must set it up at their next login)
 *                   TwoFactorLevel = 0
 *   menu function 85: set up (a QR code + the key for the app, then a code to
 *                     confirm) or turn off (needs a code; not when Required)
 * At login, after the password: the caller's code (3 tries, then hung up).
 * Not asked for rlogin (BBS links / door servers) or the local console.
 * The secret is in DATA\USERX\<n>.INI (TwoFactorKey).  Prompts 482-491, 988.
 */
#include "proboard.hpp"
#include "pbx_platform.h"
#include "pbx_msgc.hpp"
#include "pbx_settings.hpp"
#include "session.hpp"
#include "qrcodegen.h"
#include "mbedtls/md.h"
#include <string>
#include <cstring>
#include <cstdio>
#include <ctime>
#include <random>

std::string pbx_userx_get(const std::string& key, const std::string& def);
void pbx_userx_set(const std::string& key, const std::string& value);

static const char B32[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";

static std::string
b32enc(const unsigned char *d, size_t n)
{
   std::string o;
   unsigned buf = 0;
   int bits = 0;
   for(size_t i = 0; i < n; i++)
   {
      buf = (buf << 8) | d[i];
      bits += 8;
      while(bits >= 5) { o += B32[(buf >> (bits - 5)) & 31]; bits -= 5; }
   }
   if(bits > 0) o += B32[(buf << (5 - bits)) & 31];
   return o;
}

static std::string
b32dec(const std::string& s)
{
   std::string o;
   unsigned buf = 0;
   int bits = 0;
   for(char c : s)
   {
      const char *p = strchr(B32, toupper((unsigned char)c));
      if(!p || !*p) continue;
      buf = (buf << 5) | unsigned(p - B32);
      bits += 5;
      if(bits >= 8) { o += char((buf >> (bits - 8)) & 0xFF); bits -= 8; }
   }
   return o;
}

static int
totp(const std::string& key, long long step)
{
   unsigned char msg[8];
   for(int i = 7; i >= 0; i--) { msg[i] = (unsigned char)(step & 0xFF); step >>= 8; }
   unsigned char h[20];
   const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
   if(!md || mbedtls_md_hmac(md, (const unsigned char *)key.data(), key.size(), msg, 8, h) != 0) return -1;
   int off = h[19] & 0x0F;
   unsigned v = ((h[off] & 0x7F) << 24) | (h[off + 1] << 16) | (h[off + 2] << 8) | h[off + 3];
   return int(v % 1000000u);
}

/* the code for now, the step before or the step after (clocks drift) */
static bool
code_ok(const std::string& secretB32, const std::string& in)
{
   if(in.size() != 6) return false;
   for(char c : in) if(!isdigit((unsigned char)c)) return false;
   int want = atoi(in.c_str());
   std::string key = b32dec(secretB32);
   long long step = (long long)time(NULL) / 30;
   for(long long s = step - 1; s <= step + 1; s++) if(totp(key, s) == want) return true;
   return false;
}

static std::string
url_enc(const std::string& s)
{
   std::string o;
   for(unsigned char c : s)
   {
      if(isalnum(c) || c == '-' || c == '.' || c == '_') o += char(c);
      else { char b[4]; snprintf(b, sizeof b, "%%%02X", c); o += b; }
   }
   return o;
}

/* the QR code for the text, if the screen has room for it, for two lines of text above it and for the question below it */
static bool
make_qr(const std::string& text, uint8_t *qr)
{
   uint8_t tmp[qrcodegen_BUFFER_LEN_MAX];
   if(!qrcodegen_encodeText(text.c_str(), tmp, qr, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX,
                            qrcodegen_Mask_AUTO, true)) return false;
   int n = qrcodegen_getSize(qr) + 2;                          /* with the quiet zone */
   return n <= pbx_mc_cols() - 2 && (n + 1) / 2 + 3 <= pbx_mc_rows();
}

/* in half blocks (two rows a line), black on white; the cursor stays behind the last line, the question begins with a new one */
static void
show_qr(const uint8_t *qr)
{
   int n = qrcodegen_getSize(qr), q = 1;                       /* quiet zone */
   for(int y = -q; y < n + q; y += 2)
   {
      std::string line = "  ";
      for(int x = -q; x < n + q; x++)
      {
         bool top = x >= 0 && y >= 0 && x < n && y < n && qrcodegen_getModule(qr, x, y);
         bool bot = x >= 0 && y + 1 >= 0 && x < n && y + 1 < n && qrcodegen_getModule(qr, x, y + 1);
         /* white = blank module; the block characters paint the dark ones */
         line += char(top && bot ? ' ' : top ? '\xDC' : bot ? '\xDF' : '\xDB');
      }
      io.fullcolor(0x0F);
      pbx_mc_raw(line);
      io.fullcolor(7);
      if(y + 2 < n + q) io << "\r\n";
   }
}

static bool
ask_code(const std::string& secret, int tries)
{
   for(int i = 0; i < tries; i++)
   {
      std::string in = pbx_mc_ask(S_TFA_ASK_CODE, 6, "");
      if(in.empty()) return false;
      if(code_ok(secret, in)) return true;
      io << S_TFA_WRONG;
   }
   return false;
}

static void
setup()
{
   std::random_device rd;
   unsigned char raw[10];                              /* 80 bits, as Google Authenticator: the QR code fits a 25-line screen */
   for(auto& b : raw) b = (unsigned char)(rd() & 0xFF);
   std::string secret = b32enc(raw, sizeof raw);
   std::string issuer = cfg.bbsname[0] ? cfg.bbsname : "PB-X";
   std::string uri = "otpauth://totp/" + url_enc(issuer) + ":" + url_enc(user.name) + "?secret=" + secret
                   + "&issuer=" + url_enc(issuer);   /* 6 digits, 30 seconds: the defaults */
   pbx_mc_cls();
   std::string spaced;
   for(size_t i = 0; i < secret.size(); i++) { if(i && i % 4 == 0) spaced += ' '; spaced += secret[i]; }
   pbx_mc_info({ spaced, issuer, user.name });
   uint8_t qr[qrcodegen_BUFFER_LEN_MAX];
   if(ansi_mode && !pbx_petscii && make_qr(uri, qr)) { io << S_TFA_SETUP; show_qr(qr); }
   else io << S_TFA_SETUP_KEY;
   if(!ask_code(secret, 3)) { io << S_TFA_NOT_ON; return; }
   pbx_userx_set("TwoFactorKey", secret);
   LOG(1, "Two-factor login turned on");
   io << S_TFA_ON;
}

static void
settings(std::string& mode, int& level)
{
   PbxSettings st;
   st.load(syspath);
   mode = st.get("Login", "TwoFactor", "Off");
   level = atoi(st.get("Login", "TwoFactorLevel", "0").c_str());
}

static bool required_for_me(const std::string& mode, int level) { return !strcasecmp(mode.c_str(), "Required") && user.level >= level; }

/* the web login (pbxweb): 0 no code needed, 1 needed, 2 required but not set up yet */
int
pbx_2fa_state()
{
   std::string mode;
   int level;
   settings(mode, level);
   if(!strcasecmp(mode.c_str(), "Off")) return 0;
   if(!pbx_userx_get("TwoFactorKey", "").empty()) return 1;
   return required_for_me(mode, level) ? 2 : 0;
}
bool
pbx_2fa_code_ok(const std::string& code) { return code_ok(pbx_userx_get("TwoFactorKey", ""), code); }

/* function 85: set up / turn off */
void
pbx_2fa_menu(char *)
{
   std::string mode;
   int level;
   settings(mode, level);
   if(!strcasecmp(mode.c_str(), "Off")) { io << S_TFA_DISABLED; return; }
   std::string key = pbx_userx_get("TwoFactorKey", "");
   if(key.empty()) { setup(); return; }
   if(required_for_me(mode, level)) { io << S_TFA_IS_REQUIRED; return; }
   io << S_TFA_ASK_OFF;
   if(!io.ask(0)) return;
   if(!ask_code(key, 3)) return;
   pbx_userx_set("TwoFactorKey", "");
   LOG(1, "Two-factor login turned off");
   io << S_TFA_OFF;
}

/* at login, after the password */
void
pbx_2fa_login()
{
   std::string mode;
   int level;
   settings(mode, level);
   if(!strcasecmp(mode.c_str(), "Off")) return;
   if(!io.baud) return;                                         /* the local console */
   if(pbx_session_console && !strcmp(pbx_session_console->protocol(), "rlogin")) return;
   std::string key = pbx_userx_get("TwoFactorKey", "");
   if(key.empty())
   {
      if(!required_for_me(mode, level)) return;
      io << "\n\n" << S_TFA_MUST_SETUP;
      setup();
      if(pbx_userx_get("TwoFactorKey", "").empty()) { LOG(1, "Two-factor login required but not set up: hanging up"); exit_proboard(); }
      return;
   }
   io << "\n";
   if(ask_code(key, 3)) return;
   LOG(1, "Two-factor login failed: hanging up");
   io << S_HANGING_UP << "\n\xFF";
   sleep(2);
   exit_proboard();
}
