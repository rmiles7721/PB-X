/*
 * pbx_areaorder.cpp - PB-X: the order areas and groups are listed in: by name
 */
#define Use_MsgBase

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>
#include "proboard.hpp"
#include "pbx_areaorder.hpp"

typedef std::vector<std::pair<std::string, int>> Rows;

static std::vector<int>
by_name(Rows& v)
{
   std::stable_sort(v.begin(), v.end(), [](const Rows::value_type& a, const Rows::value_type& b) { return stricmp(a.first.c_str(), b.first.c_str()) < 0; });
   std::vector<int> r;
   for(auto& x : v) r.push_back(x.second);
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
pbx_groups_by_name(bool files)
{
   Rows v;
   File f;
   AreaGroup g;
   if(f.open(FileName(syspath, files ? "FGROUPS.PB" : "MGROUPS.PB")))
      for(int i = 1; f.read(&g, sizeof g) == sizeof g; i++) if(g.name[0]) v.push_back({ g.name, i });
   return by_name(v);
}
