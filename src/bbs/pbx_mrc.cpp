/*
 * pbx_mrc.cpp - PB-X: Multi Relay Chat, menu function 92 (data = a room to
 * start in; empty = the caller's own, else [MRC] Room).
 *
 * pbxd holds the board's hub connection (src/node/pbxmrc.cpp); this talks to
 * it on 127.0.0.1:[MRC] LocalPort.  The look comes from Mystic's MRC theme
 * files if the caller's theme has them in TXTFILES (mrctheme-<name>.<size>.ini
 * and mrc-<name>.<size>.ans, unchanged), else from the prompts MRC_TOP,
 * MRC_BOTTOM and MRC_INPUT.  Every other text is a prompt too.
 *
 * The column of names, the mentions list and /dlchatlog follow ANetBBS's MRC
 * client (github.com/anetonline/ANetBBS, MIT); written for PB-X.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_lang.hpp"
#include "pbx_mrctext.hpp"
#include "pbx_browse.hpp"
#include "pbx_msgc.hpp"
#include "pbx_msgc_ini.hpp"
#include "pbx_net.hpp"
#include "pbx_platform.h"
#include "pbx_prompt.hpp"
#include "pbx_settings.hpp"
#include "pbx_version.h"

std::string pbx_userx_get(const std::string& key, const std::string& def);
void pbx_userx_set(const std::string& key, const std::string& value);

namespace
{
typedef std::string S;
S up(S s) { for(char& c : s) c = char(toupper((unsigned char)c)); return s; }
S lo(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
S trim(S s) { while(!s.empty() && s.back() == ' ') s.pop_back(); while(!s.empty() && s[0] == ' ') s.erase(0, 1); return s; }
S word(S& rest) { rest = trim(rest); size_t p = rest.find(' '); S w = rest.substr(0, p); rest = p == S::npos ? S() : trim(rest.substr(p)); return w; }
std::vector<S> split(const S& s, char c)
{
   std::vector<S> v; size_t a = 0;
   for(;;) { size_t e = s.find(c, a); v.push_back(s.substr(a, e == S::npos ? S::npos : e - a)); if(e == S::npos) return v; a = e + 1; }
}
/* text without its colours */
S plain(const S& s)
{
   S o;
   for(size_t i = 0; i < s.size(); i++)
      if(s[i] == '|' && i + 2 < s.size() && isdigit((unsigned char)s[i + 1]) && isdigit((unsigned char)s[i + 2])) i += 2;
      else if((unsigned char)s[i] >= 32) o += s[i];
   return o;
}
S col(int c) { char b[8]; snprintf(b, sizeof b, "|%02d", c); return b; }

struct Line { S text; std::vector<byte> attr; };
struct Raw { S text; time_t at; bool mention, stamp; };       /* what was said, before wrapping */
struct Named { S room, from, text; time_t at; };              /* where the caller's name was said */
struct Field { int x = 0, y = 0, len = 0, a = 7; };

struct Chat
{
   intptr_t sock = -1;
   S in, me, room, topic, lastFrom, banner, pin, theme;
   std::vector<S> users, twits, banners, history;
   std::vector<Line> lines;
   std::vector<Raw> raw;
   size_t rawFrom = 0;                                         /* /cls: older ones are only in the log */
   std::vector<Named> named;
   S stBbs = "0", stRooms = "0", stAct = "0";
   int latency = 0, mentions = 0, scroll = 0, textCol = 7, nickCol = 11, clock = 24, bannerNo = 0;
   bool hub = false, done = false, shield = false, names = true, joinRefused = false;
   time_t keyAt = time(nullptr);
   S namesShown;
   time_t bannerAt = 0, hereAt = 0, usersAt = 0, bannersAt = 0;
   S clockShown;
   /* the screen */
   bool themed = false;
   std::vector<S> art;
   Field fRoom, fTopic, fScroll, fLat, fChat, fBuf, fHeart, fMent, fClock, fBbs, fRooms, fAct, fIn, fNames, fNamesB;
   int namesRows = 0, namesX = 0;                              /* namesX: our own column of names (no theme) */
   int top = 2, left = 1, width = 79, bottom = 22;
   S topAnsi, botAnsi;
   S input; int hist = -1;

   int height() const { return bottom - top + 1; }

   /* ---- the theme */
   static Field field(const PbxIni& i, const char *k)
   {
      Field f;
      std::vector<S> v = split(i.get("", k), ',');
      if(v.size() < 5) return f;
      f.x = atoi(v[0].c_str()); f.y = atoi(v[1].c_str()); f.len = atoi(v[2].c_str());
      int fg = atoi(v[3].c_str()), bg = atoi(v[4].c_str()) - 16;
      f.a = (fg & 15) | (((bg < 0 ? 0 : bg) & 7) << 4);
      return f;
   }
   static bool readText(const S& name, std::vector<S>& out)
   {
      std::vector<S> dirs = pbx_text_dirs;
      if(dirs.empty()) dirs.push_back(cfg.txtpath);
      for(S p : dirs)
      {
         if(!p.empty() && p.back() != '\\' && p.back() != '/') p += '\\';
         File f;
         if(!f.open((p + name).c_str(), fmode_read)) continue;
         S all; char b[4096]; int n;
         while((n = f.read(b, sizeof b)) > 0) all.append(b, size_t(n));
         f.close();
         size_t z = all.find('\x1a');
         if(z != S::npos) all.resize(z);
         out = split(all, '\n');
         for(S& l : out) if(!l.empty() && l.back() == '\r') l.pop_back();
         return true;
      }
      return false;
   }
   bool loadTheme()
   {
      themed = false;
      if(theme.empty() || theme.find_first_of("/\\.:") != S::npos) return false;
      int cols = pbx_mc_cols(), rows = pbx_mc_rows();
      static const char *sizes[] = { "160x59", "160x44", "132x59", "132x51", "132x36", "80x50", "80x43", "80x24" };
      PbxIni ini;
      bool ok = false;
      if(cols < 80) ok = rows >= 45 && ini.load(("mrctheme-" + theme + ".40x45.ini").c_str());
      else
      {
         for(const char *z : sizes)
         {
            int w = atoi(z), h = atoi(strchr(z, 'x') + 1);
            if(w <= cols && h <= rows && (ok = ini.load(("mrctheme-" + theme + "." + z + ".ini").c_str()))) break;
         }
         if(!ok && rows >= 24) ok = ini.load(("mrctheme-" + theme + ".default.ini").c_str());
      }
      if(!ok || !readText(ini.get("", "ansifile"), art)) return false;
      topAnsi = ini.get("", "topansi"); botAnsi = ini.get("", "botansi");
      fRoom = field(ini, "room"); fTopic = field(ini, "topic"); fScroll = field(ini, "scroll"); fLat = field(ini, "latency");
      fChat = field(ini, "chatters"); fBuf = field(ini, "buffer"); fHeart = field(ini, "heartbeat"); fMent = field(ini, "mentions");
      fClock = field(ini, "clock"); fBbs = field(ini, "bbses"); fRooms = field(ini, "rooms"); fAct = field(ini, "activity"); fIn = field(ini, "input");
      fNames = field(ini, "nicktl"); fNamesB = field(ini, "nickbl");
      namesX = 0; namesRows = fNames.len > 0 && fNames.y > 0 && fNamesB.y >= fNames.y && fNamesB.y <= rows ? fNamesB.y - fNames.y + 1 : 0;
      Field tl = field(ini, "chattl"), bl = field(ini, "chatbl");
      if(!tl.y || bl.y <= tl.y || !fIn.len || fIn.y > rows) return false;
      left = tl.x; top = tl.y; width = std::min(tl.len, cols - 1); bottom = bl.y;
      return themed = true;
   }
   void blockAt(const S& spec)
   {
      std::vector<S> v = split(spec, ',');
      if(v.size() < 4) return;
      int from = atoi(v[0].c_str()), n = atoi(v[1].c_str()), x = atoi(v[2].c_str()), y = atoi(v[3].c_str());
      for(int i = 0; i < n && from - 1 + i < int(art.size()); i++) { pbx_mc_goto(x, y + i); pbx_mc_raw(art[size_t(from - 1 + i)]); }
      io.fullcolor(7);
   }
   void put(const Field& f, const S& t, bool right = false)
   {
      if(!themed || f.len < 1) return;
      S o = plain(t).substr(0, size_t(f.len));
      o.insert(right ? 0 : o.size(), size_t(f.len) - o.size(), ' ');
      pbx_mc_goto(f.x, f.y);
      io.fullcolor(byte(f.a));
      pbx_mc_raw(o);
   }

   /* ---- drawing */
   /* the hub's commands with a password in them, as Mystic's client: where it is (0 = none) */
   static size_t secretAt(const S& t)
   {
      size_t p = 0;
      auto next = [&] { while(p < t.size() && t[p] == ' ') p++; size_t b = p; while(p < t.size() && t[p] != ' ') p++; return up(t.substr(b, p - b)); };
      S c = next();
      if(c.empty() || c[0] != '/') return 0;
      c.erase(0, 1);
      if(c == "QUOTE" || c == "TRUST") c = next();                /* /quote identify ... does the same */
      if(c == "UPDATE" || c == "ROOMCONFIG") { if(next() != "PASSWORD") return 0; }
      else if(c != "IDENTIFY" && c != "REGISTER" && c != "ROOMPASS") return 0;
      return p < t.size() ? p + 1 : 0;
   }
   S typedPart() const
   {
      S t = input;
      if(size_t p = secretAt(t)) for(; p < t.size(); p++) if(t[p] != ' ') t[p] = '*';
      size_t w = size_t(fIn.len - 1);
      return t.size() > w ? t.substr(t.size() - w) : t;
   }
   void drawInput()
   {
      if(themed)
      {
         S t = typedPart();
         pbx_mc_goto(fIn.x, fIn.y); io.fullcolor(byte(fIn.a)); pbx_mc_raw(t); pbx_mc_raw(S(size_t(fIn.len) - t.size(), ' '));
         put(fBuf, std::to_string(input.size()), true);
         io.fullcolor(byte(fIn.a));
         pbx_mc_goto(fIn.x + int(t.size()), fIn.y);
      }
      else
      {
         pbx_mc_goto(1, bottom + 2);
         pbx_say(S_MRC_INPUT, { std::to_string(input.size()) });
         size_t used = plain(pbx_fill(S_MRC_INPUT, { std::to_string(input.size()) })).size();
         fIn.x = int(used) + 1; fIn.y = bottom + 2; fIn.len = std::max(10, pbx_mc_cols() - int(used) - 1);
         S t = typedPart();
         pbx_mc_raw(t); pbx_mc_raw(S(size_t(fIn.len) - t.size(), ' '));
         pbx_mc_goto(fIn.x + int(t.size()), fIn.y);
      }
      io.flush();
   }
   S clockText(time_t t = time(nullptr)) const
   {
      struct tm *l = localtime(&t); char b[16];
      if(clock == 12) snprintf(b, sizeof b, "%02d:%02d%c", (l->tm_hour + 11) % 12 + 1, l->tm_min, l->tm_hour < 12 ? 'a' : 'p');
      else snprintf(b, sizeof b, "%02d:%02d", l->tm_hour, l->tm_min);
      return b;
   }
   /* the names in the room: in the theme's own place (NICKTL, NICKBL), as Mystic's
      client: [Name] [Name] +3; else, from 100 columns, in a column beside the chat, as ANetBBS */
   void drawNames(bool again = false)
   {
      std::vector<S> u = users;
      std::sort(u.begin(), u.end(), [](const S& a, const S& b) { return lo(a) < lo(b); });
      S key; for(auto& x : u) key += x + ",";
      if((!namesX && !namesRows) || (!again && key == namesShown)) return;
      namesShown = key;
      if(namesX)
      {
         const int h = height();
         for(int r = 0; r < h; r++)
         {
            pbx_mc_goto(namesX, top + r);
            const size_t left_ = u.size() - std::min(u.size(), size_t(h - 2));
            if(!r) pbx_say(S_MRC_NAMES_HEAD, { std::to_string(u.size()) });
            else if(r == h - 1 && left_ > 1) pbx_say(S_MRC_NAMES_MORE, { std::to_string(left_) });
            else if(size_t(r) <= u.size()) pbx_say(S_MRC_NAMES_ROW, { plain(u[size_t(r - 1)]).substr(0, NAMES_W - 1) });
            else pbx_say(S_MRC_NAMES_ROW, { "" });
         }
         io.fullcolor(7);
         return;
      }
      size_t pad = 0, i = 0;
      if(namesRows > 1) for(auto& x : u) pad = std::max(pad, plain(x).size());
      for(int r = 0; r < namesRows; r++)
      {
         size_t used = 0;
         const size_t w = size_t(fNames.len);
         const byte b = byte(fNamesB.a), n = byte(fNames.a);
         pbx_mc_goto(fNames.x, fNames.y + r);
         for(; i < u.size(); i++)
         {
            S x = plain(u[i]);
            if(x.size() < pad) x.resize(pad, ' ');
            const bool last = i + 1 == u.size();
            if(used + x.size() + 3 + (last || r + 1 < namesRows ? 0 : 5) > w) break;
            io.fullcolor(b); pbx_mc_raw(" ["); io.fullcolor(n); pbx_mc_raw(x); io.fullcolor(b); pbx_mc_raw("]");
            used += x.size() + 3;
         }
         io.fullcolor(b);
         if(r + 1 == namesRows && i < u.size())
         {
            S m = " +" + std::to_string(u.size() - i);
            if(used + m.size() <= w) { pbx_mc_raw(m); used += m.size(); }
         }
         io.fullcolor(n);
         pbx_mc_raw(S(w - used, ' '));
      }
      io.fullcolor(7);
   }
   void drawStatus()
   {
      static const char *act[] = { "NUL", "LOW", "MED", "HI" };
      S a = act[std::max(0, std::min(3, atoi(stAct.c_str())))];
      clockShown = clockText();
      S n = std::to_string(users.size());
      if(themed)
      {
         put(fRoom, "#" + room); put(fTopic, topic); put(fScroll, scroll ? pbx_fill(S_MRC_SCROLLED, { std::to_string(scroll) }) : banner);
         put(fLat, std::to_string(latency), true); put(fChat, n, true); put(fMent, std::to_string(mentions), true);
         put(fClock, clockShown); put(fBbs, stBbs, true); put(fRooms, stRooms, true); put(fAct, a);
         if(fHeart.len) { pbx_mc_goto(fHeart.x, fHeart.y); io.fullcolor(byte(hub ? 10 : 12)); pbx_mc_raw(hub ? "\x03" : "x"); }
      }
      else
      {
         pbx_mc_goto(1, 1);
         pbx_say(S_MRC_TOP, { room, topic, scroll ? pbx_fill(S_MRC_SCROLLED, { std::to_string(scroll) }) : banner });
         pbx_mc_goto(1, bottom + 1);
         pbx_say(S_MRC_BOTTOM, { n, std::to_string(latency), std::to_string(mentions), clockShown, stBbs, stRooms, a, hub ? S_MRC_UP : S_MRC_DOWN });
      }
      drawNames();
   }
   void drawChat()
   {
      int h = height(), n = int(lines.size());
      int from = std::max(0, n - h - scroll);
      for(int r = 0; r < h; r++)
      {
         pbx_mc_goto(left, top + r);
         int i = from + r;
         size_t len = 0;
         if(i < n)
         {
            const Line& l = lines[size_t(i)];
            byte cur = 7;
            io.fullcolor(7);
            for(size_t k = 0; k < l.text.size(); k++)
            {
               if(l.attr[k] != cur) io.fullcolor(cur = l.attr[k]);
               io << l.text[k];
            }
            len = l.text.size();
         }
         io.fullcolor(7);
         if(int(len) < width) pbx_mc_raw(S(size_t(width) - len, ' '));
      }
   }
   void redraw()
   {
      pbx_mc_cls();
      if(themed) { blockAt(topAnsi); blockAt(botAnsi); }
      namesShown.clear();
      drawStatus(); drawNames(true); drawChat(); drawInput();
   }

   /* ---- a line of chat: colours |00-|23 only, wrapped at a word.  `raw` keeps
      what was said, so that another width wraps it again and /dlchatlog has it all */
   void add(const S& msg, bool mention = false, bool stamp = true)
   {
      raw.push_back({ msg, time(nullptr), mention, stamp });
      if(raw.size() > 5000) { raw.erase(raw.begin(), raw.begin() + 1000); rawFrom = rawFrom > 1000 ? rawFrom - 1000 : 0; }
      size_t added = wrap(raw.back());
      if(lines.size() > 1000) lines.erase(lines.begin(), lines.begin() + 200);
      if(scroll) scroll = int(std::min(lines.size(), size_t(scroll) + added));
   }
   void rewrap()
   {
      lines.clear(); scroll = 0;
      for(size_t i = std::max(rawFrom, raw.size() > 500 ? raw.size() - 500 : 0); i < raw.size(); i++) wrap(raw[i]);
   }
   size_t wrap(const Raw& r)
   {
      const bool stamp = clock && r.stamp;
      S t = r.text;
      Line all;
      byte a = 7;
      if(stamp)
      {
         /* the time's colours: the prompt's codes, which pbx_fill leaves out */
         S p = r.mention ? S_MRC_STAMP_ME : S_MRC_STAMP;
         size_t at = p.find("|&1");
         t = at != S::npos ? p.substr(0, at) + clockText(r.at) + p.substr(at + 3) + r.text : p + r.text;
      }
      for(size_t i = 0; i < t.size(); i++)
      {
         if(t[i] == '|' && i + 2 < t.size() && isdigit((unsigned char)t[i + 1]) && isdigit((unsigned char)t[i + 2]))
         {
            int c = (t[i + 1] - '0') * 10 + t[i + 2] - '0';
            if(c < 16) a = byte((a & 0xF0) | c);
            else if(c < 32) a = byte((a & 0x0F) | ((c & 7) << 4));
            i += 2;
            continue;
         }
         if((unsigned char)t[i] < 32 || t[i] == 127) continue;
         all.text += t[i]; all.attr.push_back(a);
      }
      const size_t w = size_t(width), ind = stamp ? 6 : 1;
      bool first = true;
      size_t added = 0;
      do
      {
         size_t room_ = first ? w : w - ind, cut = all.text.size();
         if(cut > room_)
         {
            cut = all.text.rfind(' ', room_);
            if(cut == S::npos || cut + 25 < room_ || cut == 0) cut = room_;
         }
         Line l;
         if(!first) { l.text.assign(ind, ' '); l.attr.assign(ind, 7); }
         l.text += all.text.substr(0, cut); l.attr.insert(l.attr.end(), all.attr.begin(), all.attr.begin() + long(cut));
         while(cut < all.text.size() && all.text[cut] == ' ') cut++;
         all.text.erase(0, cut); all.attr.erase(all.attr.begin(), all.attr.begin() + long(cut));
         lines.push_back(l);
         added++;
         first = false;
      } while(!all.text.empty());
      return added;
   }
   void show(const S& msg, bool mention = false) { add(msg, mention); drawChat(); drawInput(); }
   void say(const char *prompt, std::initializer_list<S> v = {})     /* a prompt as chat lines, colours kept */
   {
      S p = prompt, o;
      for(size_t i = 0; i < p.size(); i++)
      {
         if(p[i] == '|' && i + 2 < p.size() && p[i + 1] == '&' && isdigit((unsigned char)p[i + 2]))
         {
            size_t n = size_t(p[i + 2] - '0');
            if(n >= 1 && n <= v.size()) o += *(v.begin() + long(n - 1));
            i += 2;
         }
         else if(!p.compare(i, 3, "|CR")) { add(o, false, false); o.clear(); i += 2; }
         else o += p[i];
      }
      show(o);
   }
   static S fillKeep(const char *prompt, const S& v)          /* a prompt sent to others: |&1 filled, colours kept */
   {
      S p = prompt; size_t at;
      while((at = p.find("|&1")) != S::npos) p.replace(at, 3, v);
      return p;
   }

   /* ---- sending */
   void send(const S& to, const S& ext, const S& toRoom, const S& body, const S& fromRoom = S())
   {
      S b = mrc_ascii(body), l = me + "~~" + (fromRoom.empty() ? room : fromRoom) + "~" + to + "~" + ext + "~" + toRoom + "~" + b + "~\n";
      if(sock >= 0 && !pbx_tcp_send(sock, l.data(), l.size())) lost();
   }
   void server(const S& t) { send("SERVER", "", room, t); }
   void lost()
   {
      if(sock >= 0) pbx_tcp_close(sock);
      sock = -1; hub = false;
      say(S_MRC_LOST);
      drawStatus(); drawInput();
   }
   void hello()
   {
      joinRefused = false;
      server("IAMHERE");
      server("TERMSIZE:" + std::to_string(pbx_mc_cols()) + "x" + std::to_string(pbx_mc_rows()));
      PbxSettings st; st.load(syspath);
      S v = st.get("MRC", "SendIP", "No");
      if(!v.empty() && toupper((unsigned char)v[0]) == 'Y') { S ip = pbx_session_console ? pbx_session_console->peerAddress() : S(); if(!ip.empty()) server("USERIP:" + ip); }
      S who;
      for(char ch : plain(st.get("MRC", "InfoSysop", ""))) if(isalnum((unsigned char)ch)) who += ch;
      if(!who.empty() && user.level) server("BBSMETA: SecLevel(" + std::to_string(user.level) + ") SysOp(" + who + ")");
      send("NOTME", "", "", fillKeep(S_MRC_ENTERS, me));          /* after the lines the hub knows a registered name by */
      server("BANNERS");
      server("NEWROOM::" + room);
      server("USERLIST");
      hereAt = usersAt = bannersAt = time(nullptr);
      send("CLIENT", "", room, "LATENCY");
   }
   /* what the hub wants to hear again and again: it takes a silent caller for gone */
   void beat(time_t now)
   {
      if(!hub) return;
      if(now - hereAt >= 60)     { hereAt = now;    server(now - keyAt >= 600 ? "IAMHERE:AWAY" : "IAMHERE:ACTIVE"); }
      if(now - usersAt >= 20)    { usersAt = now;   server("USERLIST"); }
      if(now - bannersAt >= 480) { bannersAt = now; server("BANNERS"); }
   }
   /* a room's name as typed: capitals make another room.  Only the hub's own lobby is always small */
   static S roomName(S r)
   {
      r = trim(r);
      while(!r.empty() && r[0] == '#') r.erase(0, 1);
      return lo(r) == "lobby" ? S("lobby") : r;
   }
   void join(S r, bool tell)
   {
      r = roomName(r);
      if(r.empty() || r.size() > 20 || r.find_first_of("|~: ") != S::npos) { say(S_MRC_BADROOM); return; }
      server("NEWROOM:" + room + ":" + r);
      if(tell) send("NOTME", "", room, fillKeep(S_MRC_LEAVESROOM, me));
      room = r; topic.clear(); users.clear();
      if(tell) { send("NOTME", "", room, fillKeep(S_MRC_JOINSROOM, me)); say(S_MRC_NOWIN, { room }); }
      server("USERLIST");
      drawStatus(); drawInput();
   }
   void direct(const S& who, const S& text)
   {
      if(who.empty() || text.empty()) { say(S_MRC_USAGE_MSG); return; }
      send(who, "", "", "|15* |08(|15" + me + "|08/|14DirectMsg|08) |07" + text);
      say(S_MRC_DIRECT_TO, { who, col(textCol) + text });
   }
   void saveTwits() { S t; for(auto& x : twits) t += (t.empty() ? "" : ",") + x; pbx_userx_set("MRCTwits", t); }

   /* ---- what comes in */
   bool isTwit(const S& u) const { for(auto& t : twits) if(up(t) == up(u)) return true; return false; }
   void got(const S& l)
   {
      std::vector<S> f = split(l, '~');
      if(f.size() < 7) return;
      const S from = f[0], to = f[3], toRoom = f[5], msg = f[6];
      if(from == "SERVER")
      {
         size_t c = msg.find(':');
         S cmd = msg.substr(0, c), arg = c == S::npos ? S() : msg.substr(c + 1);
         if(cmd == "PBXHUB")
         {
            bool was = hub; hub = arg == "1";
            if(hub && !was) hello();
            if(!hub) say(was ? S_MRC_HUBDOWN : S_MRC_CONNECTING);
            drawStatus(); drawInput(); return;
         }
         bool mine = to.empty() || to == "CLIENT" || to == "ALL" || up(to) == up(me) || to == "NOTME";
         if(cmd == "LATENCY") { latency = std::min(999, atoi(arg.c_str())); drawStatus(); drawInput(); return; }
         if(cmd == "STATS")
         {
            std::vector<S> v = split(arg, ' ');
            if(v.size() > 3) { stBbs = v[0]; stRooms = v[1]; stAct = v[3]; drawStatus(); drawInput(); }
            return;
         }
         if(cmd == "BANNER") { if(banners.size() < 50 && std::find(banners.begin(), banners.end(), arg) == banners.end()) banners.push_back(arg); return; }
         if(!mine) return;
         if(cmd == "ROOMTOPIC")
         {
            size_t c2 = arg.find(':');
            if(c2 != S::npos && lo(arg.substr(0, c2)) == lo(room)) { topic = arg.substr(c2 + 1); drawStatus(); drawInput(); }
            return;
         }
         if(cmd == "USERROOM") { room = roomName(arg); drawStatus(); drawInput(); return; }
         if(cmd == "USERLIST") { users.clear(); for(S& u : split(arg, ',')) if(!trim(u).empty()) users.push_back(trim(u)); drawStatus(); drawInput(); return; }
         if(msg == "HELLO") { server("IAMHERE"); return; }
         if(cmd == "USERNICK") { if(!arg.empty() && up(to) == up(me)) { me = arg; say(S_MRC_NEWNICK, { me }); } return; }
         if(cmd == "TERMINATE") { say(S_MRC_TERMINATED, { arg }); done = true; return; }
         if(!toRoom.empty() && up(toRoom) != up(room)) return;
         /* a registered name must /identify before it may join: then join by ourselves (as ANetBBS) */
         S low = lo(plain(msg));
         auto has = [&](const char *w) { return low.find(w) != S::npos; };
         if(up(to) == up(me) || low.find(lo(me)) != S::npos)
         {
            if((has("cannot join") && has("identif")) || has("must identify") || has("invalid trust")) joinRefused = true;
            if(has("successfully identified"))                    /* asked again when we are in already: does no harm */
            {
               if(joinRefused) send("NOTME", "", "", fillKeep(S_MRC_ENTERS, me));      /* nobody saw the first one */
               joinRefused = false;
               server("NEWROOM::" + room);                        /* the hub answers with the topic */
               server("USERLIST");
               usersAt = time(nullptr);
            }
         }
         show(msg);
         return;
      }
      if(from == "CLIENT") return;
      if(lo(toRoom) == "ctcp_echo_channel") { ctcp(from, to, msg); return; }
      if(!toRoom.empty() && up(toRoom) != up(room)) return;
      bool toMe = up(to) == up(me), fromMe = up(from) == up(me);
      if(!to.empty() && to != "NOTME" && !toMe) return;
      if(to == "NOTME" && fromMe) return;
      if(to.empty() && toRoom.empty() && shield && !fromMe) return;
      if(isTwit(from)) return;
      if(toMe) lastFrom = from;
      /* my name in what someone else wrote (after the name in front) */
      S p = plain(msg); size_t sp = p.find(' ');
      bool mention = !fromMe && to != "NOTME" && (toMe || (sp != S::npos && up(p.substr(sp)).find(up(me)) != S::npos));
      if(mention)
      {
         named.push_back({ toRoom, from, msg, time(nullptr) });
         if(named.size() > 50) named.erase(named.begin());
      }
      if(mention) { mentions = std::min(99, mentions + 1); io << '\7'; drawStatus(); }
      bool known = false;
      for(auto& u : users) if(up(u) == up(from)) known = true;
      if(!known) { users.push_back(from); drawNames(); }
      show(msg, mention);
   }
   void ctcp(const S& from, const S& to, const S& msg)
   {
      if(up(from) == up(me)) return;
      S r = msg, typ = up(word(r));
      if(typ == "[CTCP]")
      {
         S who = word(r), tgt = word(r), cmd = up(word(r)), a;
         if(tgt != "*" && up(tgt) != up(me) && up(tgt) != "#" + up(room)) return;
         time_t t = time(nullptr); char b[40]; strftime(b, sizeof b, "%m/%d/%y %H:%M", localtime(&t));
         if(cmd == "VERSION") a = "VERSION PB-X MRC client " PBX_VERSION;
         else if(cmd == "TIME") a = S("TIME ") + b;
         else if(cmd == "PING") a = "PING " + r;
         else if(cmd == "CLIENTINFO") a = "CLIENTINFO VERSION TIME PING CLIENTINFO";
         else return;
         send(from, "", "ctcp_echo_channel", "[CTCP-REPLY] " + me + " " + a, "ctcp_echo_channel");
      }
      else if(typ == "[CTCP-REPLY]" && up(to) == up(me)) { S who = word(r); say(S_MRC_CTCP, { who, r }); }
   }

   /* /mentions: where the name was said since the last look */
   void showMentions()
   {
      if(named.empty()) say(S_MRC_NOMENTIONS);
      else
      {
         say(S_MRC_MENTIONS, { std::to_string(named.size()) });
         for(auto& n : named)
         {
            S head = S_MRC_MENTION;
            const S v[] = { clockText(n.at), n.room.empty() ? S("*") : n.room, n.from };
            for(int k = 0; k < 3; k++) { S c = "|&" + std::to_string(k + 1); size_t at; while((at = head.find(c)) != S::npos) head.replace(at, 3, v[k]); }
            add(head, false, false);
            add("    " + n.text, false, false);
         }
         named.clear();
         drawChat();
      }
      mentions = 0;
      drawStatus(); drawInput();
   }
   /* /dlchatlog: everything of this visit, /cls or not, as a text file */
   void sendLog()
   {
      char h[1024];
      pbx_host_path((S(mypath) + "MRCCHAT.TXT").c_str(), h, sizeof h);
      FILE *f = fopen(h, "wb");
      if(!f) { LOG(1, "MRC: can't write the chat log"); return; }
      for(auto& r : raw)
      {
         char b[32]; strftime(b, sizeof b, "%Y-%m-%d %H:%M  ", localtime(&r.at));
         fprintf(f, "%s%s\r\n", b, plain(r.text).c_str());
      }
      fclose(f);
      if(hub) { server("IAMHERE"); hereAt = time(nullptr); }
      pbx_send_file(h);
      unlink(h);
      keyAt = time(nullptr);
      redraw();
   }

   /* ---- what is typed */
   void command(S rest)
   {
      S c = up(word(rest));
      if(c == "/?") say(S_MRC_HELP);
      else if(c == "/Q" || c == "/QUIT" || c == "/EXIT")
      {
         send("NOTME", "", "", fillKeep(S_MRC_LEAVES, me) + (rest.empty() ? "" : " |07(|15" + rest + "|07)"));
         done = true;
      }
      else if(c == "/JOIN" || c == "/J") join(rest, true);
      else if(c == "/ME") { if(!rest.empty()) send("", "", room, "|15* |13" + me + " " + rest); }
      else if(c == "/B")
      {
         if(shield) say(S_MRC_SHIELD);
         else if(!rest.empty()) send("", "", "", "|15* |08(|15" + me + "|08/|14Broadcast|08) |07" + rest);
      }
      else if(c == "/T" || c == "/MSG" || c == "/M" || c == "/PM" || c == "/TELL") { S w = word(rest); direct(w, rest); }
      else if(c == "/R") direct(lastFrom, rest);
      else if(c == "/TOPIC") { if(rest.size() > 55) say(S_MRC_LONGTOPIC); else server("NEWTOPIC:" + room + ":" + rest); }
      else if(c == "/WHO") { S l; for(auto& u : users) l += (l.empty() ? "" : ", ") + u; say(S_MRC_WHO, { room, l }); }
      else if(c == "/CLS" || c == "/CLEAR") { lines.clear(); rawFrom = raw.size(); scroll = 0; redraw(); }
      else if(c == "/DLCHATLOG") sendLog();
      else if(c == "/BBSES") server(trim("CONNECTED " + rest));
      else if(c == "/ROOMS") server("LIST");
      else if(c == "/QUOTE") server(rest);
      else if(c == "/MENTIONS") showMentions();
      else if(c == "/TWIT")
      {
         S a = up(word(rest)), n = word(rest);
         if(a == "ADD" && !n.empty()) { if(!isTwit(n)) twits.push_back(n); saveTwits(); }
         else if(a == "DEL" && !n.empty()) { twits.erase(std::remove_if(twits.begin(), twits.end(), [&](const S& t) { return up(t) == up(n); }), twits.end()); saveTwits(); }
         else if(a == "CLEAR") { twits.clear(); saveTwits(); }
         S l; for(auto& t : twits) l += (l.empty() ? "" : ", ") + t;
         say(S_MRC_TWITS, { l });
      }
      else if(c == "/CTCP")
      {
         S t = word(rest), k = rest.empty() ? S("VERSION") : up(rest);
         if(t.empty()) { say(S_MRC_USAGE_CTCP); return; }
         send(t == "*" || t[0] == '#' ? S() : t, "", "ctcp_echo_channel", "[CTCP] " + me + " " + t + " " + k, "ctcp_echo_channel");
      }
      else if(c == "/SET") set(rest);
      else if(c == "/THEME") { set("THEME " + rest); }
      else if(c == "/VERSION") { server("VERSION"); show("|07- |13PB-X MRC client " PBX_VERSION); }
      else server(c.substr(1) + (rest.empty() ? "" : " " + rest));        /* /motd, /identify, /register, /help ... */
   }
   void set(S rest)
   {
      S k = up(word(rest)), v = trim(rest);
      int n = atoi(v.c_str());
      if(k == "TEXTCOLOR" && n > 0 && n < 16) { textCol = n; pbx_userx_set("MRCTextColor", v); }
      else if(k == "NICKCOLOR" && n > 0 && n < 16) { nickCol = n; pbx_userx_set("MRCNickColor", v); }
      else if(k == "CLOCK") { clock = n == 12 ? 12 : up(v) == "OFF" ? 0 : 24; pbx_userx_set("MRCClock", std::to_string(clock)); rewrap(); drawChat(); }
      else if(k == "ROOM" && !roomName(v).empty() && v.size() <= 20) pbx_userx_set("MRCRoom", roomName(v));
      else if(k == "NAMES")
      {
         names = up(v) != "OFF"; pbx_userx_set("MRCNames", names ? "On" : "Off");
         if(!themed) { layout(); rewrap(); redraw(); }
         say(S_MRC_NAMES_SET, { names ? "on" : "off" });
         return;
      }
      else if(k == "SHIELD") { shield = up(v) == "ON"; pbx_userx_set("MRCShield", shield ? "On" : "Off"); }
      else if(k == "THEME")
      {
         theme = up(v) == "NONE" ? S() : lo(v);
         bool ok = loadTheme();
         if(!ok) layout();
         rewrap();
         if(ok || theme.empty()) pbx_userx_set("MRCTheme", theme.empty() ? "none" : theme);
         redraw();
         if(!ok && !theme.empty()) { say(S_MRC_NOTHEME, { v }); return; }
      }
      else if(k == "PIN") pin = up(v) == "OFF" ? S() : v;          /* not kept for the next call */
      say(S_MRC_SETTINGS, { std::to_string(textCol), std::to_string(nickCol), clock ? std::to_string(clock) : "off",
                            shield ? "on" : "off", theme.empty() ? "none" : theme, pin.empty() ? "off" : pin, pbx_userx_get("MRCRoom", room) });
   }
   void enter()
   {
      S t = trim(input);
      input.clear(); hist = -1;
      if(t.empty()) { drawInput(); return; }
      if(!secretAt(t) && (history.empty() || history.back() != t)) history.push_back(t);
      if(scroll) { scroll = 0; drawStatus(); drawChat(); }
      if(t[0] == '/') command(t);
      else if(!hub) say(S_MRC_HUBDOWN);
      else if(!pin.empty()) direct(pin, t);
      else send("", "", room, "|08<" + col(nickCol) + me + "|08> " + col(textCol) + t);
      if(!done) drawInput();
   }
   void complete()
   {
      size_t p = input.rfind(' '); p = p == S::npos ? 0 : p + 1;
      S w = up(input.substr(p));
      if(w.empty()) return;
      for(auto& u : users) if(up(u).compare(0, w.size(), w) == 0) { input = input.substr(0, p) + u + " "; drawInput(); return; }
   }
   void key(int k)
   {
      int page = height() - 1;
      keyAt = time(nullptr);
      switch(k)
      {
         case 13: enter(); return;
         case 8: case 127: case MK_DEL: if(!input.empty()) { input.pop_back(); drawInput(); } return;
         case 25: case MK_ESC: input.clear(); drawInput(); return;
         case 9: complete(); return;
         case 12: redraw(); return;
         case MK_PGUP: scroll = std::max(0, std::min(int(lines.size()) - height(), scroll + page)); drawStatus(); drawChat(); drawInput(); return;
         case MK_PGDN: scroll = std::max(0, scroll - page); drawStatus(); drawChat(); drawInput(); return;
         case MK_UP: if(!history.empty()) { hist = hist < 0 ? int(history.size()) - 1 : std::max(0, hist - 1); input = history[size_t(hist)]; drawInput(); } return;
         case MK_DOWN: if(hist >= 0) { if(++hist >= int(history.size())) { hist = -1; input.clear(); } else input = history[size_t(hist)]; drawInput(); } return;
         case MK_LEFT: case MK_RIGHT:
            textCol = (textCol + (k == MK_RIGHT ? 0 : 13)) % 15 + 1;
            pbx_userx_set("MRCTextColor", std::to_string(textCol));
            say(S_MRC_COLOR, { col(textCol) });
            return;
      }
      if(k >= 32 && k < 256 && k != '~' && input.size() < 140)
      {
         input += char(k);
         if(int(input.size()) < fIn.len && !(input.size() % 10 == 0) && !secretAt(input)) { io << char(k); io.flush(); }
         else drawInput();
      }
   }
   enum { NAMES_W = 20 };
   void layout()
   {
      themed = false; left = 1; top = 2; width = pbx_mc_cols() - 1; bottom = pbx_mc_rows() - 2;
      namesRows = 0; namesX = 0;
      if(names && pbx_mc_cols() >= 100) { width -= NAMES_W + 1; namesX = width + 2; }
   }
};
}

void
pbx_mrc(char *data)
{
   PbxSettings st;
   st.load(syspath);
   S on = st.get("MRC", "Enabled", "No");
   if(on.empty() || toupper((unsigned char)on[0]) != 'Y') { pbx_say(S_MRC_OFF, {}); return; }
   if(!ansi_mode) { pbx_say(S_MRC_NEEDANSI, {}); return; }
   Chat c;
   S n = trim(user.alias);                                 /* never the real name: every board on the network sees it */
   if(n.empty()) n = "Caller " + std::to_string(node_number);
   for(char ch : mrc_ascii(n)) if(ch != '|' && ch != ',' && c.me.size() < 30) c.me += ch == ' ' ? '_' : ch;
   if(c.me.empty()) c.me = "Caller_" + std::to_string(node_number);        /* nothing left of the handle */
   if(up(c.me) == "SERVER" || up(c.me) == "CLIENT" || up(c.me) == "NOTME") c.me += "_";
   int port = atoi(st.get("MRC", "LocalPort", "5005").c_str());
   c.sock = pbx_tcp_connect("127.0.0.1", port);
   if(c.sock < 0) { pbx_say(S_MRC_OFF, {}); return; }
   S room = data ? trim(data) : S();
   if(room.empty()) room = pbx_userx_get("MRCRoom", st.get("MRC", "Room", "lobby"));
   c.room = Chat::roomName(room).substr(0, 20);
   if(c.room.empty()) c.room = "lobby";
   c.textCol = std::max(1, std::min(15, atoi(pbx_userx_get("MRCTextColor", "7").c_str())));
   c.nickCol = std::max(1, std::min(15, atoi(pbx_userx_get("MRCNickColor", "11").c_str())));
   c.clock = atoi(pbx_userx_get("MRCClock", "24").c_str());
   c.names = pbx_userx_get("MRCNames", "On") != "Off";
   c.shield = pbx_userx_get("MRCShield", "Off") == "On";
   for(S& t : split(pbx_userx_get("MRCTwits", ""), ',')) if(!t.empty()) c.twits.push_back(t);
   c.theme = lo(pbx_userx_get("MRCTheme", st.get("MRC", "Theme", "original")));
   if(c.theme == "none") c.theme.clear();
   if(!c.loadTheme()) c.layout();
   LOG(1, "Entered MRC chat");
   c.redraw();
   c.say(S_MRC_WELCOME, { c.me, c.room });

   time_t triedAt = 0;
   while(!c.done)
   {
      if(pbx_mc_key_within(30)) { c.key(pbx_mc_key()); continue; }
      if(c.sock >= 0)
      {
         char b[4096]; int r;
         while(c.sock >= 0 && (r = pbx_tcp_recv(c.sock, b, sizeof b, 0)) != 0)
         {
            if(r < 0) { c.lost(); break; }
            c.in.append(b, size_t(r));
            size_t e;
            while((e = c.in.find('\n')) != S::npos) { S l = c.in.substr(0, e); c.in.erase(0, e + 1); c.got(l); }
            if(c.in.size() > 65536) c.in.clear();
            if(r < int(sizeof b)) break;
         }
      }
      time_t now = time(nullptr);
      if(c.sock < 0 && now - triedAt >= 5)                 /* pbxd took over other settings, or was started again */
      {
         triedAt = now;
         PbxSettings s2; s2.load(syspath);
         c.in.clear();
         c.sock = pbx_tcp_connect("127.0.0.1", atoi(s2.get("MRC", "LocalPort", "5005").c_str()));
      }
      c.beat(now);
      if(!c.banners.empty() && now - c.bannerAt >= 10)
      {
         c.bannerAt = now;
         c.banner = plain(c.banners[size_t(c.bannerNo++) % c.banners.size()]);
         c.drawStatus(); c.drawInput();
      }
      else if(c.clockShown != c.clockText()) { c.drawStatus(); c.drawInput(); }
   }
   if(c.sock >= 0) { c.send("SERVER", "", "", "LOGOFF"); pbx_tcp_close(c.sock); }
   pbx_mc_cls();
   LOG(1, "Left MRC chat");
}
