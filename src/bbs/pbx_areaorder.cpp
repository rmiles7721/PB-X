/*
 * pbx_areaorder.cpp - PB-X: the order areas and groups are listed in: by name,
 * and of the groups the one with everything in it first
 */
#define Use_MsgBase

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>
#include "proboard.hpp"
#include "pbx_areaorder.hpp"
#include "pbx_orderfile.hpp"

typedef std::vector<std::pair<std::string, int>> Rows;

static std::vector<int>
by_name(Rows& v)
{
   std::stable_sort(v.begin(), v.end(), [](const Rows::value_type& a, const Rows::value_type& b) { return stricmp(a.first.c_str(), b.first.c_str()) < 0; });
   std::vector<int> r;
   for(auto& x : v) r.push_back(x.second);
   return r;
}

/* "All Message Bases", "All File Bases": a group every area is in as well.
   src/ftn/autoarea.cpp knows it by the same start of its name. */
static bool
is_all(const Rows::value_type& g)
{
   return !strnicmp(g.first.c_str(), "All ", 4);
}

static std::vector<int>
groups_order(Rows& v)
{
   Rows all, rest;
   for(auto& g : v) (is_all(g) ? all : rest).push_back(g);
   std::vector<int> r = by_name(all), n = by_name(rest);
   r.insert(r.end(), n.begin(), n.end());
   return r;
}

std::vector<int>
pbx_msgareas_by_name()
{
   Rows v;
   MsgArea ma;
   for(int i = 1; i <= MsgArea::highAreaNum(); i++) if(ma.read(i)) v.push_back({ ma.name, i });
   return by_name(v);
}

std::vector<int>
pbx_fileareas_by_name()
{
   Rows v;
   FileArea fa;
   for(int i = 1; i <= FileArea::highAreaNum(); i++) if(fa.read(i)) v.push_back({ fa.name, i });
   return by_name(v);
}

std::vector<int>
pbx_areas_in_order(bool files)
{
   std::vector<int> v;
   MsgArea ma;
   FileArea fa;
   if(files) { for(int i = 1; i <= FileArea::highAreaNum(); i++) if(fa.read(i)) v.push_back(i); }
   else      { for(int i = 1; i <= MsgArea::highAreaNum(); i++) if(ma.read(i)) v.push_back(i); }
   return pbx_order_apply(syspath, files, v);
}

int
pbx_area_next(bool files, int from, int step)
{
   std::vector<int> v = pbx_areas_in_order(files);
   const int n = int(v.size());
   if(!n) return 0;
   int at = int(std::find(v.begin(), v.end(), from) - v.begin());
   if(at == n) at = step > 0 ? -1 : n;                  /* not there: the first or the last one */
   for(int i = 1; i <= n; i++)
   {
      int a = v[size_t(((at + i * step) % n + n) % n)];
      MsgArea ma;
      FileArea fa;
      if(files ? fa.read(a) && check_access(fa.level, fa.flags, fa.flagsNot) : ma.read(a) && check_access(ma.readLevel, ma.readFlags, ma.readFlagsNot)) return a;
   }
   return 0;
}

std::vector<int>
pbx_groups_by_name(bool files)
{
   Rows v;
   File f;
   AreaGroup g;
   if(f.open(FileName(syspath, files ? "FGROUPS.PB" : "MGROUPS.PB")))
      for(int i = 1; f.read(&g, sizeof g) == sizeof g; i++) if(g.name[0]) v.push_back({ g.name, i });
   return groups_order(v);
}

template<class Area> static bool
in_group(const Area& a, int group)
{
   if(!group || a.allGroups) return true;
   for(int g : a.groups) if(g == group) return true;
   return false;
}

std::vector<int>
pbx_msgareas_shown(int group)
{
   Rows v;
   MsgArea ma;
   for(int i = 1; i <= MsgArea::highAreaNum(); i++)
      if(ma.read(i) && ma.name[0] && (check_access(ma.readLevel, ma.readFlags, ma.readFlagsNot) || ma.sysopAccess()) && in_group(ma, group)) v.push_back({ ma.name, i });
   return by_name(v);
}

std::vector<int>
pbx_fileareas_shown(int group)
{
   Rows v;
   FileArea fa;
   for(int i = 1; i <= FileArea::highAreaNum(); i++)
      if(fa.read(i) && fa.name[0] && check_access(fa.level, fa.flags, fa.flagsNot) && in_group(fa, group)) v.push_back({ fa.name, i });
   return by_name(v);
}

std::vector<int>
pbx_groups_shown(bool files)
{
   Rows v;
   File f;
   AreaGroup g;
   if(f.open(FileName(syspath, files ? "FGROUPS.PB" : "MGROUPS.PB")))
      for(int i = 1; i <= 255 && f.read(&g, sizeof g) == sizeof g; i++) if(g.name[0] && check_access(g.level, g.flags, g.flagsNot)) v.push_back({ g.name, i });
   return groups_order(v);
}

int
pbx_shown_pick(const std::vector<int>& shown, int n)
{
   return n >= 1 && n <= int(shown.size()) ? shown[size_t(n - 1)] : 0;
}

int
pbx_shown_number(const std::vector<int>& shown, int real)
{
   auto at = std::find(shown.begin(), shown.end(), real);
   return at == shown.end() ? 0 : int(at - shown.begin()) + 1;
}

int pbx_area_shown(bool files, int real)  { return pbx_shown_number(files ? pbx_fileareas_shown() : pbx_msgareas_shown(), real); }
int pbx_group_shown(bool files, int real) { return pbx_shown_number(pbx_groups_shown(files), real); }
