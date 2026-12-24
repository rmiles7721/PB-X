/*
 * pbx_js_xtrn.cpp - PB-X: Synchronet's xtrn_area for the JavaScript engine
 *
 * ProBoard has no door list of its own: doors are menu items with
 * function 7 (run a program). So each menu file (*.PBM in the menu
 * folder) that has such items becomes one section, and each item a
 * program:
 *   xtrn_area.sec_list[]   { number, code, name, ars, can_access, prog_list[] }
 *   xtrn_area.sec / prog   by code
 *   prog: { number, sec_number, sec_code, code, name, cmd, ars, can_access,
 *           can_run, hotkey, menu }
 *   bbs.exec_xtrn(code or number) runs it the way the menu item would.
 * Codes are the menu name lowercased, and "<menu>_<hotkey>" for programs.
 */
#include "proboard.hpp"
#include "pbx_js_int.hpp"
#include <cstring>
#include <filesystem>
#include <algorithm>

extern void (*menufunctions[])(char *);

namespace
{
struct XProg
{
   std::string code, name, cmd, menu;
   char hotkey = 0;
   int sec = 0;
   _MenuItem item;
};
struct XSec
{
   std::string code, name;
   std::vector<int> progs;
};
std::vector<XSec>  g_secs;
std::vector<XProg> g_progs;

std::string lowerStr(std::string s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }

/* strip ProBoard's ^ colour markers from menu text */
std::string plainText(const char *t)
{
   std::string r;
   for(const char *p = t; *p; p++) if(*p != '^') r += *p;
   while(!r.empty() && r.back() == ' ') r.pop_back();
   size_t i = r.find_first_not_of(' ');
   return i == std::string::npos ? "" : r.substr(i);
}

void loadMenus()
{
   g_secs.clear();
   g_progs.clear();
   std::string dir = hostPath(slash(cfg.mnupath));
   std::error_code ec;
   std::vector<std::filesystem::path> files;
   for(auto& e : std::filesystem::directory_iterator(dir, ec))
   {
      std::string ext = lowerStr(e.path().extension().string());
      if(ext == ".pbm" && e.is_regular_file(ec)) files.push_back(e.path());
   }
   std::sort(files.begin(), files.end());
   for(auto& p : files)
   {
      FILE *f = fopen(p.string().c_str(), "rb");
      if(!f) continue;
      _MenuFile mf;
      if(fread(&mf, sizeof mf, 1, f) != 1) { fclose(f); continue; }
      std::string menu = p.stem().string();
      int secIdx = -1;
      _MenuItem it;
      while(fread(&it, sizeof it, 1, f) == 1)
      {
         if(it.function != 7) continue;
         it.text[sizeof it.text - 1] = 0;
         it.data[sizeof it.data - 1] = 0;
         if(secIdx < 0)
         {
            XSec s;
            s.code = lowerStr(menu);
            s.name = menu;
            g_secs.push_back(s);
            secIdx = int(g_secs.size()) - 1;
         }
         XProg x;
         x.menu = menu;
         x.hotkey = char(it.hotKey);
         x.code = lowerStr(menu) + "_" + (it.hotKey > 32 ? std::string(1, char(tolower(it.hotKey))) : std::to_string(g_progs.size()));
         x.cmd = it.data;
         x.name = plainText(it.text);
         if(x.name.empty() || x.name == ";")      /* hidden item: name it after its program */
         {
            x.name.clear();
            std::string w;
            for(size_t i = 0; i <= x.cmd.size(); i++)
            {
               char ch = i < x.cmd.size() ? x.cmd[i] : ' ';
               if(ch != ' ') { w += ch; continue; }
               if(!w.empty() && w[0] != '*' && w[0] != '/') { x.name = w; break; }
               w.clear();
            }
            size_t sl = x.name.find_last_of("\\/:");
            if(sl != std::string::npos) x.name = x.name.substr(sl + 1);
            size_t dot = x.name.rfind('.');
            if(dot != std::string::npos && dot > 0) x.name = x.name.substr(0, dot);
            if(x.name.empty()) x.name = x.code;
         }
         x.sec = secIdx;
         x.item = it;
         g_secs[size_t(secIdx)].progs.push_back(int(g_progs.size()));
         g_progs.push_back(x);
      }
      fclose(f);
   }
}

/* every menu is read (285 on Shadowscope: 5 s on Windows), so only when a
   script asks for xtrn_area, exec_xtrn or xtrn_sec, and once */
bool g_loaded = false;
void needMenus() { if(!g_loaded) { g_loaded = true; loadMenus(); } }

bool canRun(const _MenuItem& it)
{
   return check_access(it.access.minLevel, it.access.flags, it.access.flagsNot);
}

JSValue progObj(JSContext *ctx, int i)
{
   const XProg& x = g_progs[size_t(i)];
   JSValue o = JS_NewObject(ctx);
   num(ctx, o, "index", i);
   num(ctx, o, "number", i);
   num(ctx, o, "sec_number", x.sec);
   str(ctx, o, "sec_code", g_secs[size_t(x.sec)].code);
   str(ctx, o, "code", x.code);
   str(ctx, o, "name", x.name);
   str(ctx, o, "cmd", x.cmd);
   str(ctx, o, "clean_cmd", "");
   str(ctx, o, "startup_dir", "");
   str(ctx, o, "ars", "LEVEL " + std::to_string(x.item.access.minLevel));
   str(ctx, o, "execution_ars", "");
   str(ctx, o, "menu", x.menu);
   str(ctx, o, "hotkey", std::string(1, x.hotkey ? x.hotkey : ' '));
   bool ok = canRun(x.item);
   JS_SetPropertyStr(ctx, o, "can_access", JS_NewBool(ctx, ok));
   JS_SetPropertyStr(ctx, o, "can_run", JS_NewBool(ctx, ok));
   num(ctx, o, "settings", 0);
   num(ctx, o, "type", 0);
   num(ctx, o, "event", 0);
   num(ctx, o, "cost", 0);
   num(ctx, o, "max_time", 0);
   num(ctx, o, "textra", 0);
   return o;
}

int findProg(JSContext *ctx, JSValueConst v)
{
   if(JS_IsNumber(v))
   {
      int64_t n = jsInt(ctx, v, -1);
      return n >= 0 && n < int64_t(g_progs.size()) ? int(n) : -1;
   }
   std::string c = lowerStr(jsStr(ctx, v));
   for(size_t i = 0; i < g_progs.size(); i++) if(g_progs[i].code == c) return int(i);
   return -1;
}

JSFN(x_exec)
{
   UNUSED;
   if(!argc) return JS_FALSE;
   needMenus();
   int i = findProg(ctx, argv[0]);
   if(i < 0 || !canRun(g_progs[size_t(i)].item)) return JS_FALSE;
   char data[sizeof(_MenuItem::data)];
   strncpy(data, g_progs[size_t(i)].cmd.c_str(), sizeof data - 1);
   data[sizeof data - 1] = 0;
   LOG(2, "JS: running door %s", g_progs[size_t(i)].name.c_str());
   menufunctions[7](data);
   return JS_TRUE;
}

/* xtrn_sec(): list the sections and programs the caller can use and run the one picked */
JSFN(x_sec)
{
   UNUSED;
   needMenus();
   std::string out;
   std::vector<int> mine;
   for(size_t i = 0; i < g_progs.size(); i++)
      if(canRun(g_progs[i].item)) mine.push_back(int(i));
   if(mine.empty()) { rawOut("\r\nNo doors.\r\n"); return JS_FALSE; }
   rawOut("\r\n");
   for(size_t k = 0; k < mine.size(); k++)
   {
      char line[200];
      snprintf(line, sizeof line, "%3zu) %s\r\n", k + 1, g_progs[size_t(mine[k])].name.c_str());
      rawOut(line);
   }
   rawOut("\r\nWhich (Enter to quit): ");
   char buf[8] = "";
   io.read(buf, 4, READMODE_DIGITS);
   int n = atoi(buf);
   if(n < 1 || n > int(mine.size())) return JS_FALSE;
   JSValue a = JS_NewInt32(ctx, mine[size_t(n - 1)]);
   JSValue r = x_exec(ctx, this_val, 1, &a);
   return r;
}
}

static JSValue build_xtrn_area(JSContext *ctx)
{
   needMenus();
   JSValue xa = JS_NewObject(ctx);
   JSValue secList = JS_NewArray(ctx), secs = JS_NewObject(ctx), progs = JS_NewObject(ctx);
   for(size_t s = 0; s < g_secs.size(); s++)
   {
      JSValue so = JS_NewObject(ctx);
      num(ctx, so, "index", double(s));
      num(ctx, so, "number", double(s));
      str(ctx, so, "code", g_secs[s].code);
      str(ctx, so, "name", g_secs[s].name);
      str(ctx, so, "ars", "");
      JSValue pl = JS_NewArray(ctx);
      bool any = false;
      for(size_t k = 0; k < g_secs[s].progs.size(); k++)
      {
         int pi = g_secs[s].progs[k];
         JSValue po = progObj(ctx, pi);
         JS_SetPropertyUint32(ctx, pl, uint32_t(k), JS_DupValue(ctx, po));
         JS_SetPropertyStr(ctx, progs, g_progs[size_t(pi)].code.c_str(), po);
         if(canRun(g_progs[size_t(pi)].item)) any = true;
      }
      JS_SetPropertyStr(ctx, so, "can_access", JS_NewBool(ctx, any));
      JS_SetPropertyStr(ctx, so, "prog_list", pl);
      JS_SetPropertyUint32(ctx, secList, uint32_t(s), JS_DupValue(ctx, so));
      JS_SetPropertyStr(ctx, secs, g_secs[s].code.c_str(), so);
   }
   JS_SetPropertyStr(ctx, xa, "sec_list", secList);
   JS_SetPropertyStr(ctx, xa, "sec", secs);
   JS_SetPropertyStr(ctx, xa, "prog", progs);
   JS_SetPropertyStr(ctx, xa, "event", JS_NewObject(ctx));
   JS_SetPropertyStr(ctx, xa, "editor", JS_NewObject(ctx));
   return xa;
}

/* the first look at xtrn_area builds it and puts it in place of this getter */
static JSValue xtrn_getter(JSContext *ctx, JSValueConst, int, JSValueConst *)
{
   JSValue xa = build_xtrn_area(ctx);
   JSValue g = JS_GetGlobalObject(ctx);
   JS_DefinePropertyValueStr(ctx, g, "xtrn_area", JS_DupValue(ctx, xa), JS_PROP_C_W_E);
   JS_FreeValue(ctx, g);
   return xa;
}

void pbx_js_define_xtrn(JSContext *ctx, JSValue g, JSValue bbs)
{
   g_loaded = false;
   JSAtom a = JS_NewAtom(ctx, "xtrn_area");
   JS_DefinePropertyGetSet(ctx, g, a, JS_NewCFunction(ctx, xtrn_getter, "xtrn_area", 0), JS_UNDEFINED, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
   JS_FreeAtom(ctx, a);
   if(JS_IsObject(bbs))
   {
      fn(ctx, bbs, "exec_xtrn", x_exec, 1);
      fn(ctx, bbs, "xtrn_sec", x_sec, 1);
   }
}
