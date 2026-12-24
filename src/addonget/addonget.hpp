/* addonget.hpp - PB-X: add-ons from GitHub releases (addonget.cpp) */
#pragma once
#include <string>
#include <vector>
struct AddonAsset { std::string name, tag, url, sha256; long size = 0; };
struct AddonFile  { std::string from, to; int index = 0; bool keep = false; };   /* keep: a settings file that is there already */
struct AddonPack
{
   std::string data;                      /* the zip */
   std::vector<AddonFile> files;          /* to: below the system folder, with / */
   std::vector<std::string> left, addons; /* files not installed; names of the add-ons in it */
   std::vector<std::string> diz;
};
bool addon_repo_name(std::string& repo);  /* "https://github.com/a/b" -> "a/b"; false if it isn't one */
bool addon_list(const std::string& api, const std::string& repo, std::vector<AddonAsset>& v, std::string& err);
bool addon_fetch(const AddonAsset& a, AddonPack& p, const std::string& sysDir, std::string& err);
bool addon_open(AddonPack& p, const std::string& sysDir, std::string& err);
bool addon_install(const AddonPack& p, const std::string& sysDir, std::string& err);
