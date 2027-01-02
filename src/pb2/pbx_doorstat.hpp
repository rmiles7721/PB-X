/* pbx_doorstat.hpp - PB-X: how often each door was played, from the text of DATA\\DOORSTAT.CSV, most played first */
#pragma once
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

struct PbxDoorPlays { std::string name, last; long plays; };

inline std::string
pbx_doorstat_trim(const std::string& s)
{
   size_t a = s.find_first_not_of(" \t\r\n"), e = s.find_last_not_of(" \t\r\n");
   return a == std::string::npos ? std::string() : s.substr(a, e - a + 1);
}

inline std::vector<PbxDoorPlays>
pbx_top_doors(const std::string& d)
{
   std::vector<PbxDoorPlays> r;
   size_t i = d.find('\n');
   while(i != std::string::npos && ++i < d.size())
   {
      size_t e = d.find('\n', i);
      std::string l = d.substr(i, e == std::string::npos ? std::string::npos : e - i), cur;
      std::vector<std::string> c;
      bool q = false;
      for(size_t k = 0; k <= l.size(); k++)
      {
         char ch = k < l.size() ? l[k] : ',';
         if(ch == '"') { if(q && k + 1 < l.size() && l[k + 1] == '"') { cur += '"'; k++; } else q = !q; }
         else if(ch == ',' && (!q || k == l.size())) { c.push_back(pbx_doorstat_trim(cur)); cur.clear(); }
         else cur += ch;
      }
      if(c.size() >= 4 && atol(c[3].c_str()) > 0) r.push_back({ c[1].empty() ? c[0] : c[1], c.size() > 5 ? c[5].substr(0, 10) : "", atol(c[3].c_str()) });
      i = e;
   }
   std::stable_sort(r.begin(), r.end(), [](const PbxDoorPlays& a, const PbxDoorPlays& b) { return a.plays > b.plays; });
   return r;
}
