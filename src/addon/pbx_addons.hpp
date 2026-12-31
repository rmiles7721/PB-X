/*
 * pbx_addons.hpp - loads the add-ons PBX.INI [Addons] names (see pbx_addon.h)
 */
#pragma once
#include <set>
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
   /* other settings: unload what they no longer name and what is in again,
      then load and start what is missing; the rest runs on */
   void change(const PbxSettings& st, const std::set<std::string>& again);
   /* the add-on whose load() or start() runs in this thread now, or "" */
   static const std::string& starting();

   void startAll();                                  /* pbxd */
   void stopAll();

   void event(const char *name, const char *arg);    /* nodes */
   /* -1: no add-on of that name has run().  One that isn't loaded is loaded
      for this run and unloaded after it ([Addons] LoadOnUse, default Yes). */
   int  run(const char *name, const char *args);

   size_t count() const { return list.size(); }
   const std::vector<PbxLoadedAddon>& addons() const { return list; }

private:
   PbxHost                     host {};
   std::string                 addonDir;
   std::vector<PbxLoadedAddon> list;
   bool                        onUse = true;
   void loadNamed(const PbxSettings& st);
   bool loadOne(const std::string& name, PbxLoadedAddon& la, bool quiet);
   void say(const char *fmt, ...);
};

/* the node's own set (pbx): loaded on first use from the current folder
   (the system folder) */
PbxAddons& pbx_node_addons();
