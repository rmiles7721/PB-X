/*
 * filter.cpp - spam and virus checks for incoming mail, done by programs
 * the sysop installs (both run on Windows and Linux):
 *   SpamAssassin  spamd, the SPAMC/1.5 protocol (CHECK)          [Email] SpamFilter = SpamAssassin
 *   Rspamd        its HTTP API, POST /checkv2                     [Email] SpamFilter = Rspamd
 *   ClamAV        clamd, INSTREAM                                  [Email] VirusFilter = ClamAV
 * If a filter can't be reached the mail goes through (and the log says so).
 */
#include "mailcore.hpp"
#include "netconn.hpp"
#include "article.hpp"
#include <cstdio>
#include <cstring>

static void
hostPort(const std::string& s, int def, std::string& host, int& port)
{
   size_t c = s.rfind(':');
   if(c != std::string::npos && s.find(']') == std::string::npos) { host = s.substr(0, c); port = atoi(s.c_str() + c + 1); }
   else { host = s; port = def; }
   if(host.empty()) host = "127.0.0.1";
}

static std::string
join(const std::vector<std::string>& lines)
{
   std::string d;
   for(const std::string& l : lines) d += l + "\r\n";
   return d;
}

/* clamd INSTREAM: "zINSTREAM\0", chunks of <4-byte length><data>, a 0 length; answer "stream: OK" */
static bool
clamav(const std::string& data, FilterResult& r)
{
   std::string host;
   int port;
   hostPort(g_mail.virusHost, 3310, host, port);
   NetConn c;
   if(!c.open(host, port, false, 60)) { mail_log("!ClamAV at %s:%d: %s - mail not scanned", host.c_str(), port, c.error().c_str()); return false; }
   std::string out("zINSTREAM\0", 10);
   for(size_t i = 0; i < data.size(); i += 65536)
   {
      size_t n = std::min<size_t>(65536, data.size() - i);
      unsigned char len[4] = { (unsigned char)(n >> 24), (unsigned char)(n >> 16), (unsigned char)(n >> 8), (unsigned char)n };
      out.append((const char *)len, 4);
      out.append(data, i, n);
   }
   out.append(std::string(4, '\0'));
   if(!c.writeAll(out)) { mail_log("!ClamAV: %s", c.error().c_str()); return false; }
   std::string ans, chunk;
   while(c.readBytes(1, chunk) && chunk[0] != '\0') ans += chunk;
   if(ans.size() > 6 && ans.compare(ans.size() - 6, 6, " FOUND") == 0)
   {
      r.virus = true;
      size_t p = ans.find(": ");
      r.virusName = p == std::string::npos ? ans : ans.substr(p + 2, ans.size() - p - 8);
   }
   else if(ans.find("OK") == std::string::npos) mail_log("!ClamAV answered: %s", ans.c_str());
   return true;
}

/* spamd: "CHECK SPAMC/1.5" ... answer "Spam: True ; 15.2 / 5.0" */
static bool
spamassassin(const std::string& data, FilterResult& r)
{
   std::string host;
   int port;
   hostPort(g_mail.spamHost, 783, host, port);
   NetConn c;
   if(!c.open(host, port, false, 120)) { mail_log("!SpamAssassin at %s:%d: %s - mail not checked", host.c_str(), port, c.error().c_str()); return false; }
   std::string req = "CHECK SPAMC/1.5\r\nContent-length: " + std::to_string(data.size()) + "\r\n\r\n" + data;
   if(!c.writeAll(req)) return false;
   std::string l;
   if(!c.readLine(l) || l.find("EX_OK") == std::string::npos) { mail_log("!SpamAssassin answered: %s", l.c_str()); return false; }
   while(c.readLine(l) && !l.empty())
      if(!strncasecmp(l.c_str(), "Spam:", 5))
      {
         r.spam = lower(l).find("true") != std::string::npos || lower(l).find("yes") != std::string::npos;
         size_t sc = l.find(';');
         if(sc != std::string::npos) sscanf(l.c_str() + sc + 1, " %lf / %lf", &r.score, &r.required);
      }
   r.checked = true;
   return true;
}

/* Rspamd HTTP API: POST /checkv2; {"action":"...","score":x,"required_score":y} */
static bool
rspamd(const std::string& data, const std::string& ip, const std::string& from, const std::vector<std::string>& rcpts,
       const std::string& helo, FilterResult& r)
{
   std::string host;
   int port;
   hostPort(g_mail.spamHost, 11333, host, port);
   NetConn c;
   if(!c.open(host, port, false, 120)) { mail_log("!Rspamd at %s:%d: %s - mail not checked", host.c_str(), port, c.error().c_str()); return false; }
   std::string req = "POST /checkv2 HTTP/1.0\r\nContent-Length: " + std::to_string(data.size()) + "\r\n";
   if(!ip.empty()) req += "IP: " + ip + "\r\n";
   if(!from.empty()) req += "From: " + from + "\r\n";
   for(auto& x : rcpts) req += "Rcpt: " + x + "\r\n";
   if(!helo.empty()) req += "Helo: " + helo + "\r\n";
   if(!c.writeAll(req + "\r\n" + data)) return false;
   std::string l, body, chunk;
   if(!c.readLine(l) || l.find(" 200") == std::string::npos) { mail_log("!Rspamd answered: %s", l.c_str()); return false; }
   while(c.readLine(l) && !l.empty()) {}
   while(c.readBytes(1, chunk)) body += chunk;
   auto num = [&](const char *k) -> double
   {
      size_t p = body.find(std::string("\"") + k + "\"");
      if(p == std::string::npos) return 0;
      p = body.find(':', p);
      return p == std::string::npos ? 0 : atof(body.c_str() + p + 1);
   };
   std::string action;
   size_t p = body.find("\"action\"");
   if(p != std::string::npos)
   {
      size_t q = body.find('"', body.find(':', p) + 1);
      size_t e = body.find('"', q + 1);
      if(q != std::string::npos && e != std::string::npos) action = body.substr(q + 1, e - q - 1);
   }
   r.score = num("score");
   r.required = num("required_score");
   r.checked = true;
   if(action == "reject") { r.spam = true; r.reject = true; }
   else if(action == "add header" || action == "rewrite subject") r.spam = true;
   else if(action == "soft reject" || action == "greylist") r.tempfail = true;
   return true;
}

FilterResult
mail_filter(const std::vector<std::string>& lines, const std::string& ip, const std::string& from,
            const std::vector<std::string>& rcpts, const std::string& helo, bool spamCheck)
{
   FilterResult r;
   std::string data = join(lines);
   std::string vf = lower(g_mail.virusFilter), sf = lower(g_mail.spamFilter);
   if(vf == "clamav") clamav(data, r);
   if(r.virus) { r.reject = true; return r; }
   if(spamCheck)
   {
      if(sf == "spamassassin") spamassassin(data, r);
      else if(sf == "rspamd") rspamd(data, ip, from, rcpts, helo, r);
      if(r.checked && g_mail.spamRejectScore > 0 && r.score >= g_mail.spamRejectScore) r.reject = true;
   }
   return r;
}

/* a spam message is delivered with X-Spam-Flag / X-Spam-Status and "[SPAM]" in the subject */
void
mail_tag_spam(std::vector<std::string>& lines, const FilterResult& r)
{
   char st[160];
   snprintf(st, sizeof st, "X-Spam-Status: %s, score=%.1f required=%.1f (PB-X: %s)", r.spam ? "Yes" : "No", r.score, r.required,
            g_mail.spamFilter.c_str());
   size_t end = 0;
   while(end < lines.size() && !lines[end].empty()) end++;
   if(r.spam)
      for(size_t i = 0; i < end; i++)
         if(!strncasecmp(lines[i].c_str(), "Subject:", 8)) { lines[i] = "Subject: " + g_mail.spamSubject + " " + trim(lines[i].substr(8)); break; }
   lines.insert(lines.begin(), st);
   if(r.spam) lines.insert(lines.begin(), "X-Spam-Flag: YES");
}
