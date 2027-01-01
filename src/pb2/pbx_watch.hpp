/*
 * pbx_watch.hpp - PB-X: has a settings file changed?
 *
 * pbxcfg writes PBX.INI, CONFIG.PRO and the others when a screen is saved.
 * The programs that keep running look here once a second and take over what
 * is new (docs/SETTINGS.md).  A file counts as changed when its content is
 * different, and only once it is no longer being written.
 */
#pragma once
#include <cstdint>
#include <ctime>
#include <set>
#include <string>
#include <vector>

class PbxWatch
{
public:
   /* the real path; the content it has now is the known one.  Call this before
      the settings are read.  Its number is 0, 1, 2 ... in order (32 at most) */
   void add(const std::string& hostPath);
   /* once a second at most: bit n = file n has new content */
   unsigned poll();
   /* call this after reading file n: false = it was written again meanwhile
      (poll reports it once more), so what was read may be half a file */
   bool still(int n);
   /* an .INI file that looks cut off - sections that were there are missing, or
      its last line has no end - is only taken when it stays so for 30 seconds.
      What to log about that, once; "" = nothing */
   std::string doubt();

private:
   struct Item { std::string path; long long mtime = -1, size = -1; uint64_t known = 0, seen = 0; bool waiting = false;
                 bool ini = false; std::set<std::string> sections; uint64_t doubted = 0; time_t since = 0; };
   std::vector<Item> items;
   time_t last = 0;
   std::string say;
};
