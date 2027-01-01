#include "pbx_dbglog.hpp"
#include "pbx_settings.hpp"
#include "pbx_platform.h"
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include <strings.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#define getpid _getpid
#define MKD(p) _mkdir(p)
#else
#include <unistd.h>
#define MKD(p) mkdir(p, 0775)
#endif

#ifdef _WIN32
static const char SEP = '\\';
#else
static const char SEP = '/';
#endif
static FILE       *g_old = nullptr;               /* [Debug] Log */
static FILE       *g_file = nullptr;              /* [Logging] */
static std::string g_path, g_program;
static std::string g_name, g_suffix;               /* what pbx_dbg_init was called with */
static int         g_level = PBXL_OFF, g_arg = -1;
static bool        g_json = true, g_ready = false;
static long        g_max = 5120 * 1024L;
static int         g_keep = 5;
/* not handed on to doors and other programs started from here */
#ifdef _WIN32
static const char *LOGMODE = "abN";
#else
static const char *LOGMODE = "abe";
#endif
static std::mutex  g_lock;
static std::vector<std::pair<std::string, std::string>> g_fields;
static const char *names[] = { "off", "error", "warning", "normal", "verbose", "debug" };

int
pbx_log_level(const char *n, int def)
{
   if(!n || !*n || *n == '(') return def;
   if(!strcasecmp(n, "info")) return PBXL_NORMAL;
   for(int i = 0; i <= PBXL_DEBUG; i++) if(!strcasecmp(n, names[i])) return i;
   return def;
}

int
pbx_log_guess(const char *t, int level)
{
   if(level != PBXL_NORMAL) return level;
   if(strstr(t, "ERROR") || !strncasecmp(t, "Fatal", 5) || !strncasecmp(t, "Error", 5)) return PBXL_ERROR;
   if(strstr(t, "WARNING") || !strncasecmp(t, "Warning", 7)) return PBXL_WARNING;
   return level;
}

void
pbx_log_args(int& argc, char **argv)
{
   int o = 1;
   for(int i = 1; i < argc; i++)
   {
      if(!strncasecmp(argv[i], "--log=", 6)) { g_arg = pbx_log_level(argv[i] + 6, g_arg); continue; }
      argv[o++] = argv[i];
   }
   argc = o;
   argv[o] = nullptr;
}

static void
open_log()
{
   g_file = fopen(g_path.c_str(), LOGMODE);
}

static void
roll()                                            /* g_lock held */
{
   if(!g_file || g_max <= 0 || ftell(g_file) < g_max) return;
   fclose(g_file);
   if(g_keep < 1) remove(g_path.c_str());
   else
   {
      remove((g_path + "." + std::to_string(g_keep)).c_str());
      for(int i = g_keep - 1; i >= 1; i--) rename((g_path + "." + std::to_string(i)).c_str(), (g_path + "." + std::to_string(i + 1)).c_str());
      rename(g_path.c_str(), (g_path + ".1").c_str());
   }
   open_log();
}

static void
start(const std::string& folder, const char *program)
{
   g_program = program;
   for(char& c : g_program) c = char(tolower((unsigned char)c));
   MKD(folder.c_str());
   g_path = folder;
   if(!g_path.empty() && g_path.back() != '/' && g_path.back() != '\\') g_path += SEP;
   g_path += program;
   g_path += g_json ? ".json" : ".log";
   open_log();
   if(g_file) { fseek(g_file, 0, SEEK_END); roll(); }
}

/* a log file that is set right in the system folder goes to LOGS there; one that is still there is moved */
std::string
pbx_log_folder(const std::string& base, const std::string& path)
{
   char h[1024];
   pbx_host_path(base.c_str(), h, sizeof h);
   size_t b = path.find_last_of("\\/"), n = strlen(h);
   while(n && (h[n - 1] == '/' || h[n - 1] == '\\')) h[--n] = 0;
   if(!pbx_data_dir() || b == std::string::npos || b != n || strncasecmp(path.c_str(), h, n)) return path;
   std::string to = path.substr(0, b + 1) + "LOGS" + path.substr(b);
   if(FILE *f = fopen(to.c_str(), "rb")) fclose(f); else rename(path.c_str(), to.c_str());
   return to;
}

bool
pbx_log_is_text()
{
   return g_file && !g_json && g_level >= PBXL_NORMAL;
}

void
pbx_dbg_init(const char *sysDir, const char *program, const char *oldSuffix)
{
   if(g_ready) return;
   g_ready = true;
   g_name = program;
   g_suffix = oldSuffix ? oldSuffix : program;
   g_max = 5120 * 1024L;
   g_keep = 5;
   PbxSettings st;
   st.load(sysDir);
   std::string base = sysDir;
   if(!base.empty() && base.back() != '/' && base.back() != '\\') base += '/';
   auto hostOf = [&](const std::string& p) {
      char h[1024];
      pbx_host_path(p.c_str(), h, sizeof h);
      return std::string(h);
   };

   std::string f = st.get("Debug", "Log");
   if(!f.empty())
   {
      f += ".";
      f += oldSuffix ? oldSuffix : program;
      f = pbx_log_folder(base, hostOf(f));
      g_old = fopen(f.c_str(), "a");
      if(!g_old)                                  /* a DOS path this program can't map: the system folder */
      {
         size_t b = f.find_last_of("\\/:");
         g_old = fopen(pbx_log_folder(base, hostOf(base + (b == std::string::npos ? f : f.substr(b + 1)))).c_str(), "a");
      }
   }

   const char *L = "Logging";
   int all = pbx_log_level(st.get(L, "Level").c_str(), PBXL_NORMAL);
   std::string own = program;                     /* PBX1, PBX2 ... = PBX */
   while(!own.empty() && isdigit((unsigned char)own.back())) own.pop_back();
   g_level = g_arg >= 0 ? g_arg : pbx_log_level(st.get(L, own.c_str()).c_str(), all);
   g_json  = strcasecmp(st.get(L, "Format").c_str(), "Text") != 0;
   std::string mx = st.get(L, "MaxSizeKB"), kp = st.get(L, "Keep");
   if(!mx.empty()) g_max = atol(mx.c_str()) * 1024L;
   if(!kp.empty()) g_keep = atoi(kp.c_str());
   if(g_level == PBXL_OFF) return;
   std::string dir = st.get(L, "Folder");
   if(dir.empty()) dir = "LOGS";
   bool full = dir[0] == '/' || dir[0] == '\\' || (dir.size() > 1 && dir[1] == ':');
   start(hostOf(full ? dir : base + dir), program);
}

void
pbx_log_reload(const char *sysDir)
{
   std::lock_guard<std::mutex> l(g_lock);
   if(g_name.empty()) return;
   if(g_old) fclose(g_old);
   if(g_file) fclose(g_file);
   g_old = g_file = nullptr;
   g_ready = false;
   const std::string name = g_name, suffix = g_suffix;
   pbx_dbg_init(sysDir, name.c_str(), suffix.c_str());
}

void
pbx_log_env()
{
   if(!g_file) return;
   size_t b = g_path.find_last_of("/\\");
   std::string v = std::string(names[g_level]) + ";" + (g_json ? "json" : "text") + ";" + (b == std::string::npos ? "." : g_path.substr(0, b));
   static std::string keep;                       /* putenv keeps the pointer */
   keep = "PBX_LOG=" + v;
   putenv((char *)keep.c_str());
}

void
pbx_log_from_env(const char *program)
{
   if(g_ready) return;
   g_ready = true;
   const char *e = getenv("PBX_LOG");
   std::string v = e ? e : "";
   size_t a = v.find(';'), b = a == std::string::npos ? a : v.find(';', a + 1);
   if(b == std::string::npos && g_arg < 0) return;
   g_level = g_arg >= 0 ? g_arg : pbx_log_level(v.substr(0, a).c_str(), PBXL_OFF);
   if(g_level == PBXL_OFF) return;
   if(b != std::string::npos) g_json = v.compare(a + 1, 4, "text") != 0;
   start(b == std::string::npos ? "." : v.substr(b + 1), program);
}

void
pbx_log_field(const char *key, const char *value)
{
   std::lock_guard<std::mutex> g(g_lock);
   for(size_t i = 0; i < g_fields.size(); i++)
      if(g_fields[i].first == key)
      {
         if(value && *value) g_fields[i].second = value; else g_fields.erase(g_fields.begin() + long(i));
         return;
      }
   if(value && *value) g_fields.push_back({ key, value });
}

bool pbx_log_on(int level) { return g_file && level <= g_level; }
bool pbx_dbg_on()          { return g_old || pbx_log_on(PBXL_DEBUG); }

/* never a password: "pass=xxx", "pass:xxx", "password=xxx" -> "pass=***" */
static std::string
clean(const char *line)
{
   std::string tx = line, u = line;
   for(char& c : u) c = char(toupper((unsigned char)c));
   for(size_t p = u.find("PASS"); p != std::string::npos; p = u.find("PASS", p + 4))
   {
      size_t q = p + 4;
      if(u.compare(q, 4, "WORD") == 0) q += 4;
      if(q < u.size() && (u[q] == '=' || u[q] == ':'))
      {
         size_t e = q + 1;
         while(e < tx.size() && tx[e] != ' ' && tx[e] != '"' && tx[e] != '\'') e++;
         tx.replace(q + 1, e - q - 1, "***");
         u.replace(q + 1, e - q - 1, "***");
      }
   }
   return tx;
}

/* CP437 text as a JSON string */
static std::string
js(const std::string& s)
{
   static const unsigned short hi[128] = {
      0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xA2,0xA3,0xA5,0x20A7,0x192,
      0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0x2310,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB,0x2591,0x2592,0x2593,0x2502,0x2524,0x2561,0x2562,0x2556,0x2555,0x2563,0x2551,0x2557,0x255D,0x255C,0x255B,0x2510,
      0x2514,0x2534,0x252C,0x251C,0x2500,0x253C,0x255E,0x255F,0x255A,0x2554,0x2569,0x2566,0x2560,0x2550,0x256C,0x2567,0x2568,0x2564,0x2565,0x2559,0x2558,0x2552,0x2553,0x256B,0x256A,0x2518,0x250C,0x2588,0x2584,0x258C,0x2590,0x2580,
      0x3B1,0xDF,0x393,0x3C0,0x3A3,0x3C3,0xB5,0x3C4,0x3A6,0x398,0x3A9,0x3B4,0x221E,0x3C6,0x3B5,0x2229,0x2261,0xB1,0x2265,0x2264,0x2320,0x2321,0xF7,0x2248,0xB0,0x2219,0xB7,0x221A,0x207F,0xB2,0x25A0,0xA0 };
   std::string r = "\"";
   char b[8];
   for(unsigned char c : s)
   {
      if(c == '"' || c == '\\') { r += '\\'; r += char(c); }
      else if(c < 32 || c == 127) { snprintf(b, sizeof b, "\\u%04x", c); r += b; }
      else if(c > 127) { snprintf(b, sizeof b, "\\u%04x", hi[c - 128]); r += b; }
      else r += char(c);
   }
   return r + "\"";
}

static void
emit(int level, const char *line)
{
   bool toNew = pbx_log_on(level), toOld = g_old != nullptr;
   if(!toNew && !toOld) return;
   std::string tx = clean(line);
   while(!tx.empty() && (tx.back() == '\n' || tx.back() == '\r')) tx.pop_back();
   std::lock_guard<std::mutex> g(g_lock);
   toNew = pbx_log_on(level); toOld = g_old != nullptr;      /* pbx_log_reload may have closed them meanwhile */
   time_t t = time(nullptr);
   struct tm lt = *localtime(&t), gt = *gmtime(&t);
   char ts[40];
   if(toOld)
   {
      strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", &lt);
      fprintf(g_old, "%s %s\n", ts, tx.c_str());
      fflush(g_old);
   }
   if(!toNew) return;
   std::string o;
   if(g_json)
   {
      strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%S", &lt);
      gt.tm_isdst = 0;
      struct tm l2 = lt; l2.tm_isdst = 0;
      long off = long(difftime(mktime(&l2), mktime(&gt)) / 60);
      char z[16];
      snprintf(z, sizeof z, "%c%02ld:%02ld", off < 0 ? '-' : '+', labs(off) / 60, labs(off) % 60);
      o = std::string("{\"time\":\"") + ts + z + "\",\"level\":\"" + names[level] + "\",\"program\":" + js(g_program) + ",\"pid\":" + std::to_string(long(getpid()));
      for(auto& f : g_fields) o += "," + js(f.first) + ":" + js(f.second);
      o += ",\"msg\":" + js(tx) + "}\n";
   }
   else
   {
      strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", &lt);
      char lv[12];
      snprintf(lv, sizeof lv, "%-7s", names[level]);
      o = std::string(ts) + " " + lv + " ";
      for(auto& f : g_fields) o += f.first + "=" + f.second + " ";
      o += tx + "\n";
   }
   fwrite(o.data(), 1, o.size(), g_file);
   fflush(g_file);
   roll();
}

void
pbx_logf(int level, const char *fmt, ...)
{
   if(!g_old && !pbx_log_on(level)) return;
   char line[4096];
   va_list a;
   va_start(a, fmt);
   vsnprintf(line, sizeof line, fmt, a);
   va_end(a);
   emit(level, line);
}

void
pbx_dbg(const char *fmt, ...)
{
   if(!pbx_dbg_on()) return;
   char line[4096];
   va_list a;
   va_start(a, fmt);
   vsnprintf(line, sizeof line, fmt, a);
   va_end(a);
   emit(PBXL_DEBUG, line);
}
