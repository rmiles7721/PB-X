/*
 * pbx_js_bbs.cpp - PB-X: the rest of Synchronet's bbs object
 *
 * Synchronet's bbs.* functions are its built-in BBS commands.  Here each
 * one runs the ProBoard menu function that does the same job (the
 * function numbers are the menu editor's), so a script gets ProBoard's
 * screens and prompts in the caller's language:
 *
 *   logoff/logout 9, page_sysop/page_guru 11, list_users 13, user_info 14,
 *   ver/sys_info 8, read_mail/scan_msgs/scan_subs 23, scan_posts 24,
 *   qwk... 25 (quick scan), post_msg/email/netmail 27, list_files 31,
 *   batch_download/send_file 32, upload_file/bulk_upload 33,
 *   view_file 39, scan_dirs 37, whos_online/list_nodes 50,
 *   list_logons 51, edit_user 52, multinode_chat/private_chat 53,
 *   telnet_gate 77, rlogin_gate 78, menu (a text file) 5
 *
 * Functions ProBoard has nothing for answer false (or do nothing); the
 * list is in docs/JAVASCRIPT.md.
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
#include <sys/stat.h>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_js_int.hpp"

#ifdef _WIN32
#  define strcasecmp _stricmp
#else
#  include <strings.h>
#endif

extern int num_menufunctions;
bool pbx_js_can_access_sub(const std::string& code);
int  pbx_js_sub_number(const std::string& code);         /* pbx_js_msg.cpp */
int  pbx_js_dir_number(const std::string& code);         /* pbx_js_files.cpp */
std::string pbx_js_expand_atcodes(const std::string& s); /* pbx_js_atcode.cpp */

static bool callMenu(int fn, const std::string& data)
{
   if(fn < 0 || fn >= num_menufunctions || !menufunctions[fn]) return false;
   std::vector<char> buf(data.begin(), data.end());
   buf.resize(data.size() + 256, 0);           /* the functions may write into it */
   io.flush();
   (*menufunctions[fn])(buf.data());
   return true;
}

#define BFN(name) static JSValue name(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
#define B UNUSED

static std::string arg(JSContext *ctx, int argc, JSValueConst *argv, int i) { return i < argc ? jsStr(ctx, argv[i]) : ""; }

/* the message area for a sub code / number argument ("" = the caller's current one) */
static int subArg(JSContext *ctx, int argc, JSValueConst *argv, int i)
{
   if(i >= argc || JS_IsUndefined(argv[i]) || JS_IsNull(argv[i])) return user.msgArea;
   if(JS_IsNumber(argv[i])) return (int)jsInt(ctx, argv[i], 0) + 1;      /* Synchronet sub index */
   return pbx_js_sub_number(jsStr(ctx, argv[i]));
}

BFN(b_logoff)        { B; return JS_NewBool(ctx, callMenu(9, "")); }
BFN(b_page_sysop)    { B; return JS_NewBool(ctx, callMenu(11, arg(ctx, argc, argv, 0))); }
BFN(b_list_users)    { B; callMenu(13, ""); return JS_NewInt32(ctx, 0); }
BFN(b_user_info)     { B; return JS_NewBool(ctx, callMenu(14, "")); }
BFN(b_ver)           { B; return JS_NewBool(ctx, callMenu(8, "")); }
BFN(b_whos_online)   { B; return JS_NewBool(ctx, callMenu(50, "")); }
BFN(b_list_logons)   { B; return JS_NewBool(ctx, callMenu(51, argc ? std::to_string(jsInt(ctx, argv[0], 10)) : "10")); }
BFN(b_edit_user)     { B; return JS_NewBool(ctx, callMenu(52, "")); }
BFN(b_chat)          { B; return JS_NewBool(ctx, callMenu(53, "")); }
BFN(b_telnet_gate)   { B; return JS_NewBool(ctx, callMenu(77, arg(ctx, argc, argv, 0))); }
BFN(b_rlogin_gate)   { B; return JS_NewBool(ctx, callMenu(78, arg(ctx, argc, argv, 0))); }
BFN(b_list_files)    { B; callMenu(31, ""); return JS_NewInt32(ctx, 0); }
BFN(b_scan_dirs)     { B; return JS_NewBool(ctx, callMenu(37, "")); }
BFN(b_upload)        { B; return JS_NewBool(ctx, callMenu(33, "")); }
BFN(b_download)      { B; return JS_NewBool(ctx, callMenu(32, arg(ctx, argc, argv, 0))); }
BFN(b_view_file)     { B; return JS_NewBool(ctx, callMenu(39, arg(ctx, argc, argv, 0))); }
BFN(b_usage)         { B; return JS_NewBool(ctx, callMenu(64, "")); }

/* read_mail([which, usernumber, lm_mode]) / scan_subs / scan_msgs([sub]) */
BFN(b_read_mail)     { B; return JS_NewBool(ctx, callMenu(22, "")); }
BFN(b_scan_msgs)     { B; int a = subArg(ctx, argc, argv, 0); return JS_NewBool(ctx, a > 0 && callMenu(23, std::to_string(a))); }
BFN(b_scan_subs)     { B; return JS_NewBool(ctx, callMenu(25, "*")); }
BFN(b_scan_posts)    { B; int a = subArg(ctx, argc, argv, 0); return JS_NewBool(ctx, a > 0 && callMenu(24, std::to_string(a))); }

/* post_msg([sub] [,mode] [,reply_header]) */
BFN(b_post_msg)
{
   B;
   int a = subArg(ctx, argc, argv, 0);
   if(a <= 0) return JS_FALSE;
   std::string data = std::to_string(a);
   if(argc > 2 && JS_IsObject(argv[2]))
   {
      JSValue f = JS_GetPropertyStr(ctx, argv[2], "from"), s = JS_GetPropertyStr(ctx, argv[2], "subject");
      std::string from = jsStr(ctx, f), subj = jsStr(ctx, s);
      JS_FreeValue(ctx, f); JS_FreeValue(ctx, s);
      if(!from.empty()) data += " /T=" + from;
      if(!subj.empty()) data += " /S=" + std::string(strncasecmp(subj.c_str(), "Re:", 3) ? "Re: " : "") + subj;
   }
   return JS_NewBool(ctx, callMenu(27, data));
}

/* email(to_user_number [,mode] [,top] [,subject]) - to the first private local area */
BFN(b_email)
{
   B;
   long n = argc ? (long)jsInt(ctx, argv[0], 0) : 0;
   int a = pbx_js_sub_number("mail");
   if(!a) return JS_FALSE;
   std::string data = std::to_string(a);
   User u;
   if(n == user_recnr + 1) data += std::string(" /T=") + user.name;
   else if(n > 0 && u.read(n - 1)) data += std::string(" /T=") + u.name;
   if(argc > 3) data += " /S=" + jsStr(ctx, argv[3]);
   return JS_NewBool(ctx, callMenu(27, data));
}

/* netmail(address [,subject] [,mode]) - to the first NetMail area */
BFN(b_netmail)
{
   B;
   std::string addr = arg(ctx, argc, argv, 0);
   int net = 0;
   for(int a = 1, high = MsgArea::highAreaNum(); a <= high && !net; a++) { MsgArea ma; if(ma.read(a) && ma.msgKind == MSG_NET) net = a; }
   if(!net) return JS_FALSE;
   std::string data = std::to_string(net);
   size_t at = addr.find('@');
   if(at != std::string::npos) data += " /T=" + addr.substr(0, at) + " /N=" + addr.substr(at + 1);
   else if(!addr.empty()) data += " /T=" + addr;
   if(argc > 1) data += " /S=" + jsStr(ctx, argv[1]);
   return JS_NewBool(ctx, callMenu(27, data));
}

/* menu(name) - show a menu/text file from the text files folder */
BFN(b_menu)
{
   B;
   std::string n = arg(ctx, argc, argv, 0);
   if(n.empty()) return JS_FALSE;
   return JS_NewBool(ctx, callMenu(5, n));
}

BFN(b_menu_exists)
{
   B;
   std::string n = arg(ctx, argc, argv, 0);
   std::string base = slash(hostPath((char *)cfg.txtpath)) + n;
   for(const char *e : { ".ANS", ".ASC", ".AVT", ".RIP", ".ans", ".asc", ".avt", ".rip", "" })
   {
      struct stat st;
      if(stat((base + e).c_str(), &st) == 0) return JS_TRUE;
   }
   return JS_FALSE;
}

BFN(b_finduser)
{
   B;
   std::string n = arg(ctx, argc, argv, 0);
   if(n.empty()) return JS_NewInt32(ctx, 0);
   if(!strcasecmp(n.c_str(), user.name) || (user.alias[0] && !strcasecmp(n.c_str(), user.alias))) return JS_NewInt32(ctx, user_recnr + 1);
   User u;
   if(u.search((char *)n.c_str()) || u.search((char *)n.c_str(), TRUE, FALSE, TRUE)) return JS_NewInt32(ctx, u.record + 1);
   if(u.search((char *)n.c_str(), FALSE, TRUE)) return JS_NewInt32(ctx, u.record + 1);   /* fuzzy */
   return JS_NewInt32(ctx, 0);
}

BFN(b_check_name)
{
   B;
   std::string n = arg(ctx, argc, argv, 0);
   if(n.size() < 2 || n.size() > 35) return JS_FALSE;
   for(char c : n) if((unsigned char)c < 32 || strchr("@#$%^&*;:\"", c)) return JS_FALSE;
   User u;
   return JS_NewBool(ctx, !u.search((char *)n.c_str()));
}

BFN(b_check_realname)
{
   B;
   std::string n = arg(ctx, argc, argv, 0);
   return JS_NewBool(ctx, n.size() >= 2 && n.size() <= 35 && n.find(' ') != std::string::npos);
}

BFN(b_good_password)
{
   B;
   std::string p = arg(ctx, argc, argv, 0);
   if((int)p.size() < (cfg.min_passlength ? cfg.min_passlength : 4)) return JS_NewString(ctx, "Password too short");
   if(!strcasecmp(p.c_str(), user.name) || (user.alias[0] && !strcasecmp(p.c_str(), user.alias))) return JS_NewString(ctx, "Password can't be your name");
   return JS_TRUE;
}

BFN(b_check_filename)
{
   B;
   std::string f = arg(ctx, argc, argv, 0);
   if(f.empty() || f.size() > 64) return JS_FALSE;
   for(char c : f) if((unsigned char)c < 32 || strchr("\\/:*?\"<>|", c)) return JS_FALSE;
   return JS_TRUE;
}

/* trashcan(file, text): true if text is in TEXT\<file>.CAN (Synchronet's
   name / IP / host filters), looked for in the text files folder */
BFN(b_trashcan)
{
   B;
   std::string can = arg(ctx, argc, argv, 0), text = arg(ctx, argc, argv, 1);
   std::string path = slash(hostPath((char *)cfg.txtpath)) + can + ".can";
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) { path = slash(hostPath((char *)cfg.txtpath)) + can + ".CAN"; f = fopen(path.c_str(), "rb"); }
   if(!f) return JS_FALSE;
   char line[512];
   bool hit = false;
   std::string lt = text;
   for(char& c : lt) c = char(tolower((unsigned char)c));
   while(!hit && fgets(line, sizeof line, f))
   {
      std::string l = line;
      while(!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' ')) l.pop_back();
      if(l.empty() || l[0] == ';') continue;
      for(char& c : l) c = char(tolower((unsigned char)c));
      bool sub = !l.empty() && l.back() == '~';
      if(sub) { l.pop_back(); hit = lt.find(l) != std::string::npos; }
      else if(!l.empty() && l.back() == '^') { l.pop_back(); hit = lt.compare(0, l.size(), l) == 0; }
      else hit = lt == l;
   }
   fclose(f);
   return JS_NewBool(ctx, hit);
}

BFN(b_log_key)   { B; std::string k = arg(ctx, argc, argv, 0); LOG(3, (char *)"Key: %s", k.c_str()); return JS_TRUE; }
BFN(b_logline)
{
   B;
   std::string a = arg(ctx, argc, argv, 0), b = arg(ctx, argc, argv, 1);
   std::string t = argc > 1 ? a + " " + b : a;
   if(t.size() > 150) t.resize(150);
   LOG(1, (char *)"%s", t.c_str());
   return JS_TRUE;
}
BFN(b_get_time_left) { B; return JS_NewInt32(ctx, timer.left() * 60); }
BFN(b_expand_atcodes) { B; std::string s = pbx_js_expand_atcodes(arg(ctx, argc, argv, 0)); return JS_NewString(ctx, s.c_str()); }
BFN(b_cmdstr) { B; return JS_NewString(ctx, arg(ctx, argc, argv, 0).c_str()); }
BFN(b_text)   { B; return JS_NewString(ctx, ""); }
BFN(b_true)   { B; return JS_TRUE; }
BFN(b_false)  { B; return JS_FALSE; }
BFN(b_zero)   { B; return JS_NewInt32(ctx, 0); }
BFN(b_null)   { B; return JS_NULL; }
BFN(b_undef)  { B; return JS_UNDEFINED; }

/* get_filespec(): asks for a file name (wildcards allowed), "" = cancelled */
BFN(b_get_filespec)
{
   B;
   rawOut("\r\nFilespec [*.*]: ");
   std::string s;
   for(;;)
   {
      int k = getKey(-1);
      if(k < 0 || k == '\r' || k == '\n') break;
      if(k == 8 || k == 127) { if(!s.empty()) { s.pop_back(); rawOut("\b \b"); } continue; }
      if(k >= 32 && k < 127 && s.size() < 64) { s += char(k); rawOut(std::string(1, char(k))); }
   }
   rawOut("\r\n");
   return JS_NewString(ctx, s.empty() ? "*.*" : s.c_str());
}

/* show_msg_header(header) / show_msg(header [,mode]) - a simple display of a message header object */
static std::string hdrStr(JSContext *ctx, JSValueConst h, const char *n)
{
   JSValue v = JS_GetPropertyStr(ctx, h, n);
   std::string s = (JS_IsUndefined(v) || JS_IsNull(v)) ? "" : jsStr(ctx, v);
   JS_FreeValue(ctx, v);
   return s;
}
BFN(b_show_msg_header)
{
   B;
   if(!argc || !JS_IsObject(argv[0])) return JS_FALSE;
   printCtrlA("\r\n\x01n\x01hSubj : \x01n" + hdrStr(ctx, argv[0], "subject") + "\r\n");
   printCtrlA("\x01hTo   : \x01n" + hdrStr(ctx, argv[0], "to") + "\r\n");
   printCtrlA("\x01hFrom : \x01n" + hdrStr(ctx, argv[0], "from") + "\r\n");
   printCtrlA("\x01hDate : \x01n" + hdrStr(ctx, argv[0], "date") + "\r\n\r\n");
   return JS_TRUE;
}
BFN(b_show_msg)
{
   B;
   if(!argc || !JS_IsObject(argv[0])) return JS_FALSE;
   b_show_msg_header(ctx, this_val, 1, argv);
   std::string body = hdrStr(ctx, argv[0], "body");
   if(!body.empty()) printCtrlA(body);
   return JS_TRUE;
}

/* properties */
BFN(b_get_cursub)      { B; return JS_NewInt32(ctx, user.msgArea > 0 ? user.msgArea - 1 : 0); }
BFN(b_get_curdir)      { B; return JS_NewInt32(ctx, user.fileArea > 0 ? user.fileArea - 1 : 0); }
BFN(b_get_invisible)   { B; return JS_NewBool(ctx, pbx_invisible); }
BFN(b_get_curgrp)      { B; return JS_NewInt32(ctx, user.msgGroup); }
BFN(b_get_curlib)      { B; return JS_NewInt32(ctx, user.fileGroup); }
BFN(b_get_cursub_code)
{
   B;
   JSValue g = JS_GetGlobalObject(ctx);
   JSValue ma = JS_GetPropertyStr(ctx, g, "msg_area");
   JSValue sub = JS_GetPropertyStr(ctx, ma, "sub");
   std::string code;
   JSPropertyEnum *props = nullptr;
   uint32_t cnt = 0;
   if(JS_GetOwnPropertyNames(ctx, &props, &cnt, sub, JS_GPN_STRING_MASK) == 0)
   {
      for(uint32_t i = 0; i < cnt; i++)
      {
         JSValue so = JS_GetProperty(ctx, sub, props[i].atom);
         JSValue nv = JS_GetPropertyStr(ctx, so, "number");
         if(code.empty() && jsInt(ctx, nv, -1) == user.msgArea) { const char *k = JS_AtomToCString(ctx, props[i].atom); code = k ? k : ""; if(k) JS_FreeCString(ctx, k); }
         JS_FreeValue(ctx, nv); JS_FreeValue(ctx, so);
         JS_FreeAtom(ctx, props[i].atom);
      }
      js_free(ctx, props);
   }
   JS_FreeValue(ctx, sub); JS_FreeValue(ctx, ma); JS_FreeValue(ctx, g);
   return JS_NewString(ctx, code.c_str());
}
BFN(b_get_connection)  { B; return JS_NewString(ctx, io.baud ? "Telnet" : "Local"); }
BFN(b_get_client_name) { B; return JS_NewString(ctx, pbx_session_console ? pbx_session_console->peerAddress().c_str() : "localhost"); }
BFN(b_get_node_useron) { B; return JS_NewInt32(ctx, user_recnr + 1); }
BFN(b_get_logon_time)  { B; return JS_NewFloat64(ctx, double(time(nullptr) - timer.online() * 60)); }
BFN(b_get_first_node)  { B; return JS_NewInt32(ctx, 1); }
BFN(b_get_last_node)   { B; return JS_NewInt32(ctx, cfg.numnodes); }
BFN(b_get_newfiletime) { B; struct tm tm = {}; tm.tm_mday = user.lastNewFilesCheck.day(); tm.tm_mon = user.lastNewFilesCheck.month() - 1; tm.tm_year = user.lastNewFilesCheck.year() - 1900; tm.tm_isdst = -1; return JS_NewFloat64(ctx, user.lastNewFilesCheck.day() ? double(mktime(&tm)) : 0); }

void pbx_js_extend_bbs(JSContext *ctx, JSValue b)
{
   struct { const char *n; JSCFunction *f; int a; } fns[] = {
      { "logoff", b_logoff, 1 }, { "logout", b_logoff, 0 }, { "page_sysop", b_page_sysop, 1 }, { "page_guru", b_false, 0 },
      { "list_users", b_list_users, 1 }, { "user_info", b_user_info, 0 }, { "ver", b_ver, 0 }, { "sys_info", b_ver, 0 },
      { "whos_online", b_whos_online, 0 }, { "list_nodes", b_whos_online, 0 }, { "list_logons", b_list_logons, 1 },
      { "edit_user", b_edit_user, 1 }, { "change_user", b_edit_user, 0 }, { "multinode_chat", b_chat, 1 }, { "private_chat", b_chat, 0 },
      { "telnet_gate", b_telnet_gate, 2 }, { "rlogin_gate", b_rlogin_gate, 2 },
      { "list_files", b_list_files, 3 }, { "scan_dirs", b_scan_dirs, 1 }, { "upload_file", b_upload, 1 }, { "bulk_upload", b_upload, 0 },
      { "batch_upload", b_upload, 0 }, { "batch_download", b_download, 0 }, { "send_file", b_download, 1 }, { "receive_file", b_upload, 1 },
      { "view_file", b_view_file, 1 }, { "sys_stats", b_usage, 0 }, { "node_stats", b_usage, 0 },
      { "read_mail", b_read_mail, 3 }, { "scan_msgs", b_scan_msgs, 3 }, { "scan_subs", b_scan_subs, 2 }, { "scan_posts", b_scan_posts, 1 },
      { "post_msg", b_post_msg, 3 }, { "email", b_email, 4 }, { "netmail", b_netmail, 3 },
      { "menu", b_menu, 1 }, { "menu_exists", b_menu_exists, 1 }, { "finduser", b_finduser, 1 }, { "matchuserdata", b_zero, 2 },
      { "check_name", b_check_name, 1 }, { "check_realname", b_check_realname, 1 }, { "good_password", b_good_password, 1 },
      { "check_password", b_good_password, 1 }, { "check_filename", b_check_filename, 1 }, { "check_syspass", b_false, 0 },
      { "trashcan", b_trashcan, 2 }, { "log_key", b_log_key, 1 }, { "logline", b_logline, 2 }, { "get_time_left", b_get_time_left, 0 },
      { "expand_atcodes", b_expand_atcodes, 1 }, { "cmdstr", b_cmdstr, 1 }, { "text", b_text, 1 }, { "load_text", b_true, 1 },
      { "load_user_text", b_true, 0 }, { "revert_text", b_true, 1 }, { "replace_text", b_true, 2 }, { "get_filespec", b_get_filespec, 0 },
      { "show_msg", b_show_msg, 2 }, { "show_msg_header", b_show_msg_header, 2 },
      /* nothing like these in ProBoard (see docs/JAVASCRIPT.md) */
      { "auto_msg", b_false, 0 }, { "batch_add_file", b_false, 1 }, { "batch_add_list", b_false, 1 }, { "batch_clear", b_false, 0 },
      { "batch_dnload_list", b_null, 0 }, { "batch_menu", b_false, 0 }, { "batch_remove", b_false, 1 }, { "batch_sort", b_false, 0 },
      { "can_view_file", b_true, 1 }, { "cfg_msg_ptrs", b_false, 0 }, { "cfg_msg_scan", b_false, 0 }, { "change_msg_attr", b_zero, 1 },
      { "chat_sec", b_chat, 0 }, { "dir_info", b_false, 0 }, { "download_msg_attachments", b_false, 0 }, { "edit_msg", b_false, 0 },
      { "email_sec", b_read_mail, 0 }, { "exec_mod", b_false, 1 }, { "exec_xtrn", b_false, 1 }, { "export_filelist", b_zero, 2 },
      { "forward_msg", b_false, 2 }, { "get_archive_formats", b_null, 0 }, { "get_newscantime", b_zero, 0 },
      { "get_node_message", b_false, 0 }, { "get_telegram", b_null, 0 }, { "list_file_info", b_zero, 2 }, { "list_msgs", b_zero, 1 },
      { "login", b_false, 2 }, { "logon", b_false, 0 }, { "move_file", b_false, 2 }, { "newuser", b_false, 0 },
      { "private_message", b_false, 0 }, { "put_node_message", b_false, 2 }, { "put_telegram", b_false, 2 },
      { "qwk_download", b_false, 0 }, { "qwk_sec", b_false, 0 }, { "qwk_upload", b_false, 0 }, { "reinit_msg_ptrs", b_true, 0 },
      { "reload_msg_scan", b_true, 0 }, { "remove_file", b_false, 1 }, { "save_msg_scan", b_true, 0 }, { "select_editor", b_false, 0 },
      { "select_node", b_zero, 1 }, { "select_shell", b_false, 0 }, { "select_user", b_zero, 0 }, { "spy", b_false, 1 },
      { "sub_info", b_false, 0 }, { "temp_xfer", b_false, 0 }, { "text_sec", b_false, 0 }, { "time_bank", b_false, 0 },
{ "user_config", b_false, 0 }, { "user_event", b_zero, 1 }, { "user_sync", b_true, 0 },
      { "view_file_info", b_zero, 2 }, { "xfer_policy", b_false, 0 }, { "xfer_prot_menu", b_null, 1 }, { "xtrn_sec", b_false, 1 },
      { "node_sync", b_true, 0 }, { "bulk_mail", b_false, 0 },
   };
   for(auto& f : fns) fn(ctx, b, f.n, f.f, f.a);
   getset(ctx, b, "cursub", b_get_cursub, nullptr);
   getset(ctx, b, "curdir", b_get_curdir, nullptr);
   getset(ctx, b, "pbx_invisible", b_get_invisible, nullptr);      /* PB-X: invisible logon: a script that tells others about the caller should not */
   getset(ctx, b, "curgrp", b_get_curgrp, nullptr);
   getset(ctx, b, "curlib", b_get_curlib, nullptr);
   getset(ctx, b, "cursub_code", b_get_cursub_code, nullptr);
   getset(ctx, b, "connection", b_get_connection, nullptr);
   getset(ctx, b, "client_name", b_get_client_name, nullptr);
   getset(ctx, b, "node_useron", b_get_node_useron, nullptr);
   getset(ctx, b, "logon_time", b_get_logon_time, nullptr);
   getset(ctx, b, "start_time", b_get_logon_time, nullptr);
   getset(ctx, b, "answer_time", b_get_logon_time, nullptr);
   getset(ctx, b, "first_node", b_get_first_node, nullptr);
   getset(ctx, b, "last_node", b_get_last_node, nullptr);
   getset(ctx, b, "new_file_time", b_get_newfiletime, nullptr);
   getset(ctx, b, "last_new_file_time", b_get_newfiletime, nullptr);
   static const char *zeroProps[] = {
      "startup_options", "logon_number", "event_time", "node_settings", "node_status", "node_errors", "node_connection",
      "node_misc", "node_aux", "node_extaux", "node_val_user", "logon_ulb", "logon_dlb", "logon_uls", "logon_dls",
      "logon_posts", "logon_emails", "logon_fbacks", "posts_read", "errorlevel", "download_cps", "batch_upload_total",
      "batch_dnload_total", "batch_dnload_bytes", "batch_dnload_cost", "batch_dnload_time", "msghdr_top_of_screen",
      "smb_group_number", "smb_sub_number", "smb_attr", "smb_last_msg", "smb_total_msgs", "smb_msgs", "smb_curmsg",
      "msg_attr", "msg_auxattr", "msg_netattr", "msg_offset", "msg_number", "msg_expiration", "msg_forwarded",
      "msg_thread_id", "msg_thread_back", "msg_thread_orig", "msg_thread_next", "msg_thread_first", "msg_delivery_attempts",
      "msg_date", "msg_timezone", "msg_date_imported", "file_dir_number", "file_attr", "file_date", "file_size",
      "file_credits", "file_upload_date", "file_download_date", "file_download_count",
   };
   for(const char *z : zeroProps) num(ctx, b, z, 0);
   static const char *emptyProps[] = {
      "event_code", "menu_dir", "menu_file", "curdir_code", "rlogin_name", "rlogin_password", "rlogin_terminal",
      "smb_group", "smb_group_desc", "smb_sub", "smb_sub_desc", "smb_sub_code", "msg_to", "msg_to_ext", "msg_to_net",
      "msg_to_agent", "msg_from", "msg_from_ext", "msg_from_net", "msg_from_bbsid", "msg_from_agent", "msg_replyto",
      "msg_replyto_ext", "msg_replyto_net", "msg_replyto_agent", "msg_subject", "msg_id", "msg_reply_id",
      "file_name", "file_description", "file_uploader", "command_str", "optext",
   };
   for(const char *e : emptyProps) str(ctx, b, e, "");
   num(ctx, b, "main_cmds", 0);
   num(ctx, b, "file_cmds", 0);
}
