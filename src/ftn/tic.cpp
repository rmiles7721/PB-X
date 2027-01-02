/*
 * tic.cpp - file echoes (see tic.hpp)
 *
 * FTS-5006.001: a TIC is a text file "Keyword value" per line, sent with
 * the file.  Read: Area, Origin, From, To, File, Lfile/Fullname, Replaces,
 * Desc, LDesc, Size, Crc, Path, Seenby, Pw (others are passed on as they
 * are).  Written: the same, with From = us, Pw = the link's TIC password,
 * our Path line added and Seenby extended (us + every link it goes to).
 */
#include "autoarea.hpp"
#include "tic.hpp"
#include "areareq.hpp"
#include "ftnarc.hpp"
#include "ftnout.hpp"
#include "proboard.hpp"
#include "pbx_platform.h"
#include "pbx_upload.hpp"
#include "pbx_listed.hpp"
#include "miniz.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/stat.h>

void create_dirlist(int area, char *firstdir, LinkedList<String>& dirlist);

#ifdef _WIN32
static const char SEP = '\\';
#else
static const char SEP = '/';
#endif

static std::string
trim(const std::string& s)
{
   size_t a = 0, b = s.size();
   while(a < b && isspace((unsigned char)s[a])) a++;
   while(b > a && isspace((unsigned char)s[b - 1])) b--;
   return s.substr(a, b - a);
}

static std::string
upper(std::string s)
{
   for(char& c : s) c = char(toupper((unsigned char)c));
   return s;
}

static bool
ieq(const std::string& a, const std::string& b) { return upper(a) == upper(b); }

struct Tic
{
   std::vector<std::pair<std::string, std::string>> lines;      // keyword (as written), value
   std::string get(const char *k) const
   {
      for(auto& l : lines) if(ieq(l.first, k)) return l.second;
      return "";
   }
   std::vector<std::string> all(const char *k) const
   {
      std::vector<std::string> v;
      for(auto& l : lines) if(ieq(l.first, k)) v.push_back(l.second);
      return v;
   }
   bool read(const std::string& p)
   {
      FILE *f = fopen(p.c_str(), "rt");
      if(!f) return false;
      char b[2048];
      while(fgets(b, sizeof b, f))
      {
         std::string l = b;
         while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
         size_t a = 0;
         while(a < l.size() && isspace((unsigned char)l[a])) a++;
         if(a == l.size()) continue;
         size_t e = l.find_first_of(" \t", a);
         std::string k = l.substr(a, e == std::string::npos ? std::string::npos : e - a);
         std::string v = e == std::string::npos ? "" : l.substr(e + 1);
         while(!v.empty() && (v[0] == ' ' || v[0] == '\t')) v.erase(0, 1);     // the value keeps trailing text as is
         lines.push_back({ k, v });
      }
      fclose(f);
      return true;
   }
};

static uint32_t
fileCrc(const std::string& p, long& size)
{
   FILE *f = fopen(p.c_str(), "rb");
   size = -1;
   if(!f) return 0;
   mz_ulong crc = MZ_CRC32_INIT;
   unsigned char b[65536];
   size_t n;
   size = 0;
   while((n = fread(b, 1, sizeof b, f)) > 0) { crc = mz_crc32(crc, b, n); size += long(n); }
   fclose(f);
   return uint32_t(crc);
}

static bool
copyFile(const std::string& from, const std::string& to)
{
   FILE *i = fopen(from.c_str(), "rb");
   if(!i) return false;
   FILE *o = fopen(to.c_str(), "wb");
   if(!o) { fclose(i); return false; }
   char b[65536];
   size_t n;
   bool ok = true;
   while((n = fread(b, 1, sizeof b, i)) > 0) if(fwrite(b, 1, n, o) != n) { ok = false; break; }
   fclose(i);
   return (fclose(o) == 0) && ok;
}

static bool
is83(const std::string& n)
{
   size_t dot = n.find('.');
   std::string b = n.substr(0, dot), e = dot == std::string::npos ? "" : n.substr(dot + 1);
   if(b.empty() || b.size() > 8 || e.size() > 3 || e.find('.') != std::string::npos) return false;
   for(char c : n) if(c == ' ' || c == '"' || (unsigned char)c < 33) return false;
   return true;
}

/* the file into a PB-X file area: its folder, its list (FILES.BBS style) and the index */
static bool
toArea(int area, const std::string& src, const std::string& name, const std::vector<std::string>& desc,
       const std::string& replaces, std::string& placed, const std::function<void(const std::string&)>& log)
{
   FileArea fa;
   if(!fa.read(area)) { log("!file area " + std::to_string(area) + " doesn't exist"); return false; }
   char host[1024];
   pbx_host_path(fa.filepath, host, sizeof host);
#ifndef _WIN32
   pbx_resolve_case(host, sizeof host);
#endif
   std::string dir = host;
   while(dir.size() > 1 && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
   ftn_mkdirs(dir);
   if(!replaces.empty() && replaces.find_first_of("/\\:") == std::string::npos)
      for(const std::string& f : ftn_list_dir(dir))
         if(ieq(f, replaces) && !ieq(f, name)) { remove((dir + SEP + f).c_str()); log("  replaced " + f); }
   placed = dir + SEP + name;
   bool existed = ftn_exists(placed);
   remove(placed.c_str());
   if(rename(src.c_str(), placed.c_str()) != 0 && !(copyFile(src, placed) && remove(src.c_str()) == 0))
   {
      log("!can't move " + name + " into " + dir);
      return false;
   }
   if(existed)                                      // already listed, but a new version is new
   {
      std::string why;
      if(!pbx_listed_again(fa, name.c_str(), why)) log("!" + name + " won't be in the new files: " + why);
      return true;
   }
   std::vector<std::string> inside;                 // the TIC didn't say anything: what the archive says
   bool said = false;
   for(const std::string& l : desc) said |= !trim(l).empty() && !ieq(trim(l), "No description");
   if(!said) inside = pbx_file_description(placed.c_str());
   const std::vector<std::string>& text = said ? desc : inside;
   /* the list: NAME  MM-DD-YYYY  size [0] description, more lines "| ..." */
   std::string list;
   if(fa.listpath[0])
   {
      pbx_host_path(fa.listpath, host, sizeof host);
#ifndef _WIN32
      pbx_resolve_case(host, sizeof host);
#endif
      list = host;
   }
   else list = dir + SEP + "FILES.BBS";
   if(FILE *f = fopen(list.c_str(), "ab"))
   {
      time_t t = time(NULL);
      char d[16];
      strftime(d, sizeof d, "%m-%d-%Y", localtime(&t));
      std::string nm = is83(name) ? name : "\"" + name + "\"";
      std::string first = text.empty() || trim(text[0]).empty() ? "No description" : trim(text[0]);
      fprintf(f, "%s  %s  %ld [0] %s\r\n", nm.c_str(), d, ftn_file_size(placed), first.c_str());
      for(size_t i = 1; i < text.size() && i < 30; i++)
         fprintf(f, "%31s| %s\r\n", "", trim(text[i]).c_str());
      fclose(f);
   }
   /* the download index */
   if(is83(name))
   {
      pbx_host_path(FileName(syspath, "FILESIDX.PB"), host, sizeof host);
#ifndef _WIN32
      pbx_resolve_case(host, sizeof host);
#endif
      if(FILE *f = fopen(host, "ab"))
      {
         FilesIdx r;
         memset(&r, 0, sizeof r);
         strncpy(r.name, upper(name).c_str(), 12);
         r.area = uint16_t(area);
         fwrite(&r, sizeof r, 1, f);
         fclose(f);
      }
   }
   else
   {
      pbx_host_path(FileName(syspath, "FILESIDX.PBX"), host, sizeof host);
#ifndef _WIN32
      pbx_resolve_case(host, sizeof host);
#endif
      if(FILE *f = fopen(host, "at")) { fprintf(f, "%d\t%s\n", area, name.c_str()); fclose(f); }
   }
   return true;
}

/* a TIC (and the file) for each link */
static int
sendOn(FtnConfig& c, const FtnEcho& fe, const Tic& in, const FtnAddr *from, const std::string& file,
       bool fileIsOurs, const std::function<void(const std::string&)>& log)
{
   std::vector<std::string> seen = in.all("Seenby");
   auto isSeen = [&](const FtnAddr& a)
   {
      for(const std::string& s : seen) { FtnAddr x; if(x.parse(s) && x == a) return true; }
      return false;
   };
   std::vector<const FtnLink *> to;
   for(const FtnAddr& a : fe.links)
   {
      if(from && a == *from) continue;
      const FtnLink *l = c.link(a);
      if(!l || !l->active || isSeen(l->addr)) continue;
      to.push_back(l);
   }
   std::string name = file.substr(file.find_last_of("/\\") + 1);
   int sent = 0;
   time_t now = time(NULL);
   char ts[64];
   strftime(ts, sizeof ts, "%a %b %d %H:%M:%S %Y UTC", gmtime(&now));
   for(const FtnLink *l : to)
   {
      FtnAddr me = c.akaFor(l->addr);
      std::string tdir = c.temp + SEP + "TIC";
      ftn_mkdirs(tdir);
      char tn[16];
      snprintf(tn, sizeof tn, "%08x", ftn_serial(c.workDir));
      std::string tic = tdir + SEP + std::string(tn) + ".tic";
      FILE *f = fopen(tic.c_str(), "wb");
      if(!f) { log("!can't write " + tic); continue; }
      static const char *skip[] = { "From", "To", "Pw", "Path", "Seenby", nullptr };
      for(auto& kv : in.lines)
      {
         bool s = false;
         for(const char **k = skip; *k; k++) if(ieq(kv.first, *k)) s = true;
         if(!s) fprintf(f, "%s %s\r\n", kv.first.c_str(), kv.second.c_str());
      }
      fprintf(f, "From %s\r\nTo %s %s\r\n", me.str().c_str(), l->name.empty() ? "Sysop" : l->name.c_str(), l->addr.str().c_str());
      for(const std::string& p : in.all("Path")) fprintf(f, "Path %s\r\n", p.c_str());
      fprintf(f, "Path %s %ld %s\r\n", me.str().c_str(), long(now), ts);
      std::vector<std::string> sb = seen;
      auto add = [&](const FtnAddr& a) { for(auto& s : sb) { FtnAddr x; if(x.parse(s) && x == a) return; } sb.push_back(a.str()); };
      add(me);
      for(const FtnLink *x : to) add(x->addr);
      for(const std::string& s : sb) fprintf(f, "Seenby %s\r\n", s.c_str());
      if(!l->ticPw.empty()) fprintf(f, "Pw %s\r\n", l->ticPw.c_str());
      fclose(f);
      bool ok;
      if(l->fileBox != FB_NONE)
      {
         std::string box = c.fileBoxOf(*l);
         ftn_mkdirs(box);
         ok = copyFile(file, box + SEP + name) && rename(tic.c_str(), (box + SEP + std::string(tn) + ".tic").c_str()) == 0;
      }
      else
      {
         std::string base = ftn_link_bso_base(c, *l);
         std::string send = file;
         if(!fileIsOurs)
         {
            /* passthru: each link gets its own copy, deleted once sent */
            std::string pd = c.temp + SEP + "PASS" + SEP + tn;
            ftn_mkdirs(pd);
            send = pd + SEP + name;
            copyFile(file, send);
         }
         int fl = ftn_flavour(l->flavour);
         ok = ftn_bso_attach(base, fl, send, fileIsOurs ? 0 : '^') && ftn_bso_attach(base, fl, tic, '^');
      }
      if(ok) { sent++; log("  " + name + " -> " + l->addr.str()); }
      else log("!can't queue " + name + " for " + l->addr.str());
   }
   return sent;
}

TicStats
ftn_tic_toss(FtnConfig& c, const std::string& inbound, bool secure, const std::function<void(const std::string&)>& log)
{
   TicStats st;
   for(const std::string& tn : ftn_list_dir(inbound))
   {
      if(tn.size() < 5 || !ieq(tn.substr(tn.size() - 4), ".tic")) continue;
      std::string tp = inbound + SEP + tn;
      auto bad = [&](const std::string& why)
      {
         st.bad++;
         log("!" + tn + ": " + why + " - renamed .bad");
         rename(tp.c_str(), (tp.substr(0, tp.size() - 4) + ".bad").c_str());
      };
      if(!secure) { bad("TIC in the unsecure inbound"); continue; }
      Tic t;
      if(!t.read(tp)) continue;
      std::string area = upper(trim(t.get("Area")));
      std::string name = trim(t.get("Lfile"));
      if(name.empty()) name = trim(t.get("Fullname"));
      std::string shortName = trim(t.get("File"));
      if(name.empty()) name = shortName;
      if(area.empty() || shortName.empty()) { bad("no Area or File line"); continue; }
      if(shortName.find_first_of("/\\:") != std::string::npos || name.find_first_of("/\\:") != std::string::npos ||
         name.find("..") != std::string::npos) { bad("a path in the file name"); continue; }
      /* the file: by its short name (what the mailer received), any case */
      std::string fp;
      for(const std::string& f : ftn_list_dir(inbound)) if(ieq(f, shortName)) fp = inbound + SEP + f;
      if(fp.empty())
      {
         struct stat sb;
         if(stat(tp.c_str(), &sb) == 0 && time(NULL) - sb.st_mtime > 86400) bad("its file " + shortName + " never arrived");
         else st.waiting++;
         continue;
      }
      FtnAddr from;
      if(!from.parse(trim(t.get("From")))) { bad("no From address"); continue; }
      if(from.domain.empty()) from.domain = c.domainFor(from.zone);
      const FtnLink *l = c.link(from);
      if(!l) { bad(from.str() + " isn't a link"); continue; }
      if(!l->ticPw.empty() && !ieq(trim(t.get("Pw")), l->ticPw)) { bad("wrong TIC password from " + from.str()); continue; }
      long size;
      uint32_t crc = fileCrc(fp, size);
      std::string want = trim(t.get("Crc"));
      if(!want.empty() && strtoul(want.c_str(), nullptr, 16) != crc) { bad("CRC doesn't match (damaged file)"); continue; }
      std::string ws = trim(t.get("Size"));
      if(!ws.empty() && atol(ws.c_str()) != size) { bad("size doesn't match"); continue; }
      FtnEcho *fe = c.fileEcho(area);
      if(!fe) fe = ftn_new_fileecho(c, *l, area, trim(t.get("AreaDesc")), log);     /* [New Areas] */
      if(!fe) { bad("unknown file echo " + area); continue; }
      bool linked = false;
      for(const FtnAddr& a : fe->links) if(a == from) linked = true;
      if(!linked) { bad(from.str() + " isn't linked to " + area); continue; }
      ftn_request_mail(c, area, from, true);
      std::vector<std::string> desc = t.all("LDesc");
      if(desc.empty()) desc = t.all("Desc");
      log("TIC " + area + ": " + name + " (" + std::to_string(size) + " bytes) from " + from.str());
      std::string placed = fp;
      bool ours = false;
      if(fe->area)
      {
         /* stored under its long name */
         if(!toArea(fe->area, fp, name, desc, trim(t.get("Replaces")), placed, log)) { st.bad++; continue; }
         ours = true;
      }
      st.forwarded += sendOn(c, *fe, t, &from, placed, ours, log);
      if(!ours) remove(fp.c_str());               // passthru: the links have their copies
      remove(tp.c_str());
      st.received++;
   }
   return st;
}

bool
ftn_tic_hatch(FtnConfig& c, const std::string& tag, const std::string& file, const std::string& desc,
              const std::string& replaces, const std::function<void(const std::string&)>& log)
{
   FtnEcho *fe = c.fileEcho(tag);
   if(!fe) { log("!no file echo " + tag + " in FILEECHO.BBS"); return false; }
   if(!ftn_exists(file)) { log("!" + file + " doesn't exist"); return false; }
   std::string name = file.substr(file.find_last_of("/\\") + 1);
   long size;
   uint32_t crc = fileCrc(file, size);
   FtnAddr me = c.akas.empty() ? FtnAddr() : c.akas[0];
   if(!fe->links.empty()) me = c.akaFor(fe->links[0]);
   Tic t;
   t.lines.push_back({ "Area", fe->tag });
   t.lines.push_back({ "Origin", me.str() });
   std::string shortName = name;
   if(!is83(name))
   {
      /* FTS-5006: File is the name sent, Lfile the long one - we send under the long name */
      t.lines.push_back({ "Lfile", name });
   }
   t.lines.push_back({ "File", shortName });
   if(!replaces.empty()) t.lines.push_back({ "Replaces", replaces });
   t.lines.push_back({ "Desc", desc.empty() ? "No description" : desc });
   t.lines.push_back({ "Size", std::to_string(size) });
   char cb[16];
   snprintf(cb, sizeof cb, "%08X", crc);
   t.lines.push_back({ "Crc", cb });
   t.lines.push_back({ "Created", "by PB-X pbxtoss" });
   std::string placed = file;
   bool ours = true;
   if(fe->area)
   {
      /* a copy into the file area (the original stays where it is) */
      std::string tmp = c.temp + SEP + name;
      if(!copyFile(file, tmp) || !toArea(fe->area, tmp, name, { desc }, replaces, placed, log)) return false;
   }
   log("hatch " + fe->tag + ": " + name + " (" + std::to_string(size) + " bytes)");
   sendOn(c, *fe, t, nullptr, placed, ours, log);
   return true;
}
