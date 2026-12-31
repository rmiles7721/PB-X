/*
 * pbx_js_msg.cpp - PB-X: msg_area and the MsgBase class for JavaScript
 *
 * Synchronet's message model on top of ProBoard's message areas
 * (MESSAGES.PB, groups in MGROUPS.PB) and its Hudson / Squish / JAM / *.MSG
 * bases (the node's own Message / MsgArea code does the reading and
 * writing, as the message reader and editor do).
 *
 *   msg_area.grp_list[]   one group per MGROUPS.PB group that has areas,
 *                         plus "Main" (number 0) for areas in no group or
 *                         in all groups.  An area belongs to its first group.
 *   msg_area.sub[code]    every area; code = its EchoMail tag / data name
 *                         in lower case (spaces -> _), else "area<n>"
 *   msg_area.grp[name]    the groups by name
 *   new MsgBase(code)     code from msg_area.sub, "mail" (the first private
 *                         local area) or a number "1".."<n>" (area number)
 *
 * Message numbers are ProBoard's; "offsets" count the messages that exist
 * (0 = the first).  Polls, votes and MIME parts aren't in ProBoard's bases:
 * those functions answer false / null.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_MsgBase
#include <string>
#include <vector>
#include <map>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include "proboard.hpp"
#include "pbx_js_int.hpp"

#ifdef _WIN32
#  define strcasecmp _stricmp
#else
#  include <strings.h>
#endif

long post_message(char *from, char *to, char *subj, int area, int pvt);
long post_netmail_message(char *from, char *to, char *subj, int area, int zone, int net, int node, int point,
                          bool crash, bool attach, bool kill);

/* Synchronet values (smbdefs.h) */
enum { SMSG_PRIVATE = 1, SMSG_READ = 2, SMSG_PERMANENT = 4, SMSG_LOCKED = 8, SMSG_DELETE = 16, SMSG_KILLREAD = 64,
       SMSG_REPLIED = 512 };
enum { SNET_LOCAL = 1, SNET_INTRANSIT = 2, SNET_SENT = 4, SNET_KILLSENT = 8, SNET_HOLD = 32, SNET_CRASH = 64,
       SNET_IMMEDIATE = 128, SNET_DIRECT = 256 };
enum { NET_NONE = 0, NET_FIDO = 2, NET_QWK = 4, NET_INTERNET = 5 };
/* Synchronet sub settings (scfgdefs.h) */
enum { SUB_PRIV = 1 << 1, SUB_PONLY = 1 << 2, SUB_FIDO = 1 << 9, SUB_QNET = 1 << 7, SUB_INET = 1 << 8 };

/* ------------------------------------------------------------------ */
/* the areas                                                           */
/* ------------------------------------------------------------------ */

struct AreaInfo { int num; std::string code, name, tag; int group; };
static std::vector<AreaInfo> g_areas;
static std::vector<std::pair<int, std::string>> g_groups;     /* number, name (0 = Main) */

static std::string groupName(int g)
{
   if(g == 0) return "Main";
   File f(FileName(syspath, "MGROUPS.PB"));
   if(!f.opened()) return "Group " + std::to_string(g);
   AreaGroup ag;
   f.seek(long(g - 1) * sizeof(AreaGroup));
   if(f.read(&ag, sizeof ag) != sizeof ag || !ag.name[0]) return "Group " + std::to_string(g);
   std::string n = ag.name;
   while(!n.empty() && n.back() == ' ') n.pop_back();
   return n;
}

static void loadAreas()
{
   g_areas.clear();
   g_groups.clear();
   std::map<std::string, int> used;
   std::map<int, bool> haveGroup;
   int high = MsgArea::highAreaNum();
   for(int a = 1; a <= high; a++)
   {
      MsgArea ma;
      if(!ma.read(a)) continue;
      AreaInfo ai;
      ai.num = a;
      ai.name = ma.name;
      ai.tag = ma.tag;
      while(!ai.tag.empty() && ai.tag.back() == ' ') ai.tag.pop_back();
      std::string c;
      for(char ch : ai.tag) c += ch == ' ' ? '_' : char(tolower((unsigned char)ch));
      if(c.empty() || used.count(c)) c = "area" + std::to_string(a);
      used[c] = a;
      ai.code = c;
      ai.group = (!ma.allGroups && ma.groups[0]) ? ma.groups[0] : 0;
      haveGroup[ai.group] = true;
      g_areas.push_back(ai);
   }
   for(auto& g : haveGroup) g_groups.push_back({ g.first, groupName(g.first) });
}

static int areaByCode(const std::string& code)
{
   if(g_areas.empty()) loadAreas();
   std::string c;
   for(char ch : code) c += char(tolower((unsigned char)ch));
   if(c == "mail")
   {
      for(const AreaInfo& ai : g_areas)
      {
         MsgArea ma;
         if(ma.read(ai.num) && ma.msgKind == MSG_LOCAL && ma.msgType == MSG_PVT) return ai.num;
      }
      return 0;
   }
   for(const AreaInfo& ai : g_areas) if(ai.code == c) return ai.num;
   if(!c.empty() && strspn(c.c_str(), "0123456789") == c.size())
   {
      int n = atoi(c.c_str());
      for(const AreaInfo& ai : g_areas) if(ai.num == n) return n;
   }
   return 0;
}

static const AreaInfo *areaInfo(int num)
{
   if(g_areas.empty()) loadAreas();
   for(const AreaInfo& ai : g_areas) if(ai.num == num) return &ai;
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

static JSValue subObject(JSContext *ctx, const AreaInfo& ai, int index, int grpIndex)
{
   MsgArea ma;
   ma.read(ai.num);
   JSValue o = JS_NewObject(ctx);
   num(ctx, o, "index", index);
   num(ctx, o, "grp_index", grpIndex);
   num(ctx, o, "number", ai.num);
   num(ctx, o, "grp_number", ai.group);
   str(ctx, o, "grp_name", groupName(ai.group));
   str(ctx, o, "code", ai.code);
   str(ctx, o, "name", ai.name);
   str(ctx, o, "description", ai.name);
   str(ctx, o, "qwk_name", ma.qwkname[0] ? std::string(ma.qwkname) : ai.name.substr(0, 10));
   str(ctx, o, "area_tag", ai.tag);
   str(ctx, o, "newsgroup", ma.msgKind == MSG_NEWS ? ai.tag : "");
   str(ctx, o, "ars", arsOf(ma.readLevel, ma.readFlags));
   str(ctx, o, "read_ars", arsOf(ma.readLevel, ma.readFlags));
   str(ctx, o, "post_ars", arsOf(ma.writeLevel, ma.writeFlags));
   str(ctx, o, "operator_ars", arsOf(ma.sysopLevel, ma.sysopFlags));
   str(ctx, o, "moderated_ars", "");
   str(ctx, o, "data_dir", ma.path);
   str(ctx, o, "fidonet_origin", ma.origin);
   str(ctx, o, "qwknet_tagline", "");
   int settings = 0;
   if(ma.msgType == MSG_PVT) settings |= SUB_PRIV | SUB_PONLY;
   if(ma.msgType == MSG_BOTH) settings |= SUB_PRIV;
   if(ma.msgKind == MSG_ECHO || ma.msgKind == MSG_PVTECHO || ma.msgKind == MSG_NET) settings |= SUB_FIDO;
   if(ma.msgKind == MSG_QWK) settings |= SUB_QNET;
   if(ma.msgKind == MSG_NEWS) settings |= SUB_INET;
   num(ctx, o, "settings", settings);
   num(ctx, o, "ptridx", ai.num - 1);
   num(ctx, o, "max_msgs", ma.maxMsgs);
   num(ctx, o, "max_age", ma.msgKillDays);
   bool rd = check_access(ma.readLevel, ma.readFlags, ma.readFlagsNot) || ma.sysopAccess();
   bool wr = check_access(ma.writeLevel, ma.writeFlags, ma.writeFlagsNot) || ma.sysopAccess();
   JS_SetPropertyStr(ctx, o, "can_access", JS_NewBool(ctx, rd));
   JS_SetPropertyStr(ctx, o, "can_read", JS_NewBool(ctx, rd));
   JS_SetPropertyStr(ctx, o, "can_post", JS_NewBool(ctx, wr));
   JS_SetPropertyStr(ctx, o, "is_operator", JS_NewBool(ctx, ma.sysopAccess()));
   JS_SetPropertyStr(ctx, o, "is_moderated", JS_FALSE);
   long lr = ma.lastRead(user_recnr);
   num(ctx, o, "scan_ptr", lr);
   num(ctx, o, "last_read", lr);
   num(ctx, o, "scan_cfg", 1);
   num(ctx, o, "posts", ma.numMsgs());
   return o;
}

static JSValue build_msg_area(JSContext *ctx)
{
   loadAreas();
   JSValue ma = JS_NewObject(ctx);
   JSValue grpList = JS_NewArray(ctx), subMap = JS_NewObject(ctx), grpMap = JS_NewObject(ctx);
   int gi = 0, si = 0;
   for(auto& gr : g_groups)
   {
      JSValue go = JS_NewObject(ctx);
      num(ctx, go, "index", gi);
      num(ctx, go, "number", gr.first);
      str(ctx, go, "name", gr.second);
      str(ctx, go, "description", gr.second);
      str(ctx, go, "ars", "");
      JS_SetPropertyStr(ctx, go, "can_access", JS_TRUE);
      str(ctx, go, "code_prefix", "");
      JSValue subs = JS_NewArray(ctx);
      int k = 0;
      for(const AreaInfo& ai : g_areas)
      {
         if(ai.group != gr.first) continue;
         JSValue so = subObject(ctx, ai, si, gi);
         num(ctx, so, "index", k);              /* index within the group, as Synchronet */
         JS_SetPropertyUint32(ctx, subs, uint32_t(k++), JS_DupValue(ctx, so));
         JS_SetPropertyStr(ctx, subMap, ai.code.c_str(), so);
         si++;
      }
      JS_SetPropertyStr(ctx, go, "sub_list", subs);
      JS_SetPropertyStr(ctx, grpMap, gr.second.c_str(), JS_DupValue(ctx, go));
      JS_SetPropertyUint32(ctx, grpList, uint32_t(gi++), go);
   }
   JS_SetPropertyStr(ctx, ma, "grp_list", grpList);
   JS_SetPropertyStr(ctx, ma, "sub", subMap);
   JS_SetPropertyStr(ctx, ma, "grp", grpMap);
   num(ctx, ma, "settings", 0);
   num(ctx, ma, "fido_netmail_settings", 0);
   num(ctx, ma, "inet_netmail_settings", 0);
   num(ctx, ma, "fido_netmail_cost", 0);
   num(ctx, ma, "inet_netmail_cost", 0);
   return ma;
}

/* built when a script looks at it the first time, in place of this getter: it opens
   every area, and with 1,500 of them each door took ten seconds to start (12-24) */
static JSValue msg_area_getter(JSContext *ctx, JSValueConst this_val, int, JSValueConst *)
{
   JSValue v = build_msg_area(ctx);
   JSAtom a = JS_NewAtom(ctx, "msg_area");
   JSValue g = JS_GetGlobalObject(ctx);
   (void)this_val;
   JS_DefinePropertyValue(ctx, g, a, JS_DupValue(ctx, v), JS_PROP_C_W_E);
   JS_FreeValue(ctx, g);
   JS_FreeAtom(ctx, a);
   return v;
}

void pbx_js_define_areas(JSContext *ctx, JSValue g)
{
   g_areas.clear();
   JSAtom a = JS_NewAtom(ctx, "msg_area");
   JS_DefinePropertyGetSet(ctx, g, a, JS_NewCFunction(ctx, msg_area_getter, "msg_area", 0), JS_UNDEFINED, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
   JS_FreeAtom(ctx, a);
}

/* ------------------------------------------------------------------ */
/* MsgBase                                                             */
/* ------------------------------------------------------------------ */

static JSClassID g_mbClass = 0;

struct JsMsgBase
{
   std::string code;
   int area = 0;
   bool isOpen = false;
   std::string error;
   std::vector<long> nums;              /* the messages that exist, in order */
   void scan()
   {
      nums.clear();
      if(!area) return;
      Message m;
      if(!m.setArea(area)) return;
      long n = m.msgArea->lowMsg();
      if(n < 1) n = 1;
      long high = m.msgArea->highMsg();
      for(int guard = 0; n <= high && guard < 1000000; guard++)
      {
         long got = m.msgBase()->readMsg(m, n);
         if(got < 1) break;
         if(got < n) { n++; continue; }          /* (a base that answers with an older one) */
         if(got > high) break;
         nums.push_back(got);                      /* (Squish: its UMSGIDs, which don't change) */
         n = got + 1;
      }
   }
};

static void mbFinalizer(JSRuntime *, JSValue v)
{
   delete (JsMsgBase *)JS_GetOpaque(v, g_mbClass);
}

static JsMsgBase *thisMb(JSContext *ctx, JSValueConst t) { return (JsMsgBase *)JS_GetOpaque2(ctx, t, g_mbClass); }

static JSValue mbCtor(JSContext *ctx, JSValueConst newTarget, int argc, JSValueConst *argv)
{
   JSValue proto = JS_GetPropertyStr(ctx, newTarget, "prototype");
   JSValue obj = JS_NewObjectProtoClass(ctx, proto, g_mbClass);
   JS_FreeValue(ctx, proto);
   JsMsgBase *mb = new JsMsgBase;
   mb->code = argc ? jsStr(ctx, argv[0]) : "";
   JS_SetOpaque(obj, mb);
   return obj;
}

#define MBFN(name) static JSValue name(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
#define MB  JsMsgBase *mb = thisMb(ctx, this_val); if(!mb) return JS_EXCEPTION; (void)argc; (void)argv

MBFN(mb_open)
{
   MB;
   mb->area = areaByCode(mb->code);
   if(!mb->area) { mb->error = "no such message area: " + mb->code; return JS_FALSE; }
   mb->isOpen = true;
   mb->error.clear();
   mb->scan();
   return JS_TRUE;
}

MBFN(mb_close) { MB; mb->isOpen = false; mb->nums.clear(); return JS_TRUE; }

/* [by_offset,] number|offset -> a message number (0 = none) */
static long pickNumber(JSContext *ctx, JsMsgBase *mb, int argc, JSValueConst *argv, int& next)
{
   bool byOffset = false;
   next = 0;
   if(argc > 0 && JS_IsBool(argv[0])) { byOffset = jsBool(ctx, argv[0]); next = 1; }
   if(next >= argc) return 0;
   JSValueConst v = argv[next++];
   if(JS_IsString(v))                   /* a message id "<num.area@...>" or a number in a string */
   {
      std::string s = jsStr(ctx, v);
      return atol(s.c_str() + strspn(s.c_str(), "<"));
   }
   long n = (long)jsInt(ctx, v, -1);
   if(byOffset)
   {
      if(n < 0 || n >= (long)mb->nums.size()) return 0;
      return mb->nums[size_t(n)];
   }
   return n;
}

static long offsetOf(JsMsgBase *mb, long number)
{
   for(size_t i = 0; i < mb->nums.size(); i++) if(mb->nums[i] == number) return long(i);
   return -1;
}

/* the message number scripts see: ProBoard's own (for Squish its UMSGID,
   which is what the node's Squish code numbers messages by) */
static long synNum(Message& m)
{
   return m.msgArea && m.msgArea->msgBaseType == MSGBASE_SQUISH ? long(m.id) : m.num;
}

static bool readMsg(JsMsgBase *mb, Message& m, long number)
{
   if(!mb->isOpen || number < 1) return false;
   return m.read(number, mb->area);
}

static std::string faddr(int z, int n, int f, int p)
{
   if(!z && !n && !f) return "";
   char b[48];
   if(p) snprintf(b, sizeof b, "%d:%d/%d.%d", z, n, f, p);
   else  snprintf(b, sizeof b, "%d:%d/%d", z, n, f);
   return b;
}

static time_t msgTime(const Date& d, const Time& t)
{
   struct tm tm = {};
   tm.tm_mday = d.day(); tm.tm_mon = d.month() - 1; tm.tm_year = d.year() - 1900;
   tm.tm_hour = t.hour(); tm.tm_min = t.minute(); tm.tm_sec = t.seconds();
   tm.tm_isdst = -1;
   if(!d.day()) return 0;
   return mktime(&tm);
}

static int zoneMinutes(time_t t)
{
   struct tm lt = *localtime(&t);
#ifdef _WIN32
   struct tm gt = *gmtime(&t);
   int diff = (lt.tm_hour - gt.tm_hour) * 60 + (lt.tm_min - gt.tm_min);
   int dd = lt.tm_yday - gt.tm_yday;
   if(dd == 1 || dd < -1) diff += 24 * 60; else if(dd == -1 || dd > 1) diff -= 24 * 60;
   return diff;
#else
   return int(lt.tm_gmtoff / 60);
#endif
}

static std::string rfcDate(time_t t)
{
   if(!t) return "";
   char b[64];
   strftime(b, sizeof b, "%a, %d %b %Y %H:%M:%S", localtime(&t));
   int z = zoneMinutes(t);
   char zs[16];
   snprintf(zs, sizeof zs, " %c%02d%02d", z < 0 ? '-' : '+', abs(z) / 60, abs(z) % 60);
   return std::string(b) + zs;
}

static JSValue headerObject(JSContext *ctx, JsMsgBase *mb, Message& m)
{
   JSValue h = JS_NewObject(ctx);
   long sn = synNum(m);
   num(ctx, h, "number", sn);
   num(ctx, h, "offset", offsetOf(mb, sn));
   str(ctx, h, "to", m.to);
   str(ctx, h, "from", m.from);
   str(ctx, h, "subject", m.subj);
   char id[64];
   snprintf(id, sizeof id, "<%ld.%s@pbx>", sn, mb->code.c_str());
   str(ctx, h, "id", id);
   if(m.prev) { snprintf(id, sizeof id, "<%ld.%s@pbx>", m.prev, mb->code.c_str()); str(ctx, h, "reply_id", id); }
   /* to_ext / from_ext: user numbers of local users (looked up once per name) */
   static std::map<std::string, long> userNums;
   for(int k = 0; k < 2; k++)
   {
      std::string nm = k ? m.from : m.to;
      if(nm.empty()) continue;
      auto it = userNums.find(nm);
      if(it == userNums.end())
      {
         User u;
         long r = u.search((char *)nm.c_str()) ? u.record + 1 : 0;
         it = userNums.insert({ nm, r }).first;
      }
      if(it->second) num(ctx, h, k ? "from_ext" : "to_ext", it->second);
   }
   bool net = m.msgArea && (m.msgArea->msgKind == MSG_NET || m.msgArea->msgKind == MSG_ECHO || m.msgArea->msgKind == MSG_PVTECHO);
   std::string to = faddr(m.destZone, m.destNet, m.destNode, m.destPoint), from = faddr(m.origZone, m.origNet, m.origNode, m.origPoint);
   if(net && !to.empty())   { num(ctx, h, "to_net_type", NET_FIDO);   str(ctx, h, "to_net_addr", to); }
   else num(ctx, h, "to_net_type", NET_NONE);
   if(net && !from.empty()) { num(ctx, h, "from_net_type", NET_FIDO); str(ctx, h, "from_net_addr", from); }
   else num(ctx, h, "from_net_type", NET_NONE);
   int attr = 0, netattr = 0;
   if(m.attr & MSGATTR_PRIVATE)  attr |= SMSG_PRIVATE;
   if(m.attr & MSGATTR_RECEIVED) attr |= SMSG_READ;
   if(m.attr & MSGATTR_DELETED)  attr |= SMSG_DELETE;
   if(m.attr & MSGATTR_LOCKED)   attr |= SMSG_PERMANENT;
   if(m.attr & MSGATTR_LOCAL)    netattr |= SNET_LOCAL;
   if(m.attr & MSGATTR_TRANSIT)  netattr |= SNET_INTRANSIT;
   if(m.attr & MSGATTR_SENT)     netattr |= SNET_SENT;
   if(m.attr & MSGATTR_KILL)     netattr |= SNET_KILLSENT;
   if(m.attr & MSGATTR_HOLD)     netattr |= SNET_HOLD;
   if(m.attr & MSGATTR_CRASH)    netattr |= SNET_CRASH;
   if(m.attr & MSGATTR_IMMEDIATE) netattr |= SNET_IMMEDIATE;
   if(m.attr & MSGATTR_DIRECT)   netattr |= SNET_DIRECT;
   num(ctx, h, "attr", attr);
   num(ctx, h, "auxattr", 0);
   num(ctx, h, "netattr", netattr);
   time_t w = msgTime(m.postDate, m.postTime), r = msgTime(m.recvDate, m.recvTime);
   num(ctx, h, "when_written_time", double(w));
   num(ctx, h, "when_written_zone", 0);
   num(ctx, h, "when_written_zone_offset", zoneMinutes(w ? w : time(nullptr)));
   num(ctx, h, "when_imported_time", double(r ? r : w));
   num(ctx, h, "when_imported_zone", 0);
   num(ctx, h, "when_imported_zone_offset", zoneMinutes(w ? w : time(nullptr)));
   str(ctx, h, "date", rfcDate(w));
   num(ctx, h, "thread_back", m.prev);
   num(ctx, h, "thread_next", m.next);
   num(ctx, h, "thread_first", 0);
   num(ctx, h, "thread_id", 0);
   num(ctx, h, "cost", m.cost);
   num(ctx, h, "type", 0);
   num(ctx, h, "upvotes", 0);
   num(ctx, h, "downvotes", 0);
   num(ctx, h, "total_votes", 0);
   num(ctx, h, "priority", 0);
   return h;
}

/* the text of a message: lines end in CR LF; kludge lines (^A) left out */
static std::string msgText(Message& m, bool keepKludges = false)
{
   std::string raw;
   char buf[2048];
   long off = 0;
   for(;;)
   {
      word n = m.readText(buf, off, sizeof buf - 1);
      if(!n) break;
      raw.append(buf, n);
      off += n;
      if(n < sizeof buf - 1 && raw.size() > 0) { /* short read: probably the end */ }
      if(off > 4L * 1024 * 1024) break;
   }
   size_t z = raw.find('\0');
   if(z != std::string::npos) raw.resize(z);
   std::string out, line;
   auto endLine = [&]() {
      if(!keepKludges && !line.empty() && line[0] == 1) { line.clear(); return; }
      out += line; out += "\r\n"; line.clear();
   };
   for(size_t i = 0; i < raw.size(); i++)
   {
      unsigned char c = (unsigned char)raw[i];
      if(c == '\r') { endLine(); if(i + 1 < raw.size() && raw[i + 1] == '\n') i++; continue; }
      if(c == '\n') { endLine(); continue; }
      if(c == 0x8D) continue;                    /* soft return */
      line += char(c);
   }
   if(!line.empty()) endLine();
   return out;
}

MBFN(mb_get_msg_header)
{
   MB;
   int next;
   long n = pickNumber(ctx, mb, argc, argv, next);
   Message m;
   if(!readMsg(mb, m, n)) return JS_NULL;
   return headerObject(ctx, mb, m);
}

MBFN(mb_get_msg_body)
{
   MB;
   int next;
   long n = pickNumber(ctx, mb, argc, argv, next);
   bool strip = next < argc && jsBool(ctx, argv[next]);
   Message m;
   if(!readMsg(mb, m, n)) return JS_NULL;
   std::string t = msgText(m);
   if(strip)
   {
      std::string o;
      for(size_t i = 0; i < t.size(); i++) { if(t[i] == 1 && i + 1 < t.size()) { i++; continue; } o += t[i]; }
      t = o;
   }
   return JS_NewStringLen(ctx, t.data(), t.size());
}

MBFN(mb_get_msg_tail) { MB; return JS_NewString(ctx, ""); }

static JSValue indexObject(JSContext *ctx, JsMsgBase *mb, Message& m)
{
   JSValue o = JS_NewObject(ctx);
   long sn = synNum(m);
   num(ctx, o, "number", sn);
   num(ctx, o, "offset", offsetOf(mb, sn));
   int attr = 0;
   if(m.attr & MSGATTR_PRIVATE)  attr |= SMSG_PRIVATE;
   if(m.attr & MSGATTR_RECEIVED) attr |= SMSG_READ;
   if(m.attr & MSGATTR_DELETED)  attr |= SMSG_DELETE;
   num(ctx, o, "attr", attr);
   num(ctx, o, "time", double(msgTime(m.postDate, m.postTime)));
   str(ctx, o, "to", m.to);
   str(ctx, o, "from", m.from);
   str(ctx, o, "subject", m.subj);
   num(ctx, o, "votes", 0);
   num(ctx, o, "type", 0);
   return o;
}

MBFN(mb_get_msg_index)
{
   MB;
   int next;
   long n = pickNumber(ctx, mb, argc, argv, next);
   Message m;
   if(!readMsg(mb, m, n)) return JS_NULL;
   return indexObject(ctx, mb, m);
}

MBFN(mb_get_index)
{
   MB;
   if(!mb->isOpen) return JS_NULL;
   JSValue a = JS_NewArray(ctx);
   uint32_t k = 0;
   for(long n : mb->nums)
   {
      Message m;
      if(readMsg(mb, m, n)) JS_SetPropertyUint32(ctx, a, k++, indexObject(ctx, mb, m));
   }
   return a;
}

MBFN(mb_get_all_msg_headers)
{
   MB;
   if(!mb->isOpen) return JS_NULL;
   JSValue o = JS_NewObject(ctx);
   for(long n : mb->nums)
   {
      Message m;
      if(readMsg(mb, m, n)) JS_SetPropertyStr(ctx, o, std::to_string(n).c_str(), headerObject(ctx, mb, m));
   }
   return o;
}

MBFN(mb_dump_msg_header)
{
   MB;
   int next;
   long n = pickNumber(ctx, mb, argc, argv, next);
   Message m;
   if(!readMsg(mb, m, n)) return JS_NULL;
   JSValue h = headerObject(ctx, mb, m);
   JSValue a = JS_NewArray(ctx);
   JSPropertyEnum *props = nullptr;
   uint32_t cnt = 0;
   if(JS_GetOwnPropertyNames(ctx, &props, &cnt, h, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) == 0)
   {
      for(uint32_t i = 0; i < cnt; i++)
      {
         const char *k = JS_AtomToCString(ctx, props[i].atom);
         JSValue v = JS_GetProperty(ctx, h, props[i].atom);
         std::string line = std::string(k ? k : "") + ": " + jsStr(ctx, v);
         JS_SetPropertyUint32(ctx, a, i, JS_NewString(ctx, line.c_str()));
         JS_FreeValue(ctx, v);
         if(k) JS_FreeCString(ctx, k);
         JS_FreeAtom(ctx, props[i].atom);
      }
      js_free(ctx, props);
   }
   JS_FreeValue(ctx, h);
   return a;
}

static std::string propStr(JSContext *ctx, JSValueConst o, const char *name)
{
   JSValue v = JS_GetPropertyStr(ctx, o, name);
   std::string s = (JS_IsUndefined(v) || JS_IsNull(v)) ? "" : jsStr(ctx, v);
   JS_FreeValue(ctx, v);
   return s;
}

static int64_t propInt(JSContext *ctx, JSValueConst o, const char *name, int64_t def = 0)
{
   JSValue v = JS_GetPropertyStr(ctx, o, name);
   int64_t r = jsInt(ctx, v, def);
   JS_FreeValue(ctx, v);
   return r;
}

/* write the body to MSGTMP (the file the node's message code posts from).  Every line ends in CR LF, whether the
   module gave CR LF, LF or CR: Message::addOrigin reads the file as text, where a CR alone is no line end */
static bool writeMsgTmp(const std::string& body)
{
   FILE *f = fopen("MSGTMP", "wb");
   if(!f) return false;
   for(size_t i = 0; i < body.size(); i++)
   {
      char c = body[i];
      if(c != '\r' && c != '\n') { fputc(c, f); continue; }
      if(c == '\r' && i + 1 < body.size() && body[i + 1] == '\n') i++;
      fputs("\r\n", f);
   }
   fclose(f);
   return true;
}

static void copyField(char *dst, size_t n, const std::string& s)
{
   strncpy(dst, s.c_str(), n - 1);
   dst[n - 1] = 0;
}

static bool saveMessage(JsMsgBase *mb, const std::string& to, const std::string& from, const std::string& subj,
                        int sattr, const std::string& toAddr, const std::string& body)
{
   MsgArea ma;
   if(!ma.read(mb->area)) { mb->error = "area not found"; return false; }
   if(!writeMsgTmp(body)) { mb->error = "can't write MSGTMP"; return false; }
   char t[36], f[36], s[66];
   copyField(t, sizeof t, to.empty() ? "All" : to);
   copyField(f, sizeof f, from);
   copyField(s, sizeof s, subj);
   long nr;
   if(ma.msgKind == MSG_NET)
   {
      int z = 0, n = 0, nd = 0, p = 0;
      sscanf(toAddr.c_str(), "%d:%d/%d.%d", &z, &n, &nd, &p);
      nr = post_netmail_message(f, t, s, mb->area, z, n, nd, p, false, false, true);
   }
   else nr = post_message(f, t, s, mb->area, (sattr & SMSG_PRIVATE) ? 1 : 0);
   remove("MSGTMP");
   if(nr <= 0) { mb->error = "the message base didn't take the message"; return false; }
   mb->scan();
   return true;
}

MBFN(mb_save_msg)
{
   MB;
   if(!mb->isOpen) { mb->error = "not open"; return JS_FALSE; }
   if(argc < 1 || !JS_IsObject(argv[0])) { mb->error = "no header"; return JS_FALSE; }
   std::string body = argc > 1 ? jsStr(ctx, argv[1]) : "";
   std::string to = propStr(ctx, argv[0], "to"), from = propStr(ctx, argv[0], "from");
   if(from.empty()) from = user.alias[0] ? user.alias : user.name;
   /* save_msg(hdr, body, rcpt_list): one copy per recipient */
   if(argc > 2 && JS_IsArray(argv[2]))
   {
      JSValue lenv = JS_GetPropertyStr(ctx, argv[2], "length");
      int64_t len = jsInt(ctx, lenv, 0);
      JS_FreeValue(ctx, lenv);
      bool ok = true;
      for(int64_t i = 0; i < len; i++)
      {
         JSValue r = JS_GetPropertyUint32(ctx, argv[2], uint32_t(i));
         ok = saveMessage(mb, propStr(ctx, r, "to"), from, propStr(ctx, argv[0], "subject"),
                          (int)propInt(ctx, argv[0], "attr"), propStr(ctx, r, "to_net_addr"), body) && ok;
         JS_FreeValue(ctx, r);
      }
      return JS_NewBool(ctx, ok);
   }
   return JS_NewBool(ctx, saveMessage(mb, to, from, propStr(ctx, argv[0], "subject"), (int)propInt(ctx, argv[0], "attr"),
                                      propStr(ctx, argv[0], "to_net_addr"), body));
}

MBFN(mb_save_msg_from_file)
{
   MB;
   if(argc < 2) return JS_FALSE;
   FILE *f = fopen(hostPath(jsStr(ctx, argv[1])).c_str(), "rb");
   if(!f) { mb->error = "can't open the file"; return JS_FALSE; }
   std::string body;
   char b[4096];
   size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0) body.append(b, n);
   fclose(f);
   JSValue args[2] = { JS_DupValue(ctx, argv[0]), JS_NewStringLen(ctx, body.data(), body.size()) };
   JSValue r = mb_save_msg(ctx, this_val, 2, args);
   JS_FreeValue(ctx, args[0]); JS_FreeValue(ctx, args[1]);
   return r;
}

MBFN(mb_remove_msg)
{
   MB;
   int next;
   long n = pickNumber(ctx, mb, argc, argv, next);
   Message m;
   if(!readMsg(mb, m, n)) return JS_FALSE;
   m.remove();
   mb->scan();
   return JS_TRUE;
}

MBFN(mb_put_msg_header)
{
   MB;
   int next;
   long n = pickNumber(ctx, mb, argc, argv, next);
   if(next >= argc || !JS_IsObject(argv[next])) return JS_FALSE;
   Message m;
   if(!readMsg(mb, m, n)) return JS_FALSE;
   JSValueConst h = argv[next];
   JSValue v = JS_GetPropertyStr(ctx, h, "attr");
   if(!JS_IsUndefined(v))
   {
      int a = (int)jsInt(ctx, v, 0);
      auto setc = [&](bool on, dword f) { if(on) m.attr |= f; else m.attr &= ~f; };
      setc(a & SMSG_PRIVATE, MSGATTR_PRIVATE);
      setc(a & SMSG_READ, MSGATTR_RECEIVED);
      setc(a & SMSG_PERMANENT, MSGATTR_LOCKED);
   }
   JS_FreeValue(ctx, v);
   std::string s;
   if(!(s = propStr(ctx, h, "subject")).empty()) copyField(m.subj, sizeof m.subj, s);
   if(!(s = propStr(ctx, h, "to")).empty()) copyField(m.to, sizeof m.to, s);
   if(!(s = propStr(ctx, h, "from")).empty()) copyField(m.from, sizeof m.from, s);
   bool ok = m.msgBase()->updateMsg(m);
   int64_t del = propInt(ctx, h, "attr", 0);
   if(ok && (del & SMSG_DELETE)) { m.remove(); mb->scan(); }
   return JS_NewBool(ctx, ok);
}

/* copy_msg / move_msg([by_offset,] number, dest_code) */
static JSValue copyMove(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv, bool move)
{
   JsMsgBase *mb = thisMb(ctx, this_val);
   if(!mb) return JS_EXCEPTION;
   int next;
   long n = pickNumber(ctx, mb, argc, argv, next);
   if(next >= argc) return JS_FALSE;
   Message m;
   if(!readMsg(mb, m, n)) return JS_FALSE;
   JsMsgBase dest;
   dest.area = areaByCode(jsStr(ctx, argv[next]));
   if(!dest.area) { mb->error = "no such message area"; return JS_FALSE; }
   dest.isOpen = true;
   std::string body = msgText(m);
   bool ok = saveMessage(&dest, m.to, m.from, m.subj, (m.attr & MSGATTR_PRIVATE) ? SMSG_PRIVATE : 0,
                         faddr(m.destZone, m.destNet, m.destNode, m.destPoint), body);
   if(ok && move) { Message again; if(readMsg(mb, again, n)) again.remove(); mb->scan(); }
   return JS_NewBool(ctx, ok);
}
MBFN(mb_copy_msg) { return copyMove(ctx, this_val, argc, argv, false); }
MBFN(mb_move_msg) { return copyMove(ctx, this_val, argc, argv, true); }

/* not in ProBoard's message bases */
MBFN(mb_no)   { MB; mb->error = "not supported by PB-X message bases"; return JS_FALSE; }
MBFN(mb_null) { MB; return JS_NULL; }
MBFN(mb_purge) { MB; return JS_NewInt32(ctx, 0); }

MBFN(mb_get_error)  { MB; return JS_NewString(ctx, mb->error.c_str()); }
MBFN(mb_get_status) { MB; return JS_NewInt32(ctx, mb->error.empty() ? 0 : -1); }
MBFN(mb_get_isopen) { MB; return JS_NewBool(ctx, mb->isOpen); }
MBFN(mb_get_first)  { MB; return JS_NewInt64(ctx, mb->nums.empty() ? 0 : mb->nums.front()); }
MBFN(mb_get_last)   { MB; return JS_NewInt64(ctx, mb->nums.empty() ? 0 : mb->nums.back()); }
MBFN(mb_get_total)  { MB; return JS_NewInt64(ctx, (int64_t)mb->nums.size()); }
MBFN(mb_get_subnum) { MB; const AreaInfo *ai = areaInfo(mb->area); return JS_NewInt32(ctx, ai ? int(ai - &g_areas[0]) : -1); }
MBFN(mb_get_file)
{
   MB;
   MsgArea ma;
   if(!mb->area || !ma.read(mb->area)) return JS_NewString(ctx, "");
   return JS_NewString(ctx, ma.msgBaseType == MSGBASE_HUDSON ? "MSGBASE" : ma.path);
}
MBFN(mb_get_maxmsgs) { MB; MsgArea ma; return JS_NewInt32(ctx, mb->area && ma.read(mb->area) ? ma.maxMsgs : 0); }
MBFN(mb_get_maxage)  { MB; MsgArea ma; return JS_NewInt32(ctx, mb->area && ma.read(mb->area) ? ma.msgKillDays : 0); }
MBFN(mb_get_cfg)
{
   MB;
   const AreaInfo *ai = mb->area ? areaInfo(mb->area) : nullptr;
   if(!ai) return JS_NULL;
   return subObject(ctx, *ai, int(ai - &g_areas[0]), 0);
}
MBFN(mb_get_zero) { MB; return JS_NewInt32(ctx, 0); }

void pbx_js_define_msgbase(JSContext *ctx, JSValue g)
{
   JSRuntime *rt = JS_GetRuntime(ctx);
   if(!g_mbClass) JS_NewClassID(rt, &g_mbClass);
   if(!JS_IsRegisteredClass(rt, g_mbClass))
   {
      JSClassDef def = {};
      def.class_name = "MsgBase";
      def.finalizer = mbFinalizer;
      JS_NewClass(rt, g_mbClass, &def);
   }
   JSValue proto = JS_NewObject(ctx);
   struct { const char *n; JSCFunction *f; int a; } fns[] = {
      { "open", mb_open, 0 }, { "close", mb_close, 0 },
      { "get_msg_header", mb_get_msg_header, 2 }, { "get_msg_body", mb_get_msg_body, 2 },
      { "get_msg_tail", mb_get_msg_tail, 2 }, { "get_msg_index", mb_get_msg_index, 2 },
      { "get_index", mb_get_index, 0 }, { "get_all_msg_headers", mb_get_all_msg_headers, 0 },
      { "dump_msg_header", mb_dump_msg_header, 2 },
      { "save_msg", mb_save_msg, 2 }, { "save_msg_from_file", mb_save_msg_from_file, 2 },
      { "remove_msg", mb_remove_msg, 2 }, { "put_msg_header", mb_put_msg_header, 3 },
      { "copy_msg", mb_copy_msg, 2 }, { "move_msg", mb_move_msg, 2 },
      { "vote_msg", mb_no, 1 }, { "add_poll", mb_no, 1 }, { "close_poll", mb_no, 1 }, { "how_user_voted", mb_get_zero, 1 },
      { "get_msg_parts", mb_null, 1 }, { "save_msg_part", mb_no, 1 }, { "purge", mb_purge, 0 },
   };
   for(auto& f : fns) fn(ctx, proto, f.n, f.f, f.a);
   getset(ctx, proto, "error", mb_get_error, nullptr);
   getset(ctx, proto, "last_error", mb_get_error, nullptr);
   getset(ctx, proto, "status", mb_get_status, nullptr);
   getset(ctx, proto, "is_open", mb_get_isopen, nullptr);
   getset(ctx, proto, "first_msg", mb_get_first, nullptr);
   getset(ctx, proto, "last_msg", mb_get_last, nullptr);
   getset(ctx, proto, "total_msgs", mb_get_total, nullptr);
   getset(ctx, proto, "subnum", mb_get_subnum, nullptr);
   getset(ctx, proto, "file", mb_get_file, nullptr);
   getset(ctx, proto, "max_msgs", mb_get_maxmsgs, nullptr);
   getset(ctx, proto, "max_age", mb_get_maxage, nullptr);
   getset(ctx, proto, "max_crcs", mb_get_zero, nullptr);
   getset(ctx, proto, "attributes", mb_get_zero, nullptr);
   getset(ctx, proto, "retry_time", mb_get_zero, nullptr);
   getset(ctx, proto, "retry_delay", mb_get_zero, nullptr);
   getset(ctx, proto, "debug", mb_get_zero, nullptr);
   getset(ctx, proto, "cfg", mb_get_cfg, nullptr);
   JS_SetClassProto(ctx, g_mbClass, JS_DupValue(ctx, proto));
   JSValue ctor = JS_NewCFunction2(ctx, mbCtor, "MsgBase", 1, JS_CFUNC_constructor, 0);
   JS_SetConstructor(ctx, ctor, proto);
   JS_FreeValue(ctx, proto);
   JS_SetPropertyStr(ctx, g, "MsgBase", ctor);
}

bool pbx_js_can_access_sub(const std::string& code)
{
   int a = areaByCode(code);
   MsgArea ma;
   return a && ma.read(a) && (check_access(ma.readLevel, ma.readFlags, ma.readFlagsNot) || ma.sysopAccess());
}

int pbx_js_sub_number(const std::string& code) { return areaByCode(code); }
