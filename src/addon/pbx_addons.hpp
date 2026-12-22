/*
 * pbx_addons.hpp - loads the add-ons PBX.INI [Addons] names (see pbx_addon.h)
 */
#pragma once
#include <string>
#include <vector>
#include "pbx_addon.h"

struct PbxSettings;

struct PbxLoadedAddon
{
   std::string     name;         /* as named in PBX.INI, upper case */
   std::string     path;
   void           *lib   = nullptr;
   const PbxAddon *addon = nullptr;
   bool            started = false;
};

class PbxAddons
{
public:
   /* load every add-on PBX.INI names.  host: the host's functions; its
      api/size/addon_dir are filled in here.  log: where load messages go. */
   void loadAll(const PbxSettings& st, const PbxHost& host);
   void unloadAll();

   void startAll();                                  /* pbxd */
   void stopAll();

   void event(const char *name, const char *arg);    /* nodes */
   /* -1: no loaded add-on of that name has run() */
   int  run(const char *name, const char *args);

   size_t count() const { return list.size(); }
   const std::vector<PbxLoadedAddon>& addons() const { return list; }

private:
   PbxHost                     host {};
   std::string                 addonDir;
   std::vector<PbxLoadedAddon> list;
   void say(const char *fmt, ...);
};

/* the node's own set (pbx): loaded on first use from the current folder
   (the system folder) */
PbxAddons& pbx_node_addons();
