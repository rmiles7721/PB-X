/*
 * pbx_js_sys.cpp - PB-X: the rest of Synchronet's system object
 *
 * system.node_list[] (from ONLINE.PRO), system.stats (TIMELOG.PRO,
 * BINLOG.PB, the user file, the areas), new-user settings from
 * CONFIG.PRO, and the system.* functions.  get_node_message/telegrams:
 * ProBoard has no node messages, so none are ever waiting.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_MsgBase
#include <string>
#include <vector>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <random>
#include <sys/stat.h>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_js_int.hpp"

#ifdef _WIN32
#  define strcasecmp _stricmp
#  include "pbx_jsplat.hpp"     /* Win32 calls live there: windows.h clashes with ProBoard's MSG */
#else
#  include <strings.h>
#  include <sys/statvfs.h>
#  include <signal.h>
#endif

#define SFN(name) static JSValue name(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
#define S UNUSED

static std::string a(JSContext *ctx, int argc, JSValueConst *argv, int i) { return i < argc ? jsStr(ctx, argv[i]) : ""; }

/* node status values (nodedefs.js) */
enum { NODE_WFC = 0, NODE_INUSE = 3 };

static JSValue nodeObject(JSContext *ctx, int nodeNum)
{
   user_online uo;
   memset(&uo, 0, sizeof uo);
   File f(FN_ONLINE_PRO, fmode_read);
   bool have = false;
   if(f.opened())
   {
      f.seek(long(nodeNum - 1) * sizeof(uo));
      have = f.read(&uo, sizeof uo) == sizeof uo && uo.name[0] && uo.status != -2;
   }
   uo.name[35] = 0;
   JSValue o = JS_NewObject(ctx);
   num(ctx, o, "status", have ? NODE_INUSE : NODE_WFC);
   num(ctx, o, "vstatus", have ? NODE_INUSE : NODE_WFC);
   num(ctx, o, "errors", 0);
   num(ctx, o, "action", 0);
   str(ctx, o, "activity", have ? "online" : "");
   long useron = 0;
   if(have)
   {
      if(nodeNum == node_number) useron = user_recnr + 1;
      else { User u; if(u.search(uo.name)) useron = u.record + 1; }
   }
   num(ctx, o, "useron", useron);
   num(ctx, o, "connection", have ? 0xFFFF : 0);       /* telnet */
   num(ctx, o, "misc", 0);
   num(ctx, o, "aux", 0);
   num(ctx, o, "extaux", 0);
   str(ctx, o, "dir", "");
   return o;
}

SFN(s_get_node_list)
{
   S;
   JSValue arr = JS_NewArray(ctx);
   for(int i = 1; i <= std::max(int(cfg.numnodes), int(node_number)); i++) JS_SetPropertyUint32(ctx, arr, uint32_t(i - 1), nodeObject(ctx, i));
   return arr;
}
SFN(s_get_node) { S; int nn = argc ? (int)jsInt(ctx, argv[0], 1) : 1; return nn >= 1 && nn <= cfg.numnodes ? nodeObject(ctx, nn) : JS_NULL; }

/* stats */
static long totalCalls()
{
   _TimeLog tl;
   File f(FN_TIMELOG_PRO, fmode_read);
   if(!f.opened() || f.read(&tl, sizeof tl) != sizeof tl) return 0;
   return tl.totalcalls;
}
static long callsToday()
{
   File f(FN_BINLOG_PB, fmode_read);
   if(!f.opened()) return 0;
   Date t(TODAY);
   unsigned char r[200];
   long n = 0;
   while(f.read(r, sizeof r) == sizeof r)
      if(r[0] == t.day() && r[1] == t.month() && r[2] == (t.year() - 1900)) n++;
   return n;
}
SFN(s_stat)
{
   S;
   int magic = 0;
   (void)magic;
   return JS_UNDEFINED;
}
#define STAT(name, expr) SFN(name) { S; return JS_NewFloat64(ctx, double(expr)); }
STAT(st_total_logons, totalCalls())
STAT(st_logons_today, callsToday())
STAT(st_total_users, User::numUsers())
STAT(st_zero, 0)
static long countMsgs()
{
   long t = 0;
   for(int a = 1, high = MsgArea::highAreaNum(); a <= high; a++) { MsgArea ma; if(ma.read(a)) t += ma.numMsgs(); }
   return t;
}
STAT(st_total_messages, countMsgs())

SFN(s_get_lastuser)
{
   S;
   File f(FN_BINLOG_PB, fmode_read);
   if(!f.opened() || f.len() < 200) return JS_NewString(ctx, "");
   unsigned char r[200];
   f.seek(f.len() - 200);
   if(f.read(r, sizeof r) != sizeof r) return JS_NewString(ctx, "");
   char name[37];
   memcpy(name, r + 9, 36);
   name[36] = 0;
   return JS_NewString(ctx, name);
}

SFN(s_get_freedisk)
{
   S;
#ifdef _WIN32
   double fr = jsplat_disk_free(g_dataDir.c_str());
   return fr >= 0 ? JS_NewFloat64(ctx, fr) : JS_NewInt32(ctx, -1);
#else
   struct statvfs v;
   if(statvfs(g_dataDir.empty() ? "." : g_dataDir.c_str(), &v) == 0) return JS_NewFloat64(ctx, double(v.f_bavail) * double(v.f_frsize));
   return JS_NewInt32(ctx, -1);
#endif
}
SFN(s_get_freediskk) { JSValue v = s_get_freedisk(ctx, this_val, argc, argv); double d = 0; JS_ToFloat64(ctx, &d, v); JS_FreeValue(ctx, v); return JS_NewFloat64(ctx, d < 0 ? -1 : d / 1024); }

/* functions */
SFN(s_check_name)
{
   S;
   std::string nm = a(ctx, argc, argv, 0);
   if(nm.size() < 2 || nm.size() > 35) return JS_FALSE;
   for(char c : nm) if((unsigned char)c < 32 || strchr("@#$%^&*;:\"", c)) return JS_FALSE;
   return JS_TRUE;
}
SFN(s_check_realname) { S; std::string nm = a(ctx, argc, argv, 0); return JS_NewBool(ctx, nm.size() >= 2 && nm.find(' ') != std::string::npos); }
SFN(s_check_password) { S; std::string p = a(ctx, argc, argv, 0); return JS_NewBool(ctx, (int)p.size() >= (cfg.min_passlength ? cfg.min_passlength : 4)); }
SFN(s_check_filename)
{
   S;
   std::string f = a(ctx, argc, argv, 0);
   if(f.empty() || f.size() > 64) return JS_FALSE;
   for(char c : f) if((unsigned char)c < 32 || strchr("\\/:*?\"<>|", c)) return JS_FALSE;
   return JS_TRUE;
}
SFN(s_safest_filename)
{
   S;
   std::string f = a(ctx, argc, argv, 0);
   for(char c : f) if(!isalnum((unsigned char)c) && !strchr("._-", c)) return JS_FALSE;
   return JS_NewBool(ctx, !f.empty());
}
SFN(s_illegal_filename) { S; std::string f = a(ctx, argc, argv, 0); return JS_NewBool(ctx, f.find_first_of("\\/:*?\"<>|") != std::string::npos); }
SFN(s_check_birthdate)
{
   S;
   int m = 0, d = 0, y = 0;
   std::string s = a(ctx, argc, argv, 0);
   if(s.size() == 8 && strspn(s.c_str(), "0123456789") == 8) { y = atoi(s.substr(0, 4).c_str()); m = atoi(s.substr(4, 2).c_str()); d = atoi(s.substr(6, 2).c_str()); }
   else sscanf(s.c_str(), "%d/%d/%d", &m, &d, &y);
   return JS_NewBool(ctx, m >= 1 && m <= 12 && d >= 1 && d <= 31 && (y > 1900 || (y >= 0 && y < 100)));
}
SFN(s_format_birthdate)
{
   S;
   std::string s = a(ctx, argc, argv, 0);
   if(s.size() == 8 && strspn(s.c_str(), "0123456789") == 8) return JS_NewString(ctx, (s.substr(4, 2) + "/" + s.substr(6, 2) + "/" + s.substr(2, 2)).c_str());
   return JS_NewString(ctx, s.c_str());
}
SFN(s_check_netmail_addr)
{
   S;
   std::string s = a(ctx, argc, argv, 0);
   int z, n, f;
   return JS_NewBool(ctx, sscanf(s.c_str(), "%d:%d/%d", &z, &n, &f) == 3 || s.find('@') != std::string::npos);
}
SFN(s_findstr)
{
   S;
   /* findstr(path_or_array, text): a line of the list matches the text (~ = contains, ^ = starts with) */
   std::string t = a(ctx, argc, argv, 1);
   for(char& c : t) c = char(tolower((unsigned char)c));
   std::vector<std::string> list;
   if(argc && JS_IsArray(argv[0]))
   {
      JSValue lv = JS_GetPropertyStr(ctx, argv[0], "length");
      int64_t len = jsInt(ctx, lv, 0);
      JS_FreeValue(ctx, lv);
      for(int64_t i = 0; i < len; i++) { JSValue v = JS_GetPropertyUint32(ctx, argv[0], uint32_t(i)); list.push_back(jsStr(ctx, v)); JS_FreeValue(ctx, v); }
   }
   else
   {
      FILE *f = fopen(a(ctx, argc, argv, 0).c_str(), "rb");
      if(!f) return JS_FALSE;
      char line[512];
      while(fgets(line, sizeof line, f)) list.push_back(line);
      fclose(f);
   }
   for(std::string l : list)
   {
      while(!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' ')) l.pop_back();
      if(l.empty() || l[0] == ';') continue;
      for(char& c : l) c = char(tolower((unsigned char)c));
      bool hit;
      if(l.back() == '~') { l.pop_back(); hit = t.find(l) != std::string::npos; }
      else if(l.back() == '^') { l.pop_back(); hit = t.compare(0, l.size(), l) == 0; }
      else hit = t == l;
      if(hit) return JS_TRUE;
   }
   return JS_FALSE;
}
SFN(s_trashcan)
{
   S;
   std::string can = a(ctx, argc, argv, 0);
   std::string path = slash(hostPath((char *)cfg.txtpath)) + can + ".can";
   JSValue args[2] = { JS_NewString(ctx, path.c_str()), JS_DupValue(ctx, argc > 1 ? argv[1] : JS_UNDEFINED) };
   JSValue r = s_findstr(ctx, this_val, 2, args);
   JS_FreeValue(ctx, args[0]); JS_FreeValue(ctx, args[1]);
   return r;
}
SFN(s_random_password)
{
   S;
   int len = argc ? (int)jsInt(ctx, argv[0], 8) : 8;
   static const char cs[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
   std::random_device rd;
   std::string p;
   for(int i = 0; i < len; i++) p += cs[rd() % (sizeof cs - 1)];
   return JS_NewString(ctx, p.c_str());
}
SFN(s_minutestr)
{
   S;
   long m = argc ? (long)jsInt(ctx, argv[0], 0) : 0;
   char b[32];
   snprintf(b, sizeof b, "%ld:%02ld", m / 60, m % 60);
   return JS_NewString(ctx, b);
}
SFN(s_zonestr)
{
   S;
   time_t t = time(nullptr);
   char b[16];
   strftime(b, sizeof b, "%Z", localtime(&t));
   return JS_NewString(ctx, b);
}
SFN(s_hacklog)
{
   S;
   std::string t = a(ctx, argc, argv, 0) + " " + a(ctx, argc, argv, 1) + " " + a(ctx, argc, argv, 2);
   if(t.size() > 150) t.resize(150);
   LOG(1, (char *)"Hack: %s", t.c_str());
   return JS_TRUE;
}
SFN(s_spamlog)
{
   S;
   std::string t = a(ctx, argc, argv, 0) + " " + a(ctx, argc, argv, 1);
   if(t.size() > 150) t.resize(150);
   LOG(1, (char *)"Spam: %s", t.c_str());
   return JS_TRUE;
}
SFN(s_filter_ip)
{
   S;
   /* filter_ip(protocol, reason, host, ip [,username] [,filename]): add the IP to DENYLIST.TXT */
   std::string ip = a(ctx, argc, argv, 3);
   if(ip.empty()) return JS_FALSE;
   const char *dd = pbx_data_dir();
   std::string path = (dd ? std::string(dd) : slash(hostPath((char *)syspath))) + "DENYLIST.TXT";
   FILE *f = fopen(path.c_str(), "ab");
   if(!f) return JS_FALSE;
   fprintf(f, "%s ; %s %s\r\n", ip.c_str(), a(ctx, argc, argv, 0).c_str(), a(ctx, argc, argv, 1).c_str());
   fclose(f);
   return JS_TRUE;
}
SFN(s_del_user)
{
   S;
   long n = argc ? (long)jsInt(ctx, argv[0], 0) : 0;
   User u;
   if(n < 1 || n - 1 == user_recnr || !u.read(n - 1)) return JS_FALSE;
   u.uFlags |= UFLAG_DELETED;
   return JS_NewBool(ctx, u.write(FALSE));
}
SFN(s_undel_user)
{
   S;
   long n = argc ? (long)jsInt(ctx, argv[0], 0) : 0;
   User u;
   if(n < 1 || !u.read(n - 1)) return JS_FALSE;
   u.uFlags &= ~UFLAG_DELETED;
   return JS_NewBool(ctx, u.write(FALSE));
}
SFN(s_check_pid)
{
   S;
   long pid = argc ? (long)jsInt(ctx, argv[0], 0) : 0;
#ifdef _WIN32
   return JS_NewBool(ctx, jsplat_pid_alive(long(pid)));
#else
   return JS_NewBool(ctx, pid > 0 && kill(pid_t(pid), 0) == 0);
#endif
}
SFN(s_terminate_pid)
{
   S;
   long pid = argc ? (long)jsInt(ctx, argv[0], 0) : 0;
   if(pid <= 0) return JS_FALSE;
#ifdef _WIN32
   return JS_NewBool(ctx, jsplat_pid_kill(long(pid)));
#else
   return JS_NewBool(ctx, kill(pid_t(pid), SIGTERM) == 0);
#endif
}
/* popen(command): its output as an array of lines */
SFN(s_popen)
{
   S;
   std::string cmd = a(ctx, argc, argv, 0);
   if(cmd.empty()) return JS_NULL;
#ifdef _WIN32
   FILE *p = _popen(cmd.c_str(), "r");
#else
   FILE *p = popen(cmd.c_str(), "r");
#endif
   if(!p) return JS_NULL;
   JSValue arr = JS_NewArray(ctx);
   char line[1024];
   uint32_t k = 0;
   while(fgets(line, sizeof line, p))
   {
      size_t l = strlen(line);
      while(l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
      JS_SetPropertyUint32(ctx, arr, k++, JS_NewString(ctx, line));
   }
#ifdef _WIN32
   _pclose(p);
#else
   pclose(p);
#endif
   return arr;
}
SFN(s_true)  { S; return JS_TRUE; }
SFN(s_false) { S; return JS_FALSE; }
SFN(s_zero)  { S; return JS_NewInt32(ctx, 0); }
SFN(s_null)  { S; return JS_NULL; }
SFN(s_text)  { S; return JS_NewString(ctx, ""); }
SFN(s_matchuserdata) { S; return JS_NewInt32(ctx, 0); }

void pbx_js_extend_system(JSContext *ctx, JSValue s)
{
   struct { const char *n; JSCFunction *f; int a; } fns[] = {
      { "get_node", s_get_node, 1 }, { "check_name", s_check_name, 1 }, { "check_realname", s_check_realname, 1 },
      { "check_password", s_check_password, 1 }, { "check_filename", s_check_filename, 1 }, { "allowed_filename", s_check_filename, 1 },
      { "safest_filename", s_safest_filename, 1 }, { "illegal_filename", s_illegal_filename, 1 },
      { "check_birthdate", s_check_birthdate, 1 }, { "format_birthdate", s_format_birthdate, 1 },
      { "check_netmail_addr", s_check_netmail_addr, 1 }, { "findstr", s_findstr, 2 }, { "trashcan", s_trashcan, 2 },
      { "random_password", s_random_password, 1 }, { "minutestr", s_minutestr, 1 }, { "zonestr", s_zonestr, 1 },
      { "hacklog", s_hacklog, 5 }, { "spamlog", s_spamlog, 6 }, { "filter_ip", s_filter_ip, 6 },
      { "del_user", s_del_user, 1 }, { "undel_user", s_undel_user, 1 }, { "check_pid", s_check_pid, 1 },
      { "terminate_pid", s_terminate_pid, 1 }, { "popen", s_popen, 1 }, { "matchuserdata", s_matchuserdata, 2 },
      { "check_syspass", s_false, 1 }, { "find_login_id", s_zero, 1 }, { "get_node_message", s_null, 1 },
      { "put_node_message", s_false, 2 }, { "get_telegram", s_null, 1 }, { "put_telegram", s_false, 2 },
      { "notify", s_false, 3 }, { "new_user", s_null, 1 }, { "newuser", s_null, 1 }, { "qwk_pack", s_false, 1 },
      { "qwk_unpack", s_false, 1 }, { "text", s_text, 1 },
   };
   for(auto& f : fns) fn(ctx, s, f.n, f.f, f.a);
   getset(ctx, s, "node_list", s_get_node_list, nullptr);
   getset(ctx, s, "last_user", s_get_lastuser, nullptr);
   getset(ctx, s, "lastuser", s_get_lastuser, nullptr);
   getset(ctx, s, "last_useron", s_get_lastuser, nullptr);
   getset(ctx, s, "lastuseron", s_get_lastuser, nullptr);
   getset(ctx, s, "freediskspace", s_get_freedisk, nullptr);
   getset(ctx, s, "freediskspacek", s_get_freediskk, nullptr);
   (void)s_stat;
   JSValue st = JS_NewObject(ctx);
   getset(ctx, st, "total_logons", st_total_logons, nullptr);
   getset(ctx, st, "logons_today", st_logons_today, nullptr);
   getset(ctx, st, "total_users", st_total_users, nullptr);
   getset(ctx, st, "total_messages", st_total_messages, nullptr);
   for(const char *z : { "total_timeon", "timeon_today", "total_files", "files_uploaded_today", "bytes_uploaded_today",
                         "files_downloaded_today", "bytes_downloaded_today", "messages_posted_today", "total_email",
                         "email_sent_today", "total_feedback", "feedback_sent_today", "new_users_today", "node_gets" })
      getset(ctx, st, z, st_zero, nullptr);
   JS_SetPropertyStr(ctx, s, "stats", st);
   /* settings from CONFIG.PRO */
   num(ctx, s, "newuser_level", cfg.newuserlevel);
   num(ctx, s, "newuser_flags1", 0);
   num(ctx, s, "newuser_credits", 0);
   num(ctx, s, "newuser_minutes", 0);
   num(ctx, s, "min_password_length", cfg.min_passlength);
   num(ctx, s, "max_password_length", 15);
   str(ctx, s, "date_format", "MM/DD/YY");
   str(ctx, s, "date_separator", "/");
   num(ctx, s, "date_verbal", 0);
   str(ctx, s, "birthdate_format", "MM/DD/YY");
   str(ctx, s, "birthdate_template", "NN/NN/NN");
   num(ctx, s, "pwdays", 0);
   num(ctx, s, "deldays", 0);
   num(ctx, s, "autodel", 0);
   num(ctx, s, "login_settings", 0);
   num(ctx, s, "operator_available", 1);
   str(ctx, s, "guru", "");
   str(ctx, s, "phonenumber_template", "###-###-####");
   num(ctx, s, "max_trash_age", 0);
   num(ctx, s, "mailbox_quota", 0);
   num(ctx, s, "max_msgs_waiting", 0);
   JS_SetPropertyStr(ctx, s, "mqtt_enabled", JS_FALSE);
   JS_SetPropertyStr(ctx, s, "lightbar_sounds", JS_FALSE);
   str(ctx, s, "logs_dir", g_dataDir);
   str(ctx, s, "temp_path", g_dataDir);
#ifdef _WIN32
   str(ctx, s, "cmd_shell", "cmd.exe");
#else
   str(ctx, s, "cmd_shell", "/bin/sh");
#endif
   num(ctx, s, "clock_ticks_per_second", 1000);
   num(ctx, s, "stats_interval", 5);
   time_t t = time(nullptr);
   struct tm lt = *localtime(&t), gt = *gmtime(&t);
   int off = (lt.tm_hour - gt.tm_hour) * 60 + (lt.tm_min - gt.tm_min);
   int dd = lt.tm_yday - gt.tm_yday;
   if(dd == 1 || dd < -1) off += 24 * 60; else if(dd == -1 || dd > 1) off -= 24 * 60;
   num(ctx, s, "tz_offset", off);
   num(ctx, s, "first_node", 1);
}
