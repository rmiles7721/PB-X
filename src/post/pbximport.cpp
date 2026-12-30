/*
 * pbximport - brings a Mystic BBS 1.12 (A49) board's data into PB-X (docs/IMPORT.md)
 *
 *   pbximport [-D<dir>] users <Mystic's folder> [-n] [--replace] [--offline] [--theme <mystic>=<PB-X>]...
 *   pbximport [-D<dir>] messages <Mystic's folder> ...       (import_messages.cpp)
 *
 * users: the callers, with their number, statistics, settings, signature, mail
 * forwarding, two-factor key and password.  Mystic's files are only read.
 * The PB-X user files are made anew: they may hold nobody but the sysop, or
 * --replace is given.  What was there is kept in DATA\USERBAK\<date>.
 *   -n         says what it would do
 *   --offline  pbxd is stopped: somebody ONLINE.PRO still shows is left over
 *
 * Nothing it prints or logs holds an address, a birth date or a password.
 *
 * Part of PB-X (GPLv3).
 */
#define Use_MsgBase
#include "pbx_dbglog.hpp"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "proboard.hpp"
#include "session.hpp"
#include "bbsdata.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_themes.hpp"
#include "pbx_version.h"
#include "pbximport.hpp"

typedef std::string S;
namespace fs = std::filesystem;

void
say(const char *fmt, ...)
{
   char b[1024];
   va_list ap;
   va_start(ap, fmt);
   vsnprintf(b, sizeof b, fmt, ap);
   va_end(ap);
   printf("%s\n", b);
   fflush(stdout);
   LOG(1, "%s", b);
}

S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
bool there(const S& p) { std::error_code ec; return fs::exists(p, ec); }

/* ------------------------------------------- Mystic's users.dat (records.112 RecUser) */
static const size_t REC = 1536;
enum { M_LOCKED = 1, M_NORATIO = 2, M_DELETED = 4, M_NOKILL = 8, M_NOLAST = 0x10, M_QWKNET = 0x100 };

struct MUser
{
   const unsigned char *r;
   int id;
   S handle, real;
   S str(int o, int max) const { int n = r[o]; if(n > max) n = max; return bbs_trim(S((const char *)r + o + 1, size_t(n))); }
   long i32(int o) const { return long(int32_t(uint32_t(r[o]) | uint32_t(r[o + 1]) << 8 | uint32_t(r[o + 2]) << 16 | uint32_t(r[o + 3]) << 24)); }
   int  u16(int o) const { return r[o] | r[o + 1] << 8; }
   int  i16(int o) const { return int16_t(u16(o)); }
   long flags() const { return i32(4); }
};
/* where the fields are */
enum { O_PW = 8, O_HANDLE = 109, O_REAL = 140, O_ADDRESS = 171, O_CITY = 202, O_ZIP = 228, O_HOME = 238, O_DATA = 254, O_BIRTH = 270, O_GENDER = 274,
       O_EMAIL = 275, O_OPTION = 336, O_INFO = 946, O_THEME = 977, O_AF1 = 998, O_AF2 = 1002, O_SEC = 1006, O_EXPIRES = 1008, O_EXPTO = 1012,
       O_PWCHANGE = 1013, O_DATETYPE = 1044, O_TAGMODE = 1045, O_COUNTRY = 1174,
       O_FIRSTON = 1235, O_LASTON = 1239, O_CALLS = 1243, O_DLS = 1249, O_DLK = 1253, O_ULS = 1261, O_ULK = 1265, O_POSTS = 1269,
       O_TIMEBANK = 1279, O_EDIT = 1388, O_FILELIST = 1389, O_SIGUSE = 1390, O_SIGOFF = 1391, O_SIGLEN = 1395, O_HOTKEYS = 1396,
       O_READER = 1397, O_MSGINDEX = 1398, O_QUOTE = 1399, O_MAILINDEX = 1400, O_CHAT = 1401, O_PROTOCOL = 1402, O_QWKE = 1403, O_EMAILVAL = 1408 };

static bool
is_mail(const S& a)
{
   size_t at = a.find('@');
   return at != S::npos && at > 0 && a.find('.', at) != S::npos && a.find(' ') == S::npos;
}

/* a (true) Julian day number, as Mystic keeps it; false = none or nonsense */
static bool
julian(long n, Date& d)
{
   if(n < 2415386 || n > 2488434) return false;          /* 1901 - 2100 */
   long l = n + 68569, c = 4 * l / 146097;                /* Fliegel and Van Flandern */
   l -= (146097 * c + 3) / 4;
   long i = 4000 * (l + 1) / 1461001;
   l = l - 1461 * i / 4 + 31;
   long j = 80 * l / 2447, day = l - 2447 * j / 80;
   l = j / 11;
   d.set(int(day), int(j + 2 - 12 * l), int(100 * (c - 49) + i + l));
   return true;
}
/* seconds since 1970, in the board's own time */
static bool
stamp(long n, Date& d, Time *t = nullptr)
{
   if(n <= 0 || !julian(2440588L + n / 86400, d)) return false;
   if(t) { (*t)[0] = uint8_t(n / 3600 % 24); (*t)[1] = uint8_t(n / 60 % 60); (*t)[2] = uint8_t(n % 60); }
   return true;
}

bool
mystic_names(const S& path, std::vector<MysticName>& v)
{
   S d;
   if(!bbs_read_file(path, d)) { say("!can't read %s", path.c_str()); return false; }
   if(d.empty() || d.size() % REC) { say("!users.dat isn't Mystic 1.12 A49's: %zu bytes isn't a number of %zu-byte records", d.size(), REC); return false; }
   for(size_t i = 0; i < d.size() / REC; i++)
   {
      MUser m;
      m.r = (const unsigned char *)d.data() + i * REC;
      m.id = int(m.i32(0));
      m.handle = m.str(O_HANDLE, 30);
      m.real = m.str(O_REAL, 30);
      if(m.real.empty()) m.real = m.handle;
      if(!(m.flags() & M_DELETED) && m.id > 0 && m.id <= 32000 && !m.handle.empty()) v.push_back({ m.id, m.handle, m.real });
   }
   return true;
}

/* {"users": {"handle": true, ...}, ...} of the email gateway: who has forwarding on */
static std::set<S>
forward_on(const S& json)
{
   std::set<S> out;
   size_t a = json.find("\"users\"");
   if(a == S::npos || (a = json.find('{', a)) == S::npos) return out;
   size_t p = a + 1;
   while(p < json.size())
   {
      while(p < json.size() && (isspace((unsigned char)json[p]) || json[p] == ',')) p++;
      if(p >= json.size() || json[p] != '"') break;
      S k;
      for(p++; p < json.size() && json[p] != '"'; p++) { if(json[p] == '\\' && p + 1 < json.size()) p++; k += json[p]; }
      p = json.find(':', p);
      if(p == S::npos) break;
      for(p++; p < json.size() && isspace((unsigned char)json[p]); ) p++;
      if(json.compare(p, 4, "true") == 0) out.insert(low(k));
      while(p < json.size() && json[p] != ',' && json[p] != '}') p++;
      if(p < json.size() && json[p] == '}') break;
   }
   return out;
}

/* the name of a caller's key file, as Mystic's dpr_2fa script makes it */
static S
key_name(const S& handle)
{
   S o;
   for(unsigned char c : low(handle))
      if((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) o += char(c);
      else if(!o.empty() && o.back() != '_') o += '_';
   while(!o.empty() && o.back() == '_') o.pop_back();
   return o;
}

/* --------------------------------------------------- "Key = value" files */
typedef std::vector<std::pair<S, S>> Keys;

static bool
set_keys(const S& path, const Keys& k)
{
   std::vector<S> keep;
   S d;
   bbs_read_file(path, d);
   for(size_t p = 0; p < d.size(); )
   {
      size_t e = d.find('\n', p);
      S l = bbs_trim(d.substr(p, e == S::npos ? e : e - p));
      p = e == S::npos ? d.size() : e + 1;
      if(l.empty()) continue;
      S key = low(bbs_trim(l.substr(0, l.find('='))));
      bool mine = false;
      for(auto& x : k) if(low(x.first) == key) mine = true;
      if(!mine) keep.push_back(l);
   }
   FILE *f = fopen(path.c_str(), "wt");
   if(!f) return false;
   for(auto& l : keep) fprintf(f, "%s\n", l.c_str());
   for(auto& x : k) if(!x.second.empty()) fprintf(f, "%s = %s\n", x.first.c_str(), x.second.c_str());
   return fclose(f) == 0;
}

static const char *FILES[] = { "USERSIDX.BBS", "USERSPB.BBS", "USERSXI.BBS", "USERS.BBS" };      /* USERS.BBS last */

static void set_dir(const S& d) { static char b[600]; snprintf(b, sizeof b, "%s", d.c_str()); User::setDir(b); }

static int
users(const std::vector<S>& a)
{
   S from;
   bool dry = false, replace = false, offline = false;
   std::map<S, S> themes = { { "shadowscope", "NOSIGNAL" }, { "psychodelicioux", "PSYCHO" }, { "scopemoon", "MOON" }, { "oz", "OZ" },
                             { "deutsch", "DEUTSCH" }, { "spanish", "SPANISH" }, { "default", "ENGLISH" } };
   for(size_t i = 1; i < a.size(); i++)
   {
      if(a[i] == "-n") dry = true;
      else if(a[i] == "--replace") replace = true;
      else if(a[i] == "--offline") offline = true;
      else if(a[i] == "--theme" && i + 1 < a.size() && a[i + 1].find('=') != S::npos)
      {
         const S& t = a[++i];
         themes[low(t.substr(0, t.find('=')))] = t.substr(t.find('=') + 1);
      }
      else if(from.empty() && a[i][0] != '-') from = a[i];
      else { say("!%s?", a[i].c_str()); return 2; }
   }
   if(from.empty()) { say("!which folder is Mystic in?"); return 2; }
   from = bbs_host(from);
   while(from.size() > 1 && (from.back() == '/' || from.back() == '\\')) from.pop_back();
   const S md = there(from + "/users.dat") ? from : from + "/data";

   /* ---- Mystic's side: read and check everything first */
   S dat, sig, fwd;
   if(!bbs_read_file(md + "/users.dat", dat)) { say("!can't read %s", (md + "/users.dat").c_str()); return 1; }
   if(dat.empty() || dat.size() % REC) { say("!users.dat isn't Mystic 1.12 A49's: %zu bytes isn't a number of %zu-byte records", dat.size(), REC); return 1; }
   bbs_read_file(md + "/autosig.dat", sig);
   const bool haveFwd = bbs_read_file(from + "/emailgw/forward.json", fwd) || bbs_read_file(md + "/forward.json", fwd);
   const std::set<S> fwdOn = forward_on(fwd);

   std::map<int, MUser> mu;
   std::map<S, int> names;
   int errors = 0, deleted = 0;
   for(size_t i = 0; i < dat.size() / REC; i++)
   {
      MUser m;
      m.r = (const unsigned char *)dat.data() + i * REC;
      m.id = int(m.i32(0));
      m.handle = m.str(O_HANDLE, 30);
      m.real = m.str(O_REAL, 30);
      if(m.real.empty()) m.real = m.handle;
      if(m.flags() & M_DELETED) { deleted++; continue; }
      if(m.id < 1 || m.id > 32000 || m.handle.empty()) { say("!record %zu of users.dat has no name or no proper number (%d)", i + 1, m.id); errors++; continue; }
      if(!mu.emplace(m.id, m).second) { say("!number %d is in users.dat twice", m.id); errors++; }
      for(const S& n : std::set<S>{ low(m.handle), low(m.real) })
      {
         auto x = names.emplace(n, m.id);
         if(!x.second) { say("!users %d and %d have the same name or handle (%s): one couldn't log in", x.first->second, m.id, n.c_str()); errors++; }
      }
      int pt = m.r[O_PW];
      long rounds = m.i32(O_PW + 1);
      if(pt > 2 || (pt == 2 && (rounds < 1 || rounds > 1000000))) { say("!user %d: this isn't a way Mystic 1.12 A49 stores passwords", m.id); errors++; }
   }
   if(errors || mu.empty()) { say("!nothing is changed"); return 1; }
   const int top = mu.rbegin()->first;
   say("Mystic: %zu users, numbers %d to %d, %d marked deleted (left out)", mu.size(), mu.begin()->first, top, deleted);

   /* ---- PB-X's side: who is there */
   const S users_dir = User::dir();
   struct Old { S name; bool sysop; };
   std::map<int, Old> old;
   int others = 0;
   for(long r = 0, n = User::numUsers(); r < n; r++)
   {
      User u;
      if(!u.read(r) || !u.name[0]) continue;
      bool sys = !stricmp(u.name, cfg.sysopname) || (u.alias[0] && !stricmp(u.alias, cfg.sysopname));
      old[int(r) + 1] = { low(u.name), sys };
      if(!sys) others++;
   }
   say("PB-X: %zu users now, %d of them not the sysop", old.size(), others);
   if(others && !replace)
   {
      say("!the PB-X user files aren't empty.  With --replace all %zu go (into a backup) and Mystic's come instead; nothing is changed", old.size());
      return 3;
   }
   S nodes;                                               /* a killed pbx leaves its caller in ONLINE.PRO */
   for(const BbsRow& r : bbs_online()) nodes += (nodes.empty() ? "" : ", ") + r[0];
   if(!nodes.empty() && !offline)
   {
      say("!somebody is online in PB-X (node %s): stop pbxd first; nothing is changed.  When pbxd is stopped and this is left over from a call that was cut off, add --offline", nodes.c_str());
      return 1;
   }
   if(!names.count(low(cfg.sysopname))) say("note: no Mystic user is called %s, the sysop's name in pbxcfg", cfg.sysopname);
   if(!cfg.allowalias) say("note: \"Allow alias\" is off in pbxcfg: callers can only log in with their real name, not with their handle");

   PbxSettings st;
   st.load(bbs_dos.c_str());
   const int vf = toupper((unsigned char)(st.get("Login", "VerifiedFlag", "V") + " ")[0]) - 'A' + 1;
   int sigMax = atoi(st.get("Callers", "SignatureLines", "5").c_str());
   if(sigMax < 1 || sigMax > 20) sigMax = 5;
   std::map<S, bool> haveLang;
   for(const S& l : pbx_lang_names(bbs_dos.c_str())) haveLang[low(l)] = true;

   /* ---- the new files, beside the old ones */
   const S data = pbx_data_dir() ? bbs_dos + "DATA\\" : bbs_dos;
   const S work = data + "USERNEW\\", hwork = bbs_host(data + "USERNEW");
   std::error_code ec;
   std::map<int, Keys> keys;
   std::map<int, std::vector<S>> sigs;
   std::map<S, S> forward;                                /* name -> address */
   std::map<S, int> langs, noTheme;
   int nHash = 0, nClear = 0, nNoPw = 0, nVerified = 0, nLocked = 0, nTfa = 0, nFlags = 0, nOption = 0, nQwk = 0, nBirth = 0;
   unsigned long long calls = 0, posts = 0, dls = 0, uls = 0;

   std::map<int, User> made;
   for(auto& x : mu)
   {
      const MUser& m = x.second;
      User u;
      u.newUser();
      auto put = [](char *to, size_t size, const S& s) { snprintf(to, size, "%s", s.c_str()); };
      put(u.name, sizeof u.name, m.real);
      put(u.alias, sizeof u.alias, m.handle);
      put(u.address1, sizeof u.address1, m.str(O_ADDRESS, 30));
      put(u.address3, sizeof u.address3, m.str(O_ZIP, 9));
      put(u.city, sizeof u.city, m.str(O_CITY, 25));
      S land = m.str(O_COUNTRY, 60);
      if(low(land) != "unknown") put(u.country, sizeof u.country, land);
      put(u.voicePhone, sizeof u.voicePhone, m.str(O_HOME, 15));
      put(u.dataPhone, sizeof u.dataPhone, m.str(O_DATA, 15));
      put(u.comment, sizeof u.comment, m.str(O_INFO, 30));
      if(julian(m.i32(O_BIRTH), u.birthDate) && u.birthDate > Date(TODAY)) { u.birthDate = Date(); nBirth++; }
      u.sex = m.r[O_GENDER] == 'M' ? SEX_MALE : m.r[O_GENDER] == 'F' ? SEX_FEMALE : SEX_UNKNOWN;
      u.level = uint16_t(m.i16(O_SEC) < 0 ? 0 : m.i16(O_SEC));
      u.logLevel = cfg.newuserloglevel;
      if(julian(m.i32(O_EXPIRES), u.expDate)) u.expLevel = m.r[O_EXPTO];

      u.timesCalled  = uint32_t(m.i32(O_CALLS));
      u.numDownloads = uint32_t(m.u16(O_DLS));
      u.kbDownloaded = uint32_t(m.i32(O_DLK));
      u.numUploads   = uint32_t(m.i32(O_ULS));
      u.kbUploaded   = uint32_t(m.i32(O_ULK));
      u.msgsPosted   = uint32_t(m.i32(O_POSTS));
      if(u.msgsPosted > 65535) u.msgsPosted = 65535;       /* what USERS.BBS can hold */
      calls += u.timesCalled; dls += u.numDownloads; uls += u.numUploads; posts += u.msgsPosted;
      u.tbTimeBalance = int16_t(m.i16(O_TIMEBANK));
      stamp(m.i32(O_FIRSTON), u.firstDate);
      if(!stamp(m.i32(O_LASTON), u.lastDate, &u.lastTime)) u.lastDate = u.firstDate;
      u.lastNewFilesCheck = u.lastDate;
      julian(m.i32(O_PWCHANGE), u.lastPwdChange);

      static const uint8_t dates[] = { 0, 0, 2, 1 };        /* Mystic 1 MM/DD, 2 DD/MM, 3 YY/DD/MM */
      u.dateFormat = m.r[O_DATETYPE] < 4 ? dates[m.r[O_DATETYPE]] : 0;
      if(isalnum(m.r[O_PROTOCOL])) u.defaultProtocol = m.r[O_PROTOCOL];
      u.uFlags |= UFLAG_ANSI | UFLAG_CLEAR;
      if(m.r[O_EDIT]) u.uFlags |= UFLAG_FSED;
      if(m.r[O_HOTKEYS]) u.uFlags |= UFLAG_HOTKEYS;
      if(m.flags() & M_NORATIO) u.uFlags |= UFLAG_IGNORE;
      if(m.flags() & M_NOKILL) u.uFlags |= UFLAG_NOKILL;
      if(m.flags() & M_QWKNET) { u.uFlags |= UFLAG_HIDDEN | UFLAG_NOTOPS; nQwk++; }
      if(m.flags() & M_LOCKED) { u.setPbxFlag(PBXU_LOCKED, true); nLocked++; }

      S mail = m.str(O_EMAIL, 60);
      if(!mail.empty()) u.setEmail(mail.c_str());
      if(is_mail(mail) && m.i32(O_EMAILVAL))
      {
         u.setPbxFlag(PBXU_VERIFIED, true);
         if(vf >= 1 && vf <= 26) u.aFlags.setflag(vf);
         nVerified++;
      }
      if(m.i32(O_AF1) || m.i32(O_AF2)) nFlags++;
      for(int i = 0; i < 10; i++) if(m.r[O_OPTION + i * 61]) { nOption++; break; }

      S th = low(m.str(O_THEME, 20)), lang = themes.count(th) ? themes[th] : "";
      if(lang.empty() || lang.size() >= sizeof u.language || !haveLang.count(low(lang))) { noTheme[th]++; lang = cfg.defaultLanguage[0] ? cfg.defaultLanguage : "ENGLISH"; }
      put(u.language, sizeof u.language, lang);
      langs[lang]++;

      if(m.r[O_PW] == 2) { u.setMysticPassword(uint32_t(m.i32(O_PW + 1)), m.r + O_PW + 5, m.r + O_PW + 37); nHash++; }
      else
      {
         S pw((const char *)m.r + O_PW + 1, strnlen((const char *)m.r + O_PW + 1, 25));
         if(pw.empty()) { u.setPbxFlag(PBXU_LOCKED, true); nNoPw++; }
         else
         {
            if(!dry) { u.setPassword(pw.c_str(), true); if(!u.pwRounds) { say("!can't encrypt a password; nothing is changed"); return 1; } }
            nClear++;
         }
      }

      /* DATA\USERX\<number>.INI, as menu functions 85 and 94 and the taglines write it */
      Keys& k = keys[m.id];
      auto on = [&](const char *key, int o) { k.push_back({ key, m.r[o] ? "On" : "Off" }); };
      on("QuoteWindow", O_QUOTE); on("LightbarReader", O_READER); on("MessageList", O_MSGINDEX); on("MailList", O_MAILINDEX);
      on("LightbarFiles", O_FILELIST); on("FullScreenChat", O_CHAT); on("QWKE", O_QWKE);
      static const char *tag[] = { "On", "Off", "Global", "Personal" };
      k.push_back({ "TaglineMode", tag[m.r[O_TAGMODE] & 3] });
      std::vector<S> sl;
      size_t p = size_t(m.i32(O_SIGOFF));
      for(int i = 0; i < m.r[O_SIGLEN] && p < sig.size(); i++)
      {
         size_t n = (unsigned char)sig[p];
         sl.push_back(sig.substr(p + 1, std::min<size_t>(n, 79)));
         p += 1 + n;
      }
      if(int(sl.size()) > sigMax) { say("note: the signature of user %d has %zu lines, the first %d come over", m.id, sl.size(), sigMax); sl.resize(size_t(sigMax)); }
      if(!sl.empty()) sigs[m.id] = sl;
      k.push_back({ "AutoSignature", m.r[O_SIGUSE] && !sl.empty() ? "On" : "Off" });
      S key;
      if(bbs_read_file(md + "/2fa/" + key_name(m.handle) + ".key", key) && (key = bbs_trim(key)).size() >= 16) { k.push_back({ "TwoFactorKey", key }); nTfa++; }
      if(fwdOn.count(low(m.handle)) && is_mail(mail)) forward[u.name] = mail;
      made[m.id] = u;
   }
   say("passwords: %d in Mystic's scrambled form, %d readable ones%s, %d without (locked)", nHash, nClear, dry ? "" : " (encrypted now)", nNoPw);
   say("email address checked: %d; two-factor login: %d; signatures: %zu; mail forwarding on: %zu%s", nVerified, nTfa, sigs.size(), forward.size(),
       haveFwd ? "" : " (no forward.json there)");
   say("locked: %d; QWK network accounts: %d", nLocked, nQwk);
   for(auto& l : langs) say("theme %s: %d", l.first.c_str(), l.second);
   for(auto& l : noTheme) say("note: Mystic's theme \"%s\" (%d users) has no PB-X theme here (--theme %s=NAME): they get the default", l.first.c_str(), l.second, l.first.c_str());
   if(nFlags) say("note: %d users have access flags in Mystic.  They don't come over: the letters mean other things here", nFlags);
   if(nOption) say("note: %d users filled in optional questions; PB-X has no place for those", nOption);
   if(nBirth) say("note: %d users gave a birth date in the future; it is left empty", nBirth);
   if(nTfa && low(st.get("Login", "TwoFactor", "Off")) == "off") say("note: two-factor login is off in pbxcfg: turn it on, or %d callers lose their second check", nTfa);
   say("totals: %llu calls, %llu messages, %llu downloads, %llu uploads", calls, posts, dls, uls);
   if(dry) { say("users: %zu would come over; nothing changed (-n)", mu.size()); return 0; }

   fs::remove_all(hwork, ec);
   pbx_mkdir(hwork.c_str());
   set_dir(work);
   pbx_reuse_users = false;
   bool ok = true;
   for(int n = 1; ok && n <= top; n++)
   {
      auto x = made.find(n);
      if(x == made.end()) { ok = pbx_user_reserve(n - 1); continue; }
      x->second.record = n - 1;
      ok = x->second.write(false);
   }
   /* read back: the same people under the same numbers */
   for(int n = 1; ok && n <= top; n++)
   {
      User u;
      auto x = made.find(n);
      ok = u.read(n - 1) && (x == made.end() ? !u.name[0] : !strcmp(u.name, x->second.name) && !strcmp(u.alias, x->second.alias)
           && u.level == x->second.level && u.timesCalled == x->second.timesCalled && u.msgsPosted == x->second.msgsPosted && u.hasPassword() == x->second.hasPassword());
   }
   ok = ok && User::numUsers() == top;
   set_dir(users_dir);
   if(!ok) { fs::remove_all(hwork, ec); say("!can't write the new user files; nothing is changed"); return 1; }

   /* ---- the backup: all of it before anything is replaced */
   char when[40];
   time_t now = time(nullptr);
   strftime(when, sizeof when, "%Y%m%d-%H%M%S", localtime(&now));
   pbx_mkdir(bbs_host(data + "USERBAK").c_str());
   S bak = bbs_host(data + "USERBAK\\" + when);
   for(int i = 2; there(bak); i++) bak = bbs_host(data + "USERBAK\\" + when + "-" + std::to_string(i));
   const S hx = bbs_host(data + "USERX");
   fs::create_directory(bak, ec);
   auto live = [&](const char *f) { return bbs_host(users_dir + f); };
   for(const char *f : FILES) if(!ec && there(live(f))) fs::copy_file(live(f), bak + "/" + f, ec);
   if(!ec && there(hx)) fs::copy(hx, bak + "/USERX", fs::copy_options::recursive, ec);
   const S fpath = bbs_host(data + "MAIL\\FORWARD.TXT");
   if(!ec && there(fpath)) fs::copy_file(fpath, bak + "/FORWARD.TXT", ec);
   if(ec) { fs::remove_all(hwork, ec); say("!can't make the backup %s; nothing is changed", bak.c_str()); return 1; }

   for(const char *f : FILES)
   {
      std::error_code e2;
      fs::rename(hwork + "/" + f, live(f), e2);
      if(!e2) continue;
      for(const char *g : FILES)
      {
         std::error_code e3;
         if(there(bak + "/" + g)) fs::copy_file(bak + "/" + g, live(g), fs::copy_options::overwrite_existing, e3); else fs::remove(live(g), e3);
         if(e3) { say("!%s can't be put back: copy it from %s", g, bak.c_str()); }
      }
      say("!can't replace %s (is pbxd running?): the old user files are back", f);
      return 1;
   }
   fs::remove_all(hwork, ec);

   /* ---- what belongs to a number: a new person under it starts clean, the
      same person keeps what PB-X knew and gets Mystic's settings on top */
   pbx_mkdir(hx.c_str());
   int bad = 0;
   std::vector<fs::path> gone;
   auto same = [&](int n) { auto o = old.find(n); auto x = made.find(n); return o != old.end() && x != made.end() && o->second.name == low(x->second.name); };
   auto sweep = [&](const S& dir, const S& pre, char end)
   {
      std::error_code e;
      for(fs::directory_iterator it(dir, e), stop; !e && it != stop; it.increment(e))
      {
         S f = it->path().filename().string();
         if(low(f.substr(0, pre.size())) != low(pre)) continue;
         size_t p = pre.size(), q = p;
         while(q < f.size() && isdigit((unsigned char)f[q])) q++;
         if(q == p || q >= f.size() || f[q] != end || q - p > 6) continue;
         if(!same(atoi(f.substr(p, q - p).c_str()))) gone.push_back(it->path());
      }
   };
   sweep(hx, "", '.');
   sweep(bbs_host(data + "DRAFTS"), "", '_');
   sweep(bbs_host(data), "TAGLINES_", '.');
   for(auto& p : gone)
   {
      std::error_code e;
      if(p.parent_path() != fs::path(hx)) fs::copy_file(p, fs::path(bak) / p.filename(), fs::copy_options::overwrite_existing, e);
      if(!e) fs::remove(p, e);
      if(e) { say("!%s belongs to somebody else now and can't be moved to the backup", p.string().c_str()); bad++; }
   }
   for(auto& x : made)
   {
      const S base = hx + "/" + std::to_string(x.first);
      if(!set_keys(base + ".INI", keys[x.first])) bad++;
      if(!sigs.count(x.first)) continue;
      FILE *f = fopen((base + ".SIG").c_str(), "wb");
      if(!f) { bad++; continue; }
      for(auto& l : sigs[x.first]) fprintf(f, "%s\r\n", l.c_str());
      if(fclose(f)) bad++;
   }
   if(haveFwd)
   {
      Keys k;
      for(auto& x : made) k.push_back({ x.second.name, forward.count(x.second.name) ? forward[x.second.name] : S() });
      pbx_mkdir(bbs_host(data + "MAIL").c_str());
      if(!set_keys(fpath, k)) bad++;
   }
   say("users: %zu came over, %d numbers kept free; the old files are in %s", made.size(), top - int(made.size()), bak.c_str());
   if(bad) { say("!%d settings files couldn't be written or cleaned: run it again", bad); return 1; }
   return 0;
}

int
main(int argc, char **argv)
{
   pbx_log_args(argc, argv);
   S sysDir;
   std::vector<S> a;
   for(int i = 1; i < argc; i++)
   {
      S x = argv[i];
      if(a.empty() && x.size() > 2 && x[0] == '-' && toupper((unsigned char)x[1]) == 'D') sysDir = x.substr(2);
      else if(!x.empty()) a.push_back(x);
   }
   if(a.size() < 2 || (a[0] != "users" && a[0] != "messages"))
   {
      printf("pbximport %s - brings a Mystic BBS 1.12 board's data into PB-X\n"
             "usage: pbximport [-D<PB-X dir>] users <Mystic's folder> [-n] [--replace] [--offline] [--theme <mystic>=<PB-X>]\n"
             "       pbximport [-D<PB-X dir>] messages <Mystic's folder> [-n] [--make-areas] [--replace] [--offline] [--area <mystic>=<PB-X>]\n"
             "-n only says what it would do.  Mystic's files are only read.\n"
             "--replace: also when PB-X has users besides the sysop, or messages (they go into a backup).\n"
             "--make-areas: message areas PB-X doesn't have are made as they are in Mystic.\n"
             "--offline: pbxd is stopped, whoever ONLINE.PRO still shows isn't there.  docs/IMPORT.md\n", PBX_VERSION);
      return a.empty() ? 0 : 2;
   }
   /* bbs_start goes to PB-X's folder */
   for(size_t i = 1; i < a.size(); i++) { std::error_code ec; if(a[i][0] != '-' && fs::is_directory(a[i], ec)) a[i] = fs::absolute(a[i], ec).string(); }
   S why;
   if(!bbs_start(sysDir, "", "PBXIMPRT", why)) { fprintf(stderr, "pbximport: %s\n", why.c_str()); return 2; }
   try { return a[0] == "users" ? users(a) : import_messages(a); }
   catch(std::exception& e) { say("!%s", e.what()); }
   catch(PbxExit&) { say("!ended with an error"); }
   return 1;
}
