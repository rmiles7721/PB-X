/*
 * tgrelay.cpp - TGRELAY, the PB-X Telegram add-on (ADDONS\TGRELAY.DLL)
 *
 * Does in PB-X what tgrelay.py and bbspost.py do for the Mystic board:
 *
 *   - Relay (in pbxd): long-polls the bot and appends every message from
 *     the group to the chat log, one JSON object per line
 *         {"t": <unix time>, "src": "tg", "name": <sender>, "text": <text>}
 *     the same file and format as tgrelay.py, so the "Chat on Telegram"
 *     door (tgchat.py) works unchanged.  History older than Days (30) is
 *     dropped at start and once a day.  Telegram lets only ONE program
 *     read a bot's messages: don't run this and tgrelay.py at the same
 *     time with the same bot (Telegram answers 409 and both wait).
 *   - Posts (in each node): "X logged on / off" to the group, as
 *     bbspost.py logon/logoff, with bbspost.cfg's settings: post_logon,
 *     post_logoff, logon_text, logoff_text ({user} {bbs} {time}),
 *     skip_users, tags, max_per_day, telegram_enabled.  {user} is the
 *     caller's handle, never the real name: without a handle it is
 *     "A caller".  skip_users may have handles and real names.
 *   - Menu: ProBoard function 60 "TGRELAY TEXT <message>" posts a message
 *     (like "bbspost.py text").  "TGRELAY SAY <message>" is the caller talking:
 *     "[BBS] <handle>: <message>", as the chat door writes it, also into the
 *     chat log; it waits for Telegram's answer and returns 0 = it is there.
 *
 * PBX.INI:
 *   [Addons]
 *   Load = TGRELAY
 *   [Telegram]
 *   Config  = c:\mystic\python\bbspost.cfg   settings file, bbspost.cfg's
 *                                            format (telegram_token,
 *                                            telegram_chat, ...); default
 *                                            TELEGRAM.CFG in the data folder
 *   ChatLog = c:\mystic\data\tgchat\chat.log  default TGCHAT\CHAT.LOG in the
 *                                            data folder
 *   Relay   = Yes        read the group (pbxd); default No
 *   Posts   = Yes        logon/logoff posts; default Yes
 *   Days    = 30         chat history kept
 *   ApiBase = https://api.telegram.org       (for testing)
 *
 * Its own log: TGRELAY.LOG in the data folder.  The token is never logged.
 *
 * Part of PB-X (GPLv3).
 */
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdarg>
#include <functional>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <sys/stat.h>

#include "pbx_addon.h"
#include "http.hpp"
#include "minijson.hpp"

#ifdef _WIN32
#  include <windows.h>
#  include <direct.h>
#  define MKDIR(p) _mkdir(p)
#else
#  include <unistd.h>
#  define MKDIR(p) mkdir(p, 0775)
#endif

static const char *VERSION = "1.2";

static const PbxHost *H = nullptr;
static std::string    g_dataDir, g_cfgPath, g_chatLog, g_apiBase, g_logPath;
static bool           g_relayOn = false, g_postsOn = true;
static int            g_days = 30;

static std::mutex     g_logMx, g_countMx;

/* ------------------------------------------------------------------ */
/* little helpers                                                       */

static std::string
trim(const std::string& s)
{
   size_t a = 0, b = s.size();
   while(a < b && isspace((unsigned char)s[a])) a++;
   while(b > a && isspace((unsigned char)s[b - 1])) b--;
   return s.substr(a, b - a);
}

static std::string
lower(std::string s)
{
   for(char& c : s) c = (char)tolower((unsigned char)c);
   return s;
}

static bool
yes(const std::string& v)
{
   std::string l = lower(trim(v));
   return !l.empty() && (l[0] == 'y' || l[0] == '1' || l[0] == 't' || l.compare(0, 2, "on") == 0);
}

static std::string
setting(const char *key, const char *def)
{
   char buf[1024];
   if(H && H->setting && H->setting("Telegram", key, buf, sizeof buf) >= 0 && buf[0]) return buf;
   return def;
}

static std::string
nowStamp()
{
   char t[32];
   time_t now = time(nullptr);
   strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S ", localtime(&now));
   return t;
}

/* TGRELAY.LOG (and, with host=true, the program's own log too) */
static void
logf(bool host, const char *fmt, ...)
{
   char msg[1024];
   va_list ap;
   va_start(ap, fmt);
   vsnprintf(msg, sizeof msg, fmt, ap);
   va_end(ap);
   {
      std::lock_guard<std::mutex> lk(g_logMx);
      FILE *f = fopen(g_logPath.c_str(), "a");
      if(f)
      {
         if(H && H->node) fprintf(f, "%snode %d: %s\n", nowStamp().c_str(), H->node, msg);
         else fprintf(f, "%s%s\n", nowStamp().c_str(), msg);
         fclose(f);
      }
   }
   if(host && H && H->log)
   {
      std::string s = std::string("Telegram: ") + msg;
      H->log(s.c_str());
   }
}

/* CP437 (ProBoard's names and text) -> UTF-8 (Telegram) */
static std::string
cp437_to_utf8(const std::string& s)
{
   static const unsigned short hi[128] = {
      0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, 0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
      0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, 0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
      0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA, 0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
      0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
      0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
      0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
      0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4, 0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
      0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248, 0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0 };
   std::string o;
   for(unsigned char c : s)
   {
      unsigned u = c < 0x80 ? c : hi[c - 0x80];
      if(u < 0x80) o += char(u);
      else if(u < 0x800) { o += char(0xC0 | (u >> 6)); o += char(0x80 | (u & 0x3F)); }
      else { o += char(0xE0 | (u >> 12)); o += char(0x80 | ((u >> 6) & 0x3F)); o += char(0x80 | (u & 0x3F)); }
   }
   return o;
}

/* bbspost.cfg format: key = value, # or ; comments; read every time (the
   sysop may change it while the BBS runs, as with bbspost.py) */
static std::map<std::string, std::string>
loadCfg()
{
   std::map<std::string, std::string> cfg;
   std::ifstream f(g_cfgPath, std::ios::binary);
   std::string line;
   bool first = true;
   while(std::getline(f, line))
   {
      if(first && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);   /* UTF-8 BOM */
      first = false;
      line = trim(line);
      if(line.empty() || line[0] == '#' || line[0] == ';') continue;
      size_t eq = line.find('=');
      if(eq == std::string::npos) continue;
      cfg[lower(trim(line.substr(0, eq)))] = trim(line.substr(eq + 1));
   }
   return cfg;
}

static std::string
get(const std::map<std::string, std::string>& m, const char *k, const char *def = "")
{
   auto it = m.find(k);
   return it == m.end() ? def : it->second;
}

static void
makeDirsFor(const std::string& file)
{
   for(size_t i = 1; i < file.size(); i++)
      if(file[i] == '\\' || file[i] == '/')
      {
         std::string d = file.substr(0, i);
         if(d.size() == 2 && d[1] == ':') continue;
         MKDIR(d.c_str());
      }
}

static bool
replaceFile(const std::string& tmp, const std::string& dst)
{
#ifdef _WIN32
   return MoveFileExA(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
   return rename(tmp.c_str(), dst.c_str()) == 0;
#endif
}

/* ------------------------------------------------------------------ */
/* Telegram calls                                                       */

/* method with form fields; true + the parsed reply when Telegram answered
   200 with "ok": true.  status: the HTTP status (409, ...) */
static bool
api(const std::map<std::string, std::string>& cfg, const char *method,
    const std::vector<std::pair<std::string, std::string>>& fields, int timeoutSec,
    mj::Value& reply, int& status, std::string& err, HttpCancel *cancel = nullptr)
{
   std::string token = get(cfg, "telegram_token");
   if(token.empty()) { err = "no telegram_token in " + g_cfgPath; status = 0; return false; }
   std::string url = g_apiBase + "/bot" + token + "/" + method;
   std::string body;
   for(auto& f : fields)
   {
      if(!body.empty()) body += '&';
      body += url_encode(f.first) + "=" + url_encode(f.second);
   }
   std::string text;
   if(!http_post(url, body, timeoutSec, status, text, err, cancel)) return false;
   if(status != 200) { err = "HTTP " + std::to_string(status); return false; }
   if(!mj::parse(text, reply)) { err = "reply isn't JSON"; return false; }
   if(!reply["ok"].truthy()) { err = "Telegram said: " + reply["description"].str(); return false; }
   return true;
}

/* daily post counter (max_per_day, 0 = no limit), same idea as bbspost.count */
static bool
underLimit(const std::map<std::string, std::string>& cfg)
{
   int limit = atoi(get(cfg, "max_per_day", "0").c_str());
   char today[16];
   time_t now = time(nullptr);
   strftime(today, sizeof today, "%Y-%m-%d", localtime(&now));
   std::lock_guard<std::mutex> lk(g_countMx);
   std::string path = g_dataDir + "TGPOST.CNT";
   int n = 0;
   {
      std::ifstream f(path);
      std::string day; int cnt = 0;
      if(f >> day >> cnt && day == today) n = cnt;
   }
   if(limit > 0 && n >= limit) return false;
   FILE *f = fopen(path.c_str(), "w");
   if(f) { fprintf(f, "%s %d\n", today, n + 1); fclose(f); }
   return true;
}

static void
postText(const std::string& textUtf8)
{
   auto cfg = loadCfg();
   if(!yes(get(cfg, "telegram_enabled", "no"))) { logf(false, "telegram_enabled is off, not posted: %s", textUtf8.c_str()); return; }
   std::string text = textUtf8;
   std::string tags = trim(get(cfg, "tags"));
   if(!tags.empty()) text += " " + tags;
   if(!underLimit(cfg)) { logf(false, "daily limit reached, not posted: %s", text.c_str()); return; }
   mj::Value r; int status = 0; std::string err;
   if(api(cfg, "sendMessage", { { "chat_id", get(cfg, "telegram_chat") }, { "text", text } }, 15, r, status, err))
      logf(false, "posted: %s", text.c_str());
   else
      logf(true, "post FAILED (%s): %s", err.c_str(), text.c_str());
}

/* logon / logoff post, as bbspost.py.  The real name is only for skip_users:
   it must not get into a post or the log */
static void
postEvent(const std::string& kind, const std::string& handleCp437, const std::string& nameCp437)
{
   auto cfg = loadCfg();
   if(!yes(get(cfg, ("post_" + kind).c_str(), "yes"))) return;
   std::string user = trim(cp437_to_utf8(handleCp437));
   std::string lu = lower(user), ln = lower(trim(cp437_to_utf8(nameCp437)));
   if(user.empty()) user = "A caller";
   std::string skip = get(cfg, "skip_users");
   std::stringstream ss(skip);
   std::string one;
   while(std::getline(ss, one, ','))
   {
      one = lower(trim(one));
      if(!one.empty() && (one == lu || one == ln)) return;
   }
   std::string tpl = get(cfg, (kind + "_text").c_str(), "{user}");
   char hm[8];
   time_t now = time(nullptr);
   strftime(hm, sizeof hm, "%H:%M", localtime(&now));
   std::string text;
   for(size_t i = 0; i < tpl.size(); i++)
   {
      if(tpl[i] == '{' && i + 1 < tpl.size() && tpl[i + 1] == '{') { text += '{'; i++; continue; }
      if(tpl[i] == '}' && i + 1 < tpl.size() && tpl[i + 1] == '}') { text += '}'; i++; continue; }
      if(tpl.compare(i, 6, "{user}") == 0) { text += user; i += 5; continue; }
      if(tpl.compare(i, 5, "{bbs}") == 0)  { text += get(cfg, "bbs_name"); i += 4; continue; }
      if(tpl.compare(i, 6, "{time}") == 0) { text += hm; i += 5; continue; }
      text += tpl[i];
   }
   postText(text);
}

/* posts run on their own threads so a slow network never holds up the
   node; unload() waits for them (each gives up after 15 seconds) */
static std::mutex               g_postMx;
static std::vector<std::thread> g_posts;

static void
postLater(std::function<void()> fn)
{
   std::lock_guard<std::mutex> lk(g_postMx);
   g_posts.emplace_back([fn]() { try { fn(); } catch(...) {} });
}

/* ------------------------------------------------------------------ */
/* the relay (pbxd)                                                     */

static std::thread             g_relay;
static std::atomic<bool>       g_stop { false };
static HttpCancel             *g_cancel = nullptr;
static std::mutex              g_waitMx;
static std::condition_variable g_waitCv;

static void
sleepUnlessStopped(int seconds)
{
   std::unique_lock<std::mutex> lk(g_waitMx);
   g_waitCv.wait_for(lk, std::chrono::seconds(seconds), [] { return g_stop.load(); });
}

/* drop chat log lines older than g_days (the history only lives there) */
static void
tidy()
{
   makeDirsFor(g_chatLog);
   std::ifstream in(g_chatLog, std::ios::binary);
   if(!in) return;
   double cutoff = (double)time(nullptr) - g_days * 86400.0;
   std::vector<std::string> keep;
   std::string line;
   size_t total = 0;
   while(std::getline(in, line))
   {
      total++;
      std::string l = line;
      if(!l.empty() && l.back() == '\r') l.pop_back();
      mj::Value v;
      if(mj::parse(l, v) && v["t"].type == mj::Value::Number && v["t"].n >= cutoff) keep.push_back(line);
   }
   in.close();
   if(keep.size() == total) return;
   std::string tmp = g_chatLog + ".tmp";
   {
      std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
      for(auto& k : keep) out << k << "\n";
   }
   if(!replaceFile(tmp, g_chatLog)) logf(true, "tidy: can't replace %s", g_chatLog.c_str());
}

static std::string
senderOf(const mj::Value& msg)
{
   if(msg.has("sender_chat"))
   {
      std::string t = msg["sender_chat"]["title"].str();
      return t.empty() ? "Telegram" : t;
   }
   const mj::Value& u = msg["from"];
   std::string name = trim(u["first_name"].str() + " " + u["last_name"].str());
   if(!name.empty()) return name;
   if(!u["username"].str().empty()) return u["username"].str();
   return "Telegram";
}

static std::string
textOf(const mj::Value& msg)
{
   std::string t = msg["text"].str();
   if(t.empty()) t = msg["caption"].str();
   static const char *kinds[][2] = { { "photo", "photo" }, { "video", "video" }, { "animation", "GIF" },
                                     { "sticker", "sticker" }, { "voice", "voice message" }, { "audio", "audio" },
                                     { "document", "file" }, { "poll", "poll" }, { "location", "location" } };
   for(auto& k : kinds)
      if(msg.has(k[0]))
      {
         std::string extra = std::string(k[0]) == "sticker" ? msg["sticker"]["emoji"].str() : "";
         t = trim("[" + std::string(k[1]) + (extra.empty() ? "" : " " + extra) + "] " + t);
         break;
      }
   return t;
}

static void
appendRecord(const char *src, const std::string& name, const std::string& text)
{
   char t[32];
   auto now = std::chrono::system_clock::now();
   double secs = std::chrono::duration<double>(now.time_since_epoch()).count();
   snprintf(t, sizeof t, "%.6f", secs);
   std::string rec = std::string("{\"t\": ") + t + ", \"src\": \"" + src + "\", \"name\": " + mj::quote(name) +
                     ", \"text\": " + mj::quote(text) + "}\n";
   FILE *f = fopen(g_chatLog.c_str(), "ab");
   if(!f) { makeDirsFor(g_chatLog); f = fopen(g_chatLog.c_str(), "ab"); }
   if(f) { fwrite(rec.data(), 1, rec.size(), f); fclose(f); }
   else logf(true, "can't write %s", g_chatLog.c_str());
}

static void
relayLoop()
{
   try { tidy(); } catch(...) {}
   std::string offPath = g_dataDir + "TGRELAY.OFF";
   long long offset = 0;
   { std::ifstream f(offPath); f >> offset; }
   logf(true, "relay started (chat log %s)", g_chatLog.c_str());
   char tidied[16] = "";
   { time_t n = time(nullptr); strftime(tidied, sizeof tidied, "%Y-%m-%d", localtime(&n)); }

   while(!g_stop)
   {
      char today[16];
      time_t n = time(nullptr);
      strftime(today, sizeof today, "%Y-%m-%d", localtime(&n));
      if(strcmp(today, tidied)) { strcpy(tidied, today); try { tidy(); } catch(...) {} }

      auto cfg = loadCfg();
      std::string chat = trim(get(cfg, "telegram_chat"));
      mj::Value r; int status = 0; std::string err;
      bool ok = api(cfg, "getUpdates", { { "offset", std::to_string(offset) }, { "timeout", "50" },
                                         { "allowed_updates", "[\"message\"]" } }, 70, r, status, err, g_cancel);
      if(g_stop) break;
      if(!ok)
      {
         if(status == 409) { logf(true, "409: another program is reading this bot (or a webhook is set) - waiting"); sleepUnlessStopped(60); }
         else { logf(status ? true : false, "%s - retrying in 15s", err.c_str()); sleepUnlessStopped(15); }
         continue;
      }
      for(const mj::Value& up : r["result"].a)
      {
         offset = std::max(offset, up["update_id"].num() + 1);
         const mj::Value& msg = up["message"];
         if(msg.type != mj::Value::Object) continue;
         if(msg["chat"]["id"].str() != chat) continue;
         if(msg["from"]["is_bot"].truthy()) continue;
         std::string text = textOf(msg);
         if(text.empty()) continue;
         appendRecord("tg", senderOf(msg), text);
      }
      FILE *f = fopen(offPath.c_str(), "w");
      if(f) { fprintf(f, "%lld", offset); fclose(f); }
   }
   logf(true, "relay stopped");
}

/* ------------------------------------------------------------------ */
/* the add-on                                                           */

static int PBX_ADDON_CALL
a_load(const PbxHost *host)
{
   if(!host || host->api < 1) return 1;
   H = host;
   g_dataDir = host->data_dir ? host->data_dir : "";
#ifdef _WIN32
   const char *sep = "\\";
#else
   const char *sep = "/";
#endif
   g_logPath = g_dataDir + "TGRELAY.LOG";
   g_cfgPath = setting("Config", (g_dataDir + "TELEGRAM.CFG").c_str());
   g_chatLog = setting("ChatLog", (g_dataDir + "TGCHAT" + sep + "CHAT.LOG").c_str());
   g_apiBase = setting("ApiBase", "https://api.telegram.org");
   while(!g_apiBase.empty() && g_apiBase.back() == '/') g_apiBase.pop_back();
   g_relayOn = yes(setting("Relay", "No"));
   g_postsOn = yes(setting("Posts", "Yes"));
   g_days    = atoi(setting("Days", "30").c_str());
   if(g_days < 1) g_days = 30;
   return 0;
}

static int PBX_ADDON_CALL
a_start(void)
{
   if(!g_relayOn) { logf(false, "relay off (PBX.INI [Telegram] Relay = No)"); return 0; }
   g_stop = false;
   g_cancel = http_cancel_new();
   g_relay = std::thread([] { try { relayLoop(); } catch(...) { logf(true, "relay ended by an error"); } });
   return 0;
}

static void PBX_ADDON_CALL
a_stop(void)
{
   if(!g_relay.joinable()) return;
   g_stop = true;
   g_waitCv.notify_all();
   http_cancel(g_cancel);
   g_relay.join();
   http_cancel_free(g_cancel);
   g_cancel = nullptr;
}

static void PBX_ADDON_CALL
a_event(const char *name, const char *arg)
{
   if(!g_postsOn || !name) return;
   std::string kind = name;
   if(kind != "logon" && kind != "logoff") return;
   std::string real = arg ? arg : "";
   char handle[128] = "";
   if(H && PBX_HOST_HAS(H, user_text) && H->user_text("alias", handle, sizeof handle) < 0) handle[0] = 0;
   std::string user = handle;
   postLater([kind, user, real] { postEvent(kind, user, real); });
}

/* the caller talks in the group.  Not counted in max_per_day and without the
   tags: those are for the board's own posts */
static int
say(const std::string& text)
{
   auto cfg = loadCfg();
   if(!yes(get(cfg, "telegram_enabled", "no"))) { logf(false, "telegram_enabled is off, a caller's message not sent"); return 2; }
   char handle[128] = "";
   if(PBX_HOST_HAS(H, user_text) && H->user_text("alias", handle, sizeof handle) < 0) handle[0] = 0;
   std::string user = trim(cp437_to_utf8(handle));
   if(user.empty()) user = "A caller";                 /* never the real name */
   mj::Value r; int status = 0; std::string err;
   if(!api(cfg, "sendMessage", { { "chat_id", get(cfg, "telegram_chat") }, { "text", "[BBS] " + user + ": " + text } }, 15, r, status, err))
   {
      logf(true, "a caller's message FAILED (%s)", err.c_str());
      return 2;
   }
   appendRecord("bbs", user, text);
   return 0;
}

static int PBX_ADDON_CALL
a_run(const char *args)
{
   std::string a = trim(args ? args : "");
   std::string first = lower(a.substr(0, a.find(' ')));
   if(first == "text" && a.size() > 5)
   {
      std::string text = cp437_to_utf8(trim(a.substr(5)));
      postLater([text] { postText(text); });
      return 0;
   }
   if(first == "say" && a.size() > 4)
      try { return say(cp437_to_utf8(trim(a.substr(4)))); } catch(...) { return 2; }
   if(H && H->write) H->write("\nTGRELAY: menu data is TGRELAY TEXT <message> or TGRELAY SAY <message>\n");
   return 1;
}

static void PBX_ADDON_CALL
a_unload(void)
{
   a_stop();
   std::vector<std::thread> posts;
   {
      std::lock_guard<std::mutex> lk(g_postMx);
      posts.swap(g_posts);
   }
   for(auto& t : posts) if(t.joinable()) t.join();
}

static const PbxAddon g_addon = {
   PBX_ADDON_API, sizeof(PbxAddon), "TGRELAY", VERSION,
   "Telegram group relay and logon/logoff posts",
   a_load, a_unload, a_start, a_stop, a_event, a_run
};

extern "C" PBX_ADDON_EXPORT const PbxAddon * PBX_ADDON_CALL
pbx_addon_entry(void)
{
   return &g_addon;
}
