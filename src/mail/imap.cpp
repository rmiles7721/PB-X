/*
 * imap.cpp - fetching mail from a catch-all mailbox at the web host (IMAP,
 * RFC 3501; MOVE RFC 6851), as emailgw.py did: every message is delivered
 * to the BBS users it was really sent to (Envelope-To / X-Original-To /
 * Delivered-To ..., else To/Cc), then moved to a "delivered" folder; mail
 * for nobody here goes to a "rejected" folder.  Nothing is deleted.
 * Replies to reply-<token>@domain go to forward.cpp.
 */
#include "ftnaddr.hpp"
#include "mailcore.hpp"
#include "article.hpp"
#include "netconn.hpp"
#include "proboard.hpp"
#include "pbx_platform.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>

bool forward_handle_reply(const std::vector<std::string>& lines, const std::string& rcpt);   /* forward.cpp */
bool forward_is_reply_address(const std::string& addr);
bool netmail_gate_address(const std::string& address, std::string& name, FtnAddr& to);
int netmail_gate(const std::vector<std::string>& lines, const std::string& rcpt);

class Imap
{
public:
   NetConn c;
   int tagNo = 0;
   bool hasMove = false;
   std::string delim = ".";
   std::string err;

   /* send a command, collect the untagged lines (literals included as text); true on OK */
   bool cmd(const std::string& s, std::vector<std::string>& out, bool hide = false)
   {
      out.clear();
      char tag[16];
      snprintf(tag, sizeof tag, "A%03d", ++tagNo);
      if(!c.writeLine(std::string(tag) + " " + s)) { err = c.error(); return false; }
      std::string l;
      for(;;)
      {
         if(!c.readLine(l)) { err = c.error(); return false; }
         /* a literal: {n} at the end - read n bytes (as lines) */
         size_t ob = l.rfind('{');
         if(!l.empty() && l.back() == '}' && ob != std::string::npos)
         {
            long n = atol(l.c_str() + ob + 1);
            std::string lit;
            if(n < 0 || !c.readBytes(size_t(n), lit)) { err = c.error(); return false; }
            out.push_back(l);
            out.push_back(lit);
            continue;
         }
         if(l.compare(0, strlen(tag) + 1, std::string(tag) + " ") == 0)
         {
            std::string st = l.substr(strlen(tag) + 1);
            if(st.compare(0, 2, "OK") == 0) return true;
            err = (hide ? std::string("LOGIN") : s) + ": " + st;
            return false;
         }
         out.push_back(l);
      }
   }
   static std::string q(const std::string& s)
   {
      std::string o = "\"";
      for(char ch : s) { if(ch == '"' || ch == '\\') o += '\\'; o += ch; }
      return o + "\"";
   }
   bool open()
   {
      if(!c.open(g_mail().imapHost, g_mail().imapPort, g_mail().imapTls, 60)) { err = c.error(); return false; }
      std::string l;
      if(!c.readLine(l) || l.compare(0, 4, "* OK") != 0) { err = "no IMAP greeting: " + l; return false; }
      std::vector<std::string> o;
      if(!cmd("LOGIN " + q(g_mail().imapUser) + " " + q(g_mail().imapPass), o, true)) return false;
      if(cmd("CAPABILITY", o)) for(auto& x : o) if(lower(x).find(" move") != std::string::npos) hasMove = true;
      if(cmd("LIST \"\" \"\"", o) && !o.empty())
      {
         /* * LIST (\Noselect) "." "" */
         size_t a = o[0].find('"');
         if(a != std::string::npos && o[0].size() > a + 2) delim = o[0].substr(a + 1, 1);
      }
      return true;
   }
   /* a folder, made if missing; some servers only take INBOX.<name> */
   std::string folder(const std::string& name)
   {
      std::vector<std::string> o;
      for(std::string cand : { name, "INBOX" + delim + name })
      {
         if(cmd("LIST \"\" " + q(cand), o) && !o.empty()) return cand;
      }
      for(std::string cand : { name, "INBOX" + delim + name })
         if(cmd("CREATE " + q(cand), o)) return cand;
      return "";
   }
   bool move(const std::string& uid, const std::string& to)
   {
      std::vector<std::string> o;
      if(to.empty()) return false;
      if(hasMove) return cmd("UID MOVE " + uid + " " + q(to), o);
      return cmd("UID COPY " + uid + " " + q(to), o) && cmd("UID STORE " + uid + " +FLAGS.SILENT (\\Deleted)", o) && cmd("EXPUNGE", o);
   }
   void close()
   {
      std::vector<std::string> o;
      cmd("LOGOUT", o);
      c.close();
   }
};

static std::vector<std::string>
lines(const std::string& raw)
{
   std::vector<std::string> v;
   size_t i = 0;
   while(i < raw.size())
   {
      size_t e = raw.find('\n', i);
      std::string l = raw.substr(i, e == std::string::npos ? std::string::npos : e - i);
      if(!l.empty() && l.back() == '\r') l.pop_back();
      v.push_back(l);
      if(e == std::string::npos) break;
      i = e + 1;
   }
   return v;
}

/* the @domain addresses a message was really delivered for (emailgw's rule) */
static std::vector<std::string>
recipients(const Article& a)
{
   static const char *ENV[] = { "Envelope-To", "X-Envelope-To", "X-Original-To", "Delivered-To", "X-Rcpt-To", nullptr };
   std::vector<std::string> found;
   std::string mbox = lower(g_mail().imapUser);
   auto add = [&](const std::string& v)
   {
      /* "a@x, B <b@x>" */
      std::string cur;
      int depth = 0;
      auto one = [&](const std::string& s)
      {
         std::string n, ad;
         mail_name_addr(s, n, ad);
         ad = lower(trim(ad));
         std::string tail = "@" + g_mail().domain;
         if(ad.size() <= tail.size() || ad.compare(ad.size() - tail.size(), std::string::npos, tail) != 0 || ad == mbox) return;
         for(auto& f : found) if(f == ad) return;
         found.push_back(ad);
      };
      for(char ch : v)
      {
         if(ch == '"' ) depth ^= 1;
         if(ch == ',' && !depth) { one(cur); cur.clear(); } else cur += ch;
      }
      if(!trim(cur).empty()) one(cur);
   };
   bool env = false;
   for(const char **h = ENV; *h; h++)
      for(auto& f : a.fields) if(!strcasecmp_pbx(f.first.c_str(), *h)) { env = true; add(f.second); }
   if(!env)
      for(auto& f : a.fields)
         if(!strcasecmp_pbx(f.first.c_str(), "To") || !strcasecmp_pbx(f.first.c_str(), "Cc")) add(f.second);
   return found;
}

int
mail_fetch()
{
   if(g_mail().imapHost.empty()) { mail_log("no IMAP mailbox set (PBX.INI [Email] Imap)"); return 0; }
   Imap im;
   if(!im.open()) { mail_log("!IMAP %s: %s", g_mail().imapHost.c_str(), im.err.c_str()); return -1; }
   std::vector<std::string> o;
   if(!im.cmd("SELECT " + Imap::q(g_mail().imapFolder), o)) { mail_log("!IMAP: %s", im.err.c_str()); im.close(); return -1; }
   std::vector<std::string> uids;
   if(im.cmd("UID SEARCH ALL", o))
      for(auto& l : o)
         if(l.compare(0, 9, "* SEARCH ") == 0 || l == "* SEARCH")
         {
            std::string r = l.size() > 9 ? l.substr(9) : "";
            size_t i = 0;
            while(i < r.size()) { size_t e = r.find(' ', i); std::string u = r.substr(i, e - i); if(!u.empty()) uids.push_back(u); if(e == std::string::npos) break; i = e + 1; }
         }
   std::string done = uids.empty() ? "" : im.folder(g_mail().imapDone);
   std::string rejected = uids.empty() ? "" : im.folder(g_mail().imapRejected);
   int n = 0;
   for(const std::string& uid : uids)
   {
      if(!im.cmd("UID FETCH " + uid + " (BODY.PEEK[])", o)) { mail_log("!IMAP fetch %s: %s", uid.c_str(), im.err.c_str()); continue; }
      std::string raw;
      for(size_t i = 0; i + 1 < o.size(); i++) if(o[i].find("BODY[]") != std::string::npos) { raw = o[i + 1]; break; }
      if(raw.empty()) continue;
      std::vector<std::string> ls = lines(raw);
      Article a;
      a.parse(ls);
      std::string subj = decode_words(a.get("Subject"));
      std::vector<std::string> rc = recipients(a);
      std::vector<std::string> users;
      bool replies = false, later = false;
      for(const std::string& r : rc)
      {
         if(forward_is_reply_address(r)) { forward_handle_reply(ls, r); replies = true; continue; }
         std::string u = mail_find_user(r);
         std::string who;
         FtnAddr net;
         if(!u.empty()) users.push_back(u);
         else if(netmail_gate_address(r, who, net))
         {
            int k = netmail_gate(ls, r);
            if(k > 0) replies = true;
            if(k < 0) later = true;
         }
         else mail_log("fetch: %s: no such user here", r.c_str());
      }
      if(users.empty() && later) continue;                     /* the next time */
      if(users.empty())
      {
         if(!replies) mail_log("fetch: uid %s \"%s\": no address here - moved to %s", uid.c_str(), subj.c_str(), rejected.c_str());
         im.move(uid, replies ? done : rejected);
         continue;
      }
      {
         std::string fromA, fn;
         mail_name_addr(a.get("From"), fn, fromA);
         FilterResult fr = mail_filter(ls, "", fromA, rc, "", true);
         if(fr.virus || fr.reject)
         {
            mail_log("fetch: uid %s \"%s\": %s - moved to %s", uid.c_str(), subj.c_str(),
                     fr.virus ? ("virus " + fr.virusName).c_str() : "spam", rejected.c_str());
            im.move(uid, rejected);
            continue;
         }
         if(fr.checked) mail_tag_spam(ls, fr);
      }
      bool ok = false;
      std::string err;
      for(const std::string& u : users)
         if(mail_receive(ls, u, err)) ok = true;
         else mail_log("!fetch: %s: %s", u.c_str(), err.c_str());
      if(!ok) { mail_log("!fetch: uid %s left in %s (will retry)", uid.c_str(), g_mail().imapFolder.c_str()); continue; }
      im.move(uid, done);
      n++;
   }
   im.close();
   if(n) mail_log("fetched %d message(s) from %s", n, g_mail().imapHost.c_str());
   return n;
}

/* PVTFILES.PB entries from email older than AttachKeepDays: the record and the file go */
void
mail_purge_attachments()
{
   std::lock_guard<std::mutex> g(g_pbLock);
   char pv[1024];
   pbx_host_path(FileName(syspath, "PVTFILES.PB"), pv, sizeof pv);
#ifndef _WIN32
   pbx_resolve_case(pv, sizeof pv);
#endif
   FILE *f = fopen(pv, "r+b");
   if(!f) return;
   _PrivateFile p;
   long rec = 0;
   Date today;
   today.today();
   int gone = 0;
   while(fread(&p, sizeof p, 1, f) == 1)
   {
      if(p.fname[0] && !strncasecmp(p.fname, g_mail().attachDos.c_str(), g_mail().attachDos.size()) &&
         today - p.date > g_mail().attachKeepDays)
      {
         char host[1024];
         pbx_host_path(p.fname, host, sizeof host);
         remove(host);
         memset(&p, 0, sizeof p);
         fseek(f, rec * long(sizeof p), SEEK_SET);
         fwrite(&p, sizeof p, 1, f);
         fseek(f, (rec + 1) * long(sizeof p), SEEK_SET);
         gone++;
      }
      rec++;
   }
   fclose(f);
   if(gone) mail_log("%d old attachment(s) removed", gone);
}
