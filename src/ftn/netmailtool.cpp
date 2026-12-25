/*
 * netmailtool.cpp - what pbxcfg needs of the netmail area
 * (pbxcfg has no message base code of its own; it runs pbxtoss):
 *
 *   netmail list <out>          one line each: number, date, from, address, to,
 *                               address, flags, subject (tabs between them)
 *   netmail read <n> <out>      From: / To: / Date: / Subj: / Flags:, empty line, text
 *   netmail delete <n>
 *   netmail post <in>           To: / Address: / From: / Subj: / Reply: <n> /
 *                               Crash: Yes, empty line, text
 *
 * 0 = done, 1 = not found / not possible (the reason on standard error)
 */
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "proboard.hpp"
#include "msgbase.hpp"
#include "netmailtool.hpp"
#include "scanner.hpp"
#include "tosser.hpp"

typedef std::string S;

static S
tidy(S s)
{
   for(char& c : s) if((unsigned char)c < ' ') c = ' ';
   while(!s.empty() && s.back() == ' ') s.pop_back();
   return s;
}

static S
addr(int z, int n, int f, int p)
{
   if(!z && !n && !f) return "";
   S s = std::to_string(z) + ":" + std::to_string(n) + "/" + std::to_string(f);
   return p ? s + "." + std::to_string(p) : s;
}

static S
flagsOf(const Message& m)
{
   S f;
   if(m.attr & MSGATTR_LOCAL)    f += (m.attr & MSGATTR_SENT) ? "Sent " : "Waiting ";
   if(m.attr & MSGATTR_RECEIVED) f += "Read ";
   if(m.attr & MSGATTR_CRASH)    f += "Crash ";
   if(m.attr & MSGATTR_FILE)     f += "File ";
   return tidy(f);
}

static S
dateOf(const Message& m0)
{
   Message& m = const_cast<Message&>(m0);
   char b[40];
   snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d", m.postDate.year(), m.postDate.month(), m.postDate.day(), int(m.postTime[0]), int(m.postTime[1]));
   return b;
}

static int
fail(const S& why) { fprintf(stderr, "pbxtoss: %s\n", why.c_str()); return 1; }

int
ftn_netmail_tool(FtnConfig& c, const std::vector<S>& a)
{
   if(!c.netmailArea) return fail("there is no netmail area (FTN.INI [FTN] NetmailArea)");
   MsgArea ma;
   if(!ma.read(c.netmailArea) || !ma.msgBase) return fail("netmail area " + std::to_string(c.netmailArea) + " can't be opened");
   S what = a.empty() ? "" : a[0];
   if(what == "list" && a.size() > 1)
   {
      FILE *f = fopen(a[1].c_str(), "wb");
      if(!f) return fail("can't write " + a[1]);
      long hi = ma.highMsg();
      for(long n = ma.lowMsg(); n > 0 && n <= hi; n++)
      {
         Message m;
         if(!m.read(n, c.netmailArea) || (m.attr & MSGATTR_DELETED)) continue;
         fprintf(f, "%ld\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n", n, dateOf(m).c_str(), tidy(m.from).c_str(),
                 addr(m.origZone, m.origNet, m.origNode, m.origPoint).c_str(), tidy(m.to).c_str(),
                 addr(m.destZone, m.destNet, m.destNode, m.destPoint).c_str(), flagsOf(m).c_str(), tidy(m.subj).c_str());
      }
      return fclose(f) == 0 ? 0 : 1;
   }
   if((what == "read" && a.size() > 2) || (what == "delete" && a.size() > 1))
   {
      Message m;
      long n = atol(a[1].c_str());
      if(n <= 0 || !m.read(n, c.netmailArea) || (m.attr & MSGATTR_DELETED)) return fail("no netmail #" + a[1]);
      if(what == "delete") return m.msgBase()->deleteMsg(m) ? 0 : fail("netmail #" + a[1] + " can't be deleted");
      FtnMsg t;
      ftn_load_msg(m, t, false);
      FILE *f = fopen(a[2].c_str(), "wb");
      if(!f) return fail("can't write " + a[2]);
      fprintf(f, "From: %s\t%s\nTo: %s\t%s\nDate: %s\nSubj: %s\nFlags: %s\n\n", tidy(m.from).c_str(),
              addr(m.origZone, m.origNet, m.origNode, m.origPoint).c_str(), tidy(m.to).c_str(),
              addr(m.destZone, m.destNet, m.destNode, m.destPoint).c_str(), dateOf(m).c_str(), tidy(m.subj).c_str(), flagsOf(m).c_str());
      for(const S& l : t.body) fprintf(f, "%s\n", l.c_str());
      return fclose(f) == 0 ? 0 : 1;
   }
   if(what == "post" && a.size() > 1)
   {
      FILE *f = fopen(a[1].c_str(), "rb");
      if(!f) return fail("can't read " + a[1]);
      FtnMsg m;
      bool head = true, crash = false;
      long reply = 0;
      char b[4096];
      m.from = c.sysopName;
      while(fgets(b, sizeof b, f))
      {
         S l = b;
         while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
         if(!head) { m.body.push_back(l); continue; }
         if(l.empty()) { head = false; continue; }
         size_t p = l.find(':');
         S k = l.substr(0, p), v = p == S::npos ? "" : tidy(l.substr(p + 1));
         while(!v.empty() && v[0] == ' ') v.erase(0, 1);
         if(k == "To") m.to = v;
         else if(k == "From" && !v.empty()) m.from = v;
         else if(k == "Subj") m.subj = v;
         else if(k == "Address") { if(!m.dest.parse(v)) { fclose(f); return fail("bad address: " + v); } }
         else if(k == "Reply") reply = atol(v.c_str());
         else if(k == "Crash") crash = !v.empty() && strchr("YyTt1", v[0]);
      }
      fclose(f);
      if(m.to.empty()) return fail("nobody to send it to");
      if(!m.dest.valid()) return fail("no address");
      if(m.dest.domain.empty()) m.dest.domain = c.domainFor(m.dest.zone);
      if(!c.routeFor(m.dest)) return fail("no link takes mail for " + m.dest.str());
      m.orig = c.akaFor(m.dest);
      if(reply > 0)
      {
         Message o;
         if(o.read(reply, c.netmailArea))
         {
            FtnMsg t;
            ftn_load_msg(o, t, false);
            S id = t.kludge("MSGID");
            if(!id.empty()) m.kludges.push_back("REPLY: " + id);
         }
      }
      m.when = time(NULL);
      long n = pbx_write_area(c.netmailArea, m, MSGATTR_PRIVATE | MSGATTR_LOCAL | (crash ? MSGATTR_CRASH : 0));
      if(n < 1) return fail("the netmail can't be written");
      printf("%ld\n", n);
      return 0;
   }
   return fail("netmail list | read | delete | post");
}
