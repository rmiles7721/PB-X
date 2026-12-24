/*
 * mailcore.cpp - see mailcore.hpp
 */
#include "pbx_dbglog.hpp"
#include "mailcore.hpp"
#include "article.hpp"
#include "netconn.hpp"
#include "proboard.hpp"
#include "msgbase.hpp"
#include "pbx_platform.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>

MailCfg g_mail;
std::mutex g_pbLock;
static std::mutex g_logLock;

void
mail_log(const char *fmt, ...)
{
   char b[2048];
   va_list a;
   va_start(a, fmt);
   vsnprintf(b, sizeof b, fmt, a);
   va_end(a);
   std::lock_guard<std::mutex> g(g_logLock);
   time_t t = time(NULL);
   char ts[32];
   strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", localtime(&t));
   printf("%s %s\n", ts, b);
   fflush(stdout);
   pbx_logf(pbx_log_guess(b), "%s", b);
   if(!g_mail.logFile.empty())
      if(FILE *f = fopen(g_mail.logFile.c_str(), "a")) { fprintf(f, "%s %s\n", ts, b); fclose(f); }
}

static bool
yes(const std::string& v, bool def)
{
   return v.empty() ? def : strchr("YyTt1", v[0]) != nullptr;
}

bool
MailCfg::load(const PbxSettings& st, const std::string& dataDir, std::string& err)
{
   const char *E = "Email";
   domain = lower(trim(st.get(E, "Domain")));
   mailArea = atoi(st.get(E, "MailArea", "0").c_str());
   minLevel = atoi(st.get(E, "MinLevel", "0").c_str());
   smtpPort = atoi(st.get(E, "SmtpPort", "0").c_str());
   pop3Port = atoi(st.get(E, "Pop3Port", "0").c_str());
   submissionPort = atoi(st.get(E, "SubmissionPort", "0").c_str());
   smtpsPort = atoi(st.get(E, "SmtpsPort", "0").c_str());
   pop3sPort = atoi(st.get(E, "Pop3sPort", "0").c_str());
   imapPortS = atoi(st.get(E, "ImapServerPort", "0").c_str());
   imapsPort = atoi(st.get(E, "ImapsPort", "0").c_str());
   jmapPort = atoi(st.get(E, "JmapPort", "0").c_str());
   jmapsPort = atoi(st.get(E, "JmapsPort", "0").c_str());
   jmapUrl = trim(st.get(E, "JmapUrl"));
   authNeedsTls = yes(st.get(E, "LoginNeedsTLS"), true);
   listen = st.get(E, "Listen");
   certFile = st.get(E, "CertFile");
   keyFile = st.get(E, "KeyFile");
   maxSizeKB = atol(st.get(E, "MaxSizeKB", "10240").c_str());
   pop3Delete = yes(st.get(E, "Pop3Delete"), true);
   std::string r = st.get(E, "Relay");
   size_t c = r.rfind(':');
   if(c != std::string::npos && r.find(']') == std::string::npos) { relayHost = r.substr(0, c); relayPort = atoi(r.c_str() + c + 1); }
   else relayHost = r;
   relayTls = st.get(E, "RelayTLS", "StartTLS");
   relayUser = st.get(E, "RelayUser");
   relayPass = st.get(E, "RelayPassword");
   direct = !strcasecmp_pbx(trim(st.get(E, "Delivery", "Relay")).c_str(), "Direct");
   dnsServers = trim(st.get(E, "DnsServers"));
   heloName = trim(st.get(E, "HeloName"));
   dane = yes(st.get(E, "DANE"), true);
   mtaSts = yes(st.get(E, "MTASTS"), true);
   {
      std::string ca = trim(st.get(E, "CaFile"));
      if(ca.empty()) caFile = dataDir + "CACERT.PEM";
      else { char h[1024]; pbx_host_path(ca.c_str(), h, sizeof h); caFile = h; }
   }
   dkim = trim(st.get(E, "DKIM", "Direct"));
   dkimSelector = trim(st.get(E, "DkimSelector", "pbx"));
   {
      std::string k = trim(st.get(E, "DkimKeyFile"));
      if(k.empty()) dkimKey = dataDir + "DKIM.KEY";
      else { char h[1024]; pbx_host_path(k.c_str(), h, sizeof h); dkimKey = h; }
   }
   caWarnDays = atoi(st.get(E, "CaWarnDays", "45").c_str());
   retryMinutes = atoi(st.get(E, "RetryMinutes", "15").c_str());
   giveUpHours = atoi(st.get(E, "GiveUpHours", "72").c_str());
   std::string im = st.get(E, "Imap");
   c = im.rfind(':');
   if(c != std::string::npos) { imapHost = im.substr(0, c); imapPort = atoi(im.c_str() + c + 1); }
   else imapHost = im;
   imapTls = yes(st.get(E, "ImapTLS"), true);
   imapUser = st.get(E, "ImapUser");
   imapPass = st.get(E, "ImapPassword");
   imapFolder = st.get(E, "ImapFolder", "INBOX");
   imapDone = st.get(E, "ImapDeliveredFolder", "BBS-Delivered");
   imapRejected = st.get(E, "ImapRejectedFolder", "BBS-Rejected");
   imapPoll = atoi(st.get(E, "ImapPollSeconds", "120").c_str());
   attachKeepDays = atoi(st.get(E, "AttachKeepDays", "30").c_str());
   spamFilter = st.get(E, "SpamFilter", "None");
   spamHost = st.get(E, "SpamHost");
   spamRejectScore = atof(st.get(E, "SpamRejectScore", "0").c_str());
   spamSubject = st.get(E, "SpamSubjectTag", "[SPAM]");
   virusFilter = st.get(E, "VirusFilter", "None");
   virusHost = st.get(E, "VirusHost");
   forwardNetmailArea = atoi(st.get(E, "ForwardNetmailArea", "0").c_str());
   workDir = dataDir + "MAIL";
   pbx_mkdir(workDir.c_str());
   logFile = workDir + "/PBXMAIL.LOG";
   attachDos = st.get(E, "AttachDir");
   if(attachDos.empty()) attachDos = std::string(syspath) + "MAILATT\\";
   if(attachDos.back() != '\\') attachDos += '\\';
   { char h[1024]; pbx_host_path(attachDos.c_str(), h, sizeof h); attachHost = h; }
   attachDir = attachHost;
   forwardFile = workDir + "/FORWARD.TXT";
   if(domain.empty()) { err = "PBX.INI [Email] Domain is not set"; return false; }
   if(mailArea <= 0) { err = "PBX.INI [Email] MailArea is not set"; return false; }
   return true;
}

/* ------------------------------------------------------------ users */

std::string
mail_local_part(const std::string& name)
{
   std::string s;
   for(char ch : lower(trim(name)))
   {
      if(ch == ' ') ch = '.';
      if(isalnum((unsigned char)ch) || ch == '.' || ch == '_' || ch == '+' || ch == '-') s += ch;
   }
   std::string o;
   for(char ch : s) if(!(ch == '.' && !o.empty() && o.back() == '.')) o += ch;
   while(!o.empty() && o.back() == '.') o.pop_back();
   while(!o.empty() && o[0] == '.') o.erase(0, 1);
   return o;
}

std::string
mail_address_of(const std::string& userName)
{
   return mail_local_part(userName) + "@" + g_mail.domain;
}

static std::string
cstr(const char *s, size_t n)
{
   std::string r(s, strnlen(s, n));
   return trim(r);
}

std::string
mail_find_user(const std::string& who0)
{
   std::string who = trim(who0);
   if(who.size() > 1 && who[0] == '<' && who.back() == '>') who = who.substr(1, who.size() - 2);
   std::string lp;
   size_t at = who.rfind('@');
   if(at != std::string::npos)
   {
      if(lower(who.substr(at + 1)) != g_mail.domain) return "";
      lp = lower(who.substr(0, at));
   }
   std::lock_guard<std::mutex> g(g_pbLock);
   long n = User::numUsers();
   User u;
   for(long r = 0; r < n; r++)
   {
      if(!u.read(r)) continue;
      if(u.uFlags & UFLAG_DELETED) continue;
      if(u.level < g_mail.minLevel || u.level == 0 || (u.uFlags & UFLAG_GUEST)) continue;
      std::string nm = cstr(u.name, sizeof u.name), al = cstr(u.alias, sizeof u.alias);
      if(nm.empty()) continue;
      if(!lp.empty())
      {
         if(mail_local_part(nm) == lp || (!al.empty() && mail_local_part(al) == lp)) return nm;
      }
      else if(!strcasecmp_pbx(nm.c_str(), who.c_str()) || (!al.empty() && !strcasecmp_pbx(al.c_str(), who.c_str())) ||
              mail_local_part(nm) == lower(who))
         return nm;
   }
   return "";
}

bool
mail_check_password(const std::string& user, const std::string& pw)
{
   User u;
   {
      std::lock_guard<std::mutex> g(g_pbLock);
      char nm[36];
      snprintf(nm, sizeof nm, "%s", user.c_str());
      if(!u.search(nm) || (u.uFlags & UFLAG_DELETED) || pw.empty()) return false;
      /* locked out (level 0 or the Locked setting), guests, and levels below MinLevel have no mailbox login */
      if(u.level == 0 || (u.pbxFlags & PBXU_LOCKED) || (u.uFlags & UFLAG_GUEST) || u.level < g_mail.minLevel) return false;
   }
   return u.checkPassword(pw.c_str());            /* takes a moment (PBKDF2): not under the lock */
}

/* ------------------------------------------------------------ area */

std::string
BbsMail::kludge(const char *name) const
{
   size_t n = strlen(name);
   for(const std::string& k : kludges)
      if(k.size() > n && !strncasecmp(k.c_str(), name, n) && k[n] == ':') return trim(k.substr(n + 1));
   return "";
}

static std::string
fit(const std::string& s, size_t n)
{
   return s.size() > n ? s.substr(0, n) : s;
}

void
mail_load_bbs(Message& msg, BbsMail& m)
{
   m.num = msg.num;
   m.from = trim(msg.from); m.to = trim(msg.to); m.subj = trim(msg.subj);
   m.attr = msg.attr; m.prev = msg.prev;
   struct tm tm;
   memset(&tm, 0, sizeof tm);
   tm.tm_year = msg.postDate.year() - 1900; tm.tm_mon = msg.postDate.month() - 1; tm.tm_mday = msg.postDate.day();
   tm.tm_hour = msg.postTime[0]; tm.tm_min = msg.postTime[1]; tm.tm_sec = msg.postTime[2];
   tm.tm_isdst = -1;
   m.when = mktime(&tm);
   std::string text;
   char buf[4096];
   for(long off = 0;;)
   {
      word n = msg.readText(buf, off, sizeof buf);
      if(!n) break;
      text.append(buf, n);
      off += n;
      if(text.size() > (8u << 20)) break;
   }
   m.text.clear(); m.kludges.clear();
   std::string cur;
   auto line = [&](const std::string& l)
   {
      if(!l.empty() && l[0] == 1) m.kludges.push_back(l.substr(1));
      else m.text.push_back(l);
   };
   for(char c : text)
   {
      if(c == '\r' || c == char(0x8D)) { line(cur); cur.clear(); }
      else if(c != '\n') cur += c;
   }
   if(!cur.empty()) line(cur);
   while(!m.text.empty() && trim(m.text.back()).empty()) m.text.pop_back();
   std::vector<std::string> sub;
   if(msg.msgBase()->readKludges(msg, sub)) for(auto& k : sub) m.kludges.push_back(k);
}

static long
writeBbs(const std::string& from, const std::string& to, const std::string& subj, time_t when, uint32_t attr,
         const std::vector<std::string>& kludges, const std::vector<std::string>& text, std::string& err)
{
   Message msg;
   if(!msg.setArea(g_mail.mailArea)) { err = "mail area " + std::to_string(g_mail.mailArea) + " can't be opened"; return -1; }
   snprintf(msg.from, sizeof msg.from, "%s", fit(from, 35).c_str());
   snprintf(msg.to, sizeof msg.to, "%s", fit(to, 35).c_str());
   snprintf(msg.subj, sizeof msg.subj, "%s", fit(subj, 65).c_str());
   if(when <= 0) when = time(NULL);
   struct tm lt = *localtime(&when);
   msg.postDate.set(lt.tm_mday, lt.tm_mon + 1, lt.tm_year + 1900);
   msg.postTime.set(lt.tm_hour, lt.tm_min, lt.tm_sec);
   msg.attr = attr;
   std::string t;
   for(const std::string& k : kludges) t += "\1" + k + "\r";
   for(std::string l : text)
   {
      for(char& c : l) if(c == 1) c = '@';
      t += l + "\r";
   }
   FILE *f = fopen(pbx_msgtmp.c_str(), "wb");
   if(!f) { err = "can't write MSGTMP"; return -1; }
   fwrite(t.data(), 1, t.size(), f);
   fclose(f);
   long n = msg.msgBase()->appendMsg(msg);
   remove(pbx_msgtmp.c_str());
   msg.msgBase()->close();               /* a server: write it out now (the next use opens it again) */
   if(n < 1) err = "writing to the mail area failed";
   return n;
}

/* HTML -> plain text, roughly (for mail that has no text/plain part) */
std::string
mail_html_text(const std::string& h)
{
   std::string o, tag;
   bool in = false, skip = false;
   for(size_t i = 0; i < h.size(); i++)
   {
      char c = h[i];
      if(in)
      {
         if(c == '>')
         {
            in = false;
            std::string t = lower(tag);
            std::string n = t.substr(t[0] == '/' ? 1 : 0);
            n = n.substr(0, n.find_first_of(" \t\r\n/"));
            if(n == "style" || n == "script") skip = t[0] != '/';
            if(n == "br" || n == "p" || n == "div" || n == "tr" || n == "li" || n == "h1" || n == "h2" || n == "h3") o += "\n";
            tag.clear();
         }
         else tag += c;
         continue;
      }
      if(c == '<') { in = true; continue; }
      if(skip) continue;
      if(c == '&')
      {
         size_t e = h.find(';', i);
         if(e != std::string::npos && e - i < 8)
         {
            std::string ent = lower(h.substr(i + 1, e - i - 1));
            const char *r = ent == "nbsp" ? " " : ent == "amp" ? "&" : ent == "lt" ? "<" : ent == "gt" ? ">" :
                            ent == "quot" ? "\"" : ent == "#39" || ent == "apos" ? "'" : nullptr;
            if(r) { o += r; i = e; continue; }
         }
      }
      if(c == '\r') continue;
      o += c;
   }
   /* squeeze blank lines */
   std::string r;
   int nl = 0;
   for(char c : o) { if(c == '\n') { if(++nl > 2) continue; } else nl = 0; r += c; }
   return r;
}

static void
parseRfc(const std::vector<std::string>& rfc, Article& a, std::string& fromName, std::string& fromAddr,
         std::string& subj, std::vector<std::string>& text, bool& other)
{
   a.parse(rfc);
   mail_name_addr(decode_words(a.get("From")), fromName, fromAddr);
   if(fromName.empty()) fromName = fromAddr;
   subj = trim(decode_words(a.get("Subject")));
   if(subj.empty()) subj = "(no subject)";
   other = false;
   std::vector<std::string> t = article_text(a, other);
   bool hasPlain = false, hasHtml = false;
   mime_walk(a, [&](const MimePart& p)
   {
      if(p.attachment) return;
      if(p.type == "text/plain") hasPlain = true;
      if(p.type == "text/html") hasHtml = true;
   });
   bool empty = true;
   for(auto& l : t) if(!trim(l).empty()) empty = false;
   if(!hasPlain && hasHtml) empty = true;
   if(empty)
   {
      /* only HTML: make text of it */
      mime_walk(a, [&](const MimePart& p)
      {
         if(!empty || p.attachment || p.type != "text/html") return;
         std::string u = mail_html_text(to_utf8(p.data, p.charset));
         t.clear();
         size_t i = 0;
         while(i <= u.size()) { size_t e = u.find('\n', i); t.push_back(u.substr(i, e == std::string::npos ? std::string::npos : e - i)); if(e == std::string::npos) break; i = e + 1; }
         empty = false;
      });
   }
   for(const std::string& l : t) text.push_back(utf8_to_cp437(l));
   while(!text.empty() && trim(text.back()).empty()) text.pop_back();
   other = false;
   mime_walk(a, [&](const MimePart& p) { if(p.attachment) other = true; });
}

/* attachments of a message -> PB-X personal files for user (PVTFILES.PB) */
static std::vector<std::string>
saveAttachments(const Article& a, const std::string& user, const std::string& from, long num)
{
   std::vector<std::string> notes;
   int k = 0;
   mime_walk(a, [&](const MimePart& p)
   {
      if(!p.attachment || p.data.empty()) return;
      std::string name;
      for(char c : utf8_to_cp437(p.filename.empty() ? "attachment" + std::to_string(++k) + ".bin" : p.filename))
         name += (strchr("\\/:*?\"<>|", c) || (unsigned char)c < 32) ? '_' : c;
      if(name.size() > 60) name = name.substr(name.size() - 60);
      std::string dosDir = g_mail.attachDos + std::to_string(g_mail.mailArea) + "_" + std::to_string(num) + "\\";
      char host[1024];
      pbx_host_path(dosDir.c_str(), host, sizeof host);
      std::string hd = host;
      pbx_mkdir(g_mail.attachHost.c_str());
      pbx_mkdir(hd.c_str());
      std::string hp = hd + (hd.back() == '/' || hd.back() == '\\' ? "" : "/") + name;
      FILE *f = fopen(hp.c_str(), "wb");
      if(!f) return;
      fwrite(p.data.data(), 1, p.data.size(), f);
      fclose(f);
      /* the record ProBoard's "download personal files" lists */
      char pv[1024];
      pbx_host_path(FileName(syspath, "PVTFILES.PB"), pv, sizeof pv);
#ifndef _WIN32
      pbx_resolve_case(pv, sizeof pv);
#endif
      FILE *r = fopen(pv, "r+b");
      if(!r) r = fopen(pv, "w+b");
      if(r)
      {
         _PrivateFile pf;
         long rec = 0;
         while(fread(&pf, sizeof pf, 1, r) == 1 && pf.fname[0]) rec++;
         memset(&pf, 0, sizeof pf);
         pf.date.today();
         snprintf(pf.fname, sizeof pf.fname, "%s", (dosDir + name).c_str());
         snprintf(pf.to, sizeof pf.to, "%s", user.c_str());
         snprintf(pf.from, sizeof pf.from, "%s", fit(utf8_to_cp437(from), 35).c_str());
         snprintf(pf.desc, sizeof pf.desc, "Email attachment (message #%ld)", num);
         fseek(r, rec * long(sizeof pf), SEEK_SET);
         fwrite(&pf, sizeof pf, 1, r);
         fclose(r);
      }
      notes.push_back("[Attachment: " + name + " (" + std::to_string(p.data.size()) + " bytes) - download it with "
                      "\"personal files\"; kept " + std::to_string(g_mail.attachKeepDays) + " days]");
   });
   return notes;
}

bool
mail_deliver(const std::vector<std::string>& rfc, const std::string& user, std::string& err)
{
   Article a;
   std::string fromName, fromAddr, subj;
   std::vector<std::string> text;
   bool other;
   parseRfc(rfc, a, fromName, fromAddr, subj, text, other);
   std::vector<std::string> kl;
   if(!fromAddr.empty()) kl.push_back("REPLYADDR: " + fit(fromAddr, 120));
   std::string id = trim(a.get("Message-ID"));
   if(!id.empty()) kl.push_back("RFCID: " + fit(id, 200));
   kl.push_back("CHRS: CP437 2");
   time_t when = parse_date(a.get("Date"));
   std::lock_guard<std::mutex> g(g_pbLock);
   long n;
   if(other)
   {
      /* the files first (their notes go into the text), under the number the message will get */
      MsgArea ma;
      long next = (ma.read(g_mail.mailArea) && ma.msgBase) ? ma.highMsg() + 1 : 0;
      if(ma.msgBase) ma.msgBase->close();
      std::vector<std::string> notes = saveAttachments(a, user, fromName, next);
      if(!notes.empty()) { text.push_back(""); for(auto& x : notes) text.push_back(x); }
   }
   n = writeBbs(utf8_to_cp437(fromName), user, utf8_to_cp437(subj), when, MSGATTR_PRIVATE, kl, text, err);
   if(n > 0) mail_log("delivered mail from %s to %s (#%ld)", fromAddr.c_str(), user.c_str(), n);
   return n > 0;
}

bool
mail_queue_outgoing(const std::vector<std::string>& rfc, const std::string& user, const std::string& to, std::string& err)
{
   Article a;
   std::string fromName, fromAddr, subj;
   std::vector<std::string> text;
   bool other;
   parseRfc(rfc, a, fromName, fromAddr, subj, text, other);
   std::vector<std::string> kl = { "TO-ADDR: " + fit(to, 120), "CHRS: CP437 2" };
   std::string id = trim(a.get("Message-ID"));
   if(!id.empty()) kl.push_back("RFCID: " + fit(id, 200));
   if(other) text.push_back("[this message has attachments; they go out with it]");
   std::lock_guard<std::mutex> g(g_pbLock);
   long n = writeBbs(user, to, utf8_to_cp437(subj), time(NULL), MSGATTR_PRIVATE | MSGATTR_LOCAL, kl, text, err);
   if(n > 0)
   {
      /* the message as the mail program sent it goes out (attachments and all) */
      if(FILE *f = fopen((g_mail.workDir + "/OUT_" + std::to_string(n) + ".EML").c_str(), "wb"))
      {
         for(const std::string& l : rfc) { fwrite(l.data(), 1, l.size(), f); fwrite("\r\n", 1, 2, f); }
         fclose(f);
      }
      mail_log("queued mail from %s to %s (#%ld)", user.c_str(), to.c_str(), n);
   }
   return n > 0;
}

std::vector<BbsMail>
mail_list(const std::string& user)
{
   std::vector<BbsMail> v;
   std::lock_guard<std::mutex> g(g_pbLock);
   MsgArea ma;
   if(!ma.read(g_mail.mailArea) || !ma.msgBase) return v;
   long hi = ma.highMsg();
   for(long n = ma.lowMsg(); n > 0 && n <= hi; n++)
   {
      Message msg;
      if(!msg.read(n, g_mail.mailArea)) continue;
      if(msg.attr & MSGATTR_DELETED) continue;
      if(strcasecmp_pbx(trim(msg.to).c_str(), user.c_str())) continue;
      BbsMail m;
      mail_load_bbs(msg, m);
      v.push_back(m);
   }
   return v;
}

bool
mail_read(long num, BbsMail& m)
{
   std::lock_guard<std::mutex> g(g_pbLock);
   Message msg;
   if(!msg.read(num, g_mail.mailArea)) return false;
   mail_load_bbs(msg, m);
   return true;
}

bool
mail_delete(long num)
{
   std::lock_guard<std::mutex> g(g_pbLock);
   Message msg;
   if(!msg.read(num, g_mail.mailArea)) return false;
   bool ok = true;
   if(g_mail.pop3Delete) ok = msg.msgBase()->deleteMsg(msg);
   else msg.setFlag(MSGATTR_RECEIVED);
   msg.msgBase()->close();
   return ok;
}

/* ------------------------------------------------------------ RFC 5322 */

static std::string
qp(const std::string& utf8)
{
   std::string o, line;
   auto flush = [&](bool soft) { o += line + (soft ? "=\r\n" : "\r\n"); line.clear(); };
   for(size_t i = 0; i < utf8.size(); i++)
   {
      unsigned char c = utf8[i];
      std::string e;
      bool last = i + 1 == utf8.size();
      if(c == '=' || c > 126 || (c < 32 && c != '\t') || ((c == ' ' || c == '\t') && last))
      {
         char h[4];
         snprintf(h, sizeof h, "=%02X", c);
         e = h;
      }
      else e = std::string(1, char(c));
      if(line.size() + e.size() > 75) flush(true);
      line += e;
   }
   if(line == "." ) line = "=2E";
   flush(false);
   return o;
}

static std::string
angle(const std::string& id)
{
   std::string s = trim(id);
   if(s.empty()) return s;
   if(s[0] != '<') s = "<" + s + ">";
   return s;
}

std::vector<std::pair<std::string, std::string>> mail_attachments_of(long num);
std::string mail_mime(const std::string& head, const std::vector<std::string>& textUtf8, const std::vector<std::pair<std::string, std::string>>& files);

std::string
mail_to_rfc(const BbsMail& m, const std::string& toAddr)
{
   std::string fromAddr = m.kludge("REPLYADDR");
   if(fromAddr.empty()) fromAddr = mail_address_of(m.from);
   std::string r;
   r += "From: " + encode_words(cp437_to_utf8(m.from)) + " <" + fromAddr + ">\r\n";
   std::string toName = m.to.find('@') == std::string::npos ? m.to : "";
   r += "To: " + (toName.empty() ? "" : encode_words(cp437_to_utf8(toName)) + " ") + "<" + toAddr + ">\r\n";
   r += "Subject: " + encode_words(cp437_to_utf8(m.subj)) + "\r\n";
   r += "Date: " + format_date(m.when > 0 ? m.when : time(NULL)) + "\r\n";
   std::string id = m.kludge("RFCID");
   if(id.empty() || m.attr & MSGATTR_LOCAL)
      id = "<" + std::to_string(m.num) + "." + std::to_string(g_mail.mailArea) + "." + std::to_string(long(m.when)) + "@" + g_mail.domain + ">";
   r += "Message-ID: " + angle(id) + "\r\n";
   std::string re = m.kludge("IN-REPLY-TO");
   if(!re.empty()) r += "In-Reply-To: " + angle(re) + "\r\nReferences: " + angle(re) + "\r\n";
   std::vector<std::pair<std::string, std::string>> files;
   files = mail_attachments_of(m.num);          /* PB-X: also mail written on the BBS (the mailbox's uploads) */
   if(!files.empty())
   {
      std::vector<std::string> t;
      for(const std::string& l : m.text) t.push_back(cp437_to_utf8(l));
      return mail_mime(r, t, files);
   }
   r += "MIME-Version: 1.0\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: quoted-printable\r\n";
   r += "X-Mailer: PB-X pbxmail\r\n\r\n";
   for(const std::string& l : m.text) r += qp(cp437_to_utf8(l));
   return r;
}

std::string
mail_b64_lines(const std::string& s)
{
   static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   std::string o, line;
   int val = 0, bits = -6;
   auto put = [&](char c) { line += c; if(line.size() == 76) { o += line + "\r\n"; line.clear(); } };
   for(unsigned char c : s) { val = (val << 8) + c; bits += 8; while(bits >= 0) { put(T[(val >> bits) & 63]); bits -= 6; } }
   if(bits > -6) put(T[((val << 8) >> (bits + 8)) & 63]);
   while((o.size() + line.size()) % 4 && line.size() % 4) put('=');
   if(!line.empty()) o += line + "\r\n";
   return o;
}

/* the personal files (attachments) of message num */
std::vector<std::pair<std::string, std::string>>
mail_attachments_of(long num)
{
   std::vector<std::pair<std::string, std::string>> v;
   std::string dos = g_mail.attachDos + std::to_string(g_mail.mailArea) + "_" + std::to_string(num) + "\\";
   char host[1024];
   pbx_host_path(dos.c_str(), host, sizeof host);
#ifndef _WIN32
   pbx_resolve_case(host, sizeof host);
#endif
   std::string hd = host;
   if(DIR *d = opendir(hd.c_str()))
   {
      while(struct dirent *e = readdir(d))
      {
         std::string n = e->d_name;
         if(n == "." || n == "..") continue;
         std::string p = hd + (hd.back() == '/' || hd.back() == '\\' ? "" : "/") + n;
         if(FILE *f = fopen(p.c_str(), "rb"))
         {
            std::string data;
            char b[8192];
            size_t k;
            while((k = fread(b, 1, sizeof b, f)) > 0) data.append(b, k);
            fclose(f);
            v.push_back({ n, data });
         }
      }
      closedir(d);
   }
   return v;
}

std::string
mail_mime(const std::string& head, const std::vector<std::string>& textUtf8, const std::vector<std::pair<std::string, std::string>>& files)
{
   std::string body;
   for(const std::string& l : textUtf8) body += l + "\r\n";
   std::string r = head + "MIME-Version: 1.0\r\nX-Mailer: PB-X pbxmail\r\n";
   if(files.empty())
      return r + "Content-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: base64\r\n\r\n" + mail_b64_lines(body);
   std::string bd = "=_pbx_" + std::to_string(long(time(NULL)));
   r += "Content-Type: multipart/mixed; boundary=\"" + bd + "\"\r\n\r\n";
   r += "--" + bd + "\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: base64\r\n\r\n" + mail_b64_lines(body);
   for(auto& f : files)
      r += "--" + bd + "\r\nContent-Type: application/octet-stream; name=\"" + f.first + "\"\r\nContent-Disposition: attachment; filename=\"" +
           f.first + "\"\r\nContent-Transfer-Encoding: base64\r\n\r\n" + mail_b64_lines(f.second);
   return r + "--" + bd + "--\r\n";
}


/* ------------------------------------------------------------ SMTP client */

static std::string
b64(const std::string& s)
{
   static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   std::string o;
   size_t i = 0;
   for(; i + 2 < s.size(); i += 3)
   {
      unsigned v = (unsigned char)s[i] << 16 | (unsigned char)s[i + 1] << 8 | (unsigned char)s[i + 2];
      o += T[v >> 18]; o += T[(v >> 12) & 63]; o += T[(v >> 6) & 63]; o += T[v & 63];
   }
   if(i < s.size())
   {
      unsigned v = (unsigned char)s[i] << 16 | (i + 1 < s.size() ? (unsigned char)s[i + 1] << 8 : 0);
      o += T[v >> 18]; o += T[(v >> 12) & 63];
      o += i + 1 < s.size() ? T[(v >> 6) & 63] : '=';
      o += '=';
   }
   return o;
}

/* one SMTP reply (all its lines); code, or -1 */
static int
reply(NetConn& c, std::string& text)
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

bool
smtp_send(const std::string& from, const std::vector<std::string>& to, const std::string& unsignedData,
          std::string& err, bool& permanent)
{
   permanent = false;
   const std::string data = dkim_outgoing(unsignedData, g_mail.direct);
   if(g_mail.direct)                                     /* PB-X: no relay, straight to their MX */
   {
      bool all = true;
      for(const std::string& r : to)
      {
         bool perm = false;
         std::string e;
         if(!direct_send(from, r, data, e, perm)) { all = false; err = e; permanent = permanent || perm; }
      }
      return all;
   }
   if(g_mail.relayHost.empty()) { err = "no relay (PBX.INI [Email] Relay)"; return false; }
   NetConn c;
   bool implicitTls = !strcasecmp_pbx(g_mail.relayTls.c_str(), "TLS");
   if(!c.open(g_mail.relayHost, g_mail.relayPort, implicitTls, 60)) { err = c.error(); return false; }
   std::string t;
   auto cmd = [&](const std::string& s, int want) -> bool
   {
      if(!s.empty() && !c.writeLine(s)) { err = c.error(); return false; }
      int r = reply(c, t);
      if(r / 100 != want / 100)
      {
         err = (s.compare(0, 4, "AUTH") == 0 ? std::string("AUTH") : s) + ": " + (r < 0 ? c.error() : trim(t));
         if(r >= 500) permanent = true;
         return false;
      }
      return true;
   };
   if(!cmd("", 220)) return false;
   if(!cmd("EHLO " + g_mail.domain, 250)) return false;
   if(!implicitTls && !strcasecmp_pbx(g_mail.relayTls.c_str(), "StartTLS"))
   {
      if(!cmd("STARTTLS", 220)) { permanent = false; return false; }
      if(!c.startTls(g_mail.relayHost)) { err = c.error(); return false; }
      if(!cmd("EHLO " + g_mail.domain, 250)) return false;
   }
   if(!g_mail.relayUser.empty())
   {
      std::string caps = lower(t);
      if(caps.find("plain") != std::string::npos)
      {
         if(!cmd("AUTH PLAIN " + b64(std::string("\0", 1) + g_mail.relayUser + std::string("\0", 1) + g_mail.relayPass), 235)) { permanent = false; return false; }
      }
      else
      {
         if(!cmd("AUTH LOGIN", 334) || !cmd(b64(g_mail.relayUser), 334) || !cmd(b64(g_mail.relayPass), 235))
         { err = "AUTH LOGIN refused"; permanent = false; return false; }
      }
   }
   if(!cmd("MAIL FROM:<" + from + ">", 250)) return false;
   for(const std::string& r : to) if(!cmd("RCPT TO:<" + r + ">", 250)) return false;
   if(!cmd("DATA", 354)) return false;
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
   if(!c.writeAll(body) || !cmd(".", 250)) return false;
   c.writeLine("QUIT");
   return true;
}

/* when each queued message was first tried: MAIL\QUEUE.TXT "<num> <time>" */
static std::map<long, time_t>
loadQueue()
{
   std::map<long, time_t> q;
   if(FILE *f = fopen((g_mail.workDir + "/QUEUE.TXT").c_str(), "rt"))
   {
      long n, t;
      while(fscanf(f, "%ld %ld", &n, &t) == 2) q[n] = t;
      fclose(f);
   }
   return q;
}

static void
saveQueue(const std::map<long, time_t>& q)
{
   if(FILE *f = fopen((g_mail.workDir + "/QUEUE.TXT").c_str(), "wt"))
   {
      for(auto& x : q) fprintf(f, "%ld %ld\n", x.first, long(x.second));
      fclose(f);
   }
}

int
mail_send_queue()
{
   std::vector<BbsMail> out;
   {
      std::lock_guard<std::mutex> g(g_pbLock);
      MsgArea ma;
      if(!ma.read(g_mail.mailArea) || !ma.msgBase) return 0;
      long hi = ma.highMsg();
      for(long n = ma.lowMsg(); n > 0 && n <= hi; n++)
      {
         Message msg;
         if(!msg.read(n, g_mail.mailArea)) continue;
         if(!(msg.attr & MSGATTR_LOCAL) || (msg.attr & (MSGATTR_SENT | MSGATTR_DELETED))) continue;
         BbsMail m;
         mail_load_bbs(msg, m);
         /* where to: TO-ADDR kludge, an address typed as the name, or the
            address of the message this one answers */
         std::string to = m.kludge("TO-ADDR");
         if(to.empty() && m.to.find('@') != std::string::npos) to = m.to;
         if(to.empty() && m.prev > 0)
         {
            Message p;
            if(p.read(m.prev, g_mail.mailArea))
            {
               BbsMail pm;
               mail_load_bbs(p, pm);
               std::string ra = pm.kludge("REPLYADDR");
               if(!ra.empty() && !strcasecmp_pbx(pm.from.c_str(), m.to.c_str())) to = ra;
               std::string pid = pm.kludge("RFCID");
               if(!pid.empty()) m.kludges.push_back("IN-REPLY-TO: " + pid);
            }
         }
         if(to.empty()) continue;                    /* local mail between BBS users */
         m.kludges.push_back("TO-ADDR: " + to);
         out.push_back(m);
      }
   }
   if(out.empty()) return 0;
   std::map<long, time_t> q = loadQueue();
   int sent = 0;
   for(BbsMail& m : out)
   {
      std::string to = m.kludge("TO-ADDR");
      /* our own users: deliver here */
      std::string local = mail_find_user(to);
      std::string err;
      bool permanent = false, ok;
      std::string data = mail_to_rfc(m, to);
      std::string raw = g_mail.workDir + "/OUT_" + std::to_string(m.num) + ".EML";
      bool haveRaw = false;
      if(FILE *f = fopen(raw.c_str(), "rb"))
      {
         std::string d;
         char b[8192];
         size_t k;
         while((k = fread(b, 1, sizeof b, f)) > 0) d.append(b, k);
         fclose(f);
         data = d;
         haveRaw = true;
      }
      if(!local.empty())
      {
         std::vector<std::string> lines;
         size_t i = 0;
         while(i < data.size()) { size_t e = data.find("\r\n", i); lines.push_back(data.substr(i, e - i)); if(e == std::string::npos) break; i = e + 2; }
         ok = mail_deliver(lines, local, err);
      }
      else ok = smtp_send(mail_address_of(m.from), { to }, data, err, permanent);
      if(!q.count(m.num)) q[m.num] = time(NULL);
      bool giveUp = !ok && (permanent || time(NULL) - q[m.num] > g_mail.giveUpHours * 3600L);
      if(ok || giveUp)
      {
         std::lock_guard<std::mutex> g(g_pbLock);
         Message msg;
         if(msg.read(m.num, g_mail.mailArea)) { msg.setFlag(MSGATTR_SENT); msg.msgBase()->close(); }
         q.erase(m.num);
         if(haveRaw) remove(raw.c_str());
      }
      if(ok) { sent++; mail_log("sent #%ld from %s to %s", m.num, m.from.c_str(), to.c_str()); }
      else
      {
         mail_log("!#%ld to %s: %s%s", m.num, to.c_str(), err.c_str(), giveUp ? " - given up" : " - will retry");
         if(giveUp)
         {
            std::string e2;
            std::lock_guard<std::mutex> g(g_pbLock);
            writeBbs("Mail system", m.from, "Not delivered: " + m.subj, time(NULL), MSGATTR_PRIVATE,
                     { "CHRS: CP437 2" }, [&] {
                        std::vector<std::string> b = { "Your mail to " + to + " could not be delivered:", "", err, "",
                                                       "--- your message ---" };
                        for(const std::string& l : m.text) b.push_back(l);
                        return b; }(), e2);
         }
      }
   }
   saveQueue(q);
   return sent;
}
