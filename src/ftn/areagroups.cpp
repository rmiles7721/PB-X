/* areagroups.cpp - see areagroups.hpp */
#include "areagroups.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>

typedef std::string S;
static S up(S s) { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }
static S trim(const S& s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == S::npos ? S() : s.substr(a, b - a + 1); }

std::vector<FtnGroup>
ftn_groups(const S& text, const std::vector<S>& all, std::vector<S>& wrong)
{
   std::vector<FtnGroup> r;
   auto find = [&](const S& name) { for(size_t n = 1; n < all.size(); n++) if(!name.empty() && up(trim(all[n])) == up(name)) return int(n); return 0; };
   auto add = [&](int num, const S& name)
   {
      for(const FtnGroup& g : r) if(num ? g.num == num : up(g.name) == up(name)) return;
      if(r.size() < FTN_GROUPS_MAX) r.push_back({ num, name }); else wrong.push_back(name);
   };
   std::vector<S> part;
   for(size_t a = 0; a <= text.size();)
   {
      size_t b = text.find(',', a);
      if(b == S::npos) b = text.size();
      part.push_back(text.substr(a, b - a));
      a = b + 1;
   }
   for(size_t i = 0; i < part.size();)
   {
      /* the longest name that is there: one can have a comma in it */
      size_t end = part.size();
      int num = 0;
      for(; end > i; end--)
      {
         S s = part[i];
         for(size_t k = i + 1; k < end; k++) s += "," + part[k];
         if((num = find(trim(s))) != 0) break;
      }
      if(num) { add(num, trim(all[size_t(num)])); i = end; continue; }
      S s = trim(part[i++]);
      if(s.empty()) continue;
      if(s.find_first_not_of("0123456789 ") != S::npos) { add(0, s); continue; }
      for(size_t a = 0; (a = s.find_first_not_of(' ', a)) != S::npos;)
      {
         size_t b = std::min(s.find(' ', a), s.size());
         S d = s.substr(a, b - a);
         int n = d.size() < 4 ? atoi(d.c_str()) : 0;
         if(n > 0 && size_t(n) < all.size() && !trim(all[size_t(n)]).empty()) add(n, trim(all[size_t(n)])); else wrong.push_back(d);
         a = b;
      }
   }
   return r;
}

S
ftn_groups_text(const std::vector<FtnGroup>& groups, const std::vector<S>& all)
{
   S r;
   for(int numbers = 0; numbers < 2; numbers++)
   {
      r.clear();
      for(const FtnGroup& g : groups)
      {
         std::vector<S> bad;
         std::vector<FtnGroup> back = ftn_groups(g.name, all, bad);
         bool name = !g.num || (!numbers && g.name.find_first_of(";#") == S::npos && back.size() == 1 && back[0].num == g.num);
         r += (r.empty() ? "" : ", ") + (name ? g.name : std::to_string(g.num));
      }
      if(r.size() <= 250) break;
   }
   return r;
}
