/*
 * pbx_nodemsg.cpp - PB-X: node messages (Mystic NS), menu function 83
 *
 *   83 (no data)        asks which node (0 = everybody) and the text
 *   83 <node>;<text>    sends <text> to that node, 0 = everybody online, as
 *                       Mystic's NS does; &1 in the text = the sender's
 *                       handle (the name without one), &2 = the sender's node (e.g. login notices:
 *                       "0;&1 just logged in on node &2")
 * Messages wait in <data>\NODEMSG\<node>.TXT and are shown when the caller
 * on that node gets to the next menu (prompt 472 from a person, 473 for a
 * message sent with data to everybody).  Under a message from a person:
 * reply, C or go on.  What C does is PBX.INI [NodeMsg] ChatKey: page the
 * sysop (prompt 808), nothing (981) or write to the board's Telegram group
 * (982-986).  Prompts 468-473, 808, 981-987.
 */
#include "proboard.hpp"
#include "pbx_platform.h"
#include "pbx_msgc.hpp"
#include "pbx_callerset.hpp"
#include "pbx_browse.hpp"
#include "pbx_prompt.hpp"
#include "pbx_settings.hpp"
#include "pbx_chatkey.hpp"
#include "pbx_addons.hpp"
#include "session.hpp"
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cstdlib>

static std::string
box_file(int node)
{
   const char *dd = pbx_data_dir();
   std::string d;
   if(dd) d = std::string(dd) + "NODEMSG";
   else { char host[1024]; pbx_host_path(FileName(syspath, "NODEMSG"), host, sizeof host); d = host; }
   pbx_mkdir(d.c_str());
#ifdef _WIN32
   return d + "\\" + std::to_string(node) + ".TXT";
#else
   return d + "/" + std::to_string(node) + ".TXT";
#endif
}

static bool
node_online(int node, std::string& name)
{
   user_online uo;
   memset(&uo, 0, sizeof uo);
   uo.readAny(node);                /* the sysop can message an invisible caller */
   name = uo.name;
   return uo.name[0] != 0;
}

/* what other callers see of a user: the handle, or the name without one.  name is
   the real name, as ONLINE.PRO has it */
std::string
pbx_shown_name(const char *name)
{
   if(user_recnr >= 0 && !stricmp(name, user.name)) return user.alias[0] ? user.alias : user.name;
   User x;
   if(name[0] && x.search((char *)name) && x.alias[0]) return x.alias;
   return name;
}

static std::string
fill(const std::string& t)
{
   std::string o;
   for(size_t i = 0; i < t.size(); i++)
   {
      if(t[i] == '&' && i + 1 < t.size() && t[i + 1] == '1') { o += pbx_shown_name(user.name); i++; continue; }
      if(t[i] == '&' && i + 1 < t.size() && t[i + 1] == '2') { o += std::to_string(node_number); i++; continue; }
      o += t[i];
   }
   return o;
}

/* one message into node n's box: kind P (person) or S (system) */
static void
put(int n, char kind, const std::string& text)
{
   FILE *f = fopen(box_file(n).c_str(), "ab");
   if(!f) return;
   std::string t = text;
   for(char& c : t) if(c == '\r' || c == '\n' || c == '\t') c = ' ';
   fprintf(f, "%c\t%s\t%d\t%s\n", kind, pbx_shown_name(user.name).c_str(), node_number, t.c_str());
   fclose(f);
}

void
pbx_node_message(char *data)
{
   std::string d = data ? data : "";
   while(!d.empty() && d[0] == ' ') d.erase(0, 1);
   size_t semi = d.find(';');
   if(semi != std::string::npos && semi > 0 && isdigit((unsigned char)d[0]))
   {
      /* Mystic NS data: <node>;<text>; 0 = everybody but this node */
      int n = atoi(d.c_str());
      std::string t = fill(d.substr(semi + 1));
      if(n == 0)
      {
         for(int i = 1; i <= cfg.numnodes; i++)
         {
            std::string nm;
            if(i != node_number && node_online(i, nm)) put(i, 'S', t);
         }
      }
      else if(n != node_number)
      {
         std::string nm;
         if(node_online(n, nm)) put(n, 'P', t);
      }
      return;
   }

   io << "\n\n" << S_NS_ASK_NODE;
   char b[8] = "";
   io.read(b, 3, READMODE_DIGITS);
   if(!b[0]) return;
   int n = atoi(b);
   std::string nm;
   if(n != 0 && (n < 1 || n > cfg.numnodes || !node_online(n, nm)))
   {
      pbx_mc_info({ std::to_string(n) });
      io << S_NS_NO_NODE;
      return;
   }
   if(n != 0 && !pbx_user_available(nm.c_str())) { pbx_say((char *)S_USER_UNAVAILABLE, { pbx_shown_name(nm.c_str()) }); return; }
   io << S_NS_ASK_TEXT;
   char t[200] = "";
   io.read(t, 70, 0);
   if(!t[0]) return;
   if(n == 0)
   {
      for(int i = 1; i <= cfg.numnodes; i++)
         if(i != node_number && node_online(i, nm) && pbx_user_available(nm.c_str())) put(i, 'P', t);
   }
   else put(n, 'P', t);
   LOG(2, "Node message to %s", n ? std::to_string(n).c_str() : "everybody");
   io << S_NS_SENT;
}

extern void pagesysop(char *data);               /* chat.cpp */
extern void (*menufunctions[])(char *);

/* what C does for this caller, now */
static PbxChatKey
chat_key(const PbxSettings& st)
{
   PbxChatKey k = pbx_chat_key(st);
   if(k != PBX_CHAT_TELEGRAM) return k;
   if((int)user.level < st.number("NodeMsg", "TelegramLevel", 25, 0, 65535)) return PBX_CHAT_NOTHING;
   for(const PbxLoadedAddon& a : pbx_node_addons().addons()) if(a.name == "TGRELAY") return k;
   return PBX_CHAT_NOTHING;                      /* named in PBX.INI, but not there */
}

/* the board's Telegram group: the chat door of [NodeMsg] TelegramDoor, or one
   line through the add-on.  Others see the handle, never the real name: *$ in the
   door's command is the name of a caller without a handle, so those get the line */
static void
telegram(const PbxSettings& st)
{
   std::string door = st.get("NodeMsg", "TelegramDoor");
   if(!door.empty() && user.alias[0])
   {
      std::string theme = user.language[0] ? user.language : cfg.defaultLanguage;
      for(char& c : theme) c = char(tolower((unsigned char)c));
      for(size_t at; (at = door.find("{theme}")) != std::string::npos; ) door.replace(at, 7, theme);
      std::vector<char> d(door.begin(), door.end());
      d.push_back(0);
      LOG(2, "Telegram chat from a node message");
      (*menufunctions[7])(d.data());
      return;
   }
   io << S_TG_ASK;
   char t[200] = "";
   io.read(t, 70, 0);
   if(!t[0]) return;
   io << S_TG_SENDING << char(0xFF);
   bool ok = pbx_addon_run("TGRELAY", (std::string("SAY ") + t).c_str()) == 0;
   LOG(2, "Message to Telegram%s", ok ? "" : " failed");
   io << (ok ? S_TG_SENT : S_TG_FAILED);
}

/* a message from a person: show it, then reply, C or go on */
static void
from_person(const std::string& name, int node, const std::string& text)
{
   std::string head = S_NS_RECEIVED;             /* 808 waits, so the |PA at the end of 472 doesn't */
   while(head.size() >= 3 && head.compare(head.size() - 3, 3, "|PA") == 0) head.resize(head.size() - 3);
   pbx_say(head.c_str(), { name, std::to_string(node), text });
   PbxSettings st;
   st.load(syspath);
   const PbxChatKey ck = chat_key(st);
   int k;
   if(ck == PBX_CHAT_PAGE)          { io << S_NS_KEYS;    k = wait_language_hotkeys(K_NS_KEYS); }
   else if(ck == PBX_CHAT_TELEGRAM) { io << S_NS_KEYS_TG; k = wait_language_hotkeys(K_NS_KEYS_TG); }
   else                             { io << S_NS_KEYS_R;  k = wait_language_hotkeys(K_NS_KEYS_R); }
   io << "\n";
   if(k == 1 && ck == PBX_CHAT_PAGE)     { pagesysop((char *)S_NS_PAGING); return; }
   if(k == 1 && ck == PBX_CHAT_TELEGRAM) { telegram(st); return; }
   if(k != 0) return;
   std::string nm;
   if(!node_online(node, nm) || pbx_shown_name(nm.c_str()) != name)      /* gone, or somebody else is there now */
   {
      pbx_mc_info({ std::to_string(node) });
      io << S_NS_NO_NODE;
      return;
   }
   io << S_NS_ASK_TEXT;
   char t[200] = "";
   io.read(t, 70, 0);
   if(!t[0]) return;
   put(node, 'P', t);
   LOG(2, "Node message to %s", std::to_string(node).c_str());
   io << S_NS_SENT;
}

/* at the menu: messages waiting for this node */
void
pbx_node_message_check()
{
   std::string fn = box_file(node_number);
   FILE *f = fopen(fn.c_str(), "rb");
   if(!f) return;
   std::vector<std::string> lines;
   char b[512];
   while(fgets(b, sizeof b, f))
   {
      std::string l = b;
      while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      if(!l.empty()) lines.push_back(l);
   }
   fclose(f);
   remove(fn.c_str());
   for(const std::string& l : lines)
   {
      std::vector<std::string> p;
      size_t a = 0;
      for(int i = 0; i < 3; i++)
      {
         size_t e = l.find('\t', a);
         if(e == std::string::npos) break;
         p.push_back(l.substr(a, e - a));
         a = e + 1;
      }
      if(p.size() < 3) continue;
      p.push_back(l.substr(a));
      pbx_mc_info({ p[1], p[2], p[3] });
      if(p[0] == "M") { pbx_show_fields(S_MSP_RECEIVED); continue; }
      if(p[0] == "S") io << S_NS_SYSTEM;
      else from_person(p[1], atoi(p[2].c_str()), p[3]);
   }
}

/* a line from the board itself to everybody else who is on */
void
pbx_system_note(const std::string& t)
{
   for(int i = 1; i <= cfg.numnodes; i++)
   {
      std::string nm;
      if(i != node_number && node_online(i, nm)) put(i, 'S', t);
   }
}

/* the call ends: a line to everybody on (PBX.INI [Login] LogoutAlert, default Yes) */
void
pbx_logout_alert()
{
   PbxSettings st;
   st.load(syspath);
   std::string on = st.get("Login", "LogoutAlert", "Yes");
   if(!on.empty() && toupper((unsigned char)on[0]) == 'N') return;
   std::string t = pbx_fill(fill(S_LOGOUT_ALERT).c_str(), {});
   if(!t.empty()) pbx_system_note(t);
}
