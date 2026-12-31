/*
 * pbxnews - PB-X NewsLink: Usenet (NNTP) <-> ProBoard message areas
 *
 * Works like Synchronet's NewsLink (exec/newslink.js), which it follows:
 * for each linked area it first EXPORTS the area's new messages to the
 * newsgroup (POST), then IMPORTS the group's new articles into the area.
 * Run it from an event or by hand; it isn't a resident program.
 *
 *   pbxnews [-D<dir>] [-S<dos path>] [-M...] [options] [command]
 *
 * commands:
 *   (none)        export + import every linked area
 *   list [wild]   LIST ACTIVE -> DATA\NEWS\GROUPS.TXT (name, last, first,
 *                 posting flag, description) - for choosing groups
 * options (as newslink.js):
 *   -d    debug (show the NNTP conversation, password hidden)
 *   -ri   reset import pointers (import everything the server has)
 *   -ui   update import pointers (import nothing, start from now)
 *   -re   reset export pointers (export every message again)
 *   -ue   update export pointers (export nothing)
 *   -ix N import only the last N articles of each group this time
 *   -a N  only area N
 *
 * Settings: PBX.INI [News] (see docs/NEWS.md):
 *   Server, Port (119 / 563 with TLS), TLS, User, Password, ReaderMode,
 *   Hostname (for Message-IDs and From addresses), Organization, Tagline,
 *   Flags (applied to every area), FirstImport (articles taken the first
 *   time a group is linked, default 100), MaxNewsgroups (spam check,
 *   default 5), Timeout, VerifyCert + CAFile, Disabled
 *   Area = <area number> <newsgroup> [flags] [attachment dir]
 *
 * Area flags (Synchronet's letters):
 *   x  no tear/tag line on exported messages
 *   n  no "From Newsgroup" line on imported messages
 *   t  no tear line on imported messages
 *   a  extended characters -> ASCII on imported messages
 *   r  no "Newsgroups:" kludge kept on imported messages
 *   o  always use this newsgroup in "Newsgroups:" on exports
 *   b  decode binary attachments (single-part uuencode / yEnc) to files
 *   i  import all (not just new) articles the first time
 *   s  no subject filtering
 *   g  gate between net types (PB-X: like Synchronet's sub-board setting
 *      "Gate Between Net Types"): messages from Usenet are made ready for
 *      the echomail tosser in an echomail area (so they reach FTN
 *      downlinks), and echomail tossed into the area goes to Usenet.
 *      Without g, only messages written on this BBS go to Usenet, and
 *      Usenet messages stay on this BBS.
 *
 * Kept in DATA\NEWS\: PBXNEWS.PTR (pointers), A<area>.IDS (message number
 * <-> Message-ID, for loop/dupe checks and References), PBXNEWS.LOG.
 * DATA\NEWS\PBXNEWS.STOP stops a run between articles.
 */
#define Use_MsgBase

#include "pbx_dbglog.hpp"
#include "pbx_newscfg.hpp"
#include "pbx_version.h"
#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <sys/stat.h>

#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "nntp.hpp"
#include "article.hpp"

#ifdef _WIN32
#  include <direct.h>
#  define MKDIR(p) _mkdir(p)
#  define getcwd _getcwd
#  define chdir _chdir
#else
#  include <unistd.h>
#  define MKDIR(p) mkdir(p, 0775)
#endif

static const char *REVISION = PBX_VERSION;

#ifdef _WIN32
static const char PBX_SEP = '\\';
#else
static const char PBX_SEP = '/';
#endif

std::string pbx_host_path_str(const std::string& dos);

static std::string g_newsDir;          /* host path, ends in separator */
static bool        g_debug = false;
static FILE       *g_log = nullptr;

static void
say(const char *fmt, ...)
{
   char buf[2048];
   va_list ap;
   va_start(ap, fmt);
   vsnprintf(buf, sizeof buf, fmt, ap);
   va_end(ap);
   printf("%s\n", buf);
   fflush(stdout);
   pbx_logf(pbx_log_guess(buf), "%s", buf);
   if(g_log)
   {
      char t[32];
      time_t now = time(nullptr);
      strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S ", localtime(&now));
      fprintf(g_log, "%s%s\n", t, buf);
      fflush(g_log);
   }
}

class QuietConsole : public PbxConsole
{
public:
   void out(const std::string&) override {}
   void log(int level, const char *text) override { if(g_debug) printf("  [pb %d] %s\n", level, text); pbx_logf(PBXL_VERBOSE, "[pb %d] %s", level, text); }
};

/* ------------------------------------------------------------------ */
/* settings                                                             */

struct Link
{
   int         area = 0;
   int         srv = 0;                       /* index into NewsCfg::servers */
   std::string group, flags, attachDir;
   bool flag(char c) const { return flags.find(c) != std::string::npos; }
};

struct NewsCfg
{
   std::string hostname, org, tagline, globalFlags;
   int  timeout = 60, firstImport = 100, maxGroups = 5;
   bool disabled = false, ignoreBinaries = false;
   std::vector<NewsServerCfg> servers;        /* PBX.INI [News Server N] */
   std::vector<Link> links;                   /* every server's links, server by server */
};


static NewsCfg
loadCfg(const PbxSettings& st)
{
   NewsCfgAll a;
   a.load(st);
   NewsCfg c;
   c.hostname    = a.hostname;
   c.org         = a.org;
   c.tagline     = trim(a.tagline);
   c.globalFlags = lower(a.flags);
   c.timeout     = a.timeout;
   c.firstImport = a.firstImport;
   c.maxGroups   = a.maxGroups;
   c.disabled    = a.disabled;
   c.ignoreBinaries = a.ignoreBinaries;
   c.servers     = a.servers;
   for(size_t i = 0; i < a.servers.size(); i++)
      for(const NewsLinkCfg& k : a.servers[i].links)
      {
         Link l;
         l.area = k.area; l.srv = int(i); l.group = k.group;
         l.flags = lower(k.flags) + c.globalFlags;
         l.attachDir = k.attachDir;
         c.links.push_back(l);
      }
   return c;
}

/* ------------------------------------------------------------------ */
/* pointers and Message-ID index                                        */

struct Ptr { long imp = -1, exp = -1; };        /* -1: never run */

/* one pointer pair per link: "<area> <newsgroup>" */
static std::map<std::string, Ptr>
loadPtrs()
{
   std::map<std::string, Ptr> m;
   std::ifstream f(g_newsDir + "PBXNEWS.PTR");
   std::string line;
   while(std::getline(f, line))
   {
      if(!line.empty() && line.back() == '\r') line.pop_back();
      char key[600]; long i, e;
      int a;
      char grp[512];
      if(sscanf(line.c_str(), "%d %511s %ld %ld", &a, grp, &i, &e) == 4)
      {
         snprintf(key, sizeof key, "%d %s", a, grp);
         m[key].imp = i; m[key].exp = e;
      }
   }
   return m;
}

static void
savePtrs(const std::map<std::string, Ptr>& m)
{
   std::string tmp = g_newsDir + "PBXNEWS.PT$";
   FILE *f = fopen(tmp.c_str(), "w");
   if(!f) return;
   for(auto& kv : m) fprintf(f, "%s %ld %ld\n", kv.first.c_str(), kv.second.imp, kv.second.exp);
   fclose(f);
   std::string dst = g_newsDir + "PBXNEWS.PTR";
   remove(dst.c_str());
   rename(tmp.c_str(), dst.c_str());
}

struct Ids
{
   std::map<std::string, long> byId;        /* Message-ID -> number */
   std::map<long, std::string> byNum;
   std::set<long>              imported;    /* numbers that came from Usenet */
   std::string                 path;

   void load(int area)
   {
      path = g_newsDir + "A" + std::to_string(area) + ".IDS";
      std::ifstream f(path);
      std::string line;
      while(std::getline(f, line))
      {
         if(!line.empty() && line.back() == '\r') line.pop_back();
         size_t t1 = line.find('\t'), t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
         if(t2 == std::string::npos) continue;
         long n = atol(line.c_str());
         std::string id = line.substr(t2 + 1);
         byId[id] = n; byNum[n] = id;
         if(line.compare(t1 + 1, t2 - t1 - 1, "I") == 0) imported.insert(n);
      }
   }
   void add(long n, char kind, const std::string& id)
   {
      byId[id] = n; byNum[n] = id;
      if(kind == 'I') imported.insert(n);
      FILE *f = fopen(path.c_str(), "a");
      if(f) { fprintf(f, "%ld\t%c\t%s\n", n, kind, id.c_str()); fclose(f); }
   }
};

/* ------------------------------------------------------------------ */
/* helpers                                                              */

static std::string
sysName()
{
   return trim(cfg.bbsname);
}

static std::string
hostOf(const NewsCfg& nc)
{
   if(!nc.hostname.empty()) return nc.hostname;
   std::string h;
   for(char c : sysName()) if(isalnum((unsigned char)c)) h += (char)tolower((unsigned char)c);
   return (h.empty() ? "pbx" : h) + ".bbs";
}

static bool
stopRequested()
{
   FILE *f = fopen((g_newsDir + "PBXNEWS.STOP").c_str(), "r");
   if(f) { fclose(f); return true; }
   return false;
}

static std::string
fit(const std::string& s, size_t n)
{
   return s.size() > n ? s.substr(0, n) : s;
}

static std::string
originAddr(MsgArea *ma)
{
   aka a;
   if(a.ofArea(*ma) < 0 || !a.zone) return "";
   char b[48];
   if(a.point) snprintf(b, sizeof b, "%d:%d/%d.%d", a.zone, a.net, a.node, a.point);
   else snprintf(b, sizeof b, "%d:%d/%d", a.zone, a.net, a.node);
   return b;
}

static bool
isEcho(MsgArea *ma)
{
   return ma->msgKind == MSG_ECHO || ma->msgKind == MSG_PVTECHO;
}

/* the text of a message: kludge lines and SEEN-BY dropped, CR-separated
   lines -> vector */
static std::vector<std::string>
messageLines(Message& m)
{
   std::string all;
   char buf[4096];
   for(long off = 0;; )
   {
      word n = m.readText(buf, off, sizeof buf);
      if(!n) break;
      all.append(buf, n);
      off += n;
      if(all.size() > 1000000) break;
   }
   std::vector<std::string> out;
   std::string cur;
   auto flush = [&]() {
      if(!cur.empty() && (cur[0] == 1 || cur.compare(0, 8, "SEEN-BY:") == 0)) { cur.clear(); return; }
      out.push_back(cur);
      cur.clear();
   };
   for(char c : all)
   {
      if(c == '\r') flush();
      else if(c == '\n' || (unsigned char)c == 0x8D) continue;
      else cur += c;
   }
   if(!cur.empty()) flush();
   while(!out.empty() && trim(out.back()).empty()) out.pop_back();
   return out;
}

/* lines longer than 79: wrap at spaces (paragraphs written as one line) */
static void
wrapInto(std::vector<std::string>& out, const std::string& line)
{
   std::string s = line;
   while(s.size() > 79)
   {
      size_t cut = s.rfind(' ', 79);
      if(cut == std::string::npos || cut < 20) cut = 79;
      out.push_back(s.substr(0, cut));
      s = s.substr(cut);
      if(!s.empty() && s[0] == ' ') s.erase(0, 1);
   }
   out.push_back(s);
}

static time_t
msgTime(Message& m)
{
   struct tm t;
   memset(&t, 0, sizeof t);
   t.tm_year = m.postDate.year() - 1900;
   t.tm_mon  = m.postDate.month() - 1;
   t.tm_mday = m.postDate.day();
   t.tm_hour = m.postTime.hour();
   t.tm_min  = m.postTime[1];
   t.tm_sec  = m.postTime[2];
   t.tm_isdst = -1;
   return mktime(&t);
}

static std::string
mailbox(const std::string& name, const std::string& host)
{
   std::string u;
   for(char c : name)
   {
      unsigned char uc = (unsigned char)c;
      if(isalnum(uc) || c == '-' || c == '_') u += (char)tolower(uc);
      else if(c == ' ' || c == '.') u += '.';
   }
   while(!u.empty() && u.back() == '.') u.pop_back();
   if(u.empty()) u = "user";
   return u + "@" + host;
}

/* ------------------------------------------------------------------ */
/* EXPORT                                                               */

static int
exportArea(Nntp& nntp, const NewsCfg& nc, const Link& l, MsgArea& ma, Ids& ids, Ptr& ptr,
           bool reset, bool update)
{
   long high = ma.highMsg(), low = ma.lowMsg();
   if(reset) ptr.exp = 0;
   if(update || ptr.exp < 0) { ptr.exp = high; return 0; }   /* first run: nothing old */
   long n = ptr.exp + 1;
   if(n < low) n = low;
   int done = 0;
   std::string host = hostOf(nc);
   bool echo = isEcho(&ma);
   std::string tag = ma.tag;

   for(; n <= high; n++)
   {
      if(stopRequested() || !nntp.connected()) break;
      Message m;
      if(!m.read(n, l.area)) { ptr.exp = n; continue; }
      if(m.testFlag(MSGATTR_DELETED) || m.testFlag(MSGATTR_PRIVATE)) { ptr.exp = n; continue; }
      if(ids.imported.count(m.num)) { ptr.exp = n; continue; }        /* came from Usenet */
      bool local = m.testFlag(MSGATTR_LOCAL);
      if(!local && !l.flag('g'))                                       /* from FTN etc. */
      {
         if(g_debug) say("  #%ld: from another network, not gated", m.num);
         ptr.exp = n;
         continue;
      }

      std::vector<std::string> body = messageLines(m);
      std::string id = "<" + std::to_string(m.num) + "." + std::to_string(l.area) + "@" + host + ">";
      if(ids.byNum.count(m.num)) id = ids.byNum[m.num];

      std::string fromName = cp437_to_utf8(trim(m.from));
      std::string toName = cp437_to_utf8(trim(m.to));
      std::string subj = cp437_to_utf8(trim(m.subj));
      if(subj.empty()) subj = "(no subject)";

      std::vector<std::string> art;
      art.push_back("From: \"" + encode_words(fromName) + "\" <" + mailbox(trim(m.from), host) + ">");
      art.push_back("Newsgroups: " + l.group);
      art.push_back("Subject: " + encode_words(subj));
      art.push_back("Message-ID: " + id);
      art.push_back("Date: " + format_date(msgTime(m)));
      art.push_back("Path: " + host + "!not-for-mail");
      art.push_back("Organization: " + encode_words(cp437_to_utf8(nc.org.empty() ? sysName() : nc.org)));
      if(!toName.empty() && lower(toName) != "all") art.push_back("X-Comment-To: " + encode_words(toName));
      /* References: the thread above this message (ProBoard's reply links) */
      {
         std::vector<std::string> refs;
         long up = m.prev;
         for(int depth = 0; up > 0 && depth < 20; depth++)
         {
            auto it = ids.byNum.find(up);
            if(it != ids.byNum.end()) refs.insert(refs.begin(), it->second);
            Message pm;
            if(!pm.read(up, l.area)) break;
            up = pm.prev;
         }
         if(!refs.empty())
         {
            std::string r;
            for(auto& x : refs) r += (r.empty() ? "" : " ") + x;
            art.push_back("References: " + r);
         }
      }
      if(echo && !local && !tag.empty()) art.push_back("X-FTN-AREA: " + tag);
      art.push_back(std::string("X-Gateway: ") + host + " [PB-X NewsLink " + REVISION + "]");
      art.push_back(std::string("User-Agent: PB-X NewsLink ") + REVISION);

      std::vector<std::string> text;
      if(!toName.empty() && lower(toName) != "all") text.push_back("  To: " + toName);
      for(auto& bl : body) wrapInto(text, cp437_to_utf8(bl));
      if(!l.flag('x'))
      {
         text.push_back(std::string("--- PB-X NewsLink ") + REVISION);
         std::string tl = nc.tagline.empty() ? " * " + sysName() + " - " + host : nc.tagline;
         text.push_back(cp437_to_utf8(tl));
      }
      bool ascii = true;
      for(auto& t : text) if(!is_ascii(t)) { ascii = false; break; }
      art.push_back(std::string("Content-Type: text/plain; charset=") + (ascii ? "US-ASCII" : "UTF-8"));
      art.push_back("Content-Transfer-Encoding: 8bit");
      art.push_back("MIME-Version: 1.0");
      art.push_back("");
      for(auto& t : text) art.push_back(t);

      if(!nntp.post(art))
      {
         say("!POST of message #%ld to %s failed: %s", m.num, l.group.c_str(), nntp.error().c_str());
         break;                                       /* try again next run */
      }
      ids.add(m.num, 'E', id);
      ptr.exp = n;
      done++;
      say("Exported message #%ld to %s", m.num, l.group.c_str());
   }
   return done;
}

/* ------------------------------------------------------------------ */
/* IMPORT                                                               */

static bool
writeMsgTmp(const std::string& data)
{
   FILE *f = fopen(pbx_msgtmp.c_str(), "wb");
   if(!f) return false;
   fwrite(data.data(), 1, data.size(), f);
   fclose(f);
   return true;
}

static std::string
safeFileName(const std::string& n)
{
   std::string o;
   for(char c : n)
   {
      if(c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') o += '_';
      else if((unsigned char)c >= 32) o += c;
   }
   while(!o.empty() && (o[0] == '.' || o[0] == ' ')) o.erase(0, 1);
   return o.empty() ? "file" : o;
}

static bool
fileExists(const std::string& p)
{
   FILE *f = fopen(p.c_str(), "rb");
   if(f) fclose(f);
   return f != nullptr;
}

/* flag b: the article's attachments to files (newslink: binaries are
   only saved as files, the article isn't imported).  true: it was a
   binary article */
static bool
saveAttachments(const Article& a, const Link& l, int& saved)
{
   std::vector<Attachment> at = decode_attachments(a.body);
   if(at.empty()) return false;
   std::string dir = l.attachDir;
   if(dir.empty()) dir = g_newsDir + "ATTACH" + std::string(1, PBX_SEP) + "A" + std::to_string(l.area);
   if(dir.back() != '/' && dir.back() != '\\') dir += PBX_SEP;
   std::string d2;
   for(size_t i = 0; i < dir.size(); i++)
   {
      d2 += dir[i];
      if((dir[i] == '/' || dir[i] == '\\') && i > 2) MKDIR(d2.c_str());
   }
   std::string listPath = dir + "CRC.LST";
   std::set<std::string> known;
   { std::ifstream f(listPath); std::string s; while(std::getline(f, s)) known.insert(s.substr(0, s.find(' '))); }
   for(auto& x : at)
   {
      if(!x.complete) { say("  incomplete attachment %s - not saved", x.name.c_str()); continue; }
      char key[32];
      snprintf(key, sizeof key, "%08lx%08lx", crc32_of(x.data), (unsigned long)x.data.size());
      if(known.count(key)) { say("  duplicate attachment %s - not saved", x.name.c_str()); continue; }
      std::string name = safeFileName(x.name), path = dir + name;
      for(int k = 1; fileExists(path) && k < 1000; k++)
      {
         size_t dot = name.rfind('.');
         path = dir + (dot == std::string::npos ? name + "." + std::to_string(k)
                                                : name.substr(0, dot) + "." + std::to_string(k) + name.substr(dot));
      }
      FILE *f = fopen(path.c_str(), "wb");
      if(!f) { say("!can't write %s", path.c_str()); continue; }
      fwrite(x.data.data(), 1, x.data.size(), f);
      fclose(f);
      FILE *lf = fopen(listPath.c_str(), "a");
      if(lf) { fprintf(lf, "%s %s\n", key, name.c_str()); fclose(lf); }
      known.insert(key);
      saved++;
      say("  saved attachment %s", path.c_str());
   }
   return true;
}

static int
importArea(Nntp& nntp, const NewsCfg& nc, const Link& l, MsgArea& ma, Ids& ids, Ptr& ptr,
           bool reset, bool update, long importAmount, int& attachments)
{
   long count, first, last;
   if(!nntp.group(l.group, count, first, last))
   {
      say("!GROUP %s failed: %s", l.group.c_str(), nntp.error().c_str());
      return 0;
   }
   long p;
   if(reset) p = 0;
   else if(update) p = last;
   else if(importAmount > 0) p = last - importAmount;
   else if(ptr.imp < 0) p = l.flag('i') ? 0 : last - nc.firstImport;    /* first time */
   else p = ptr.imp;
   if(p < first - 1) p = first - 1;
   if(p > last) p = last;
   say("%s: articles %ld-%ld, last imported %ld", l.group.c_str(), first, last, p);
   ptr.imp = p;
   if(p >= last) return 0;

   std::vector<long> nums;
   if(!nntp.overview(p + 1, last, nums))
      for(long k = p + 1; k <= last; k++) nums.push_back(k);         /* no XOVER: try each */

   std::string host = hostOf(nc);
   bool echo = isEcho(&ma);
   bool gate = echo && l.flag('g');
   std::string origin = echo ? originAddr(&ma) : "";
   int done = 0;

   for(long num : nums)
   {
      if(stopRequested() || !nntp.connected()) break;
      std::vector<std::string> lines;
      if(!nntp.article(num, lines))
      {
         if(!nntp.connected()) break;
         ptr.imp = num;                                    /* gone (cancelled / expired) */
         continue;
      }
      ptr.imp = num;
      Article a;
      a.parse(lines);

      std::string id = trim(a.get("Message-ID"));
      if(id.empty() || ids.byId.count(id)) continue;                                       /* dupe */
      if(id.find("@" + host + ">") != std::string::npos) continue;                          /* our own */
      if(a.get("Path").find(host) != std::string::npos) continue;
      if(a.get("X-Gateway").find(host) != std::string::npos) continue;
      if(a.has("Control")) continue;
      if(nc.maxGroups > 0)
      {
         std::string ng = a.get("Newsgroups");
         int groups = ng.empty() ? 1 : 1 + (int)std::count(ng.begin(), ng.end(), ',');
         if(groups > nc.maxGroups) { say("  article %ld: posted to %d groups - not imported (spam?)", num, groups); continue; }
      }

      /* [News] IgnoreBinaries: a post with a file in it (uuencode / yEnc,
         or a MIME part that isn't text) isn't imported at all */
      if(nc.ignoreBinaries && !decode_attachments(a.body).empty())
      { say("  article %ld: binary post - not imported (IgnoreBinaries)", num); continue; }

      if(l.flag('b') && saveAttachments(a, l, attachments)) continue;

      bool otherParts = false;
      std::vector<std::string> text = article_text(a, otherParts);
      if(nc.ignoreBinaries && otherParts)
      { say("  article %ld: binary post - not imported (IgnoreBinaries)", num); continue; }
      bool blank = true;
      for(auto& t : text) if(!trim(t).empty()) { blank = false; break; }
      if(blank) { say("  article %ld: blank - not imported", num); continue; }

      std::string fromName, fromAddr;
      mail_name_addr(a.get("From"), fromName, fromAddr);
      std::string toName = "All";
      if(a.has("X-Comment-To")) { std::string n, ad; mail_name_addr(a.get("X-Comment-To"), n, ad); if(!n.empty()) toName = n; }
      std::string subj = trim(decode_words(a.get("Subject")));
      if(subj.empty()) subj = "(no subject)";
      auto cp = [&](const std::string& u) { std::string s = utf8_to_cp437(u); return l.flag('a') ? to_ascii(s) : s; };

      Message msg;
      if(!msg.setArea(l.area)) { say("!area %d: can't open", l.area); return done; }
      strncpy(msg.from, fit(cp(fromName), 35).c_str(), 35); msg.from[35] = 0;
      strncpy(msg.to,   fit(cp(toName), 35).c_str(), 35);   msg.to[35] = 0;
      strncpy(msg.subj, fit(cp(subj), 65).c_str(), 65);     msg.subj[65] = 0;
      time_t when = parse_date(a.get("Date"));
      if(when <= 0) when = time(nullptr);
      struct tm lt = *localtime(&when);
      msg.postDate.set(lt.tm_mday, lt.tm_mon + 1, lt.tm_year + 1900);
      msg.postTime.set(lt.tm_hour, lt.tm_min, lt.tm_sec);
      if(echo)
      {
         aka ak;
         if(ak.ofArea(ma) == 0)
         {
            msg.origZone = msg.destZone = ak.zone; msg.origNet = msg.destNet = ak.net;
            msg.origNode = msg.destNode = ak.node; msg.origPoint = msg.destPoint = ak.point;
         }
         msg.attr = MSGATTR_ECHOMAIL | (gate ? MSGATTR_LOCAL : MSGATTR_SENT);
      }

      /* kludges: an FTN MSGID made from the Message-ID (as gateways do),
         REPLY from the last References entry, the address to answer */
      std::string kl;
      char hex[16];
      std::string addr = origin.empty() ? host : origin;
      snprintf(hex, sizeof hex, "%08lx", crc32_of(id));
      kl += "\1MSGID: " + addr + " " + hex + "\r";
      std::string refs = trim(a.get("References"));
      std::string lastRef;
      if(!refs.empty())
      {
         size_t lt2 = refs.rfind('<');
         if(lt2 != std::string::npos) lastRef = refs.substr(lt2, refs.find('>', lt2) - lt2 + 1);
         snprintf(hex, sizeof hex, "%08lx", crc32_of(lastRef));
         kl += "\1REPLY: " + addr + " " + hex + "\r";
      }
      kl += std::string("\1PID: PB-X NewsLink ") + REVISION + "\r";
      kl += "\1RFCID: " + fit(id, 200) + "\r";
      if(!fromAddr.empty()) kl += "\1REPLYADDR: " + fit(fromAddr, 120) + "\r";
      if(!l.flag('r') && !a.get("Newsgroups").empty()) kl += "\1NEWSGROUPS: " + fit(a.get("Newsgroups"), 200) + "\r";
      kl += std::string("\1CHRS: ") + (l.flag('a') ? "ASCII 1" : "CP437 2") + "\r";

      std::string body;
      if(!l.flag('n')) body += "From Newsgroup: " + l.group + "\r\r";
      size_t bytes = 0;
      for(auto& t : text)
      {
         std::string line = cp(t);
         if(echo && (line.compare(0, 4, "--- ") == 0 || line == "---")) line = "-+-" + line.substr(3);  /* not a tear line */
         if(echo && line.compare(0, 10, " * Origin:") == 0) line = " + Origin:" + line.substr(10);
         if(line.compare(0, 8, "SEEN-BY:") == 0) line = "SEEN-BY;" + line.substr(8);
         body += line + "\r";
         bytes += line.size() + 1;
         if(bytes > 60000) { body += "[... the rest of this article was too long ...]\r"; break; }
      }
      if(otherParts) body += "[this article had attachments, not shown]\r";
      if(!l.flag('t') || echo)
         body += std::string("--- PB-X NewsLink ") + REVISION + "\r";
      if(echo)
      {
         std::string o = ma.origin[0] ? ma.origin : cfg.originline;
         body += " * Origin: " + fit(trim(o), 55) + " (" + origin + ")\r";
      }
      if(!writeMsgTmp(kl + body)) { say("!can't write MSGTMP"); return done; }

      long newNum = msg.msgBase()->appendMsg(msg);
      remove(pbx_msgtmp.c_str());
      if(newNum < 1) { say("!article %ld: writing to area %d failed", num, l.area); continue; }
      ids.add(newNum, 'I', id);
      if(!lastRef.empty() && ids.byId.count(lastRef))
      {
         Message parent;
         if(parent.read(ids.byId[lastRef], l.area))
         {
            Message mine;
            if(mine.read(newNum, l.area)) mine.addReply(parent);
         }
      }
      if(gate && ma.tag[0])
      {
         FILE *f = fopen(pbx_host_path_str(std::string(syspath) + "ECHOTOSS.LOG").c_str(), "a");
         if(f) { fprintf(f, "%s\n", ma.tag); fclose(f); }
      }
      done++;
      if(g_debug || done % 25 == 1) say("Imported article %ld into area %d as #%ld", num, l.area, newNum);
   }
   return done;
}

/* ------------------------------------------------------------------ */

static std::string
hostPathOf(const std::string& dos)
{
   char b[1024];
   pbx_host_path(dos.c_str(), b, sizeof b);
   return b;
}

std::string
pbx_host_path_str(const std::string& dos)
{
   return hostPathOf(dos);
}

static int
run(int argc, char **argv)
{
   pbx_log_args(argc, argv);                          /* PB-X: --log=<level> */
   std::string sysDir, sysDos, command;
   std::vector<std::string> cmdArgs;
   bool ri = false, ui = false, re = false, ue = false;
   long ix = 0;
   int onlyArea = 0, onlyServer = 0;

   for(int i = 1; i < argc; i++)
   {
      std::string a = argv[i];
      if(a.size() > 2 && (a[0] == '-' || a[0] == '/') && toupper((unsigned char)a[1]) == 'D') sysDir = a.substr(2);
      else if(a.size() > 2 && a[0] == '-' && a[1] == 'S') sysDos = a.substr(2);
      else if(a.size() > 4 && a[0] == '-' && a[1] == 'M')
      {
         std::string m = a.substr(2);
         size_t eq = m.find('=');
         if(eq == 1 || (eq == 2 && m[1] == ':')) pbx_map_drive(m[0], m.substr(eq + 1).c_str());
         else if(eq != std::string::npos) pbx_map_dir(m.substr(0, eq).c_str(), m.substr(eq + 1).c_str());
      }
      else if(a == "-d") g_debug = true;
      else if(a == "-ri") ri = true;
      else if(a == "-ui") ui = true;
      else if(a == "-re") re = true;
      else if(a == "-ue") ue = true;
      else if(a == "-ix" && i + 1 < argc) ix = atol(argv[++i]);
      else if(a == "-a" && i + 1 < argc) onlyArea = atoi(argv[++i]);
      else if(a == "-s" && i + 1 < argc) onlyServer = atoi(argv[++i]);
      else if(a == "-h" || a == "-?" || a == "/?")
      {
         printf("pbxnews %s - PB-X NewsLink (Usenet <-> message areas)\n"
                "usage: pbxnews [-D<dir>] [-d] [-ri|-ui] [-re|-ue] [-ix N] [-a area] [-s server#] [list [wildmat] | test]\n"
                "settings: PBX.INI [News]; see docs/NEWS.md\n", REVISION);
         return 0;
      }
      else if(command.empty()) command = lower(a);
      else cmdArgs.push_back(a);
   }

   if(sysDir.empty())
   {
      char cwd[1024];
      if(getcwd(cwd, sizeof cwd)) sysDir = cwd;
   }
   if(!sysDir.empty() && sysDir.back() != '/' && sysDir.back() != '\\') sysDir += PBX_SEP;
   if(chdir(sysDir.c_str()) != 0) { fprintf(stderr, "pbxnews: can't change to %s\n", sysDir.c_str()); return 2; }
#ifdef _WIN32
   if(sysDos.empty()) sysDos = sysDir;
#else
   if(sysDos.empty()) { sysDos = "C:\\PB\\"; pbx_map_dir("C:\\PB", sysDir.c_str()); }
#endif
   if(sysDos.back() != '\\') sysDos += '\\';

   PbxSettings st;
   pbx_set_data_dir(sysDos.c_str());
   st.load(sysDos.c_str());
   pbx_dbg_init(sysDos.c_str(), "PBXNEWS");
   pbx_logf(PBXL_NORMAL, "pbxnews start");
   NewsCfg nc = loadCfg(st);

   std::string data = pbx_data_dir() ? pbx_data_dir() : sysDir;
   if(data.back() != '/' && data.back() != '\\') data += PBX_SEP;
   g_newsDir = data + "NEWS" + std::string(1, PBX_SEP);
   MKDIR(g_newsDir.c_str());
   g_log = fopen((g_newsDir + "PBXNEWS.LOG").c_str(), "a");

   if(nc.disabled) { say("PB-X NewsLink is disabled (PBX.INI [News] Disabled = Yes)"); return 0; }
   if(nc.servers.empty()) { say("!No news server: add one in pbxcfg (Shift-F5, News)"); return 1; }

   /* ProBoard's own setup: CONFIG.PRO, MESSAGES.PB, the message bases */
   static QuietConsole console;
   pbx_session_console = &console;
   strcpy(syspath, sysDos.c_str());
   readconfig();
   pbx_own_msgtmp();
   pbx_session_start(sysDos.c_str());

   /* one server at a time (-s N picks one: 1 = the first) */
   auto connectTo = [&](Nntp& nntp, const NewsServerCfg& sv) -> bool {
      say("PB-X NewsLink %s: server %s (%s port %d%s)", REVISION, sv.title().c_str(), sv.server.c_str(),
          sv.realPort(), sv.tls ? ", TLS" : "");
      nntp.debug = g_debug;
      nntp.log = [](const std::string& s) { say("%s", s.c_str()); };
      if(!nntp.connect(sv.server, sv.realPort(), sv.tls, nc.timeout, sv.verify, sv.caFile))
      {
         say("!can't connect to %s: %s", sv.server.c_str(), nntp.error().c_str());
         return false;
      }
      if(sv.readerMode) nntp.modeReader();
      if(!sv.user.empty() && !nntp.login(sv.user, sv.pass))
      {
         say("!%s: %s", sv.server.c_str(), nntp.error().c_str());
         nntp.quit();
         return false;
      }
      return true;
   };

   if(command == "list" || command == "test")
   {
      int n = onlyServer > 0 ? onlyServer : 1;
      if(n > (int)nc.servers.size()) { say("!there is no news server %d", n); return 1; }
      const NewsServerCfg& sv = nc.servers[n - 1];
      if(sv.server.empty()) { say("!news server %d has no address", n); return 1; }
      Nntp nntp;
      if(!connectTo(nntp, sv)) { say("TEST FAILED: server %d (%s)", n, sv.title().c_str()); return 1; }
      if(command == "test")
      {
         say("TEST OK: server %d (%s) - connected%s", n, sv.title().c_str(),
             sv.user.empty() ? " (no login set)" : " and logged in");
         nntp.quit();
         return 0;
      }
      std::string wild = cmdArgs.empty() ? "" : cmdArgs[0];
      std::vector<std::string> act, desc;
      if(!nntp.listActive(wild, act)) { say("!LIST ACTIVE failed: %s", nntp.error().c_str()); nntp.quit(); return 1; }
      nntp.listNewsgroups(wild, desc);
      std::map<std::string, std::string> d;
      for(auto& l : desc)
      {
         size_t sp = l.find_first_of(" \t");
         if(sp != std::string::npos) d[l.substr(0, sp)] = trim(l.substr(sp + 1));
      }
      std::string fn = g_newsDir + "GROUPS" + std::to_string(n) + ".TXT";
      FILE *f = fopen(fn.c_str(), "w");
      for(auto& l : act)
      {
         char name[512] = ""; long hi = 0, lo = 0; char flag[8] = "";
         if(sscanf(l.c_str(), "%511s %ld %ld %7s", name, &hi, &lo, flag) < 1) continue;
         std::string ds = d.count(name) ? utf8_to_cp437(d[name]) : "";
         if(f) fprintf(f, "%s\t%ld\t%ld\t%s\t%s\n", name, hi, lo, flag, ds.c_str());
      }
      if(f) fclose(f);
      say("%zu newsgroups listed in %s", act.size(), fn.c_str());
      nntp.quit();
      return 0;
   }

   std::map<std::string, Ptr> ptrs = loadPtrs();
   int exported = 0, imported = 0, attachments = 0;
   remove((g_newsDir + "PBXNEWS.STOP").c_str());

   for(size_t si = 0; si < nc.servers.size(); si++)
   {
      const NewsServerCfg& sv = nc.servers[si];
      if(onlyServer > 0 && int(si) + 1 != onlyServer) continue;
      if(sv.disabled || sv.server.empty()) continue;
      bool any = false;
      for(const Link& l : nc.links)
         if(l.srv == int(si) && (!onlyArea || l.area == onlyArea)) any = true;
      if(!any) continue;
      if(stopRequested()) { say("stopped (PBXNEWS.STOP)"); break; }
      Nntp nntp;
      if(!connectTo(nntp, sv)) continue;

      for(const Link& l : nc.links)
      {
         if(l.srv != int(si)) continue;
         if(onlyArea && l.area != onlyArea) continue;
         if(stopRequested()) { say("stopped (PBXNEWS.STOP)"); break; }
         if(!nntp.connected()) { say("!disconnected by the server"); break; }
         MsgArea ma;
         if(!ma.read(l.area) || !ma.msgBase)
         {
            say("!area %d (for %s) doesn't exist", l.area, l.group.c_str());
            continue;
         }
         if(ma.msgKind == MSG_NET) { say("!area %d is a netmail area - skipped", l.area); continue; }
         say("area %d (%s) <-> %s%s", l.area, trim(ma.name).c_str(), l.group.c_str(),
             l.flags.empty() ? "" : (" [" + l.flags + "]").c_str());
         /* as Synchronet: an area goes to Usenet through ONE newsgroup, its
            first link (on any server); further links only bring articles in */
         bool exportLink = true;
         for(const Link& o : nc.links) { if(&o == &l) break; if(o.area == l.area) exportLink = false; }
         Ids ids;
         ids.load(l.area);
         /* pointers: article numbers belong to a server; server 1 keeps the old key */
         std::string key = std::to_string(l.area) + " " + l.group + (si ? "@" + std::to_string(si + 1) : std::string());
         Ptr& p = ptrs[key];
         if(exportLink) exported += exportArea(nntp, nc, l, ma, ids, p, re, ue);
         savePtrs(ptrs);
         imported += importArea(nntp, nc, l, ma, ids, p, ri, ui, ix, attachments);
         savePtrs(ptrs);
      }
      nntp.quit();
   }

   say("PB-X NewsLink %s done: %d exported, %d imported%s", REVISION, exported, imported,
       attachments ? (", " + std::to_string(attachments) + " attachments saved").c_str() : "");
   pbx_session_end();
   if(g_log) fclose(g_log);
   return 0;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxnews", run, argc, argv, [](const std::string& s) { say("%s", s.c_str()); }); }
