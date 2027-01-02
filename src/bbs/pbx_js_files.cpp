/*
 * pbx_js_files.cpp - PB-X: file_area and the FileBase class for JavaScript
 *
 * Synchronet's file model on top of ProBoard's file areas (FILECFG.PRO,
 * groups in FGROUPS.PB) and their FILES.BBS lists.
 *
 *   file_area.lib_list[]  one library per FGROUPS.PB group that has areas,
 *                         plus "Main" (number 0) for areas in no group
 *   file_area.dir[code]   every area; code = its name in lower case
 *                         (letters and digits, others -> _), else "dir<n>"
 *   new FileBase(code)    a dir code or an area number "1".."<n>"
 *
 * A file's description is its FILES.BBS line; continuation lines (+ | !)
 * are its extended description.  "[n]" at the start of the description is
 * ProBoard's download counter (times_downloaded).  Size and time come from
 * the file itself.  New files are written the way ProBoard's uploads are:
 * "NAME.EXT     description", then "+more" lines.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sys/stat.h>
#include "proboard.hpp"
#include "pbx_js_int.hpp"
#include "pbx_desc.hpp"
#include "pbx_listed.hpp"

#ifdef _WIN32
#  define strcasecmp _stricmp
#else
#  include <strings.h>
#endif

/* Synchronet dir settings (scfgdefs.h) */
enum { DIR_FREE = 1 << 4, DIR_NOUPLOAD = 0 };

struct DirInfo { int num; std::string code, name, libName; int lib; };
static std::vector<DirInfo> g_dirs;
static std::vector<std::pair<int, std::string>> g_libs;

static std::string fgroupName(int g)
{
   if(g == 0) return "Main";
   File f(FileName(syspath, "FGROUPS.PB"));
   if(!f.opened()) return "Library " + std::to_string(g);
   AreaGroup ag;
   f.seek(long(g - 1) * sizeof(AreaGroup));
   if(f.read(&ag, sizeof ag) != sizeof ag || !ag.name[0]) return "Library " + std::to_string(g);
   std::string n = ag.name;
   while(!n.empty() && n.back() == ' ') n.pop_back();
   return n;
}

static void loadDirs()
{
   g_dirs.clear();
   g_libs.clear();
   std::map<std::string, int> used;
   std::map<int, bool> haveLib;
   int high = FileArea::highAreaNum();
   for(int a = 1; a <= high; a++)
   {
      FileArea fa;
      if(!fa.read(a)) continue;
      DirInfo di;
      di.num = a;
      di.name = fa.name;
      while(!di.name.empty() && di.name.back() == ' ') di.name.pop_back();
      std::string c;
      for(char ch : di.name)
      {
         char l = char(tolower((unsigned char)ch));
         c += isalnum((unsigned char)l) ? l : '_';
      }
      while(c.find("__") != std::string::npos) c.erase(c.find("__"), 1);
      while(!c.empty() && c.back() == '_') c.pop_back();
      if(c.size() > 24) c.resize(24);
      if(c.empty() || used.count(c)) c = "dir" + std::to_string(a);
      used[c] = a;
      di.code = c;
      di.lib = (!fa.allGroups && fa.groups[0]) ? fa.groups[0] : 0;
      haveLib[di.lib] = true;
      g_dirs.push_back(di);
   }
   for(auto& l : haveLib) g_libs.push_back({ l.first, fgroupName(l.first) });
   for(DirInfo& d : g_dirs) for(auto& l : g_libs) if(l.first == d.lib) d.libName = l.second;
}

static int dirByCode(const std::string& code)
{
   if(g_dirs.empty()) loadDirs();
   std::string c;
   for(char ch : code) c += char(tolower((unsigned char)ch));
   for(const DirInfo& d : g_dirs) if(d.code == c) return d.num;
   if(!c.empty() && strspn(c.c_str(), "0123456789") == c.size())
   {
      int n = atoi(c.c_str());
      for(const DirInfo& d : g_dirs) if(d.num == n) return n;
   }
   return 0;
}

static const DirInfo *dirInfo(int num)
{
   if(g_dirs.empty()) loadDirs();
   for(const DirInfo& d : g_dirs) if(d.num == num) return &d;
   return nullptr;
}

static std::string arsOf(unsigned level, AccessFlags fl)
{
   std::string r = level ? "LEVEL " + std::to_string(level) : "";
   char s[40] = { 0 };
   fl.flagstostr(s);
   for(char *p = s; *p; p++)
      if(*p != '-' && *p != ' ') { if(!r.empty()) r += " "; r += "FLAG "; r += *p; }
   return r;
}

static std::string listPath(FileArea& fa) { return hostPath(fa.listpath); }
static std::string filePath(FileArea& fa) { return slash(hostPath(fa.filepath)); }

/* ------------------------------------------------------------------ */
/* FILES.BBS                                                           */
/* ------------------------------------------------------------------ */

struct Entry
{
   std::string name, desc, ext;
   std::string front;                   /* date, size and counter before the description, as they are */
   int counter = -1;
   size_t first = 0, last = 0;          /* its lines in the list */
};

static bool readLines(const std::string& path, std::vector<std::string>& lines)
{
   lines.clear();
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return false;
   std::string cur;
   int c;
   while((c = fgetc(f)) != EOF)
   {
      if(c == '\n') { if(!cur.empty() && cur.back() == '\r') cur.pop_back(); lines.push_back(cur); cur.clear(); }
      else cur += char(c);
   }
   if(!cur.empty()) { if(cur.back() == '\r') cur.pop_back(); lines.push_back(cur); }
   fclose(f);
   return true;
}

static bool writeLines(const std::string& path, const std::vector<std::string>& lines)
{
   FILE *f = fopen(path.c_str(), "wb");
   if(!f) return false;
   for(const std::string& l : lines) { fputs(l.c_str(), f); fputs("\r\n", f); }
   fclose(f);
   return true;
}

static void parseList(const std::vector<std::string>& lines, std::vector<Entry>& out)
{
   out.clear();
   for(size_t i = 0; i < lines.size(); i++)
   {
      const std::string& l = lines[i];
      if(l.empty()) continue;
      unsigned char c0 = (unsigned char)l[0];
      bool fileLine = c0 == '"' || (c0 > ' ' && !strchr("-+|!;*", c0));
      if(!fileLine)
      {
         size_t nb = l.find_first_not_of(" \t");
         if(!out.empty() && nb != std::string::npos && strchr("+|!", l[nb]) && out.back().last + 1 == i)
         {
            Entry& e = out.back();
            std::string t = l.substr(nb + 1);
            while(!t.empty() && t[0] == ' ') t.erase(0, 1);
            if(!e.ext.empty()) e.ext += "\r\n";
            e.ext += t;
            e.last = i;
         }
         continue;
      }
      Entry e;
      size_t p;
      if(c0 == '"') { p = l.find('"', 1); e.name = l.substr(1, p == std::string::npos ? std::string::npos : p - 1); p = p == std::string::npos ? l.size() : p + 1; }
      else { p = l.find_first_of(" \t"); e.name = l.substr(0, p); if(p == std::string::npos) p = l.size(); }
      std::string d = l.substr(p);
      while(!d.empty() && (d[0] == ' ' || d[0] == '\t')) d.erase(0, 1);
      e.front = d.substr(0, pbx_desc_front(d, &e.counter));
      e.desc = d.substr(e.front.size());
      e.first = e.last = i;
      out.push_back(e);
   }
}

static bool wildMatch(const char *p, const char *s)
{
   for(; *p; p++, s++)
   {
      if(*p == '*') { for(p++; ; s++) { if(wildMatch(p, s)) return true; if(!*s) return false; } }
      if(!*s) return false;
      if(*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*s)) return false;
   }
   return !*s;
}

/* ------------------------------------------------------------------ */
/* file_area                                                           */
/* ------------------------------------------------------------------ */

static JSValue dirObject(JSContext *ctx, const DirInfo& di, int index, int libIndex)
{
   FileArea fa;
   fa.read(di.num);
   JSValue o = JS_NewObject(ctx);
   num(ctx, o, "index", index);
   num(ctx, o, "number", di.num);
   num(ctx, o, "lib_index", libIndex);
   num(ctx, o, "lib_number", di.lib);
   str(ctx, o, "lib_name", di.libName);
   str(ctx, o, "code", di.code);
   str(ctx, o, "name", di.name);
   str(ctx, o, "description", di.name);
   str(ctx, o, "area_tag", "");
   str(ctx, o, "path", filePath(fa));
   std::string ars = arsOf(fa.level, fa.flags);
   if(fa.minAge) ars += (ars.empty() ? "AGE " : " AGE ") + std::to_string(fa.minAge);
   str(ctx, o, "ars", ars);
   str(ctx, o, "upload_ars", ars);
   str(ctx, o, "download_ars", ars);
   str(ctx, o, "exempt_ars", "");
   str(ctx, o, "operator_ars", "LEVEL 32000");
   str(ctx, o, "extensions", "");
   str(ctx, o, "upload_sem", "");
   str(ctx, o, "data_dir", filePath(fa));
   num(ctx, o, "settings", fa.free ? DIR_FREE : 0);
   num(ctx, o, "seqdev", fa.cdrom ? 1 : 0);
   num(ctx, o, "sort", 0);
   num(ctx, o, "max_files", fa.maxfiles);
   num(ctx, o, "max_age", 0);
   num(ctx, o, "upload_credit_pct", 0);
   num(ctx, o, "download_credit_pct", 0);
   str(ctx, o, "vdir", di.code);
   str(ctx, o, "vpath", di.libName + "/" + di.code + "/");
   str(ctx, o, "vshortcut", "");
   std::vector<std::string> lines;
   std::vector<Entry> es;
   readLines(listPath(fa), lines);
   parseList(lines, es);
   num(ctx, o, "files", (double)es.size());
   struct stat st;
   num(ctx, o, "update_time", stat(listPath(fa).c_str(), &st) == 0 ? double(st.st_mtime) : 0);
   bool acc = fa.allowed();
   JS_SetPropertyStr(ctx, o, "can_access", JS_NewBool(ctx, acc));
   JS_SetPropertyStr(ctx, o, "can_upload", JS_NewBool(ctx, acc && !fa.cdrom));
   JS_SetPropertyStr(ctx, o, "can_download", JS_NewBool(ctx, acc));
   JS_SetPropertyStr(ctx, o, "is_exempt", JS_NewBool(ctx, fa.free != 0));
   JS_SetPropertyStr(ctx, o, "is_operator", JS_NewBool(ctx, !strcasecmp(user.name, (char *)cfg.sysopname)));
   JS_SetPropertyStr(ctx, o, "is_offline", JS_NewBool(ctx, !dirExists(filePath(fa))));
   JS_SetPropertyStr(ctx, o, "is_upload", JS_FALSE);
   JS_SetPropertyStr(ctx, o, "is_sysop", JS_FALSE);
   return o;
}

static JSValue build_file_area(JSContext *ctx)
{
   loadDirs();
   JSValue fa = JS_NewObject(ctx);
   JSValue libList = JS_NewArray(ctx), dirMap = JS_NewObject(ctx), libMap = JS_NewObject(ctx);
   int li = 0;
   for(auto& lb : g_libs)
   {
      JSValue lo = JS_NewObject(ctx);
      num(ctx, lo, "index", li);
      num(ctx, lo, "number", lb.first);
      str(ctx, lo, "name", lb.second);
      str(ctx, lo, "description", lb.second);
      str(ctx, lo, "ars", "");
      str(ctx, lo, "vdir", lb.second);
      str(ctx, lo, "code_prefix", "");
      JS_SetPropertyStr(ctx, lo, "can_access", JS_TRUE);
      JSValue dirs = JS_NewArray(ctx);
      int k = 0;
      for(const DirInfo& di : g_dirs)
      {
         if(di.lib != lb.first) continue;
         JSValue d = dirObject(ctx, di, k, li);
         JS_SetPropertyUint32(ctx, dirs, uint32_t(k++), JS_DupValue(ctx, d));
         JS_SetPropertyStr(ctx, dirMap, di.code.c_str(), d);
      }
      JS_SetPropertyStr(ctx, lo, "dir_list", dirs);
      JS_SetPropertyStr(ctx, libMap, lb.second.c_str(), JS_DupValue(ctx, lo));
      JS_SetPropertyUint32(ctx, libList, uint32_t(li++), lo);
   }
   JS_SetPropertyStr(ctx, fa, "lib_list", libList);
   JS_SetPropertyStr(ctx, fa, "dir", dirMap);
   JS_SetPropertyStr(ctx, fa, "lib", libMap);
   num(ctx, fa, "min_diskspace", 0);
   num(ctx, fa, "max_filename_length", 64);
   num(ctx, fa, "settings", 0);
   str(ctx, fa, "web_vpath_prefix", "");
   JS_SetPropertyStr(ctx, fa, "protocol_list", JS_NewArray(ctx));
   JS_SetPropertyStr(ctx, fa, "extractor_list", JS_NewArray(ctx));
   JS_SetPropertyStr(ctx, fa, "compressor_list", JS_NewArray(ctx));
   JS_SetPropertyStr(ctx, fa, "viewer_list", JS_NewArray(ctx));
   JS_SetPropertyStr(ctx, fa, "tester_list", JS_NewArray(ctx));
   return fa;
}

/* built when a script looks at it the first time, in place of this getter: it opens
   every area, and with 1,500 of them each door took ten seconds to start (12-24) */
static JSValue file_area_getter(JSContext *ctx, JSValueConst this_val, int, JSValueConst *)
{
   JSValue v = build_file_area(ctx);
   JSAtom a = JS_NewAtom(ctx, "file_area");
   JSValue g = JS_GetGlobalObject(ctx);
   (void)this_val;
   JS_DefinePropertyValue(ctx, g, a, JS_DupValue(ctx, v), JS_PROP_C_W_E);
   JS_FreeValue(ctx, g);
   JS_FreeAtom(ctx, a);
   return v;
}

void pbx_js_define_files(JSContext *ctx, JSValue g)
{
   g_dirs.clear();
   JSAtom a = JS_NewAtom(ctx, "file_area");
   JS_DefinePropertyGetSet(ctx, g, a, JS_NewCFunction(ctx, file_area_getter, "file_area", 0), JS_UNDEFINED, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
   JS_FreeAtom(ctx, a);
}

/* ------------------------------------------------------------------ */
/* FileBase                                                            */
/* ------------------------------------------------------------------ */

static JSClassID g_fbClass = 0;

struct JsFileBase
{
   std::string code;
   int area = 0;
   bool isOpen = false;
   std::string error;
   std::vector<std::string> lines;
   std::vector<Entry> files;
   PbxListedDays listed;
   bool load()
   {
      FileArea fa;
      if(!fa.read(area)) return false;
      readLines(listPath(fa), lines);
      parseList(lines, files);
      std::string why;
      if(!pbx_listed(fa, listed, why)) LOG("New files of area %d: %s", area, why.c_str());
      return true;
   }
   /* when it came into the list: the start of that day, 0 = long ago */
   time_t added(const std::string& name) const
   {
      auto i = listed.find(pbx_listed_key(name.c_str()));
      if(i == listed.end() || !i->second) return 0;
      struct tm t = {};
      t.tm_year = i->second / 10000 - 1900; t.tm_mon = i->second / 100 % 100 - 1; t.tm_mday = i->second % 100; t.tm_isdst = -1;
      time_t v = mktime(&t);
      return v < 0 ? 0 : v;
   }
   bool save()
   {
      FileArea fa;
      if(!fa.read(area)) return false;
      return writeLines(listPath(fa), lines);
   }
   Entry *find(const std::string& name)
   {
      std::string n = name;
      size_t s = n.find_last_of("\\/");
      if(s != std::string::npos) n = n.substr(s + 1);
      for(Entry& e : files) if(!strcasecmp(e.name.c_str(), n.c_str())) return &e;
      return nullptr;
   }
};

static void fbFinalizer(JSRuntime *, JSValue v) { delete (JsFileBase *)JS_GetOpaque(v, g_fbClass); }
static JsFileBase *thisFb(JSContext *ctx, JSValueConst t) { return (JsFileBase *)JS_GetOpaque2(ctx, t, g_fbClass); }

static JSValue fbCtor(JSContext *ctx, JSValueConst newTarget, int argc, JSValueConst *argv)
{
   JSValue proto = JS_GetPropertyStr(ctx, newTarget, "prototype");
   JSValue obj = JS_NewObjectProtoClass(ctx, proto, g_fbClass);
   JS_FreeValue(ctx, proto);
   JsFileBase *fb = new JsFileBase;
   fb->code = argc ? jsStr(ctx, argv[0]) : "";
   JS_SetOpaque(obj, fb);
   return obj;
}

#define FBFN(name) static JSValue name(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
#define FB  JsFileBase *fb = thisFb(ctx, this_val); if(!fb) return JS_EXCEPTION; (void)argc; (void)argv

FBFN(fb_open)
{
   FB;
   fb->area = dirByCode(fb->code);
   if(!fb->area) { fb->error = "no such file area: " + fb->code; return JS_FALSE; }
   fb->load();
   fb->isOpen = true;
   fb->error.clear();
   return JS_TRUE;
}
FBFN(fb_close) { FB; fb->isOpen = false; return JS_TRUE; }
FBFN(fb_true)  { FB; return JS_TRUE; }

static std::string nameArg(JSContext *ctx, JSValueConst v)
{
   if(JS_IsObject(v))
   {
      JSValue n = JS_GetPropertyStr(ctx, v, "name");
      std::string s = jsStr(ctx, n);
      JS_FreeValue(ctx, n);
      return s;
   }
   return jsStr(ctx, v);
}

static JSValue fileObject(JSContext *ctx, JsFileBase *fb, const Entry& e, int detail)
{
   FileArea fa;
   fa.read(fb->area);
   const DirInfo *di = dirInfo(fb->area);
   JSValue o = JS_NewObject(ctx);
   str(ctx, o, "name", e.name);
   str(ctx, o, "vpath", (di ? di->libName + "/" + di->code + "/" : std::string()) + e.name);
   struct stat st;
   bool have = stat((filePath(fa) + e.name).c_str(), &st) == 0;
   num(ctx, o, "time", have ? double(st.st_mtime) : 0);
   if(detail >= 1)
   {
      str(ctx, o, "desc", e.desc);
      str(ctx, o, "from", "");
      str(ctx, o, "author", "");
      str(ctx, o, "tags", "");
      num(ctx, o, "size", have ? double(st.st_size) : -1);
      num(ctx, o, "added", double(fb->added(e.name)));
      num(ctx, o, "cost", 0);
      num(ctx, o, "times_downloaded", e.counter < 0 ? 0 : e.counter);
      num(ctx, o, "last_downloaded", 0);
   }
   if(detail >= 2) str(ctx, o, "extdesc", e.ext);
   if(detail >= 3) str(ctx, o, "metadata", "");
   return o;
}

FBFN(fb_get)
{
   FB;
   if(!fb->isOpen || !argc) return JS_NULL;
   int detail = argc > 1 ? (int)jsInt(ctx, argv[1], 1) : 1;
   Entry *e = fb->find(nameArg(ctx, argv[0]));
   return e ? fileObject(ctx, fb, *e, detail) : JS_NULL;
}

static std::vector<const Entry *> selectFiles(JSContext *ctx, JsFileBase *fb, const std::string& spec, time_t since,
                                              bool sort, int order)
{
   FileArea fa;
   fa.read(fb->area);
   std::vector<const Entry *> v;
   std::map<const Entry *, std::pair<time_t, off_t>> st;
   for(const Entry& e : fb->files)
   {
      if(!spec.empty() && !wildMatch(spec.c_str(), e.name.c_str())) continue;
      struct stat s;
      bool have = stat((filePath(fa) + e.name).c_str(), &s) == 0;
      if(since)                          /* only the day is known: all of that day counts */
      {
         const time_t t = fb->added(e.name);
         if(!have || !t || t + 86400 <= since) continue;
      }
      st[&e] = { have ? s.st_mtime : 0, have ? s.st_size : 0 };
      v.push_back(&e);
   }
   (void)ctx;
   if(sort)
      std::stable_sort(v.begin(), v.end(), [&](const Entry *a, const Entry *b) {
         switch(order)
         {
            case 1: return strcasecmp(a->name.c_str(), b->name.c_str()) > 0;
            case 2: return a->name < b->name;
            case 3: return a->name > b->name;
            case 4: return st[a].first < st[b].first;
            case 5: return st[a].first > st[b].first;
            case 6: return st[a].second < st[b].second;
            case 7: return st[a].second > st[b].second;
            default: return strcasecmp(a->name.c_str(), b->name.c_str()) < 0;
         }
      });
   return v;
}

/* get_list([filespec] [,detail] [,since] [,sort [,order]]) */
FBFN(fb_get_list)
{
   FB;
   if(!fb->isOpen) return JS_NULL;
   int a = 0;
   std::string spec = "*";
   if(a < argc && JS_IsString(argv[a])) spec = jsStr(ctx, argv[a++]);
   int detail = a < argc && JS_IsNumber(argv[a]) ? (int)jsInt(ctx, argv[a++], 1) : 1;
   time_t since = a < argc && JS_IsNumber(argv[a]) ? (time_t)jsInt(ctx, argv[a++], 0) : 0;
   bool sort = a < argc ? jsBool(ctx, argv[a++], true) : true;
   int order = a < argc ? (int)jsInt(ctx, argv[a++], 0) : 0;
   JSValue arr = JS_NewArray(ctx);
   uint32_t k = 0;
   for(const Entry *e : selectFiles(ctx, fb, spec, since, sort, order)) JS_SetPropertyUint32(ctx, arr, k++, fileObject(ctx, fb, *e, detail));
   return arr;
}

/* get_names([filespec] [,since] [,sort [,order]]) */
FBFN(fb_get_names)
{
   FB;
   if(!fb->isOpen) return JS_NULL;
   int a = 0;
   std::string spec = "*";
   if(a < argc && JS_IsString(argv[a])) spec = jsStr(ctx, argv[a++]);
   time_t since = a < argc && JS_IsNumber(argv[a]) ? (time_t)jsInt(ctx, argv[a++], 0) : 0;
   bool sort = a < argc ? jsBool(ctx, argv[a++], true) : true;
   int order = a < argc ? (int)jsInt(ctx, argv[a++], 0) : 0;
   JSValue arr = JS_NewArray(ctx);
   uint32_t k = 0;
   for(const Entry *e : selectFiles(ctx, fb, spec, since, sort, order)) JS_SetPropertyUint32(ctx, arr, k++, JS_NewString(ctx, e->name.c_str()));
   return arr;
}

FBFN(fb_get_name)
{
   FB;
   std::string p = argc ? jsStr(ctx, argv[0]) : "";
   size_t s = p.find_last_of("\\/:");
   return JS_NewString(ctx, (s == std::string::npos ? p : p.substr(s + 1)).c_str());
}

FBFN(fb_get_path)
{
   FB;
   if(!fb->area || !argc) return JS_NULL;
   FileArea fa;
   fa.read(fb->area);
   return JS_NewString(ctx, (filePath(fa) + nameArg(ctx, argv[0])).c_str());
}

FBFN(fb_get_size)
{
   FB;
   if(!fb->area || !argc) return JS_NewInt32(ctx, -1);
   FileArea fa;
   fa.read(fb->area);
   struct stat st;
   return stat((filePath(fa) + nameArg(ctx, argv[0])).c_str(), &st) == 0 ? JS_NewFloat64(ctx, double(st.st_size)) : JS_NewInt32(ctx, -1);
}

FBFN(fb_get_time)
{
   FB;
   if(!fb->area || !argc) return JS_NewInt32(ctx, -1);
   FileArea fa;
   fa.read(fb->area);
   struct stat st;
   return stat((filePath(fa) + nameArg(ctx, argv[0])).c_str(), &st) == 0 ? JS_NewFloat64(ctx, double(st.st_mtime)) : JS_NewInt32(ctx, -1);
}

static std::string propS(JSContext *ctx, JSValueConst o, const char *n)
{
   JSValue v = JS_GetPropertyStr(ctx, o, n);
   std::string s = (JS_IsUndefined(v) || JS_IsNull(v)) ? "" : jsStr(ctx, v);
   JS_FreeValue(ctx, v);
   return s;
}

static std::vector<std::string> entryLines(const std::string& name, const std::string& desc, const std::string& ext, const std::string& front)
{
   std::vector<std::string> out;
   char b[64];
   bool quote = name.find(' ') != std::string::npos;
   snprintf(b, sizeof b, quote ? "\"%s\" " : "%-12s ", name.c_str());
   std::string first = b;
   first += front;
   if(!front.empty() && front.back() == ']') first += ' ';
   first += desc;
   out.push_back(first);
   std::string e = ext, line;
   for(size_t i = 0; i <= e.size(); i++)
   {
      if(i == e.size() || e[i] == '\n') { while(!line.empty() && line.back() == '\r') line.pop_back(); if(!line.empty()) out.push_back("+" + line); line.clear(); }
      else line += e[i];
   }
   return out;
}

FBFN(fb_add)
{
   FB;
   if(!fb->isOpen || !argc || !JS_IsObject(argv[0])) { fb->error = "no file object"; return JS_FALSE; }
   std::string name = propS(ctx, argv[0], "name");
   if(name.empty()) { fb->error = "no file name"; return JS_FALSE; }
   if(fb->find(name)) { fb->error = "already listed: " + name; return JS_FALSE; }
   std::vector<std::string> add = entryLines(name, propS(ctx, argv[0], "desc"), propS(ctx, argv[0], "extdesc"), "");
   fb->lines.insert(fb->lines.end(), add.begin(), add.end());
   bool ok = fb->save();
   fb->load();
   if(!ok) fb->error = "can't write the file list";
   return JS_NewBool(ctx, ok);
}

FBFN(fb_remove)
{
   FB;
   if(!fb->isOpen || !argc) return JS_FALSE;
   std::string name = nameArg(ctx, argv[0]);
   Entry *e = fb->find(name);
   if(!e) { fb->error = "not listed: " + name; return JS_FALSE; }
   bool del = argc > 1 && jsBool(ctx, argv[1]);
   std::string real = e->name;
   fb->lines.erase(fb->lines.begin() + long(e->first), fb->lines.begin() + long(e->last) + 1);
   bool ok = fb->save();
   fb->load();
   if(ok && del)
   {
      FileArea fa;
      fa.read(fb->area);
      remove((filePath(fa) + real).c_str());
   }
   return JS_NewBool(ctx, ok);
}

FBFN(fb_update)
{
   FB;
   if(!fb->isOpen || argc < 2 || !JS_IsObject(argv[1])) return JS_FALSE;
   std::string name = nameArg(ctx, argv[0]);
   Entry *e = fb->find(name);
   if(!e) { fb->error = "not listed: " + name; return JS_FALSE; }
   std::string nn = propS(ctx, argv[1], "name");
   if(nn.empty()) nn = e->name;
   JSValue dv = JS_GetPropertyStr(ctx, argv[1], "desc");
   std::string desc = JS_IsUndefined(dv) ? e->desc : jsStr(ctx, dv);
   JS_FreeValue(ctx, dv);
   JSValue xv = JS_GetPropertyStr(ctx, argv[1], "extdesc");
   std::string ext = JS_IsUndefined(xv) ? e->ext : jsStr(ctx, xv);
   JS_FreeValue(ctx, xv);
   std::vector<std::string> repl = entryLines(nn, desc, ext, e->front);
   if(strcasecmp(nn.c_str(), e->name.c_str()))
   {
      FileArea fa;
      fa.read(fb->area);
      rename((filePath(fa) + e->name).c_str(), (filePath(fa) + nn).c_str());
   }
   size_t first = e->first, last = e->last;
   fb->lines.erase(fb->lines.begin() + long(first), fb->lines.begin() + long(last) + 1);
   fb->lines.insert(fb->lines.begin() + long(first), repl.begin(), repl.end());
   bool ok = fb->save();
   fb->load();
   return JS_NewBool(ctx, ok);
}

FBFN(fb_renew) { FB; return JS_NewBool(ctx, fb->isOpen && argc && fb->find(nameArg(ctx, argv[0]))); }
FBFN(fb_hash)  { FB; return JS_NULL; }

FBFN(fb_dump)
{
   FB;
   if(!fb->isOpen || !argc) return JS_NULL;
   Entry *e = fb->find(nameArg(ctx, argv[0]));
   if(!e) return JS_NULL;
   JSValue a = JS_NewArray(ctx);
   uint32_t k = 0;
   for(size_t i = e->first; i <= e->last; i++) JS_SetPropertyUint32(ctx, a, k++, JS_NewString(ctx, fb->lines[i].c_str()));
   return a;
}

/* format_name(path [,size=12] [,pad=false]) */
FBFN(fb_format_name)
{
   FB;
   std::string p = argc ? jsStr(ctx, argv[0]) : "";
   size_t s = p.find_last_of("\\/:");
   if(s != std::string::npos) p = p.substr(s + 1);
   int size = argc > 1 ? (int)jsInt(ctx, argv[1], 12) : 12;
   bool pad = argc > 2 && jsBool(ctx, argv[2]);
   if(size < 1) size = 12;
   if((int)p.size() > size)
   {
      size_t dot = p.find_last_of('.');
      std::string ext = dot == std::string::npos ? "" : p.substr(dot);
      if((int)ext.size() >= size) ext.clear();
      p = p.substr(0, size_t(size) - ext.size()) + ext;
   }
   if(pad)
   {
      size_t dot = p.find_last_of('.');
      if(dot != std::string::npos && size == 12 && dot < 8) p = p.substr(0, dot) + std::string(8 - dot, ' ') + p.substr(dot);
      while((int)p.size() < size) p += ' ';
   }
   return JS_NewString(ctx, p.c_str());
}

FBFN(fb_get_error)  { FB; return JS_NewString(ctx, fb->error.c_str()); }
FBFN(fb_get_status) { FB; return JS_NewInt32(ctx, fb->error.empty() ? 0 : -1); }
FBFN(fb_get_isopen) { FB; return JS_NewBool(ctx, fb->isOpen); }
FBFN(fb_get_files)  { FB; return JS_NewInt32(ctx, (int)fb->files.size()); }
FBFN(fb_get_file)   { FB; FileArea fa; return JS_NewString(ctx, fb->area && fa.read(fb->area) ? listPath(fa).c_str() : ""); }
FBFN(fb_get_update) { FB; FileArea fa; struct stat st; return JS_NewFloat64(ctx, fb->area && fa.read(fb->area) && stat(listPath(fa).c_str(), &st) == 0 ? double(st.st_mtime) : 0); }
FBFN(fb_get_maxfiles) { FB; FileArea fa; return JS_NewInt32(ctx, fb->area && fa.read(fb->area) ? fa.maxfiles : 0); }
FBFN(fb_get_dirnum) { FB; const DirInfo *d = fb->area ? dirInfo(fb->area) : nullptr; return JS_NewInt32(ctx, d ? int(d - &g_dirs[0]) : -1); }
FBFN(fb_get_lastfile)
{
   FB;
   FileArea fa;
   time_t newest = 0;
   if(fb->area && fa.read(fb->area))
      for(const Entry& e : fb->files) newest = std::max(newest, fb->added(e.name));
   return JS_NewFloat64(ctx, double(newest));
}
FBFN(fb_get_zero) { FB; return JS_NewInt32(ctx, 0); }

void pbx_js_define_filebase(JSContext *ctx, JSValue g)
{
   JSRuntime *rt = JS_GetRuntime(ctx);
   if(!g_fbClass) JS_NewClassID(rt, &g_fbClass);
   if(!JS_IsRegisteredClass(rt, g_fbClass))
   {
      JSClassDef def = {};
      def.class_name = "FileBase";
      def.finalizer = fbFinalizer;
      JS_NewClass(rt, g_fbClass, &def);
   }
   JSValue proto = JS_NewObject(ctx);
   struct { const char *n; JSCFunction *f; int a; } fns[] = {
      { "open", fb_open, 0 }, { "close", fb_close, 0 }, { "lock", fb_true, 0 }, { "unlock", fb_true, 0 },
      { "get", fb_get, 2 }, { "get_list", fb_get_list, 4 }, { "get_names", fb_get_names, 3 },
      { "get_name", fb_get_name, 1 }, { "get_path", fb_get_path, 1 }, { "get_size", fb_get_size, 1 },
      { "get_time", fb_get_time, 1 }, { "add", fb_add, 2 }, { "remove", fb_remove, 2 }, { "update", fb_update, 2 },
      { "renew", fb_renew, 1 }, { "hash", fb_hash, 1 }, { "dump", fb_dump, 1 }, { "format_name", fb_format_name, 3 },
   };
   for(auto& f : fns) fn(ctx, proto, f.n, f.f, f.a);
   getset(ctx, proto, "error", fb_get_error, nullptr);
   getset(ctx, proto, "last_error", fb_get_error, nullptr);
   getset(ctx, proto, "status", fb_get_status, nullptr);
   getset(ctx, proto, "is_open", fb_get_isopen, nullptr);
   getset(ctx, proto, "files", fb_get_files, nullptr);
   getset(ctx, proto, "file", fb_get_file, nullptr);
   getset(ctx, proto, "update_time", fb_get_update, nullptr);
   getset(ctx, proto, "last_file_time", fb_get_lastfile, nullptr);
   getset(ctx, proto, "max_files", fb_get_maxfiles, nullptr);
   getset(ctx, proto, "dirnum", fb_get_dirnum, nullptr);
   getset(ctx, proto, "first_file", fb_get_zero, nullptr);
   getset(ctx, proto, "last_file", fb_get_files, nullptr);
   getset(ctx, proto, "max_age", fb_get_zero, nullptr);
   getset(ctx, proto, "attributes", fb_get_zero, nullptr);
   getset(ctx, proto, "retry_time", fb_get_zero, nullptr);
   getset(ctx, proto, "retry_delay", fb_get_zero, nullptr);
   getset(ctx, proto, "debug", fb_get_zero, nullptr);
   JS_SetClassProto(ctx, g_fbClass, JS_DupValue(ctx, proto));
   JSValue ctor = JS_NewCFunction2(ctx, fbCtor, "FileBase", 1, JS_CFUNC_constructor, 0);
   JS_SetConstructor(ctx, ctor, proto);
   JS_FreeValue(ctx, proto);
   JSValue det = JS_NewObject(ctx);
   num(ctx, det, "MIN", 0); num(ctx, det, "NORM", 1); num(ctx, det, "EXTENDED", 2); num(ctx, det, "AUX", 3); num(ctx, det, "MAX", 4);
   JS_SetPropertyStr(ctx, ctor, "DETAIL", det);
   JSValue so = JS_NewObject(ctx);
   const char *sn[] = { "NAME_AI", "NAME_DI", "NAME_AS", "NAME_DS", "DATE_A", "DATE_D", "SIZE_A", "SIZE_D" };
   for(int i = 0; i < 8; i++) num(ctx, so, sn[i], i);
   JS_SetPropertyStr(ctx, ctor, "SORT", so);
   JS_SetPropertyStr(ctx, g, "FileBase", ctor);
}

bool pbx_js_can_access_dir(const std::string& code)
{
   int a = dirByCode(code);
   FileArea fa;
   return a && fa.read(a) && fa.allowed();
}

