/*
 * pbx_addon_node.cpp - add-ons on a node (pbx): the host functions they
 * get (log, PBX.INI, the caller) and the node's set of loaded add-ons.
 * See src/addon/pbx_addon.h.
 *
 * ProBoard ends a call by throwing (PbxExit when the caller hangs up, ...).
 * An exception must never pass through an add-on's own code (it was built
 * by another compiler, or at least another copy of the runtime), so the
 * caller functions catch it, tell the add-on "caller gone" (-2) and the
 * exception is thrown again here once the add-on's run() has returned.
 */
#define Use_MsgBase
#include <string.h>
#include <string>
#include <chrono>
#include <thread>
#include <exception>
#include <tswin.hpp>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_addons.hpp"
#include "pbx_msgc.hpp"
#include "pbx_addon_host.hpp"
#include "pbx_prompt.hpp"
#include "pbx_browse.hpp"
#include "pbx_codes.hpp"
#include "pbx_callerset.hpp"
#include <vector>

#ifdef _WIN32
#  include <direct.h>
#  define getcwd _getcwd
#  define SEP '\\'
#else
#  include <unistd.h>
#  define SEP '/'
#endif

#define g_pending pbx_addon_exception      /* ProBoard's exception, held (pbx_addon_msg.cpp has some of the functions) */
static PbxSettings        g_settings;
static std::string        g_sysDir, g_dataDir;

static void PBX_ADDON_CALL
h_log(const char *text)
{
   LOG((char *)"%s", text ? text : "");
}

static int PBX_ADDON_CALL
h_setting(const char *section, const char *key, char *out, int size)
{
   std::string none = "\x01";
   std::string v = g_settings.get(section, key, none.c_str());
   if(v == none) { if(out && size > 0) out[0] = 0; return -1; }
   if(out && size > 0) { strncpy(out, v.c_str(), size - 1); out[size - 1] = 0; }
   return (int)v.size();
}

static void PBX_ADDON_CALL
h_write(const char *text)
{
   if(g_pending || !text) return;
   try { io << (char *)text << char(0xFF); }
   catch(...) { g_pending = std::current_exception(); }
}

static int PBX_ADDON_CALL
h_get_key(int wait_ms)
{
   if(g_pending) return -2;
   try
   {
      auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(wait_ms < 0 ? 0 : wait_ms);
      for(;;)
      {
         byte k = io.readkey();
         if(k) return k;
         if(wait_ms == 0 || (wait_ms > 0 && std::chrono::steady_clock::now() >= end)) return -1;
         std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
   }
   catch(...) { g_pending = std::current_exception(); return -2; }
}

static int PBX_ADDON_CALL
h_get_line(char *buf, int size)
{
   if(!buf || size <= 0) return 0;
   buf[0] = 0;
   if(g_pending) return -2;
   try
   {
      std::string tmp(size + 1, '\0');
      io.read(&tmp[0], size - 1);
      strncpy(buf, tmp.c_str(), size - 1);
      buf[size - 1] = 0;
      return (int)strlen(buf);
   }
   catch(...) { g_pending = std::current_exception(); return -2; }
}

static int PBX_ADDON_CALL
h_user_name(char *out, int size)
{
   if(!out || size <= 0) return 0;
   strncpy(out, user_recnr >= 0 ? (char *)user.name : "", size - 1);
   out[size - 1] = 0;
   return (int)strlen(out);
}

static int PBX_ADDON_CALL
h_user_level(void)
{
   return user_recnr >= 0 ? (int)user.level : 0;
}

/* ---- since 24 Dec 2026 (check host->size) */
static int PBX_ADDON_CALL h_user_record(void) { return user_recnr; }

static int PBX_ADDON_CALL
h_user_theme(char *out, int size)
{
   if(!out || size <= 0) return 0;
   strncpy(out, user_recnr >= 0 && user.language[0] ? (char *)user.language : (char *)cfg.defaultLanguage, size - 1);
   out[size - 1] = 0;
   return (int)strlen(out);
}

static int PBX_ADDON_CALL
h_user_screen(int *columns, int *rows)
{
   if(columns) *columns = pbx_mc_cols();
   if(rows) *rows = pbx_mc_rows();
   return (ansi_mode ? 1 : 0) | (avatar ? 2 : 0) | (rip_mode ? 4 : 0);
}

extern void (*menufunctions[])(char *);
extern int num_menufunctions;

static int PBX_ADDON_CALL
h_run_function(int function, const char *data)
{
   if(g_pending) return -2;
   if(function < 1 || function >= num_menufunctions || !menufunctions[function]) return -1;
   std::vector<char> d(data ? strlen(data) + 1 : 1, 0);
   if(data) strcpy(d.data(), data);
   try { (*menufunctions[function])(d.data()); return 0; }
   catch(...) { g_pending = std::current_exception(); return -2; }
}

static int PBX_ADDON_CALL
h_send_file(const char *path)
{
   if(!path || !*path) return -1;
   std::string d = std::string("/F=") + path + " /T /I /N";
   return h_run_function(32, d.c_str());
}

/* USERDOES.<node> in the system folder: written by DOES.PEX, read by the
   who's online lists.  "" puts back what was there, unless a menu has
   written something new meanwhile */
static int PBX_ADDON_CALL
h_set_status(const char *text)
{
   static std::string before, mine;
   static bool set = false;
   if(pbx_invisible) return 0;
   std::string path = g_sysDir + "USERDOES." + std::to_string(node_number), now;
   if(FILE *f = fopen(path.c_str(), "rb")) { char b[200]; size_t n = fread(b, 1, sizeof b, f); now.assign(b, n); fclose(f); }
   std::string t = text ? text : "";
   for(char& c : t) if((unsigned char)c < 32) c = ' ';
   if(t.size() > 26) t.resize(26);
   if(t.empty())
   {
      if(!set) return 0;
      set = false;
      if(now != mine) return 0;
      t = before;
   }
   else
   {
      if(!set || now != mine) before = now;
      set = true;
      mine = t;
   }
   if(FILE *f = fopen(path.c_str(), "wb")) { fwrite(t.data(), 1, t.size(), f); fclose(f); }
   return 0;
}

/* ---- since 26 Dec 2026; the board, the caller and the messages: pbx_addon_msg.cpp */
static int PBX_ADDON_CALL
h_prompt(int number, const char *const *fields, int count)
{
   if(g_pending) return -2;
   if(number < 0 || number >= pb_num_lang) return -1;
   try
   {
      if(number == 6) { io << S_PRESS_ENTER_TO_CONTINUE; return 0; }
      pbx_mc_info({});
      for(int i = 0; i < count && i < 10; i++) pbx_prompt_info[i == 9 ? 0 : i + 1] = fields[i] ? fields[i] : "";
      pbx_show_fields(pb_lang[number].s);
      return 0;
   }
   catch(...) { g_pending = std::current_exception(); return -2; }
}

static int PBX_ADDON_CALL
h_ask(int def)
{
   if(g_pending) return -2;
   try { return io.ask(def) ? 1 : 0; }
   catch(...) { g_pending = std::current_exception(); return -2; }
}

static int PBX_ADDON_CALL
h_link_write(const char *data, int size)
{
   PbxConsole *c = pbx_session_console;
   if(g_pending || !c || !c->carrier()) return -2;
   if(data && size > 0) { c->out(std::string(data, size_t(size))); c->flush(); }
   return size;
}

static int PBX_ADDON_CALL
h_link_read(char *data, int size, int wait_ms)
{
   PbxConsole *c = pbx_session_console;
   if(g_pending || !c) return -2;
   auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(wait_ms < 0 ? 0 : wait_ms);
   for(;;)
   {
      int n = 0;
      while(n < size && c->keyReady())
      {
         int k = c->readKey();
         if(k < 0) return -2;
         if(k <= 0xFF) data[n++] = char(k);
      }
      if(n) return n;
      if(!c->carrier()) return -2;
      if(std::chrono::steady_clock::now() >= end) return 0;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
   }
}

PbxAddons&
pbx_node_addons()
{
   static PbxAddons addons;
   static bool loaded = false;
   if(loaded) return addons;
   loaded = true;

   char cwd[1024] = "";
   if(!getcwd(cwd, sizeof cwd)) cwd[0] = 0;
   g_sysDir = pbx_host_sysdir.empty() ? std::string(cwd) : pbx_host_sysdir;   // PB-X: nodes work in NODEn
   if(!g_sysDir.empty() && g_sysDir.back() != '\\' && g_sysDir.back() != '/') g_sysDir += SEP;
   if(!pbx_data_dir()) pbx_set_data_dir(g_sysDir.c_str());
   g_dataDir = pbx_data_dir() ? pbx_data_dir() : g_sysDir;
   if(!g_dataDir.empty() && g_dataDir.back() != '\\' && g_dataDir.back() != '/') g_dataDir += SEP;
   g_settings.load(g_sysDir.c_str());

   PbxHost h {};
   h.sys_dir    = g_sysDir.c_str();
   h.data_dir   = g_dataDir.c_str();
   h.node       = node_number;
   h.program    = "pbx";
   h.log        = h_log;
   h.setting    = h_setting;
   h.write      = h_write;
   h.get_key    = h_get_key;
   h.get_line   = h_get_line;
   h.user_name  = h_user_name;
   h.user_level = h_user_level;
   h.user_record  = h_user_record;
   h.user_theme   = h_user_theme;
   h.user_screen  = h_user_screen;
   h.run_function = h_run_function;
   h.send_file    = h_send_file;
   h.set_status   = h_set_status;
   h.prompt       = h_prompt;
   h.ask          = h_ask;
   h.link_write   = h_link_write;
   h.link_read    = h_link_read;
   pbx_addon_board_host(h);
   addons.loadAll(g_settings, h);
   return addons;
}

/* ProBoard menu function 60 with no NAME.PEX: an add-on called NAME.
   -1 = no such add-on */
int
pbx_addon_run(const char *name, const char *args)
{
   PbxAddons& a = pbx_node_addons();
   std::exception_ptr outer = g_pending;             /* an add-on may run a menu function that runs an add-on */
   g_pending = nullptr;
   int r = a.run(name, args);
   if(g_pending) { auto e = g_pending; g_pending = outer; std::rethrow_exception(e); }
   g_pending = outer;
   return r;
}

void
pbx_addon_event(const char *name, const char *arg)
{
   PbxAddons& a = pbx_node_addons();
   if(!a.count()) return;
   g_pending = nullptr;
   a.event(name, arg);
   if(g_pending) { auto e = g_pending; g_pending = nullptr; std::rethrow_exception(e); }
}

void
pbx_addon_shutdown()
{
   pbx_node_addons().unloadAll();
}

/* menu functions that are add-ons (86, 87, 98): the menus need no change */
static void
addon_function(const char *addon, const char *shown, int function, char *data)
{
   if(pbx_addon_run(addon, data ? data : "") != -1) return;
   LOG("Function %d needs the add-on %s (ADDONS): pbxcfg, Add-ons, Get add-ons from GitHub", function, addon);
   pbx_say((char *)S_NET_NOT_SET_UP, { shown });
   io << S_PRESS_ENTER_TO_CONTINUE;
}
void pbx_bbslink(char *data)   { addon_function("BBSLINK", "BBSLink", 86, data); }
void pbx_doorparty(char *data) { addon_function("DOORPARTY", "DoorParty", 87, data); }
void pbx_qwk_mail(char *data)  { addon_function("QWKMENU", "QWK", 98, data); }
