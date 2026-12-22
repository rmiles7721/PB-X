/*
 * forward.cpp - forwarding BBS mail to callers' own email, and replies
 * coming back (as emailgw's forward.py did)
 *
 * DATA\MAIL\FORWARD.TXT:   <BBS user name> = <their own email address>
 *
 * Each new message for such a user in the email area (and the netmail area,
 * [Email] ForwardNetmailArea) is sent to that address, from
 * reply-<token>@<Domain>; the BBS keeps its copy.  A reply to that address
 * (it comes back through the catch-all mailbox or the SMTP server) is only
 * taken from the user's own address; the quoted original is cut off, and it
 * goes out the way the message came in:
 *    internet email -> email from the user's BBS address to the writer
 *    BBS email      -> BBS email to the writer
 *    netmail        -> netmail to the writer's name and address (pbxtoss sends it)
 */
#include "mailcore.hpp"
#include "article.hpp"
#include "proboard.hpp"
#include "msgbase.hpp"
#include "pbx_platform.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <random>
#include <dirent.h>

static const char *PREFIX = "reply-";

struct Token { std::string user; char kind = 'L'; int area = 0; long num = 0; long created = 0; };

static std::map<std::string, std::string>
forwards()
{
   std::map<std::string, std::string> m;
   if(FILE *f = fopen(g_mail.forwardFile.c_str(), "rt"))
   {
      char b[512];
      while(fgets(b, sizeof b, f))
      {
         std::string l = trim(b);
         if(l.empty() || l[0] == ';' || l[0] == '#') continue;
         size_t eq = l.find('=');
         if(eq == std::string::npos) continue;
         std::string u = trim(l.substr(0, eq)), a = trim(l.substr(eq + 1));
         if(!u.empty() && a.find('@') != std::string::npos) m[lower(u)] = a;
      }
      fclose(f);
   }
   return m;
}

static std::string tokensFile() { return g_mail.workDir + "/TOKENS.TXT"; }

static std::map<std::string, Token>
loadTokens()
{
   std::map<std::string, Token> t;
   if(FILE *f = fopen(tokensFile().c_str(), "rt"))
   {
      char b[512];
      while(fgets(b, sizeof b, f))
      {
         char tok[64], kind[4], user[64];
         int area; long num, created;
         if(sscanf(b, "%63s %3s %d %ld %ld %63[^\n]", tok, kind, &area, &num, &created, user) == 6)
            t[tok] = { user, kind[0], area, num, created };
      }
      fclose(f);
   }
   return t;
}

static void
saveTokens(const std::map<std::string, Token>& t)
{
   long cut = long(time(NULL)) - 120L * 86400;
   if(FILE *f = fopen(tokensFile().c_str(), "wt"))
   {
      for(auto& x : t)
         if(x.second.created >= cut)
            fprintf(f, "%s %c %d %ld %ld %s\n", x.first.c_str(), x.second.kind, x.second.area, x.second.num,
                    x.second.created, x.second.user.c_str());
      fclose(f);
   }
}

bool
forward_is_reply_address(const std::string& a)
{
   std::string l = lower(a);
   return l.compare(0, strlen(PREFIX), PREFIX) == 0 && l.size() > g_mail.domain.size() &&
          l.compare(l.size() - g_mail.domain.size() - 1, std::string::npos, "@" + g_mail.domain) == 0;
}

static std::string
b64lines(const std::string& s)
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
static std::vector<std::pair<std::string, std::string>>
attachmentsOf(long num)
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

static std::string
mime(const std::string& head, const std::vector<std::string>& textUtf8, const std::vector<std::pair<std::string, std::string>>& files)
{
   std::string body;
   for(const std::string& l : textUtf8) body += l + "\r\n";
   std::string r = head + "MIME-Version: 1.0\r\nX-Mailer: PB-X pbxmail\r\n";
   if(files.empty())
      return r + "Content-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: base64\r\n\r\n" + b64lines(body);
   std::string bd = "=_pbx_" + std::to_string(long(time(NULL)));
   r += "Content-Type: multipart/mixed; boundary=\"" + bd + "\"\r\n\r\n";
   r += "--" + bd + "\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: base64\r\n\r\n" + b64lines(body);
   for(auto& f : files)
      r += "--" + bd + "\r\nContent-Type: application/octet-stream; name=\"" + f.first + "\"\r\nContent-Disposition: attachment; filename=\"" +
           f.first + "\"\r\nContent-Transfer-Encoding: base64\r\n\r\n" + b64lines(f.second);
   return r + "--" + bd + "--\r\n";
}

/* new mail for users with forwarding: send a copy.  ptr file MAIL\FORWARD.PTR "<area> <last>" */
int
forward_scan()
{
   std::map<std::string, std::string> fw = forwards();
   if(fw.empty()) return 0;
   std::vector<int> areas = { g_mail.mailArea };
   if(g_mail.forwardNetmailArea > 0) areas.push_back(g_mail.forwardNetmailArea);
   std::map<int, long> ptr;
   std::string pf = g_mail.workDir + "/FORWARD.PTR";
   if(FILE *f = fopen(pf.c_str(), "rt")) { int a; long n; while(fscanf(f, "%d %ld", &a, &n) == 2) ptr[a] = n; fclose(f); }
   std::map<std::string, Token> tokens = loadTokens();
   std::mt19937 rng((unsigned)time(NULL) ^ (unsigned)(uintptr_t)&rng);
   int sent = 0;
   for(int area : areas)
   {
      struct Job { BbsMail m; std::string to; };
      std::vector<Job> jobs;
      {
         std::lock_guard<std::mutex> g(g_pbLock);
         MsgArea ma;
         if(!ma.read(area) || !ma.msgBase) continue;
         long hi = ma.highMsg();
         if(!ptr.count(area)) { ptr[area] = hi; continue; }          /* first time: nothing old */
         for(long n = ptr[area] + 1; n > 0 && n <= hi; n++)
         {
            ptr[area] = n;
            Message msg;
            if(!msg.read(n, area) || (msg.attr & MSGATTR_DELETED)) continue;
            auto it = fw.find(lower(trim(msg.to)));
            if(it == fw.end() || !strcasecmp_pbx(trim(msg.from).c_str(), trim(msg.to).c_str())) continue;
            BbsMail m;
            extern void mail_load_bbs(Message&, BbsMail&);
            mail_load_bbs(msg, m);
            jobs.push_back({ m, it->second });
         }
         if(ma.msgBase) ma.msgBase->close();
      }
      for(Job& j : jobs)
      {
         char tok[24];
         snprintf(tok, sizeof tok, "%08x%04x", unsigned(rng()), unsigned(rng() & 0xFFFF));
         Token t;
         t.user = trim(j.m.to); t.area = area; t.num = j.m.num; t.created = long(time(NULL));
         t.kind = area != g_mail.mailArea ? 'N' : j.m.kludge("REPLYADDR").empty() ? 'L' : 'I';
         std::string from = std::string(PREFIX) + tok + "@" + g_mail.domain;
         const char *what = t.kind == 'N' ? "netmail" : t.kind == 'I' ? "email" : "BBS email";
         std::string head = "From: " + encode_words(cp437_to_utf8(j.m.from) + " via " + g_mail.domain) + " <" + from + ">\r\n" +
                            "To: <" + j.to + ">\r\nSubject: " + encode_words(cp437_to_utf8(j.m.subj)) + "\r\n" +
                            "Date: " + format_date(j.m.when > 0 ? j.m.when : time(NULL)) + "\r\n" +
                            "Message-ID: <fwd." + std::string(tok) + "@" + g_mail.domain + ">\r\n";
         std::vector<std::string> text = { "[" + std::string(what) + " for " + cp437_to_utf8(t.user) + " on " + g_mail.domain +
                                           " from " + cp437_to_utf8(j.m.from) + " - reply to this email to answer it]", "" };
         for(const std::string& l : j.m.text) text.push_back(cp437_to_utf8(l));
         std::string err;
         bool perm;
         if(smtp_send(from, { j.to }, mime(head, text, area == g_mail.mailArea ? attachmentsOf(j.m.num) : decltype(attachmentsOf(0))()), err, perm))
         {
            tokens[tok] = t;
            sent++;
            mail_log("forwarded #%ld (%s) for %s to %s", j.m.num, what, t.user.c_str(), j.to.c_str());
         }
         else mail_log("!forward #%ld for %s: %s", j.m.num, t.user.c_str(), err.c_str());
      }
   }
   if(FILE *f = fopen(pf.c_str(), "wt")) { for(auto& x : ptr) fprintf(f, "%d %ld\n", x.first, x.second); fclose(f); }
   saveTokens(tokens);
   return sent;
}

/* the new text of an emailed reply, without the quoted original */
static std::vector<std::string>
replyText(const std::vector<std::string>& t)
{
   std::vector<std::string> o;
   for(const std::string& l : t)
   {
      std::string x = trim(l);
      if(!x.empty() && x[0] == '>') break;
      if(x.find("-----Original Message-----") != std::string::npos) break;
      if(x.compare(0, 3, "On ") == 0 && x.size() > 6 && x.compare(x.size() - 6, 6, "wrote:") == 0) break;
      if(x.compare(0, 5, "From:") == 0 && !o.empty() && trim(o.back()).empty()) break;   /* Outlook style header block */
      if(x.compare(0, 1, "[") == 0 && x.find(" - reply to this email to answer it]") != std::string::npos) break;
      o.push_back(l);
   }
   while(!o.empty() && trim(o.back()).empty()) o.pop_back();
   return o;
}

bool
forward_handle_reply(const std::vector<std::string>& lines, const std::string& rcpt)
{
   std::string tok = lower(rcpt.substr(strlen(PREFIX), rcpt.find('@') - strlen(PREFIX)));
   std::map<std::string, Token> tokens = loadTokens();
   auto it = tokens.find(tok);
   if(it == tokens.end()) { mail_log("reply to %s: unknown or expired", rcpt.c_str()); return false; }
   Token t = it->second;
   Article a;
   a.parse(lines);
   std::string n, from;
   mail_name_addr(decode_words(a.get("From")), n, from);
   std::map<std::string, std::string> fw = forwards();
   auto f = fw.find(lower(t.user));
   if(f == fw.end() || lower(trim(from)) != lower(trim(f->second)))
   {
      mail_log("reply to %s from %s refused: not %s's own address", rcpt.c_str(), from.c_str(), t.user.c_str());
      return false;
   }
   bool other;
   std::vector<std::string> utf = article_text(a, other);
   std::vector<std::string> text = replyText(utf);
   BbsMail orig;
   bool have;
   {
      std::lock_guard<std::mutex> g(g_pbLock);
      Message msg;
      extern void mail_load_bbs(Message&, BbsMail&);
      have = msg.read(t.num, t.area);
      if(have) mail_load_bbs(msg, orig);
   }
   if(!have) { mail_log("reply to %s: the original message is gone", rcpt.c_str()); return false; }
   std::string subj = orig.subj.compare(0, 3, "Re:") == 0 ? orig.subj : "Re: " + orig.subj;
   std::vector<std::string> cp;
   for(auto& l : text) cp.push_back(utf8_to_cp437(l));
   std::string err;
   bool ok;
   if(t.kind == 'I')
   {
      /* out to the Internet writer, from the user's BBS address, with any files */
      std::vector<std::pair<std::string, std::string>> files;
      mime_walk(a, [&](const MimePart& p) { if(p.attachment && !p.data.empty()) files.push_back({ p.filename.empty() ? "file.bin" : p.filename, p.data }); });
      std::string to = orig.kludge("REPLYADDR");
      std::string head = "From: " + encode_words(cp437_to_utf8(t.user)) + " <" + mail_address_of(t.user) + ">\r\nTo: <" + to + ">\r\n" +
                         "Subject: " + encode_words(cp437_to_utf8(subj)) + "\r\nDate: " + format_date(time(NULL)) + "\r\n" +
                         "Message-ID: <" + tok + "." + std::to_string(long(time(NULL))) + "@" + g_mail.domain + ">\r\n";
      std::string ref = orig.kludge("RFCID");
      if(!ref.empty()) head += "In-Reply-To: " + ref + "\r\nReferences: " + ref + "\r\n";
      bool perm;
      ok = smtp_send(mail_address_of(t.user), { to }, mime(head, text, files), err, perm);
   }
   else
   {
      /* a BBS email or a netmail to whoever wrote the original */
      std::lock_guard<std::mutex> g(g_pbLock);
      Message msg;
      ok = msg.setArea(t.area);
      if(ok)
      {
         snprintf(msg.from, sizeof msg.from, "%s", t.user.c_str());
         snprintf(msg.to, sizeof msg.to, "%s", orig.from.c_str());
         snprintf(msg.subj, sizeof msg.subj, "%s", subj.substr(0, 65).c_str());
         msg.postDate.today(); msg.postTime.now();
         msg.attr = MSGATTR_PRIVATE | MSGATTR_LOCAL | (t.kind == 'N' ? MSGATTR_NETMAIL : 0);
         Message om;
         if(om.read(t.num, t.area))
         {
            msg.destZone = om.origZone; msg.destNet = om.origNet; msg.destNode = om.origNode; msg.destPoint = om.origPoint;
            msg.origZone = om.destZone; msg.origNet = om.destNet; msg.origNode = om.destNode; msg.origPoint = om.destPoint;
         }
         std::string body;
         for(auto& l : cp) body += l + "\r";
         if(FILE *mf = fopen("MSGTMP", "wb")) { fwrite(body.data(), 1, body.size(), mf); fclose(mf); }
         long r = msg.msgBase()->appendMsg(msg);
         remove("MSGTMP");
         msg.msgBase()->close();
         ok = r > 0;
         if(ok && om.num > 0) { Message mine; if(mine.read(r, t.area)) mine.addReply(om); }
      }
      else err = "area " + std::to_string(t.area) + " can't be opened";
   }
   mail_log("reply by email from %s (%s) to %s: %s", t.user.c_str(), t.kind == 'I' ? "internet" : t.kind == 'N' ? "netmail" : "BBS email",
            orig.from.c_str(), ok ? "sent" : err.c_str());
   return ok;
}
