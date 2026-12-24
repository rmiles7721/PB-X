/* addonget.hpp - PB-X: add-ons from GitHub (addonget.cpp) */
#pragma once
#include <string>
#include <vector>
struct AddonAsset { std::string name, tag, url, sha256, gitsha, text; long size = 0; };   /* gitsha, text: from the folder addons */
struct AddonFile  { std::string from, to; int index = 0; bool keep = false, merge = false; };   /* keep: a settings file that is there already; merge: sections for PBX.INI */
struct AddonPack
{
   std::string data;                      /* the zip */
   std::vector<AddonFile> files;          /* to: below the system folder, with / */
   std::vector<std::string> left, addons; /* files not installed; names of the add-ons in it */
   std::vector<std::string> diz, notes;   /* notes: what to do after installing */
   int same = 0;                          /* files that are there already, just like these */
};
bool addon_repo_name(std::string& repo);  /* "https://github.com/a/b" -> "a/b"; false if it isn't one */
bool addon_list(const std::string& api, const std::string& repo, std::vector<AddonAsset>& v, std::string& err);
bool addon_fetch(const AddonAsset& a, AddonPack& p, const std::string& sysDir, std::string& err);
bool addon_open(AddonPack& p, const std::string& sysDir, std::string& err);
bool addon_install(const AddonPack& p, const std::string& sysDir, std::string& err);
