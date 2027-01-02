/*
 * pbxmqtt.cpp - PB-X: MQTT client in pbxd (task 19)
 *
 * MQTT 3.1.1 through MQTT-C (src/ext/mqttc, MIT), plain or TLS (Mbed TLS).
 *
 * Publishes (retained), under [MQTT] BaseTopic:
 *   server                 Online / Offline (Offline is the will)
 *   node/<n>               {"node","user","active","action","location","since","service"}
 *   online                 {"count","callers":[..]}
 *   last_caller, last_logoff  {"user","time","node"}
 *   stats/<key>            total_calls calls_today downloads_today total_downloads
 *                          file_areas total_files message_bases total_messages
 *                          messages_today banned_ips downloaded_mb uploads_today
 *                          emails_today updated
 *   sysop_page             {"state":"ON","reason","node","time"} (HA turns it off after 5 min)
 *   web/status, web/callers, web/cert_days   (WebSocket terminal, its callers, certificate)
 * and Home Assistant discovery for all of them under [MQTT] Discovery,
 * again when Home Assistant says <Discovery>/status = online (once a minute
 * at most; the copy the broker kept from before is not a restart).
 *
 * Subscribes to [MQTT Sub 1..8] Topic and does Action:
 *   flag  File created when the value is in On (comma list), deleted otherwise
 *   file  Template (with {value}) written to File; {topic} in File = the last
 *         part of the topic, so that one subscription can keep many files
 *   run   Command (with {value}) run
 * Json = take that field (dots for nested fields) from a JSON payload,
 * Default = the value when the payload is empty.  {value} in a command is
 * cut to letters, digits and . _ - @ : / and spaces.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <ctime>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <cstdarg>
#include <sys/stat.h>
#include <thread>
#include <chrono>
#include <mutex>
#include <atomic>

#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#else
#  include <unistd.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <errno.h>
#  include <sys/socket.h>
#  include <sys/select.h>
#  include <netinet/in.h>
#  include <sys/wait.h>
#endif

#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/net_sockets.h"

extern "C" {
#include "mqtt.h"
}

#include "pbx_settings.hpp"
#include "pbx_platform.h"
#include "pbx_version.h"
#include "pbxmqtt.hpp"
#include "../compat/pbx_dial.hpp"

/* ------------------------------------------------------------------ */
/* the socket MQTT-C writes to: plain or TLS                           */
/* ------------------------------------------------------------------ */

struct pbx_mqtt_sock
{
   intptr_t s = -1;
   bool tls = false;
   mbedtls_ssl_context ssl;
   mbedtls_ssl_config conf;
   mbedtls_entropy_context ent;
   mbedtls_ctr_drbg_context drbg;
   mbedtls_x509_crt ca;
};

#ifdef _WIN32
#  define SK(x) ((SOCKET)(x))
static void closeS(intptr_t s) { closesocket((SOCKET)s); }
static bool wouldBlock() { return WSAGetLastError() == WSAEWOULDBLOCK; }
#else
#  define SK(x) ((int)(x))
static void closeS(intptr_t s) { ::close((int)s); }
static bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK; }
#endif

static int bioSend(void *ctx, const unsigned char *b, size_t n)
{
   pbx_mqtt_sock *m = (pbx_mqtt_sock *)ctx;
   int k = (int)send(SK(m->s), (const char *)b, int(n), 0);
   if(k < 0) return wouldBlock() ? MBEDTLS_ERR_SSL_WANT_WRITE : -1;
   return k;
}

static int bioRecv(void *ctx, unsigned char *b, size_t n)
{
   pbx_mqtt_sock *m = (pbx_mqtt_sock *)ctx;
   int k = (int)recv(SK(m->s), (char *)b, int(n), 0);
   if(k < 0) return wouldBlock() ? MBEDTLS_ERR_SSL_WANT_READ : -1;
   if(k == 0) return -1;
   return k;
}

extern "C" ssize_t mqtt_pal_sendall(mqtt_pal_socket_handle fd, const void *buf, size_t len, int)
{
   size_t sent = 0;
   while(sent < len)
   {
      int k;
      if(fd->tls)
      {
         k = mbedtls_ssl_write(&fd->ssl, (const unsigned char *)buf + sent, len - sent);
         if(k == MBEDTLS_ERR_SSL_WANT_READ || k == MBEDTLS_ERR_SSL_WANT_WRITE) break;
      }
      else
      {
         k = (int)send(SK(fd->s), (const char *)buf + sent, int(len - sent), 0);
         if(k < 0 && wouldBlock()) break;
      }
      if(k <= 0) return MQTT_ERROR_SOCKET_ERROR;
      sent += size_t(k);
   }
   return (ssize_t)sent;
}

extern "C" ssize_t mqtt_pal_recvall(mqtt_pal_socket_handle fd, void *buf, size_t bufsz, int)
{
   size_t got = 0;
   while(got < bufsz)
   {
      int k;
      if(fd->tls)
      {
         k = mbedtls_ssl_read(&fd->ssl, (unsigned char *)buf + got, bufsz - got);
         if(k == MBEDTLS_ERR_SSL_WANT_READ || k == MBEDTLS_ERR_SSL_WANT_WRITE) break;
         if(k == 0) return MQTT_ERROR_SOCKET_ERROR;
      }
      else
      {
         k = (int)recv(SK(fd->s), (char *)buf + got, int(bufsz - got), 0);
         if(k < 0 && wouldBlock()) break;
         if(k == 0) return MQTT_ERROR_SOCKET_ERROR;
      }
      if(k < 0) return MQTT_ERROR_SOCKET_ERROR;
      got += size_t(k);
   }
   return (ssize_t)got;
}

/* ------------------------------------------------------------------ */
/* settings and state                                                  */
/* ------------------------------------------------------------------ */

struct Sub { std::string name, topic, action, json, def, on, command, tmpl; std::vector<std::string> files; };

static struct Cfg
{
   bool enabled = false;
   std::string broker = "127.0.0.1", user, pass, clientId, base = "pbx/bbs", disc = "homeassistant";
   std::string devId = "pbx-bbs", devName = "PB-X BBS";
   int port = 1883, keepAlive = 60, pubQos = 0, subQos = 1, statsSecs = 60;
   bool tls = false, verbose = true;
   std::vector<Sub> subs;
} C;

static std::string g_sys, g_data;
static std::vector<std::string> g_log;
static pbx_mqtt_sock g_sock;
static struct mqtt_client g_cli;
static uint8_t g_sendbuf[65536], g_recvbuf[65536];
static bool    g_connected = false;
static time_t  g_nextTry = 0, g_lastStats = 0, g_connectedAt = 0;
static bool    g_republish = false;
static time_t  g_lastRepublish = 0;
static std::map<int, std::string> g_nodeSent;           /* node -> last JSON */
static std::string g_onlineSent, g_webSent;
static std::map<int, std::string> g_nodeUser;           /* node -> real user seen */
static std::string g_lastCaller, g_lastLogoff;
struct InMsg { std::string topic, payload; bool kept; };   /* kept = the broker's retained copy, sent after a subscribe */
static std::vector<InMsg> g_inbox;
static int     g_maxNodeAnnounced = 0;

static std::mutex g_logLock;
static void mlog(const char *fmt, ...)
{
   std::lock_guard<std::mutex> lk(g_logLock);
   char b[600];
   va_list va;
   va_start(va, fmt);
   vsnprintf(b, sizeof b, fmt, va);
   va_end(va);
   g_log.push_back(std::string("MQTT: ") + b);
}

/* a connection problem: logged once, not every 30 s */
static std::string g_lastFail;
static void failLog(const std::string& m)
{
   if(m == g_lastFail) return;
   g_lastFail = m;
   std::lock_guard<std::mutex> lk(g_logLock);
   g_log.push_back("MQTT: " + m + " - trying again every 30 s");
}

std::vector<std::string> mqtt_take_log() { std::lock_guard<std::mutex> lk(g_logLock); std::vector<std::string> v; v.swap(g_log); return v; }

static bool yesv(const std::string& v, bool def)
{
   if(v.empty()) return def;
   return strchr("YyTt1", v[0]) != NULL;
}

void mqtt_configure(const std::string& sysDir, const std::string& dataDir)
{
   g_sys = sysDir; g_data = dataDir;
   PbxSettings st;
   st.load(sysDir.c_str());
   const char *M = "MQTT";
   C = Cfg();
   C.enabled   = yesv(st.get(M, "Enabled"), false);
   C.broker    = st.get(M, "Broker", "127.0.0.1");
   C.port      = atoi(st.get(M, "Port", "1883").c_str());
   C.tls       = yesv(st.get(M, "TLS"), false);
   C.keepAlive = atoi(st.get(M, "KeepAlive", "60").c_str());
   C.user      = st.get(M, "Username");
   C.pass      = st.get(M, "Password");
   C.clientId  = st.get(M, "ClientId", "pbx-bbs");
   C.pubQos    = atoi(st.get(M, "PublishQoS", "0").c_str());
   C.subQos    = atoi(st.get(M, "SubscribeQoS", "1").c_str());
   C.base      = st.get(M, "BaseTopic", "pbx/bbs");
   C.disc      = st.get(M, "Discovery", "homeassistant");
   C.devId     = st.get(M, "DeviceId", "pbx-bbs");
   C.devName   = st.get(M, "DeviceName", "PB-X BBS");
   C.statsSecs = atoi(st.get(M, "StatsSeconds", "60").c_str());
   C.verbose   = st.get(M, "Verbosity", "High") != "Low";
   while(!C.base.empty() && C.base.back() == '/') C.base.pop_back();
   if(C.pubQos < 0 || C.pubQos > 2) C.pubQos = 0;
   if(C.subQos < 0 || C.subQos > 2) C.subQos = 1;
   if(C.statsSecs < 10) C.statsSecs = 10;
   for(int i = 1; i <= 8; i++)
   {
      std::string sec = "MQTT Sub " + std::to_string(i);
      Sub s;
      s.topic = st.get(sec.c_str(), "Topic");
      if(s.topic.empty()) continue;
      s.name    = st.get(sec.c_str(), "Name", sec.c_str());
      s.action  = st.get(sec.c_str(), "Action", "flag");
      s.json    = st.get(sec.c_str(), "Json");
      s.def     = st.get(sec.c_str(), "Default");
      s.on      = st.get(sec.c_str(), "On", "on,yes,true,1,away,not_home");
      s.command = st.get(sec.c_str(), "Command");
      s.tmpl    = st.get(sec.c_str(), "Template", "{value}");
      for(const std::string& f : st.getAll(sec.c_str(), "File")) if(!f.empty()) s.files.push_back(f);
      C.subs.push_back(s);
   }
}

/* ------------------------------------------------------------------ */
/* JSON                                                                */
/* ------------------------------------------------------------------ */

static std::string jstr(const std::string& s)
{
   std::string o = "\"";
   for(unsigned char c : s)
   {
      if(c == '"' || c == '\\') { o += '\\'; o += char(c); }
      else if(c < 32) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
      else if(c < 128) o += char(c);
      else
      {
         /* CP437 names -> UTF-8 (Latin-1 letters only; others '?') */
         static const unsigned short hi[128] = {
            0xC7,0xFC,0xE9,0xE2,0xE4,0xE0,0xE5,0xE7,0xEA,0xEB,0xE8,0xEF,0xEE,0xEC,0xC4,0xC5,
            0xC9,0xE6,0xC6,0xF4,0xF6,0xF2,0xFB,0xF9,0xFF,0xD6,0xDC,0xA2,0xA3,0xA5,0x3F,0x3F,
            0xE1,0xED,0xF3,0xFA,0xF1,0xD1,0xAA,0xBA,0xBF,0x3F,0xAC,0xBD,0xBC,0xA1,0xAB,0xBB };
         unsigned u = c - 128 < 48 ? hi[c - 128] : '?';
         if(u < 0x80) o += char(u);
         else { o += char(0xC0 | (u >> 6)); o += char(0x80 | (u & 0x3F)); }
      }
   }
   return o + "\"";
}

/* a field (dots = nested) from a JSON object; "" if missing */
static std::string jsonField(const std::string& js, const std::string& path)
{
   size_t pos = 0;
   std::string rest = path, cur;
   std::string obj = js;
   while(!rest.empty())
   {
      size_t d = rest.find('.');
      std::string key = rest.substr(0, d);
      rest = d == std::string::npos ? "" : rest.substr(d + 1);
      std::string pat = "\"" + key + "\"";
      pos = obj.find(pat);
      if(pos == std::string::npos) return "";
      pos = obj.find(':', pos + pat.size());
      if(pos == std::string::npos) return "";
      pos++;
      while(pos < obj.size() && isspace((unsigned char)obj[pos])) pos++;
      if(pos >= obj.size()) return "";
      if(obj[pos] == '"')
      {
         std::string v;
         for(size_t i = pos + 1; i < obj.size() && obj[i] != '"'; i++)
         {
            if(obj[i] == '\\' && i + 1 < obj.size()) { i++; }
            v += obj[i];
         }
         cur = v;
      }
      else if(obj[pos] == '{')
      {
         int depth = 0; size_t e = pos;
         for(; e < obj.size(); e++) { if(obj[e] == '{') depth++; else if(obj[e] == '}' && --depth == 0) break; }
         cur = obj.substr(pos, e - pos + 1);
      }
      else
      {
         size_t e = obj.find_first_of(",}]", pos);
         cur = obj.substr(pos, (e == std::string::npos ? obj.size() : e) - pos);
         while(!cur.empty() && isspace((unsigned char)cur.back())) cur.pop_back();
      }
      obj = cur;
   }
   return cur;
}

/* ------------------------------------------------------------------ */
/* publishing                                                          */
/* ------------------------------------------------------------------ */

static void pub(const std::string& topic, const std::string& payload, bool retain = true)
{
   if(!g_connected) return;
   uint8_t flags = (C.pubQos == 2 ? MQTT_PUBLISH_QOS_2 : C.pubQos == 1 ? MQTT_PUBLISH_QOS_1 : MQTT_PUBLISH_QOS_0);
   if(retain) flags |= MQTT_PUBLISH_RETAIN;
   mqtt_publish(&g_cli, topic.c_str(), payload.data(), payload.size(), flags);
   mqtt_sync(&g_cli);
}

static std::string device()
{
   return "{\"identifiers\":[" + jstr(C.devId) + "],\"name\":" + jstr(C.devName) +
          ",\"manufacturer\":\"PB-X\",\"model\":\"PB-X " PBX_VERSION " (ProBoard 2.22)\"}";
}

static void disc(const char *kind, const std::string& oid, const std::string& body)
{
   if(C.disc.empty()) return;
   pub(C.disc + "/" + kind + "/" + C.devId + "/" + oid + "/config",
       "{" + body + ",\"device\":" + device() + "}");
}

static std::string uid(const std::string& s) { return jstr(C.devId + "-" + s); }

struct StatDef { const char *key, *name, *icon, *sclass, *unit; };
static const StatDef STATS[] = {
   { "total_calls",     "Total Calls",            "mdi:phone-classic",     "total_increasing", "calls" },
   { "calls_today",     "Today's Calls",          "mdi:phone-incoming",    "measurement",      "calls" },
   { "downloads_today", "Downloads Today",        "mdi:download",          "measurement",      "files" },
   { "total_downloads", "Total Downloads",        "mdi:download-multiple", "total_increasing", "files" },
   { "file_areas",      "File Areas",             "mdi:folder-multiple",   "measurement",      "areas" },
   { "total_files",     "Total Files",            "mdi:file-multiple",     "measurement",      "files" },
   { "message_bases",   "Message Bases",          "mdi:forum",             "measurement",      "bases" },
   { "total_messages",  "Total Messages",         "mdi:email-multiple",    "measurement",      "messages" },
   { "messages_today",  "Messages Written Today", "mdi:pencil",            "measurement",      "messages" },
   { "banned_ips",      "Banned IP Addresses",    "mdi:shield-lock",       "measurement",      "IPs" },
   { "downloaded_mb",   "Total Downloaded",       "mdi:harddisk",          "total_increasing", "MB" },
   { "uploads_today",   "Uploads Today",          "mdi:upload",            "measurement",      "files" },
   { "emails_today",    "Emails Today",           "mdi:email-edit",        "measurement",      "emails" },
   { "updated",         "Stats Updated",          "mdi:clock-outline",     NULL,               NULL },
};

static void nodeDiscovery(int n)
{
   std::string t = C.base + "/node/" + std::to_string(n);
   disc("sensor", "node" + std::to_string(n),
        "\"name\":" + jstr("Node " + std::to_string(n)) + ",\"unique_id\":" + uid("node" + std::to_string(n)) +
        ",\"state_topic\":" + jstr(t) + ",\"value_template\":\"{{ value_json.user }}\",\"json_attributes_topic\":" + jstr(t) +
        ",\"icon\":\"mdi:console-network\"");
}

static void allDiscovery(int nodes)
{
   const std::string& b = C.base;
   disc("sensor", "server", "\"name\":\"Server\",\"unique_id\":" + uid("server") + ",\"state_topic\":" + jstr(b + "/server") + ",\"icon\":\"mdi:server\"");
   disc("sensor", "last_caller", "\"name\":\"Last Caller\",\"unique_id\":" + uid("last-caller") + ",\"state_topic\":" + jstr(b + "/last_caller") +
        ",\"value_template\":\"{{ value_json.user }}\",\"json_attributes_topic\":" + jstr(b + "/last_caller") + ",\"icon\":\"mdi:account-arrow-right\"");
   disc("sensor", "last_logoff", "\"name\":\"Last Logoff\",\"unique_id\":" + uid("last-logoff") + ",\"state_topic\":" + jstr(b + "/last_logoff") +
        ",\"value_template\":\"{{ value_json.user }}\",\"json_attributes_topic\":" + jstr(b + "/last_logoff") + ",\"icon\":\"mdi:account-arrow-left\"");
   disc("sensor", "callers_online", "\"name\":\"Callers Online\",\"unique_id\":" + uid("callers-online") + ",\"state_topic\":" + jstr(b + "/online") +
        ",\"value_template\":\"{{ value_json.count }}\",\"json_attributes_topic\":" + jstr(b + "/online") +
        ",\"json_attributes_template\":\"{{ {\\\"callers\\\": value_json.callers} | tojson }}\",\"state_class\":\"measurement\",\"unit_of_measurement\":\"callers\",\"icon\":\"mdi:account-group\"");
   for(const StatDef& s : STATS)
   {
      std::string key = s.key, u = key;
      for(char& ch : u) if(ch == '_') ch = '-';
      std::string body = "\"name\":" + jstr(s.name) + ",\"unique_id\":" + uid(u) + ",\"state_topic\":" + jstr(b + "/stats/" + key) +
                         ",\"icon\":" + jstr(s.icon);
      if(key == "updated") body += ",\"device_class\":\"timestamp\",\"entity_category\":\"diagnostic\"";
      if(s.sclass) body += ",\"state_class\":" + jstr(s.sclass);
      if(s.unit) body += ",\"unit_of_measurement\":" + jstr(s.unit);
      disc("sensor", key, body);
   }
   disc("binary_sensor", "sysop_page", "\"name\":\"Sysop Page\",\"unique_id\":" + uid("sysop-page") + ",\"state_topic\":" + jstr(b + "/sysop_page") +
        ",\"value_template\":\"{{ value_json.state }}\",\"json_attributes_topic\":" + jstr(b + "/sysop_page") +
        ",\"payload_on\":\"ON\",\"payload_off\":\"OFF\",\"off_delay\":300,\"icon\":\"mdi:bell-ring\"");
   disc("binary_sensor", "web_terminal", "\"name\":\"Web Terminal\",\"unique_id\":" + uid("web-terminal") + ",\"state_topic\":" + jstr(b + "/web/status") +
        ",\"payload_on\":\"online\",\"payload_off\":\"offline\",\"device_class\":\"connectivity\",\"icon\":\"mdi:web\"");
   disc("sensor", "web_callers", "\"name\":\"Web Callers\",\"unique_id\":" + uid("web-callers") + ",\"state_topic\":" + jstr(b + "/web/callers") +
        ",\"state_class\":\"measurement\",\"unit_of_measurement\":\"callers\",\"icon\":\"mdi:account-network\"");
   disc("sensor", "web_cert_days", "\"name\":\"Web Certificate Days Left\",\"unique_id\":" + uid("web-cert-days") + ",\"state_topic\":" + jstr(b + "/web/cert_days") +
        ",\"unit_of_measurement\":\"d\",\"entity_category\":\"diagnostic\",\"icon\":\"mdi:certificate\"");
   for(int n = 1; n <= nodes; n++) nodeDiscovery(n);
   g_maxNodeAnnounced = nodes;
}

static std::string nowIso()
{
   char b[40];
   time_t t = time(nullptr);
   strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S", localtime(&t));
   long off = 0;
#ifdef _WIN32
   TIME_ZONE_INFORMATION tz;
   DWORD r = GetTimeZoneInformation(&tz);
   off = -(tz.Bias + (r == TIME_ZONE_ID_DAYLIGHT ? tz.DaylightBias : 0));
#else
   struct tm lt = *localtime(&t);
   off = lt.tm_gmtoff / 60;
#endif
   char z[12];
   snprintf(z, sizeof z, "%c%02ld:%02ld", off < 0 ? '-' : '+', labs(off) / 60, labs(off) % 60);
   return std::string(b) + z;
}

/* ------------------------------------------------------------------ */
/* statistics from ProBoard's files                                    */
/* ------------------------------------------------------------------ */

static std::string hostPath(const std::string& p)
{
   char h[1024];
   pbx_host_path(p.c_str(), h, sizeof h);
   return h;
}

static std::string findData(const char *name)
{
   struct stat st;
   std::string a = g_data + name, b = g_sys + name;
   if(!g_data.empty() && stat(a.c_str(), &st) == 0) return a;
   return b;
}

static long fileSize(const std::string& p)
{
   struct stat st;
   return stat(p.c_str(), &st) == 0 ? long(st.st_size) : -1;
}

/* counts from PROBOARD.LOG: read on from where we were; today's counts reset at midnight */
static struct LogCounts
{
   long pos = 0;
   std::string day;            /* "23-Dec-26" */
   long dlToday = 0, ulToday = 0, msgToday = 0, dlTotal = 0;
   std::vector<std::string> pages;     /* "reason" of new pages since the last look */
} L;

static std::string todayLogDate()
{
   static const char *mon[] = { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" };
   time_t t = time(nullptr);
   struct tm *tm = localtime(&t);
   char b[16];
   snprintf(b, sizeof b, "%02d-%s-%02d", tm->tm_mday, mon[tm->tm_mon], tm->tm_year % 100);
   return b;
}

static void readProboardLog(bool first)
{
   char lp[2048];
   std::string path = pbx_log_path("PROBOARD.LOG", lp, sizeof lp);
   long sz = fileSize(path);
   if(sz < 0) return;
   std::string today = todayLogDate();
   if(today != L.day) { L.day = today; L.dlToday = L.ulToday = L.msgToday = 0; if(!first) { L.pos = 0; L.dlTotal = 0; } }
   if(sz < L.pos) { L.pos = 0; L.dlTotal = 0; L.dlToday = L.ulToday = L.msgToday = 0; }
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return;
   fseek(f, L.pos, SEEK_SET);
   char line[1024];
   while(fgets(line, sizeof line, f))
   {
      size_t n = strlen(line);
      if(n && line[n - 1] != '\n' && !feof(f)) continue;
      bool isToday = strncmp(line, today.c_str(), today.size()) == 0;
      const char *text = n > 19 ? line + 19 : "";
      if(!strncmp(text, "Download-", 9)) { L.dlTotal++; if(isToday) L.dlToday++; }
      else if(!strncmp(text, "Upload-", 7) && !strstr(text, "(DUPE)")) { if(isToday) L.ulToday++; }
      else if(!strncmp(text, "Msg #", 5) && strstr(text, " entered")) { if(isToday) L.msgToday++; }
      else if(!first && isToday && !strncmp(text, "Sysop paged: ", 13))
      {
         std::string r = text + 13;
         while(!r.empty() && (r.back() == '\n' || r.back() == '\r')) r.pop_back();
         L.pages.push_back(r);
      }
   }
   L.pos = ftell(f);
   fclose(f);
}

static long countToday(const std::string& path, const char *what)
{
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return 0;
   char d[16];
   time_t t = time(nullptr);
   strftime(d, sizeof d, "%Y-%m-%d", localtime(&t));
   long n = 0;
   char line[1024];
   while(fgets(line, sizeof line, f))
      if(!strncmp(line, d, 10) && strstr(line, what)) n++;
   fclose(f);
   return n;
}

static long countMsgFiles(const std::string& dir)
{
   long n = 0;
   std::string d = dir;
   if(!d.empty() && d.back() != '/' && d.back() != '\\') d += '/';
   int miss = 0;                      /* *.MSG are numbered; stop after 50 missing in a row */
   for(int i = 1; i < 100000; i++)
   {
      if(fileSize(d + std::to_string(i) + ".MSG") >= 0 || fileSize(d + std::to_string(i) + ".msg") >= 0) { n++; miss = 0; }
      else if(++miss > 50) break;
   }
   return n;
}

static void gatherStats(std::vector<std::pair<std::string, std::string>>& out)
{
   readProboardLog(false);
   /* calls: TIMELOG.PRO total; BINLOG.PB (200-byte records, date = day, month, year-1900) today and KB */
   long totalCalls = 0, callsToday = 0;
   double kbDown = 0;
   {
      FILE *f = fopen(findData("TIMELOG.PRO").c_str(), "rb");
      if(f)
      {
         unsigned char b[447];
         if(fread(b, 1, sizeof b, f) == sizeof b) { int32_t v; memcpy(&v, b + 2 + 3 + 24 * 4 + 7 * 4 + 53 * 4, 4); totalCalls = v; }
         fclose(f);
      }
      f = fopen(findData("BINLOG.PB").c_str(), "rb");
      if(f)
      {
         time_t t = time(nullptr);
         struct tm *tm = localtime(&t);
         unsigned char r[200];
         while(fread(r, 1, sizeof r, f) == sizeof r)
         {
            if(r[0] < 1 || r[0] > 31 || r[1] < 1 || r[1] > 12) continue;     /* not a real record */
            if(r[0] == tm->tm_mday && r[1] == tm->tm_mon + 1 && r[2] == (tm->tm_year % 256)) callsToday++;
            int32_t kd; memcpy(&kd, r + 3 + 3 + 3 + 36 + 26 + 26 + 4 + 2, 4);
            if(kd > 0 && kd < 100000000) kbDown += kd;
         }
         fclose(f);
      }
   }
   /* file areas: FILECFG.PRO (266-byte records), files = entries in each FILES.BBS */
   long fileAreas = 0, totalFiles = 0;
   {
      FILE *f = fopen(findData("FILECFG.PRO").c_str(), "rb");
      if(f)
      {
         unsigned char r[266];
         while(fread(r, 1, sizeof r, f) == sizeof r)
         {
            if(!r[0]) continue;
            fileAreas++;
            char lp[81]; memcpy(lp, r + 80, 80); lp[80] = 0;
            std::string list = lp;
            if(list.empty()) { char fp[81]; memcpy(fp, r + 160, 80); fp[80] = 0; list = std::string(fp) + "FILES.BBS"; }
            /* each list is counted again only when it changes */
            static std::map<std::string, std::pair<std::string, long>> seen;   /* path -> (size+time, count) */
            std::string hp = hostPath(list);
            struct stat stt;
            if(stat(hp.c_str(), &stt) != 0) continue;
            std::string stamp = std::to_string((long long)stt.st_size) + "/" + std::to_string((long long)stt.st_mtime);
            auto it = seen.find(hp);
            if(it != seen.end() && it->second.first == stamp) { totalFiles += it->second.second; continue; }
            FILE *fl = fopen(hp.c_str(), "rb");
            if(!fl) continue;
            long cnt = 0;
            char line[512];
            while(fgets(line, sizeof line, fl))
               if(line[0] > ' ' && line[0] != '-' && line[0] != ';' && line[0] != '|' && line[0] != '+') cnt++;
            fclose(fl);
            seen[hp] = { stamp, cnt };
            totalFiles += cnt;
         }
         fclose(f);
      }
   }
   /* message bases: MESSAGES.PB (500-byte records), messages from each base's index size */
   long msgBases = 0, totalMsgs = 0;
   {
      FILE *f = fopen(findData("MESSAGES.PB").c_str(), "rb");
      bool hudson = false;
      if(f)
      {
         unsigned char r[500];
         while(fread(r, 1, sizeof r, f) == sizeof r)
         {
            if(!r[4]) continue;
            msgBases++;
            int type = r[4 + 81 + 2];                       /* msgBaseType */
            char p[82]; memcpy(p, r + 4 + 81 + 3, 81); p[81] = 0;
            std::string base = hostPath(p);
            if(type == 0) { hudson = true; continue; }
            long sz;
            if(type == 1 && ((sz = fileSize(base + ".SQI")) > 0 || (sz = fileSize(base + ".sqi")) > 0)) totalMsgs += sz / 12;     /* Squish index */
            else if(type == 3 && ((sz = fileSize(base + ".JDX")) > 0 || (sz = fileSize(base + ".jdx")) > 0)) totalMsgs += sz / 8; /* JAM index */
            else if(type == 2) totalMsgs += countMsgFiles(base);                                                      /* *.MSG */
         }
         fclose(f);
      }
      if(hudson)
      {
         /* Hudson: MSGINFO.BBS (low, high, total) in CONFIG.PRO's message path */
         std::string mp;
         FILE *c = fopen(findData("CONFIG.PRO").c_str(), "rb");
         if(c) { char p[62] = { 0 }; if(fseek(c, 239, SEEK_SET) == 0 && fread(p, 1, 61, c) == 61) mp = hostPath(p); fclose(c); }
         if(!mp.empty() && mp.back() != '/' && mp.back() != '\\') mp += '/';
         FILE *mi = fopen((mp + "MSGINFO.BBS").c_str(), "rb");
         if(mi) { uint16_t v[3]; if(fread(v, 2, 3, mi) == 3) totalMsgs += v[2]; fclose(mi); }
      }
   }
   /* banned IPs: DENYLIST.TXT */
   long banned = 0;
   {
      FILE *f = fopen(findData("DENYLIST.TXT").c_str(), "rb");
      if(f)
      {
         char line[512];
         while(fgets(line, sizeof line, f)) { char *p = line; while(*p == ' ' || *p == '\t') p++; if(*p && *p != ';' && *p != '#' && *p != '\r' && *p != '\n') banned++; }
         fclose(f);
      }
   }
   /* emails callers sent today: pbxmail's log, <data>MAIL/PBXMAIL.LOG */
   long emails = countToday(g_data + "MAIL/PBXMAIL.LOG", "queued mail from");
   char mb[32]; snprintf(mb, sizeof mb, "%.1f", kbDown / 1024.0);
   out = {
      { "total_calls", std::to_string(totalCalls) }, { "calls_today", std::to_string(callsToday) },
      { "downloads_today", std::to_string(L.dlToday) }, { "total_downloads", std::to_string(L.dlTotal) },
      { "file_areas", std::to_string(fileAreas) }, { "total_files", std::to_string(totalFiles) },
      { "message_bases", std::to_string(msgBases) }, { "total_messages", std::to_string(totalMsgs) },
      { "messages_today", std::to_string(L.msgToday) }, { "banned_ips", std::to_string(banned) },
      { "downloaded_mb", mb }, { "uploads_today", std::to_string(L.ulToday) },
      { "emails_today", std::to_string(emails) }, { "updated", nowIso() },
   };
}

/* ------------------------------------------------------------------ */
/* subscriptions                                                       */
/* ------------------------------------------------------------------ */

static void onPublish(void **, struct mqtt_response_publish *p)
{
   std::string topic((const char *)p->topic_name, p->topic_name_size);
   std::string msg((const char *)p->application_message, p->application_message_size);
   g_inbox.push_back({ topic, msg, p->retain_flag != 0 });
}

static bool topicMatches(const std::string& filter, const std::string& topic)
{
   size_t f = 0, t = 0;
   while(f < filter.size())
   {
      if(filter[f] == '#') return true;
      if(filter[f] == '+')
      {
         while(t < topic.size() && topic[t] != '/') t++;
         f++;
         continue;
      }
      if(t >= topic.size() || filter[f] != topic[t]) return false;
      f++; t++;
   }
   return t == topic.size();
}

static std::string lower(std::string s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }

static void runCommand(const std::string& cmd)
{
#ifdef _WIN32
   std::string line = "cmd.exe /C " + cmd;
   STARTUPINFOA si; PROCESS_INFORMATION pi;
   memset(&si, 0, sizeof si); si.cb = sizeof si;
   if(CreateProcessA(NULL, &line[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, g_sys.c_str(), &si, &pi))
   { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
   else mlog("can't run %s", cmd.c_str());
#else
   pid_t p = fork();
   if(p == 0)
   {
      if(fork() == 0) { if(chdir(g_sys.c_str())) {} execl("/bin/sh", "sh", "-c", cmd.c_str(), (char *)NULL); _exit(127); }
      _exit(0);
   }
   if(p > 0) { int st; waitpid(p, &st, 0); }
#endif
}

/* the last part of a topic as a file name; empty when it has more than letters, digits, - and _ */
static std::string topicName(const std::string& topic)
{
   std::string o;
   for(char c : topic.substr(topic.rfind('/') == std::string::npos ? 0 : topic.rfind('/') + 1))
   {
      if(!(isalnum((unsigned char)c) || c == '-' || c == '_') || o.size() == 60) return "";
      o += c;
   }
   static const char *const dev[] = { "con", "prn", "aux", "nul" };      /* Windows takes these for devices */
   const std::string l = lower(o);
   for(const char *d : dev) if(l == d) return "";
   if(l.size() == 4 && (l.compare(0, 3, "com") == 0 || l.compare(0, 3, "lpt") == 0) && isdigit((unsigned char)l[3])) return "";
   return o;
}

/* all of it or nothing: a caller's screen may be reading the file */
static bool writeWhole(const std::string& p, const std::string& text)
{
   const std::string tmp = p + ".tmp";
   FILE *fp = fopen(tmp.c_str(), "wb");
   if(!fp) return false;
   bool ok = fwrite(text.data(), 1, text.size(), fp) == text.size();
   ok = fclose(fp) == 0 && ok;
#ifdef _WIN32
   for(int i = 0; ok; i++)
   {
      if(MoveFileExA(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING)) break;
      if(i == 10) ok = false; else Sleep(20);                /* somebody has it open */
   }
#else
   ok = ok && rename(tmp.c_str(), p.c_str()) == 0;
#endif
   if(!ok) remove(tmp.c_str());
   return ok;
}

static void handleMessage(const std::string& topic, const std::string& payload, bool kept)
{
   if(!C.disc.empty() && topic == C.disc + "/status")
   {
      if(!kept && lower(payload).find("online") != std::string::npos) g_republish = true;
      return;
   }
   for(const Sub& s : C.subs)
   {
      if(!topicMatches(s.topic, topic)) continue;
      std::string v = payload;
      if(!s.json.empty()) v = jsonField(payload, s.json);
      while(!v.empty() && isspace((unsigned char)v.back())) v.pop_back();
      if(v.empty()) v = s.def;
      if(s.action == "flag")
      {
         bool on = false;
         std::string lv = lower(v), list = "," + lower(s.on) + ",";
         for(char& c : list) if(c == ' ') c = ',';
         if(!lv.empty() && list.find("," + lv + ",") != std::string::npos) on = true;
         for(const std::string& f : s.files)
         {
            std::string p = hostPath(f);
            if(on) { FILE *fp = fopen(p.c_str(), "wb"); if(fp) fclose(fp); }
            else remove(p.c_str());
         }
         mlog("[%s] %s -> %s", s.name.c_str(), v.c_str(), on ? "on" : "off");
      }
      else if(s.action == "file")
      {
         std::string text = s.tmpl;
         size_t at = 0;
         while((at = text.find("{value}", at)) != std::string::npos) { text.replace(at, 7, v); at += v.size(); }
         const std::string last = topicName(topic);
         for(const std::string& f0 : s.files)
         {
            std::string f = f0;
            const bool each = f.find("{topic}") != std::string::npos;
            if(each && last.empty()) { mlog("[%s] %s: no name for a file", s.name.c_str(), topic.c_str()); continue; }
            while((at = f.find("{topic}")) != std::string::npos) f.replace(at, 7, last);
            const bool ok = writeWhole(hostPath(f), text);
            if(!each) { mlog("[%s] %s %s", s.name.c_str(), ok ? "wrote" : "can't write", v.c_str()); continue; }
            /* values that come all the time, and may be long: only the file's name, and only when something is new */
            static std::map<std::string, bool> told;
            auto it = told.find(f);
            if(it == told.end() || it->second != ok) { told[f] = ok; mlog("[%s] %s %s", s.name.c_str(), ok ? "writes" : "can't write", f.c_str()); }
         }
      }
      else if(s.action == "run")
      {
         std::string safe;
         for(char c : v) if(isalnum((unsigned char)c) || strchr(" ._-@:/", c)) safe += c;
         std::string cmd = s.command;
         size_t at;
         while((at = cmd.find("{value}")) != std::string::npos) cmd.replace(at, 7, safe);
         if(!cmd.empty()) { runCommand(cmd); mlog("[%s] ran %s", s.name.c_str(), cmd.c_str()); }
      }
   }
}

/* ------------------------------------------------------------------ */
/* connection                                                          */
/* ------------------------------------------------------------------ */

static void dropConnection()
{
   if(g_sock.tls)
   {
      mbedtls_ssl_free(&g_sock.ssl); mbedtls_ssl_config_free(&g_sock.conf);
      mbedtls_ctr_drbg_free(&g_sock.drbg); mbedtls_entropy_free(&g_sock.ent); mbedtls_x509_crt_free(&g_sock.ca);
      g_sock.tls = false;
   }
   if(g_sock.s >= 0) { closeS(g_sock.s); g_sock.s = -1; }
   g_connected = false;
}

static bool openSocket()
{
   addrinfo hints, *res = nullptr;
   memset(&hints, 0, sizeof hints);
   hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;
   std::string ps = std::to_string(C.port);
   if(getaddrinfo(C.broker.c_str(), ps.c_str(), &hints, &res) || !res) { failLog("can't find " + C.broker); return false; }
   intptr_t s = pbx_dial(res);
   freeaddrinfo(res);
   if(s < 0) { failLog("can't reach " + C.broker + ":" + std::to_string(C.port)); return false; }
#ifdef _WIN32
   SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);
#else
   fcntl((int)s, F_SETFD, FD_CLOEXEC);
#endif
   g_sock.s = s;
   if(C.tls)
   {
      g_sock.tls = true;
      mbedtls_ssl_init(&g_sock.ssl); mbedtls_ssl_config_init(&g_sock.conf);
      mbedtls_ctr_drbg_init(&g_sock.drbg); mbedtls_entropy_init(&g_sock.ent); mbedtls_x509_crt_init(&g_sock.ca);
      mbedtls_ctr_drbg_seed(&g_sock.drbg, mbedtls_entropy_func, &g_sock.ent, (const unsigned char *)"pbx-mqtt", 8);
      mbedtls_ssl_config_defaults(&g_sock.conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
      mbedtls_ssl_conf_rng(&g_sock.conf, mbedtls_ctr_drbg_random, &g_sock.drbg);
      mbedtls_ssl_conf_authmode(&g_sock.conf, MBEDTLS_SSL_VERIFY_NONE);      /* home brokers: self-signed */
      mbedtls_ssl_setup(&g_sock.ssl, &g_sock.conf);
      mbedtls_ssl_set_hostname(&g_sock.ssl, C.broker.c_str());
      mbedtls_ssl_set_bio(&g_sock.ssl, &g_sock, bioSend, bioRecv, NULL);
      int rc;
      time_t start = time(nullptr);
      while((rc = mbedtls_ssl_handshake(&g_sock.ssl)) != 0)
         if((rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) || time(nullptr) - start > 15)
         { failLog("TLS to " + C.broker + ":" + std::to_string(C.port) + " failed"); dropConnection(); return false; }
   }
#ifdef _WIN32
   u_long nb = 1; ioctlsocket((SOCKET)s, FIONBIO, &nb);
#else
   fcntl((int)s, F_SETFL, fcntl((int)s, F_GETFL, 0) | O_NONBLOCK);
#endif
   return true;
}

static bool connectBroker()
{
   if(!openSocket()) return false;
   mqtt_init(&g_cli, &g_sock, g_sendbuf, sizeof g_sendbuf, g_recvbuf, sizeof g_recvbuf, onPublish);
   std::string will = C.base + "/server";
   uint8_t flags = MQTT_CONNECT_CLEAN_SESSION | MQTT_CONNECT_WILL_RETAIN;
   mqtt_connect(&g_cli, C.clientId.c_str(), will.c_str(), "Offline", 7,
                C.user.empty() ? NULL : C.user.c_str(), C.user.empty() ? NULL : C.pass.c_str(), flags,
                uint16_t(C.keepAlive > 0 ? C.keepAlive : 60));
   /* wait (up to 10 s) for the broker's answer */
   time_t start = time(nullptr);
   while(g_cli.error == MQTT_OK && g_cli.typical_response_time < 0 && time(nullptr) - start < 10)
   {
      mqtt_sync(&g_cli);
#ifdef _WIN32
      Sleep(50);
#else
      usleep(50000);
#endif
   }
   if(g_cli.error != MQTT_OK || g_cli.typical_response_time < 0)
   {
      const char *why = g_cli.error == MQTT_ERROR_CONNECTION_REFUSED ? "the broker said no (user name or password?)" :
                        g_cli.error == MQTT_ERROR_CONNECT_CLIENT_ID_REFUSED ? "the broker refused the client id" :
                        g_cli.error == MQTT_OK ? "no answer from the broker" :
                        g_cli.error == MQTT_ERROR_SOCKET_ERROR ? "the broker closed the connection (user name or password?)" :
                        mqtt_error_str(g_cli.error);
      failLog("can't connect to " + C.broker + ":" + std::to_string(C.port) + ": " + why);
      dropConnection();
      return false;
   }
   g_connected = true;
   g_connectedAt = time(nullptr);
   g_lastFail.clear();
   return true;
}

/* once for each connection: a broker sends its kept messages again after every subscribe */
static void subscribeAll()
{
   uint8_t q = uint8_t(C.subQos);
   if(!C.disc.empty()) mqtt_subscribe(&g_cli, (C.disc + "/status").c_str(), q);
   for(const Sub& s : C.subs) mqtt_subscribe(&g_cli, s.topic.c_str(), q);
   mqtt_sync(&g_cli);
}

/* discovery and all values: after connecting, and when Home Assistant restarts */
static void announce(int nodes)
{
   allDiscovery(nodes);
   pub(C.base + "/server", "Online");
   if(!g_lastCaller.empty()) pub(C.base + "/last_caller", g_lastCaller);
   if(!g_lastLogoff.empty()) pub(C.base + "/last_logoff", g_lastLogoff);
   g_nodeSent.clear(); g_onlineSent.clear(); g_webSent.clear();
   g_lastStats = 0;
}

static void work(const std::vector<MqttNode>& nodes, const MqttWeb& web)
{
   time_t now = time(nullptr);
   static bool first = true;
   if(first) { first = false; readProboardLog(true); }
   if(!g_connected)
   {
      if(now < g_nextTry) return;
      g_nextTry = now + 30;
      if(!connectBroker()) return;
      mlog("connected to %s:%d%s (topics under %s)", C.broker.c_str(), C.port, C.tls ? " (TLS)" : "", C.base.c_str());
      announce(int(nodes.size()));
      subscribeAll();
   }
   mqtt_sync(&g_cli);
   if(g_cli.error != MQTT_OK)
   {
      mlog("lost the broker (%s) - trying again in 30 s", mqtt_error_str(g_cli.error));
      dropConnection();
      g_nextTry = now + 30;
      return;
   }
   /* incoming */
   std::vector<InMsg> in;
   in.swap(g_inbox);
   for(auto& m : in) handleMessage(m.topic, m.payload, m.kept);
   if(g_republish && now - g_lastRepublish >= 60) { g_republish = false; g_lastRepublish = now; announce(int(nodes.size())); }

   /* nodes, callers online, last caller / logoff */
   std::string callers;
   int count = 0;
   for(const MqttNode& n : nodes)
   {
      if(n.num > g_maxNodeAnnounced) { nodeDiscovery(n.num); g_maxNodeAnnounced = n.num; }
      bool real = n.busy && !n.user.empty();
      static std::map<int, bool> hadUser;                  /* this call had a logged-in user */
      if(!n.busy) hadUser[n.num] = false; else if(real) hadUser[n.num] = true;
      std::string js = "{\"node\":" + std::to_string(n.num) + ",\"user\":" +
                       jstr(real ? n.user : !n.busy ? "Waiting for caller" : hadUser[n.num] ? "Logging off" : "Logging in") +
                       ",\"active\":" + (n.busy ? "true" : "false");
      if(n.busy && C.verbose)
      {
         if(!n.action.empty())   js += ",\"action\":" + jstr(n.action);
         if(!n.location.empty()) js += ",\"location\":" + jstr(n.location);
         if(!n.service.empty())  js += ",\"service\":" + jstr(n.service);
         if(n.since) { char b[32]; strftime(b, sizeof b, "%Y-%m-%d %H:%M", localtime(&n.since)); js += ",\"since\":" + jstr(b); }
      }
      js += "}";
      if(g_nodeSent[n.num] != js) { pub(C.base + "/node/" + std::to_string(n.num), js); g_nodeSent[n.num] = js; }
      if(real) { if(count++) callers += ","; callers += jstr(n.user); }
      std::string& was = g_nodeUser[n.num];
      std::string is = real ? n.user : "";
      if(is != was)
      {
         if(!was.empty())
         {
            g_lastLogoff = "{\"user\":" + jstr(was) + ",\"time\":" + jstr(nowIso()) + ",\"node\":" + std::to_string(n.num) + "}";
            pub(C.base + "/last_logoff", g_lastLogoff);
         }
         if(!is.empty())
         {
            g_lastCaller = "{\"user\":" + jstr(is) + ",\"time\":" + jstr(nowIso()) + ",\"node\":" + std::to_string(n.num) + "}";
            pub(C.base + "/last_caller", g_lastCaller);
         }
         was = is;
      }
   }
   std::string online = "{\"count\":" + std::to_string(count) + ",\"callers\":[" + callers + "]}";
   if(online != g_onlineSent) { pub(C.base + "/online", online); g_onlineSent = online; }

   /* web terminal */
   std::string w = std::string(web.on ? "online" : "offline") + "|" + std::to_string(web.callers) + "|" + std::to_string(web.certDays);
   if(w != g_webSent)
   {
      pub(C.base + "/web/status", web.on ? "online" : "offline");
      pub(C.base + "/web/callers", std::to_string(web.callers));
      if(web.certDays >= 0) pub(C.base + "/web/cert_days", std::to_string(web.certDays));
      g_webSent = w;
   }

   /* sysop pages, stats */
   if(now - g_lastStats >= C.statsSecs)
   {
      g_lastStats = now;
      std::vector<std::pair<std::string, std::string>> st;
      gatherStats(st);
      for(auto& kv : st) pub(C.base + "/stats/" + kv.first, kv.second);
      for(const std::string& r : L.pages)
         pub(C.base + "/sysop_page", "{\"state\":\"ON\",\"reason\":" + jstr(r) + ",\"time\":" + jstr(nowIso()) + "}", false);   /* an event: not kept */
      L.pages.clear();
   }
}

/* ------------------------------------------------------------------ */
/* the MQTT thread: pbxd never waits on the broker                     */
/* ------------------------------------------------------------------ */

static std::mutex             g_snapLock;
static std::vector<MqttNode>  g_snapNodes;
static MqttWeb                g_snapWeb;
static std::atomic<bool>      g_running(false), g_stop(false), g_done(false), g_change(false);

static void threadMain()
{
   while(!g_stop)
   {
      std::vector<MqttNode> n;
      MqttWeb w;
      { std::lock_guard<std::mutex> lk(g_snapLock); n = g_snapNodes; w = g_snapWeb; }
      work(n, w);
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
   }
   if(g_connected)
   {
      pub(C.base + "/server", "Offline");
      mqtt_disconnect(&g_cli);
      mqtt_sync(&g_cli);
      dropConnection();
   }
   g_done = true;
}

void mqtt_change() { g_change = true; g_stop = true; }

void mqtt_tick(const std::vector<MqttNode>& nodes, const MqttWeb& web)
{
   if(g_change)
   {
      if(g_running && !g_done) return;             /* the thread is still saying goodbye to the old broker */
      g_change = g_stop = g_running = g_done = false;
      const bool was = C.enabled;
      mqtt_configure(g_sys, g_data);
      g_nextTry = g_lastRepublish = 0;
      g_republish = false;
      g_lastFail.clear();
      if(C.enabled) mlog(was ? "new settings, connecting again" : "switched on");
      else if(was) mlog("switched off");
   }
   if(!C.enabled) return;
   { std::lock_guard<std::mutex> lk(g_snapLock); g_snapNodes = nodes; g_snapWeb = web; }
   if(!g_running) { g_running = true; std::thread(threadMain).detach(); }
}

void mqtt_shutdown()
{
   g_change = false;
   if(!g_running) return;
   g_stop = true;                       /* the thread says Offline and disconnects */
   for(int i = 0; i < 60 && !g_done; i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
}
