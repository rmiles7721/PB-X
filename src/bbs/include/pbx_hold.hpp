/* pbx_hold.hpp - PB-X: uploads that wait until somebody approves them
   (pbx_hold.cpp, docs/UPLOADS.md).  Each one is in its own folder,
   <system>\UPLOADS\HOLD\<number>, with HOLD.INF next to it: nothing that lists,
   sends or indexes files can find it there. */
#pragma once
#include <string>
#include <vector>

struct PbxHeld
{
   int id = 0;
   std::string name;                /* the file */
   std::string dir, list;           /* where it goes: DOS folder with \ at the end, FILES.BBS */
   std::string user, date;          /* date: YYYY-MM-DD HH:MM */
   std::string failed;              /* why it failed a scan; "" = it didn't */
   std::vector<std::string> desc;   /* the lines of FILES.BBS, without the name and the + */
   long long size = 0;
   std::string dos() const;         /* the file itself, DOS path */
};

struct PbxHoldCfg { bool on = false; int level = 100, failedLevel = 255; };
PbxHoldCfg pbx_hold_cfg();                                  /* PBX.INI [Uploads] */

bool pbx_hold_add(PbxHeld& h, const std::string& hostFile);  /* moves the file; sets id, date, size */
/* a file that failed a scan (h.failed: why): deleted when "action" is Delete, in the
   bad file area when it is Move and approval is false, else it is kept with the
   waiting uploads.  false: it couldn't be moved and is where it was */
bool pbx_scan_failed(PbxHeld& h, const std::string& hostFile, bool approval);
bool pbx_hold_save(const PbxHeld& h);                        /* HOLD.INF again */
std::vector<PbxHeld> pbx_hold_all(bool failedToo);
bool pbx_hold_approve(PbxHeld& h, std::string& why);         /* into its folder and list; false: why not */
bool pbx_hold_remove(const PbxHeld& h);
bool pbx_file_move(const std::string& from, const std::string& to);   /* host paths, another drive too; never over a file */
/* the lines go in FILES.BBS */
bool pbx_list_append(const std::string& list, const std::string& name, const std::vector<std::string>& desc);
