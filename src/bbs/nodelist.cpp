/*
 * nodelist.cpp - looking up and browsing FidoNet addresses
 *
 * PB-X reads the nodelists themselves (FTS-5000: NODELIST.359, FSXNET.359 ...)
 * from the nodelist folder (pbxcfg, Options, Paths; also FTN.INI [FTN]
 * Nodelists).  Nothing has to be compiled: ProBoard's NODE_IDX.PRO, made by
 * its own compiler for DOS, isn't used any more.  Of each name only the
 * newest file counts.  An address that isn't in a nodelist is still accepted
 * when it is a link in FTN.INI, or when no nodelist has its zone and mail for
 * that zone has a link to go to.
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include "proboard.hpp"
#include "pbx_msgc.hpp"
#include "pbx_fit.hpp"
#include "pbx_prompt.hpp"

namespace fs = std::filesystem;
typedef std::string S;

enum { N_ZONE = 1, N_REGION, N_HOST, N_HUB, N_PVT, N_DOWN, N_HOLD, N_NODE };

struct NlEntry { int type = N_NODE, zone = 0, net = 0, node = 0; S name, city; };

static S
host_path(const S& dos)
{
   char h[1024];
   pbx_host_path(dos.c_str(), h, sizeof h);
   return h;
}

static S
upper(S s)
{
   for(char& c : s) c = char(toupper((unsigned char)c));
   return s;
}

static S
trim(const S& s)
{
   size_t a = s.find_first_not_of(" \t\r\n\x1a"), b = s.find_last_not_of(" \t\r\n\x1a");
   return a == S::npos ? S() : s.substr(a, b - a + 1);
}

/* FTN.INI's lines, as section, key, value (this reader needs nothing else) */
struct IniLine { S section, key, value; };

static std::vector<IniLine>
ftn_ini()
{
   std::vector<IniLine> v;
   S dir = pbx_data_dir() ? pbx_data_dir() : (char *)syspath;
   if(!dir.empty() && dir.back() != '\\' && dir.back() != '/') dir += '\\';
   FILE *f = fopen(host_path(dir + "FTN.INI").c_str(), "rt");
   if(!f) return v;
   char b[1024];
   S sec;
   while(fgets(b, sizeof b, f))
   {
      S l = trim(b);
      if(l.empty() || l[0] == ';') continue;
      if(l[0] == '[') { size_t e = l.find(']'); sec = trim(l.substr(1, e == S::npos ? S::npos : e - 1)); v.push_back({ sec, "", "" }); continue; }
      size_t e = l.find('=');
      if(e == S::npos) continue;
      S val = l.substr(e + 1);
      size_t c = val.find(" ;");
      if(c != S::npos) val.erase(c);
      v.push_back({ sec, upper(trim(l.substr(0, e))), trim(val) });
   }
   fclose(f);
   return v;
}

/* the newest NAME.ddd (or NAME without an extension) of every name */
static void
find_lists(const S& dir, std::map<S, fs::path>& lists)
{
   if(dir.empty()) return;
   std::error_code ec;
   for(fs::directory_iterator it(host_path(dir), ec), end; !ec && it != end; it.increment(ec))
   {
      std::error_code e2;
      if(!it->is_regular_file(e2)) continue;
      S ext = it->path().extension().string(), stem = upper(it->path().stem().string());
      if(!ext.empty() && !(ext.size() == 4 && isdigit((unsigned char)ext[1]) && isdigit((unsigned char)ext[2]) && isdigit((unsigned char)ext[3]))) continue;
      auto old = lists.find(stem);
      if(old == lists.end() || fs::last_write_time(it->path(), e2) > fs::last_write_time(old->second, e2)) lists[stem] = it->path();
   }
}

static void
load_nodelists(std::vector<NlEntry>& out, const std::vector<IniLine>& ini)
{
   std::map<S, fs::path> lists;
   find_lists(cfg.nodelistdir, lists);
   for(const IniLine& l : ini)
      if(upper(l.section) == "FTN" && l.key == "NODELISTS" && !l.value.empty())
         find_lists(l.value.find(':') == S::npos && l.value[0] != '\\' && l.value[0] != '/' ? S((char *)syspath) + l.value : l.value, lists);

   static const char *types[] = { "ZONE", "REGION", "HOST", "HUB", "PVT", "DOWN", "HOLD" };
   for(auto& p : lists)
   {
      FILE *f = fopen(p.second.string().c_str(), "rb");
      if(!f) { LOG("Can't read nodelist %s", p.second.string().c_str()); continue; }
      char b[2048];
      int zone = 0, net = 0;
      while(fgets(b, sizeof b, f))
      {
         if(b[0] == ';' || !strchr(b, ',')) continue;
         S fld[4];
         const char *q = b;
         int n = 0;
         for(; n < 4 && *q; n++)
         {
            const char *e = q;
            while(*e && *e != ',' && *e != '\r' && *e != '\n') e++;
            fld[n].assign(q, e);
            if(*e != ',') { n++; break; }
            q = e + 1;
         }
         if(n < 3 || !isdigit((unsigned char)fld[1][0])) continue;
         NlEntry x;
         S t = upper(fld[0]);
         for(int i = 0; i < 7; i++) if(t == types[i]) x.type = i + 1;
         int num = atoi(fld[1].c_str());
         if(x.type == N_ZONE) { zone = net = num; }
         else if(x.type == N_REGION || x.type == N_HOST) net = num;
         else x.node = num;
         x.zone = zone;
         x.net = net;
         for(int i = 2; i < 4; i++) std::replace(fld[i].begin(), fld[i].end(), '_', ' ');
         x.name = fld[2].substr(0, 49);
         x.city = fld[3].substr(0, 49);
         out.push_back(x);
      }
      fclose(f);
   }
}

/* false: the caller stopped the list */
static bool
show(const NlEntry& x)
{
   static const char *names[] = { "", "ZONE", "REGION", "NET", "HUB", "PVT", "DOWN", "HOLD", "" };
   int num = x.type == N_ZONE ? x.zone : x.type <= N_HOST ? x.net : x.node;
   io.enablestop();
   stopped = 0;
   const PbxFitTable fit(S_NODELIST_ROW, { 1, 2, 3 });
   PbxFitTable::Row *row = new PbxFitTable::Row(fit);
   pbx_say((char *)S_NODELIST_ROW, { names[x.type], std::to_string(num), x.name, x.city, "0" });
   delete row;
   io.disablestop();
   return !stopped && !linecounter();
}

/* A link of FTN.INI: exact, or (whole_zone) any link that takes mail for the
   zone: one in that zone, or one whose Route starts with it. */
static bool
is_link(const std::vector<IniLine>& ini, int zone, int net, int node, bool whole_zone, S& name)
{
   S sec;
   bool hit = false, exact = false;
   for(const IniLine& l : ini)
   {
      if(l.key.empty())
      {
         if(hit && !whole_zone) return true;
         hit = exact = false;
         sec = l.section;
         int z = 0, n = 0, f = 0;
         if(upper(sec.substr(0, 5)) == "LINK " && sscanf(sec.c_str() + 5, "%d:%d/%d", &z, &n, &f) == 3)
         {
            exact = z == zone && n == net && f == node;
            hit = exact || (whole_zone && z == zone);
            if(hit && whole_zone) return true;
         }
         continue;
      }
      if(upper(sec.substr(0, 5)) != "LINK ") continue;
      if(exact && l.key == "NAME") name = l.value.substr(0, 49);
      if(whole_zone && l.key == "ROUTE")
      {
         size_t p = 0;
         while((p = l.value.find_first_not_of(" ,\t", p)) != S::npos)
         {
            size_t e = l.value.find_first_of(" ,\t", p);
            S w = l.value.substr(p, e == S::npos ? S::npos : e - p);
            if(w[0] == '*' || (atoi(w.c_str()) == zone && zone)) return true;
            if(e == S::npos) break;
            p = e;
         }
      }
   }
   return hit && !whole_zone;
}

/*
 * s: "zone:net/node.point" ("@domain" is left out), parts not given stay as
 * they are; a ? shows a list.  Returns the point number, or -1: nothing to
 * send to (a list was shown, or the address isn't known).
 */
int
node_entry::read(char *s)
{
   S a = trim(s);
   a = a.substr(0, a.find('@'));
   int point = 0;
   size_t p;

   type = N_NODE;
   region = 0;
   cost = 0;
   name[0] = city[0] = '\0';

   if((p = a.find('.')) != S::npos) { point = atoi(a.c_str() + p + 1); a.erase(p); }
   if((p = a.find(':')) != S::npos) { zone = a[0] == '?' ? -1 : atoi(a.c_str()); a.erase(0, p + 1); }
   else if(a[0] == '?') zone = -1;
   if((p = a.find('/')) != S::npos) { net = a[0] == '?' ? -1 : atoi(a.c_str()); a.erase(0, p + 1); }
   else if(a[0] == '?') net = -1;
   node = a[0] == '?' ? -1 : atoi(a.c_str());

   std::vector<IniLine> ini = ftn_ini();
   std::vector<NlEntry> nl;
   load_nodelists(nl, ini);

   if(zone == -1 || net == -1 || node == -1)
   {
      const PbxFitTable fit(S_NODELIST_ROW, { 1, 2, 3 });
      PbxFitTable::Row *row = new PbxFitTable::Row(fit);
      if(zone == -1) io << S_ZONELIST_HEADER;
      else if(net == -1) io << S_NETLIST_HEADER(form("%d", zone));
      else io << S_NODELIST_HEADER(form("%d:%d", zone, net));
      delete row;
      io << '\n';
      linecounter(2);
      for(const NlEntry& x : nl)
      {
         bool want = zone == -1 ? x.type == N_ZONE
                   : net == -1  ? x.zone == zone && x.type <= N_HOST
                                : x.zone == zone && x.net == net;
         if(want && !show(x)) break;
      }
      return -1;
   }

   bool zoneListed = false;
   for(const NlEntry& x : nl)
   {
      if(x.zone != zone) continue;
      zoneListed = true;
      if(x.net != net || x.node != node) continue;
      type = byte(x.type);
      strcpy(name, x.name.c_str());
      strcpy(city, x.city.c_str());
      return point;
   }

   S who;
   if(is_link(ini, zone, net, node, false, who) || (!zoneListed && is_link(ini, zone, net, node, true, who)))
   {
      snprintf(name, sizeof name, "%s", who.c_str());
      return point;
   }

   io << S_NODE_NUMBER_NOT_FOUND;
   LOG("Netmail address %d:%d/%d.%d: not in a nodelist", zone, net, node, point);
   return -1;
}
