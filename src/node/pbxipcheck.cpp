/*
 * pbxipcheck - PB-X: show what pbxd would do with an address
 *   pbxipcheck <system or DATA dir> <ip> [ip ...]
 */
#include <stdio.h>
#include <string>
#include "pbx_access.hpp"
#include "pbx_settings.hpp"

int main(int argc, char **argv)
{
   if(argc < 3) { fprintf(stderr, "usage: pbxipcheck <dir> <ip> [ip ...]\n"); return 1; }
   std::string dir = argv[1];
   if(dir.back() != '/' && dir.back() != '\\') dir += '/';
   PbxSettings s; s.load(argv[1]);
   PbxAccess a; a.load(dir, s);
   for(int i = 2; i < argc; i++)
   {
      std::string why, cc;
      bool ok = a.check(argv[i], why, cc);
      printf("%-40s %-3s %-7s %s\n", argv[i], cc.empty() ? "?" : cc.c_str(), ok ? "allowed" : "BLOCKED", why.c_str());
   }
   return 0;
}
