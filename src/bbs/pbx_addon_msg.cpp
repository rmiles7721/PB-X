/*
 * pbx_addon_msg.cpp - what add-ons can ask about the board, the caller and the
 * message areas (PbxHost since 26 Dec 2026, src/addon/pbx_addon.h).  They work on
 * `user`; pbxftp fills them in too, for a caller's QWK packets.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_MsgBase
#define _FILE_OFFSET_BITS 64
#include "pbx_version.h"
#include <string>
#include <cstdio>
#include <cstring>
#include <exception>
#include "proboard.hpp"
#include "pbx_hooks.hpp"
#include "pbx_platform.h"
#include "pbx_msgc.hpp"
#include "pbx_callerset.hpp"
#include "pbx_addon_host.hpp"

typedef std::string S;
std::exception_ptr pbx_addon_exception;                    /* ProBoard's exception, held while an add-on runs */

static S trim(S s)
{
   while(!s.empty() && strchr(" \t\r\n", s.back())) s.pop_back();
   size_t k = s.find_first_not_of(" \t");
   return k == S::npos ? S() : s.substr(k);
}
static int give(const S& v, char *out, int size)
{
   if(out && size > 0) { strncpy(out, v.c_str(), size_t(size - 1)); out[size - 1] = 0; }
   return int(v.size());
}
#define HELD(bad) if(pbx_addon_exception) return bad
#define CATCH(bad) catch(...) { pbx_addon_exception = std::current_exception(); return bad; }

std::string
pbx_qwk_id()
{
   S s;
   for(char c : S(cfg.QWKid)) if(isalnum((unsigned char)c)) s += char(toupper((unsigned char)c));
   if(s.empty()) for(char c : S(cfg.bbsname)) if(isalnum((unsigned char)c) && s.size() < 8) s += char(toupper((unsigned char)c));
   return s.empty() ? "PBXBBS" : s.substr(0, 8);
}

static int PBX_ADDON_CALL
h_config(const char *what, char *out, int size)
{
   S w = what ? what : "";
   if(w == "bbsname")  return give(trim(cfg.bbsname), out, size);
   if(w == "location") return give(trim(cfg.location), out, size);
   if(w == "sysop")    return give(trim(cfg.sysopname), out, size);
   if(w == "qwkid")    return give(pbx_qwk_id(), out, size);
   if(w == "version")  return give(PBX_VERSION, out, size);
   if(w == "nodedir")  return give(S(syspath) + "NODE" + std::to_string(node_number) + "\\", out, size);
   if(out && size > 0) out[0] = 0;
   return -1;
}

static int PBX_ADDON_CALL
h_user_text(const char *what, char *out, int size)
{
   S w = what ? what : "";
   if(out && size > 0) out[0] = 0;
   if(user_recnr < 0) return -1;
   if(w == "name")  return give(user.name, out, size);
   if(w == "alias") return give(user.alias, out, size);
   if(w == "city")  return give(user.city, out, size);
   return -1;
}

static int PBX_ADDON_CALL
h_user_get(const char *what, long *value)
{
   S w = what ? what : "";
   if(user_recnr < 0 || !value) return -1;
   if(w == "timeleft")         *value = timer.left();
   else if(w == "kbtoday")     *value = user.kbToday;
   else if(w == "kbleft")      *value = long(download_limit) - user.kbToday;
   else if(w == "banktime")    *value = user.tbTimeBalance;
   else if(w == "bankkb")      *value = user.tbKbBalance;
   else if(w == "banktimein")  *value = user.tbTimeDeposited;
   else if(w == "banktimeout") *value = user.tbTimeWithdrawn;
   else if(w == "bankkbin")    *value = user.tbKbDeposited;
   else if(w == "bankkbout")   *value = user.tbKbWithdrawn;
   else if(w == "bankdate")    *value = user.tbLastUsed.ok() ? user.tbLastUsed.year() * 10000L + user.tbLastUsed.month() * 100 + user.tbLastUsed.day() : 0;
   else if(w == "posts")       *value = long(user.msgsPosted);
   else if(w == "qwkmax")      *value = user.qwkMaxMsgs;
   else if(w == "qwkareamax")  *value = user.qwkMaxMsgsPerArea;
   else if(w == "qwke")        *value = pbx_caller_set(PBX_SET_QWKE);
   else return -1;
   return 0;
}

static int PBX_ADDON_CALL
h_user_set(const char *what, long v)
{
   S w = what ? what : "";
   HELD(-1);
   if(user_recnr < 0) return -1;
   const bool small = v >= 0 && v <= 32767;
   try
   {
      if(w == "timeleft")
      {
         if(v < 0 || v > 1440) return -1;
         user.timeUsed += timer.left() - v;                /* so it still counts at the next call today */
         timer.changeleft(int(v));
         updatemenu = TRUE;
      }
      else if(w == "kbtoday")                  { user.kbToday = int32_t(v); updatemenu = TRUE; }
      else if(w == "banktime" && small)        user.tbTimeBalance = int16_t(v);
      else if(w == "bankkb" && small)          user.tbKbBalance = int16_t(v);
      else if(w == "banktimein" && small)      user.tbTimeDeposited = uint16_t(v);
      else if(w == "banktimeout" && small)     user.tbTimeWithdrawn = int16_t(v);
      else if(w == "bankkbin" && small)        user.tbKbDeposited = uint16_t(v);
      else if(w == "bankkbout" && small)       user.tbKbWithdrawn = int16_t(v);
      else if(w == "bankdate" && v > 19000000) user.tbLastUsed.set(int(v % 100), int(v / 100 % 100), int(v / 10000));
      else return -1;
      user.write(FALSE);
      return 0;
   }
   CATCH(-1)
}

static int PBX_ADDON_CALL h_area_count(void) { return MsgArea::highAreaNum(); }

static int PBX_ADDON_CALL
h_area_get(int area, PbxArea *out)
{
   HELD(-1);
   if(!out || out->size < sizeof(PbxArea) || area < 1) return -1;
   try
   {
      MsgArea ma;
      if(!ma.read(area) || !ma.name[0]) return -1;
      unsigned size = out->size;
      memset(out, 0, sizeof *out);
      out->size = size;
      out->number = area;
      give(trim(ma.name), out->name, sizeof out->name);
      out->kind = ma.msgKind == MSG_NET ? 1 : ma.msgKind == MSG_ECHO ? 2 : 0;
      out->can_read = pbx_mc_can_read(ma);
      out->can_write = pbx_mc_can_write(ma);
      out->selected = user.combinedBoards.connected(area) || pbx_mc_mandatory(ma);
      out->handles = ma.flags == 3;
      out->private_only = ma.msgType == MSG_PVT;
      out->private_allowed = ma.msgType == MSG_PVT || ma.msgType == MSG_BOTH;
      if(out->can_read) { out->high = ma.highMsg(); out->last_read = ma.lastRead(user_recnr); }
      return 0;
   }
   CATCH(-1)
}

static int PBX_ADDON_CALL
h_set_last_read(int area, long number)
{
   HELD(-1);
   try
   {
      MsgArea ma;
      if(area < 1 || !ma.read(area)) return -1;
      ma.setLastRead(user_recnr, number);
      return 0;
   }
   CATCH(-1)
}

static int PBX_ADDON_CALL
h_msg_read(int area, long number, PbxMsg *out)
{
   static S text;
   HELD(-1);
   if(!out || out->size < sizeof(PbxMsg)) return -1;
   try
   {
      Message m;
      if(!m.read(number, area) || m.num != number) return -1;
      if((m.attr & MSGATTR_DELETED) || !m.readAccess()) return -1;
      S all;
      char buf[4096];
      for(long off = 0; ; ) { word n = m.readText(buf, off, sizeof buf); if(!n) break; all.append(buf, n); off += n; if(all.size() > 900000) break; }
      /* the text without the network's own lines */
      text.clear();
      S cur;
      auto end = [&]() { if((cur.empty() || cur[0] != 1) && cur.compare(0, 8, "SEEN-BY:")) text += cur + "\r\n"; cur.clear(); };
      for(char c : all) { if(c == '\r') end(); else if(c == '\n' || c == 0 || (unsigned char)c == 0x8D) continue; else cur += c; }
      if(!cur.empty()) end();
      out->area = area; out->number = number;
      give(trim(m.from), out->from, sizeof out->from);
      give(trim(m.to), out->to, sizeof out->to);
      give(trim(m.subj), out->subject, sizeof out->subject);
      out->year = m.postDate.year(); out->month = m.postDate.month(); out->day = m.postDate.day();
      out->hour = m.postTime.hour(); out->minute = m.postTime[1];
      out->is_private = (m.attr & MSGATTR_PRIVATE) != 0;
      out->text = text.c_str();
      return 0;
   }
   CATCH(-1)
}

static long PBX_ADDON_CALL
h_msg_post(const PbxMsg *p)
{
   HELD(-1);
   if(!p || p->size < sizeof(PbxMsg) || user_recnr < 0) return -1;
   try
   {
      MsgArea ma;
      if(p->area < 1 || !ma.read(p->area) || !ma.name[0] || !pbx_mc_can_write(ma) || ma.msgKind == MSG_NET) return -1;
      Message msg(p->area);
      strncpy(msg.from, ma.flags == 3 && user.alias[0] ? user.alias : user.name, sizeof msg.from - 1);
      strncpy(msg.to, p->to[0] ? p->to : "All", sizeof msg.to - 1);
      strncpy(msg.subj, p->subject, sizeof msg.subj - 1);
      if(ma.msgType == MSG_PVT || (ma.msgType == MSG_BOTH && p->is_private)) msg.attr |= MSGATTR_PRIVATE;
      unlink("MSGTMP");
      FILE *f = fopen("MSGTMP", "wb");
      if(!f) return -1;
      if(p->text) fputs(p->text, f);
      fclose(f);
      msg.postDate.today();
      msg.postTime.now();
      long nr = msg.add();
      unlink("MSGTMP");
      if(nr < 1) return -1;
      user.msgsPosted++;
      pbx_hook_post(ma, user.name, msg.subj, msg.attr & MSGATTR_PRIVATE);
      return nr;
   }
   CATCH(-1)
}

void
pbx_addon_board_host(PbxHost& h)
{
   h.config        = h_config;
   h.user_text     = h_user_text;
   h.user_get      = h_user_get;
   h.user_set      = h_user_set;
   h.area_count    = h_area_count;
   h.area_get      = h_area_get;
   h.set_last_read = h_set_last_read;
   h.msg_read      = h_msg_read;
   h.msg_post      = h_msg_post;
}
