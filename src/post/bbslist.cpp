/*
 * bbslist.cpp - PB-X: the board's entry for the Synchronet BBS List
 *
 * Synchronet boards send each other their list as messages in the echo SYNCDATA:
 * to SBL, subject = the board's name, and in the text the fields as "Name: value"
 * lines (for old versions) and again as JSON between json-begin and json-end.
 * Written from the description of that format in Synchronet's exec/sbbslist.js
 * and exec/load/sbbslist_lib.js; no code of it is used.
 *
 * Copyright (C) 2026-2027 PB-X contributors.  GPL 3.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <set>
#include <string>
#include <vector>
#include <sys/stat.h>
#define Use_MsgBase
#define Use_LinkedList
#include "pbx_dbglog.hpp"
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_version.h"
#include "bbsdata.hpp"
#include "ftncfg.hpp"
#include "bbslist.hpp"
#ifdef _WIN32
#  include <io.h>
#  include <share.h>
#else
#  include <unistd.h>
#endif
#ifndef O_BINARY
#  define O_BINARY 0
#endif

typedef std::string S;

static long long sizeOf(const S& dos)
{
   struct stat s;
   return stat(bbs_host(dos).c_str(), &s) ? 0 : (long long)s.st_size;
}

/* file areas, and the files in their lists; areas that share a list count it once */
static void countFiles(long& areas, long& files)
{
   std::set<S> seen;
   areas = files = 0;
   for(int n = 1; n <= FileArea::highAreaNum(); n++)
   {
      FileArea fa;
      if(!fa.read(n) || !fa.name[0]) continue;
      areas++;
      const S list = bbs_host(fa.listpath[0] ? S(fa.listpath) : S(fa.filepath) + "FILES.BBS");
      S d;
      if(!seen.insert(list).second || !bbs_read_file(list, d)) continue;
      for(size_t i = 0; i < d.size();)
      {
         const char c = d[i];
         if((unsigned char)c > ' ' && !strchr("-;|+", c)) files++;
         size_t e = d.find('\n', i);
         i = e == S::npos ? d.size() : e + 1;
      }
   }
}

/* message areas, and the messages in them by the size of their index */
static void countMsgs(long& areas, long& msgs)
{
   areas = msgs = 0;
   bool hudson = false;
   for(int n = 1; n <= MsgArea::highAreaNum(); n++)
   {
      MsgArea ma;
      if(!ma.read(n) || !ma.name[0]) continue;
      areas++;
      if(ma.msgBaseType == MSGBASE_SQUISH) msgs += long(sizeOf(S(ma.path) + ".SQI") / 12);
      else if(ma.msgBaseType == MSGBASE_JAM) msgs += long(sizeOf(S(ma.path) + ".JDX") / 8);
      else if(ma.msgBaseType == MSGBASE_HUDSON) hudson = true;
   }
   S d;
   if(hudson && bbs_read_file(bbs_host(S(cfg.msgpath) + "MSGINFO.BBS"), d) && d.size() >= 6) msgs += (unsigned char)d[4] | (unsigned char)d[5] << 8;
}

/* the different games of the door list (docs/DOORLIST.md) */
static long countDoors()
{
   S d;
   std::set<S> names;
   if(!bbs_read_file(bbs_host(bbs_data + "DOORLIST.DAT"), d)) return 0;
   for(size_t i = 0; i < d.size();)
   {
      size_t e = d.find('\n', i);
      if(e == S::npos) e = d.size();
      if(d[i] == 'G' && i + 2 < e && d[i + 1] == '\t')
      {
         S n = bbs_trim(d.substr(i + 2, d.find_first_of("\t\r\n", i + 2) - i - 2));
         for(char& c : n) c = char(tolower((unsigned char)c));
         if(!n.empty() && n != "-") names.insert(n);
      }
      i = e + 1;
   }
   return long(names.size());
}

static S quoted(const S& s)
{
   S o = "\"";
   for(char c : s)
   {
      if(c == '"' || c == '\\') o += '\\';
      if((unsigned char)c >= ' ') o += c;
   }
   return o + "\"";
}

static S line(const char *name, const S& value)
{
   char b[16];
   snprintf(b, sizeof b, "%-15s", (S(name) + ":").c_str());
   return value.empty() ? S() : b + value + "\r\n";
}

/* a network's name as people write it; FTN.INI has the short one in small letters */
static S shown(const S& domain)
{
   static const char *const names[][2] = { { "fidonet", "FidoNet" }, { "fsxnet", "fsxNet" }, { "agoranet", "AgoraNet" }, { "tqwnet", "tqwNet" }, { "chefnet", "ChefNet" }, { "alley", "Alley Realms" }, { "zeronet", "Zer0net" } };
   for(auto& n : names) if(domain == n[0]) return n[1];
   return domain;
}

BbsListEntry bbslist_entry(const PbxSettings& st)
{
   static const char *sec = "BBSList";
   BbsListEntry e;
   auto set = [&](const char *key, const S& def = "") { S v = bbs_trim(st.get(sec, key)); return v.empty() ? def : v; };
   auto most = [&](const char *what, const S& v, size_t len) { if(v.size() > len) e.problems.push_back(S(what) + " is longer than " + std::to_string(len) + " letters: " + v); };
   const S name = set("Name", bbs_trim((char *)cfg.bbsname)), sysop = set("Sysop", bbs_trim((char *)cfg.sysopname)),
           address = set("Address", bbs_trim(st.get("Web", "HostName"))), site = set("WebSite"), location = set("Location"), email = set("Email"),
           software = S("PB-X ") + PBX_VERSION;
   const int year = st.number(sec, "Year", 0, 1970, 2100);
   if(name.empty()) e.problems.push_back("the board has no name");
   if(sysop.empty()) e.problems.push_back("the sysop has no name");
   if(address.empty()) e.problems.push_back("there is no address to call (Address)");
   if(!set("Year").empty() && !year) e.problems.push_back("Year is no year: " + set("Year"));
   most("the name", name, 30); most("the sysop's name", sysop, 25); most("the address", address, 35);
   most("the web site", site, 40); most("the location", location, 30); most("the email address", email, 40);
   std::vector<S> desc;
   for(int i = 1; i <= 5; i++)
   {
      S d = set(("Description" + std::to_string(i)).c_str());
      most("a line of the description", d, 50);
      if(!d.empty()) desc.push_back(d);
   }
   if(desc.empty()) e.problems.push_back("there is no description");

   struct Service { S protocol; int port; };
   std::vector<Service> services;
   auto yes = [&](const char *s, const char *def) { const S v = st.get(s, "Enabled", def); return !v.empty() && strchr("YyTt1", v[0]); };
   if(yes("Telnet", "Yes")) services.push_back({ "telnet", st.number("Telnet", "Port", 23, 1, 65535) });
   if(yes("SSH", "No")) services.push_back({ "ssh", st.number("SSH", "Port", 22, 1, 65535) });
   if(services.empty()) e.problems.push_back("neither telnet nor SSH is on");

   FtnConfig fc;
   fc.load(bbs_dos.c_str());
   std::vector<std::pair<S, S>> nets;     /* networks we have an active link in, each once */
   for(const FtnAddr& k : fc.akas)
   {
      bool linked = false;
      for(const FtnLink& l : fc.links) if(l.active && fc.network(l.addr) == fc.network(k)) linked = true;
      for(auto& n : nets) if(n.first == shown(fc.network(k))) linked = false;
      if(linked && nets.size() < 10) nets.push_back({ shown(fc.network(k)), k.str4() });
   }
   e.area = st.number(sec, "Area", 0, 1, 65535);
   if(!e.area) if(const FtnEcho *echo = fc.echo("SYNCDATA")) e.area = echo->area;
   MsgArea ma;
   if(!e.area) e.problems.push_back("the echo SYNCDATA is not in AREAS.BBS; ask your hub for it, or give its area (Area)");
   else if(!ma.read(e.area) || !ma.name[0]) e.problems.push_back("there is no message area " + std::to_string(e.area));
   else if(ma.msgKind != MSG_ECHO) e.problems.push_back("message area " + std::to_string(e.area) + " is no echo");

   long subs, msgs, dirs, files;
   countMsgs(subs, msgs);
   countFiles(dirs, files);
   const long doors = set("Doors").empty() ? countDoors() : st.number(sec, "Doors", 0, 0, 99999), users = User::numUsers();
   auto num = [](long n) { return n > 0 ? std::to_string(n) : S(); };

   S& t = e.text;
   t += line("Name", name);
   if(year) { char b[8]; snprintf(b, sizeof b, "%02d", year % 100); t += line("Birth", S("01/01/") + b); }
   t += line("Software", software) + line("Sysop", sysop) + line("e-mail", email) + line("Web-site", site) + line("Location", location);
   for(const Service& s : services) if(s.protocol == "telnet") t += line("Telnet", address) + (s.port == 23 ? S() : line("Port", std::to_string(s.port)));
   for(auto& n : nets) t += line("Network", n.first) + line("Address", n.second);
   t += line("Terminal", "TTY") + line("Terminal", "ANSI") + line("Nodes", num(st.numNodes)) + line("Msgs", num(msgs)) + line("Files", num(files))
      + line("Users", num(users)) + line("Subs", num(subs)) + line("Dirs", num(dirs)) + line("Xtrns", num(doors));
   for(const S& d : desc) t += line("Desc", d);

   auto list = [](const std::vector<S>& v, const char *in) { S o; for(size_t i = 0; i < v.size(); i++) o += S(in) + v[i] + (i + 1 < v.size() ? "," : "") + "\r\n"; return o; };
   std::vector<S> sv, nv, dv;
   for(const Service& s : services) sv.push_back("{ \"protocol\": " + quoted(s.protocol) + ", \"address\": " + quoted(address) + ", \"port\": " + std::to_string(s.port) + " }");
   for(auto& n : nets) nv.push_back("{ \"name\": " + quoted(n.first) + ", \"address\": " + quoted(n.second) + " }");
   for(const S& d : desc) dv.push_back(quoted(d));
   t += "\r\njson-begin\r\n{\r\n \"name\": " + quoted(name) + ",\r\n"
        " \"sysop\": [\r\n  { \"name\": " + quoted(sysop) + (email.empty() ? S() : ", \"email\": " + quoted(email)) + " }\r\n ],\r\n"
        " \"service\": [\r\n" + list(sv, "  ") + " ],\r\n"
        " \"terminal\": { \"nodes\": " + std::to_string(st.numNodes) + ", \"types\": [ \"TTY\", \"ANSI\" ] },\r\n"
        " \"network\": [\r\n" + list(nv, "  ") + " ],\r\n"
        " \"description\": [\r\n" + list(dv, "  ") + " ],\r\n"
        " \"total\": {\r\n  \"users\": " + std::to_string(users) + ",\r\n  \"subs\": " + std::to_string(subs) + ",\r\n  \"dirs\": " + std::to_string(dirs) +
        ",\r\n  \"doors\": " + std::to_string(doors) + ",\r\n  \"msgs\": " + std::to_string(msgs) + ",\r\n  \"files\": " + std::to_string(files) + "\r\n },\r\n";
   if(!location.empty()) t += " \"location\": " + quoted(location) + ",\r\n";
   if(!site.empty()) t += " \"web_site\": " + quoted(site) + ",\r\n";
   if(year) t += " \"first_online\": \"" + std::to_string(year) + "-01-01T12:00:00.000Z\",\r\n";
   t += " \"software\": " + quoted(software) + "\r\n}\r\njson-end\r\n";
   e.from = sysop;
   e.subject = name;
   return e;
}

static bool day(const S& s, struct tm& t)
{
   char junk;
   memset(&t, 0, sizeof t);
   if(s.size() != 10 || sscanf(s.c_str(), "%4d-%2d-%2d%c", &t.tm_year, &t.tm_mon, &t.tm_mday, &junk) != 3 || t.tm_mon < 1 || t.tm_mon > 12 || t.tm_mday < 1 || t.tm_mday > 31) return false;
   t.tm_year -= 1900; t.tm_mon--; t.tm_hour = 12; t.tm_isdst = -1;
   return true;
}

bool bbslist_due(const S& last, const S& today, int from, S& why)
{
   struct tm l, n;
   if(!day(today, n)) { why = "today's date can't be read"; return false; }
   if(!last.empty())
   {
      if(!day(last, l)) { why = "BBSLIST.DAT has no date in it"; return false; }
      if(last > today) { why = "the last one is from " + last + ", later than today: is the clock right?"; return false; }
      if(last.substr(0, 7) == today.substr(0, 7)) { why = "this month's went out on " + last; return false; }
   }
   if(n.tm_mday < from) { why = "it goes out on day " + std::to_string(from) + " of the month"; return false; }
   if(!last.empty() && difftime(mktime(&n), mktime(&l)) < 6.5 * 86400) { why = "the last one went out on " + last + ", less than a week ago"; return false; }
   return true;
}

bool BbsListLog::open(const S& path, S& why)
{
   fd = sopen(path.c_str(), O_RDWR | O_CREAT | O_BINARY, SH_DENYRW, 0666);
   if(fd < 0) { why = "can't open " + path + " (is another pbxpost busy?)"; return false; }
   char b[65];
   const int n = int(::read(fd, b, sizeof b));
   if(n < 0 || n == int(sizeof b)) { why = "can't read " + path; return false; }
   last = bbs_trim(S(b, size_t(n)));
   if(last.empty() && n > 0) last = "?";                       /* something is in it, and it's no date */
   return true;
}

bool BbsListLog::write(const S& today)
{
   const S t = today + "\r\n";
   return fd >= 0 && lseek(fd, 0, SEEK_SET) == 0 && ::write(fd, t.data(), unsigned(t.size())) == int(t.size())
#ifdef _WIN32
      && _commit(fd) == 0;
#else
      && fsync(fd) == 0;
#endif
}

BbsListLog::~BbsListLog() { if(fd >= 0) ::close(fd); }
