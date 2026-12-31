/*
 * pbx_addons.cpp - loads the add-ons PBX.INI [Addons] names (see pbx_addon.h)
 */
#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include "pbx_addons.hpp"
#include "pbx_settings.hpp"

#ifdef _WIN32
#  include <windows.h>
#  define SEP "\\"
#else
#  include <dlfcn.h>
#  include <dirent.h>
#  include <strings.h>
#  define SEP "/"
#endif

static thread_local std::string g_starting;
const std::string& PbxAddons::starting() { return g_starting; }

void
PbxAddons::say(const char *fmt, ...)
{
   char buf[1024];
   va_list ap;
   va_start(ap, fmt);
   vsnprintf(buf, sizeof buf, fmt, ap);
   va_end(ap);
   if(host.log) host.log(buf);
}

static void *
openLib(const std::string& path)
{
#ifdef _WIN32
   return (void *)LoadLibraryA(path.c_str());
#else
   return dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
}

static void *
libSymbol(void *lib, const char *name)
{
#ifdef _WIN32
   return (void *)GetProcAddress((HMODULE)lib, name);
#else
   return dlsym(lib, name);
#endif
}

static void
closeLib(void *lib)
{
#ifdef _WIN32
   FreeLibrary((HMODULE)lib);
#else
   dlclose(lib);
#endif
}

static int
strcasecmp_compat(const char *a, const char *b)
{
   for(; *a && *b; a++, b++)
   {
      int d = toupper((unsigned char)*a) - toupper((unsigned char)*b);
      if(d) return d;
   }
   return toupper((unsigned char)*a) - toupper((unsigned char)*b);
}

static bool
fileExists(const std::string& p)
{
   FILE *f = fopen(p.c_str(), "rb");
   if(f) fclose(f);
   return f != nullptr;
}

/* the add-on's file: NAME.DLL (Windows); NAME.so, name.so or any case on
   Linux */
static std::string
findLib(const std::string& dir, const std::string& name)
{
#ifdef _WIN32
   std::string p = dir + name + ".DLL";
   return fileExists(p) ? p : std::string();
#else
   std::string want = name + ".so";
   DIR *d = opendir(dir.c_str());
   if(!d) return std::string();
   std::string found;
   while(struct dirent *e = readdir(d))
   {
      if(strcasecmp(e->d_name, want.c_str()) == 0) { found = dir + e->d_name; break; }
   }
   closedir(d);
   return found;
#endif
}

/* host is at a fixed address (this object): add-ons keep the pointer */
bool
PbxAddons::loadOne(const std::string& name, PbxLoadedAddon& la, bool quiet)
{
   std::string path = findLib(addonDir, name);
   if(path.empty()) { if(!quiet) say("add-on %s: no file in %s", name.c_str(), addonDir.c_str()); return false; }
   void *lib = openLib(path);
   if(!lib) { say("add-on %s: can't load %s", name.c_str(), path.c_str()); return false; }
   auto entry = (PbxAddonEntry)libSymbol(lib, "pbx_addon_entry");
   const PbxAddon *a = entry ? entry() : nullptr;
   if(!a || a->api < 1 || a->size < sizeof(unsigned) * 2)
   {
      say("add-on %s: not a PB-X add-on (no pbx_addon_entry)", name.c_str());
      closeLib(lib);
      return false;
   }
   if(a->api > PBX_ADDON_API)
   {
      say("add-on %s: needs a newer PB-X (add-on interface %u, this PB-X has %u)",
          name.c_str(), a->api, (unsigned)PBX_ADDON_API);
      closeLib(lib);
      return false;
   }
   g_starting = name;
   const bool good = !a->load || a->load(&host) == 0;
   g_starting.clear();
   if(!good)
   {
      say("add-on %s: refused to load", name.c_str());
      closeLib(lib);
      return false;
   }
   la.name = name; la.path = path; la.lib = lib; la.addon = a;
   if(!quiet) say("add-on %s %s loaded", a->name ? a->name : name.c_str(), a->version ? a->version : "");
   return true;
}

void
PbxAddons::loadAll(const PbxSettings& st, const PbxHost& h)
{
   host = h;
   host.api  = PBX_ADDON_API;
   host.size = sizeof(PbxHost);
   addonDir = std::string(h.sys_dir ? h.sys_dir : "") + "ADDONS" SEP;
   host.addon_dir = addonDir.c_str();
   loadNamed(st);
}

/* the names in [Addons] Load, in order, in capitals */
static std::vector<std::string>
namesOf(const PbxSettings& st)
{
   std::vector<std::string> v;
   for(std::string line : st.getAll("Addons", "Load"))
   {
      for(char& c : line) c = c == ',' || c == ';' || c == '\t' ? ' ' : (char)toupper((unsigned char)c);
      size_t p = 0;
      while(p < line.size())
      {
         size_t e = line.find(' ', p);
         if(e == std::string::npos) e = line.size();
         if(e > p) v.push_back(line.substr(p, e - p));
         p = e + 1;
      }
   }
   return v;
}

void
PbxAddons::loadNamed(const PbxSettings& st)
{
   std::string u = st.get("Addons", "LoadOnUse", "Yes");
   onUse = u.empty() || toupper((unsigned char)u[0]) != 'N';

   for(const std::string& name : namesOf(st))
   {
      bool dup = false;
      for(auto& a : list) if(a.name == name) dup = true;
      if(dup) continue;

      PbxLoadedAddon la;
      if(loadOne(name, la, false)) list.push_back(la);
   }
}

void
PbxAddons::change(const PbxSettings& st, const std::set<std::string>& again)
{
   const std::vector<std::string> names = namesOf(st);
   for(size_t i = list.size(); i-- > 0; )
   {
      PbxLoadedAddon a = list[i];
      if(!again.count(a.name) && std::find(names.begin(), names.end(), a.name) != names.end()) continue;
      if(a.started && a.addon->stop) a.addon->stop();
      if(a.addon->unload) a.addon->unload();
      closeLib(a.lib);
      list.erase(list.begin() + long(i));
      say("add-on %s stopped", a.name.c_str());
   }
   loadNamed(st);
   startAll();
}

void
PbxAddons::startAll()
{
   for(auto& a : list)
      if(a.addon->start && !a.started)
      {
         g_starting = a.name;
         const int r = a.addon->start();
         g_starting.clear();
         if(r == 0) a.started = true;
         else say("add-on %s: service didn't start", a.name.c_str());
      }
}

void
PbxAddons::stopAll()
{
   for(auto it = list.rbegin(); it != list.rend(); ++it)
      if(it->started && it->addon->stop) { it->addon->stop(); it->started = false; }
}

void
PbxAddons::unloadAll()
{
   stopAll();
   for(auto it = list.rbegin(); it != list.rend(); ++it)
   {
      if(it->addon->unload) it->addon->unload();
      closeLib(it->lib);
   }
   list.clear();
}

void
PbxAddons::event(const char *name, const char *arg)
{
   for(auto& a : list)
      if(a.addon->event) a.addon->event(name, arg ? arg : "");
}

int
PbxAddons::run(const char *name, const char *args)
{
   std::string n = name ? name : "";
   for(char& c : n) c = (char)toupper((unsigned char)c);
   for(auto& a : list)
      if(a.addon->run && (a.name == n || (a.addon->name && !strcasecmp_compat(a.addon->name, n.c_str()))))
      {
         int r = a.addon->run(args ? args : "");
         return r == -1 ? 0 : r;                     /* -1 means "no such add-on" */
      }
   if(!onUse || n.empty() || n.size() > 32) return -1;
   for(char c : n) if(!isalnum((unsigned char)c) && c != '_' && c != '-') return -1;
   PbxLoadedAddon la;
   if(!loadOne(n, la, true)) return -1;
   int r = la.addon->run ? la.addon->run(args ? args : "") : -1;
   if(la.addon->unload) la.addon->unload();
   closeLib(la.lib);
   return r == -1 && la.addon->run ? 0 : r;
}
