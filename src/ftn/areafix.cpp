/*
 * areafix.cpp - AreaFix (see areafix.hpp)
 *
 * FSC-0057.003: the request is a netmail To "AreaFix" (or "AreaMgr"), the
 * subject is the link's AreaFix password, optionally followed by switches
 * (-L list, -Q query, -U unlinked, -H help).  Each line of the text:
 *    TAG or +TAG   link (wildcards * and ? allowed)
 *    -TAG          unlink
 *    %LIST %QUERY %LINKED %UNLINKED %HELP
 * Text after a tear line ("---") is ignored.
 */
#include "areafix.hpp"
#include "areareq.hpp"
#include "autoarea.hpp"
#include "proboard.hpp"
#include "msgbase.hpp"
#include <cstdio>
#include <cstring>
#include <ctime>

static std::string
upper(std::string s)
{
   for(char& c : s) c = char(toupper((unsigned char)c));
   return s;
}

static std::string
trim(const std::string& s)
{
   size_t a = 0, b = s.size();
   while(a < b && isspace((unsigned char)s[a])) a++;
   while(b > a && isspace((unsigned char)s[b - 1])) b--;
   return s.substr(a, b - a);
}

static bool
wild(const char *p, const char *s)
{
   for(; *p; p++, s++)
   {
      if(*p == '*')
      {
         while(*p == '*') p++;
         if(!*p) return true;
         for(; *s; s++) if(wild(p, s)) return true;
         return false;
      }
      if(!*s) return false;
      if(*p != '?' && toupper((unsigned char)*p) != toupper((unsigned char)*s)) return false;
   }
   return !*s;
}

/* the same for file echoes (FILEECHO.BBS) */
static bool
ftn_is_filefix(const FtnMsg& m)
{
   std::string t = upper(trim(m.to));
   return t == "FILEFIX" || t == "FILE FIX" || t == "FILEMGR" || t == "ALLFIX";
}

bool
ftn_is_areafix(const FtnMsg& m)
{
   std::string t = upper(trim(m.to));
   return m.area.empty() && (t == "AREAFIX" || t == "AREAMGR" || t == "AREALINK" || t == "ECHOMGR" || ftn_is_filefix(m));
}

static bool
linked(const FtnEcho& e, const FtnAddr& a)
{
   for(const FtnAddr& x : e.links) if(x == a) return true;
   return false;
}

/* the network an echo is of: its uplink's, any link's, else the address of its message area */
static std::string
network_of(const FtnConfig& c, const FtnEcho& e, bool file)
{
   for(const FtnAddr& a : e.links) if(const FtnLink *l = c.link(a)) if(l->uplink) return c.network(a);
   if(!e.links.empty()) return c.network(e.links[0]);
   MsgArea ma;
   if(!file && e.area && ma.read(e.area) && ma.aka < c.akas.size()) return c.network(c.akas[ma.aka]);
   return "";
}

static const char *HELP[] = {
   "Send a netmail to AreaFix at this system, with your AreaFix password as",
   "the subject.  One request per line:",
   "",
   "  ECHOTAG  or  +ECHOTAG   subscribe (* and ? wildcards are allowed)",
   "  -ECHOTAG                unsubscribe",
   "  %LIST                   every echo of your network this system carries",
   "  %QUERY  or  %LINKED     the echoes you are subscribed to",
   "  %UNLINKED               the echoes you are not subscribed to",
   "  %HELP                   this text",
   "",
   "An echo that isn't here is asked for at our uplinks; name it in full.",
   "",
   "The subject may also carry the switches -L, -Q, -U and -H.",
   nullptr };

bool
ftn_areafix(FtnConfig& c, FtnOutbound& out, const FtnMsg& m, const std::function<void(const std::string&)>& log)
{
   const bool file = ftn_is_filefix(m);
   const std::string robot = file ? "FileFix" : "AreaFix";
   std::vector<FtnEcho>& echoes = file ? c.fileEchoes : c.echoes;
   FtnAddr from = m.orig;
   if(from.domain.empty()) from.domain = c.domainFor(from.zone);
   FtnLink *l = c.link(from);
   std::vector<std::string> reply;
   bool changed = false;

   /* subject: password [switches] */
   std::string subj = trim(m.subj), pw = subj, sw;
   size_t sp = subj.find(' ');
   if(sp != std::string::npos) { pw = subj.substr(0, sp); sw = upper(subj.substr(sp + 1)); }

   if(!l || l->areafixPw.empty() || upper(pw) != upper(l->areafixPw) || !l->active)
   {
      log("  " + robot + ": refused request from " + from.str() + " (" + (l ? "wrong password" : "not a link") + ")");
      reply.push_back("Your " + robot + " request was refused: " +
                      std::string(l ? "the password is wrong or AreaFix is off for your link." : "your system is not a link of this one."));
   }
   else
   {
      std::vector<std::string> cmds;
      for(const std::string& w : { std::string("-L"), std::string("-Q"), std::string("-U"), std::string("-H") })
         if(sw.find(w) != std::string::npos)
            cmds.push_back(w == "-L" ? "%LIST" : w == "-Q" ? "%QUERY" : w == "-U" ? "%UNLINKED" : "%HELP");
      for(const std::string& line : m.body)
      {
         std::string t = trim(line);
         if(t.compare(0, 3, "---") == 0) break;
         if(t.empty() || t.compare(0, 8, "* Origin") == 0) continue;
         cmds.push_back(t);
      }
      const std::string net = c.network(from);              /* a link sees and gets its own network only */
      for(std::string t : cmds)
      {
         std::string u = upper(t);
         size_t s = u.find(' ');
         std::string word = s == std::string::npos ? u : u.substr(0, s);
         if(word == "%HELP") { for(const char **h = HELP; *h; h++) { std::string t2 = *h; for(size_t p; file && (p = t2.find("AreaFix")) != std::string::npos; ) t2.replace(p, 7, "FileFix"); reply.push_back(t2); } reply.push_back(""); continue; }
         if(word == "%LIST" || word == "%QUERY" || word == "%LINKED" || word == "%UNLINKED")
         {
            reply.push_back(word == "%LIST" ? "Echoes carried here (* = you are subscribed):" :
                            word == "%UNLINKED" ? "Echoes you are not subscribed to:" : "Echoes you are subscribed to:");
            int n = 0;
            for(const FtnEcho& e : echoes)
            {
               bool in = linked(e, from);
               if(!in && (network_of(c, e, file) != net || (!l->sysop && c.sysopEcho(e.tag)))) continue;
               if((word == "%QUERY" || word == "%LINKED") && !in) continue;
               if(word == "%UNLINKED" && in) continue;
               reply.push_back(std::string(word == "%LIST" && in ? " * " : "   ") + e.tag);
               n++;
            }
            reply.push_back("(" + std::to_string(n) + ")");
            reply.push_back("");
            continue;
         }
         if(word[0] == '%') { reply.push_back(t + ": not a command here (send %HELP)"); continue; }
         bool del = word[0] == '-';
         std::string pat = (word[0] == '-' || word[0] == '+') ? word.substr(1) : word;
         if(pat.empty()) continue;
         int hits = 0;
         bool other = false, closed = false;
         for(FtnEcho& e : echoes)
         {
            if(!wild(pat.c_str(), e.tag.c_str())) continue;
            bool in = linked(e, from);
            if(!in && network_of(c, e, file) != net) { other = true; continue; }
            if(!in && !del && !l->sysop && c.sysopEcho(e.tag)) { closed = true; continue; }
            hits++;
            if(del && in)
            {
               for(size_t i = 0; i < e.links.size(); i++) if(e.links[i] == from) { e.links.erase(e.links.begin() + i); break; }
               reply.push_back(e.tag + ": unsubscribed");
               changed = true;
            }
            else if(!del && !in)
            {
               e.links.push_back(from);
               reply.push_back(e.tag + ": subscribed" + (ftn_request_open(c, e.tag, file) ? ", still waiting for our uplink" : ""));
               changed = true;
            }
            else reply.push_back(e.tag + (del ? ": you were not subscribed" : ": already subscribed"));
         }
         if(hits) continue;
         const std::string tag = ftn_echo_tag(pat);
         std::string asked;
         if(!del && !l->sysop && !tag.empty() && pat.find_first_of("*?") == std::string::npos && c.sysopEcho(tag)) closed = true;
         if(closed && !other)
         {
            reply.push_back(pat + (pat.find_first_of("*?") == std::string::npos ? ": only for sysops of a node" : ": no such echo here"));
            continue;
         }
         if(!del && !other && !l->uplink && !tag.empty() && pat.find_first_of("*?") == std::string::npos) asked = ftn_request_new(c, out, from, tag, file, log);
         if(!asked.empty())
         {
            reply.push_back(tag + ": not here yet, asked " + asked + " for it.  You are subscribed when it comes.");
            changed = true;
         }
         else if(other && pat.find_first_of("*?") == std::string::npos) reply.push_back(pat + ": not an echo of your network");
         else reply.push_back(pat + ": no such echo here");
      }
      if(changed && !(file ? c.saveFileEchoes() : c.saveAreas())) { reply.push_back("(could not save the changes - the sysop has been told)"); log("!AreaFix: can't save the echo list"); changed = false; }
      log("  " + robot + ": request from " + from.str() + (changed ? ", subscriptions changed" : ""));
   }

   /* the answer; not to another robot, or the two go on for ever */
   {
      std::string who = upper(trim(m.from));
      for(const char *x : { "AREAFIX", "AREAMGR", "AREALINK", "ECHOMGR", "FILEFIX", "ALLFIX", "UPLINK MANAGER" })
         if(who.compare(0, strlen(x), x) == 0) { log("  AreaFix: no answer to " + m.from); return changed; }
      if(upper(trim(m.subj)).compare(0, 13, "AREAFIX REPLY") == 0 || upper(trim(m.subj)).compare(0, 13, "FILEFIX REPLY") == 0) { log("  AreaFix: no answer to an answer"); return changed; }
   }
   FtnMsg r;
   r.orig = c.akaFor(from);
   r.dest = from;
   r.from = robot;
   r.to = m.from.empty() ? "Sysop" : m.from;
   r.subj = robot + " reply";
   r.when = time(NULL);
   r.attr = FA_PRIVATE;
   char id[16];
   snprintf(id, sizeof id, "%08x", ftn_serial(c.workDir));
   r.kludges.push_back("MSGID: " + r.orig.str() + " " + id);
   std::string rid = m.kludge("MSGID");
   if(!rid.empty()) r.kludges.push_back("REPLY: " + rid);
   r.kludges.push_back("PID: PB-X pbxtoss");
   r.kludges.push_back("TZUTC: " + ftn_tzutc(r.when));
   r.kludges.push_back("CHRS: CP437 2");
   r.body = reply;
   r.body.push_back("");
   r.body.push_back("--- PB-X pbxtoss " + robot);
   if(const FtnLink *rt = c.routeFor(from)) out.netmail(*rt, r);
   else log("!AreaFix: no route back to " + from.str());
   return changed;
}
