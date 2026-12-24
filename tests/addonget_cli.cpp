/* addonget_cli <api> <repo> <system folder/>: installs the first asset; prints the plan (tests/addon/run_addonget_test.py) */
#include "addonget.hpp"
#include <cstdio>
int main(int, char **v)
{
   std::string repo = v[2], err;
   if(!addon_repo_name(repo)) { printf("bad repo\n"); return 3; }
   std::vector<AddonAsset> a; AddonPack p;
   if(!addon_list(v[1], repo, a, err) || !addon_fetch(a[0], p, v[3], err)) { printf("ERR %s\n", err.c_str()); return 1; }
   for(auto& f : p.files) printf("%s%s\n", f.to.c_str(), f.keep ? " KEEP" : "");
   for(auto& l : p.left) printf("LEFT %s\n", l.c_str());
   if(!a[0].text.empty()) printf("TEXT %s\n", a[0].text.c_str());
   for(auto& l : p.notes) printf("NOTE %s\n", l.c_str());
   for(auto& l : p.diz) printf("DIZ %s\n", l.c_str());
   if(!addon_install(p, v[3], err)) { printf("ERR %s\n", err.c_str()); return 1; }
   return 0;
}
