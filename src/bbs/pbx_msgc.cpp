/*
 * pbx_msgc.cpp - PB-X: the Message Center (menu function 82)
 *
 * Mystic-style message reading: the read question, the lightbar message
 * index (ANSIMLST), the lightbar reader (ANSIMRD), new-message scans,
 * searches, the group list and posting with the built-in editor
 * (pbx_msged2.cpp).  ProBoard's own message functions are left as they are.
 *
 * Everything shown comes from outside: the screens are display files in the
 * theme's TXTFILES (Mystic's names and its |!n / |&n codes), the texts are
 * language prompts 400-441 (pbx_newprompts.hpp).  docs/MSGCENTER.md.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_MsgBase
#include <string>
#include <vector>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <ctime>
#include <chrono>
#include <thread>
#include <algorithm>
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_fit.hpp"
#include "pbx_areaorder.hpp"
#include "pbx_prompt.hpp"
void pbx_msggroup_screen();        /* setarea.cpp */
#include "session.hpp"
#include "pbx_codes.hpp"
#include "pbx_lang.hpp"
#include "pbx_msgc.hpp"
#include "pbx_hd.hpp"
#include "pbx_msgart.hpp"
#include "pbx_lightbar.hpp"
#include "pbx_browse.hpp"
#include "pbx_callerset.hpp"

/* ------------------------------------------------------------- keys */
namespace
{
int g_pend = -1;

int rawk(int ms)
{
   if(g_pend >= 0) { int k = g_pend; g_pend = -1; return k; }
   if(int c = (unsigned char)io.inputbuffer.getnext()) return c;   /* a key a |#V / |#H pop-up chose */
   auto start = std::chrono::steady_clock::now();
   for(;;)
   {
      io.flush();
      byte k = io.readkey();
      if(k) return k;
      if(ms >= 0 && std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(ms)) return -1;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
   }
}
}

/* PB-X: wait up to ms for a key; false = none came (the key stays for pbx_mc_key) */
bool pbx_mc_key_within(int ms)
{
   if(g_pend >= 0 || io.inputbuffer.pollnext()) return true;
   int c = rawk(ms);
   if(c < 0) return false;
   g_pend = c;
   return true;
}

int pbx_mc_key()
{
   int c = rawk(-1);
   if(c == 13) { int d = rawk(15); if(d >= 0 && d != 10 && d != 0) g_pend = d; return 13; }
   if(c == 0) return pbx_mc_key();
   if(c != 27) return c;
   int behind, k = pbx_mc_after_esc(behind);
   if(behind >= 0) g_pend = behind;
   return k ? k : pbx_mc_key();
}

/* PB-X: an Escape was read: the rest of an arrow or function key, as MK_*; 0 = a key without a
   name here, MK_ESC = the Escape key itself (behind = the key read after it, -1 = none) */
int pbx_mc_after_esc(int& behind)
{
   behind = -1;
   int d = rawk(120);
   if(d < 0) return MK_ESC;
   if(d != '[' && d != 'O') { behind = d; return MK_ESC; }
   std::string p;
   int e;
   for(;;)
   {
      e = rawk(200);
      if(e < 0) return MK_ESC;
      if(isdigit(e) || e == ';') { p += char(e); continue; }
      break;
   }
   switch(e)
   {
      case 'A': return MK_UP;
      case 'B': return MK_DOWN;
      case 'C': return MK_RIGHT;
      case 'D': return MK_LEFT;
      case 'H': return MK_HOME;
      case 'F': case 'K': return MK_END;
      case 'V': return MK_PGUP;          /* SyncTERM and the programs that send its keys */
      case 'U': return MK_PGDN;
      case '@': return MK_INS;
      case '~':
         switch(atoi(p.c_str()))
         {
            case 1: case 7: return MK_HOME;
            case 2: return MK_INS;
            case 3: return MK_DEL;
            case 4: case 8: return MK_END;
            case 5: return MK_PGUP;
            case 6: return MK_PGDN;
         }
   }
   return 0;
}

/* ------------------------------------------------------------ output */
void pbx_mc_raw(const std::string& s)            /* no codes read: caller text */
{
   for(char c : s) io << c;
}

void pbx_mc_cls()                                 /* always clears (the caller's "clear screen" setting is for menus) */
{
   if(ansi_mode || avatar) io << "\x1b[0m\x1b[2J\x1b[H"; else io << "\r\n";
   linecounter(0);
}

void pbx_mc_goto(int x, int y)
{
   if(!ansi_mode && !avatar) return;
   io << (char *)form("\x1b[%d;%dH", y, x);
}

void pbx_mc_info(std::initializer_list<std::string> v)
{
   for(auto& s : pbx_prompt_info) s.clear();
   int i = 1;
   for(const std::string& s : v) { if(i < 15) pbx_prompt_info[i == 10 ? 0 : i] = s; i++; }
}

/* the last row NAME.C40.ANS (or NAME.C40S.ANS, where that is shown) writes on or marks (|!1); 0 = there is none */
static int narrow_height(const char *name)
{
   std::vector<std::string> dirs = pbx_text_dirs;
   dirs.insert(dirs.begin(), cfg.txtpath);
   std::string all;
   for(std::string p : dirs)
   {
      if(!p.empty() && p.back() != '\\' && p.back() != '/') p += '\\';
      p += name;
      File f;
      if(!(pbx_short_screen() && f.open((p + ".C40S.ANS").c_str(), fmode_read)) && !f.open((p + ".C40.ANS").c_str(), fmode_read)) continue;
      char b[4096];
      for(int n; (n = f.read(b, sizeof b)) > 0;) all.append(b, size_t(n));
      break;
   }
   const int cols = pbx_mc_cols();
   int x = 1, y = 1, last = 0;
   auto two = [&](size_t i) { return i + 1 < all.size() && isdigit((unsigned char)all[i]) && isdigit((unsigned char)all[i + 1]) ? (all[i] - '0') * 10 + all[i + 1] - '0' : -1; };
   for(size_t i = 0; i < all.size(); i++)
   {
      const char c = all[i];
      if(c == 26) break;                                          /* SAUCE follows */
      if(c == '\r') { x = 1; continue; }
      if(c == '\n') { y++; continue; }
      if(c == 12) { x = y = 1; continue; }
      if(c == 27 && i + 1 < all.size() && all[i + 1] == '[')
      {
         int n[2] = { 0, 0 }, k = 0;
         for(i += 2; i < all.size() && (isdigit((unsigned char)all[i]) || all[i] == ';' || all[i] == '?'); i++)
         {
            if(all[i] == ';') k++;
            else if(all[i] != '?' && k < 2) n[k] = std::min(999, n[k] * 10 + all[i] - '0');
         }
         const int by = std::max(1, n[0]);
         switch(i < all.size() ? all[i] : 0)
         {
            case 'H': case 'f': y = by; x = std::max(1, n[1]); break;
            case 'A': y = std::max(1, y - by); break;
            case 'B': y += by; break;
            case 'C': x = std::min(cols, x + by); break;
            case 'D': x = std::max(1, x - by); break;
            case 'd': y = by; break;
            case 'J': if(n[0] == 2) x = y = 1; break;
         }
         continue;
      }
      if(c == '|' && i + 2 < all.size())
      {
         const char a = all[i + 1], b = all[i + 2];
         const int v = two(i + 3);
         if(a == '[' && b == 'Y' && v >= 0) { y = std::max(1, v); i += 4; continue; }
         if(a == '[' && b == 'X' && v >= 0) { x = std::max(1, v); i += 4; continue; }
         if(a == '$' && v >= 0) { last = std::max(last, y); i += 4; continue; }
         if(a == 'C' && b == 'L') x = y = 1;
         else if(a == 'C' && b == 'R') { x = 1; y++; }
         else if(a == '!' || a == '&') last = std::max(last, y);
         i += 2;
         continue;
      }
      if((unsigned char)c < 32) continue;
      if(x > cols) { x = 1; y++; }
      last = std::max(last, y);
      x++;
   }
   return last;
}

/* false: the theme's screen for narrow callers has more rows than this caller.  The themes' are made for
   40 x 50, and what stood below the edge was written over the last row or scrolled the rest away */
bool pbx_mc_screen_fits(const char *name)
{
   if(pbx_mc_cols() >= 80) return true;
   if(pbx_petscii) return false;                             /* 25 rows: the 40 column templates are taller */
   /* the terminal's own height, not the caller's setting: that one is often still 24 on a screen with 50 rows */
   int r = pbx_session_console ? pbx_session_console->termRows() : 0;
   return !ansi_mode || narrow_height(name) <= (r > 10 ? r : pbx_mc_rows());
}

/* a template screen; false if the theme has none that fits (then PB-X draws its own) */
bool pbx_mc_screen(const char *name)
{
   pbx_clear_screen_info();
   pbx_mc_cls();
   if(!pbx_mc_screen_fits(name)) return false;
   pbx_petscii_template = pbx_petscii;
   word saved = user.uFlags;
   user.uFlags &= ~UFLAG_PAUSE;            /* a template is never paused */
   char r = showansasc((char *)name, NULL);
   pbx_petscii_template = false;
   user.uFlags = saved;
   linecounter(0);
   return r != ANS_NOFILE;
}

int pbx_mc_cols()
{
   int c = pbx_session_console ? pbx_session_console->termCols() : 80;
   return c < 20 ? 80 : pbx_view_cols(c);
}
int pbx_mc_rows()
{
   int r = user.screenLength > 10 ? user.screenLength : 24;
   if(pbx_session_console && pbx_session_console->termRows() > 10 && pbx_session_console->termRows() < r)
      r = pbx_session_console->termRows();
   return r;
}

/* a line of text read with the language prompt in front */
std::string pbx_mc_ask(const char *prompt, int max, const char *def)
{
   io << prompt;
   if(max > 250) max = 250;
   std::string b = def ? def : "";
   if((int)b.size() > max) b.resize(size_t(max));
   pbx_mc_raw(b);                          /* the answer starts as the default and can be edited */
   for(;;)
   {
      int k = pbx_mc_key();
      if(k == 13) break;
      if(k == MK_ESC) { while(!b.empty()) { b.pop_back(); io << "\b \b"; } break; }
      if(k == 8 || k == 127 || k == MK_LEFT || k == MK_DEL) { if(!b.empty()) { b.pop_back(); io << "\b \b"; } continue; }
      if(k == 25) { while(!b.empty()) { b.pop_back(); io << "\b \b"; } continue; }   /* Ctrl-Y: clear */
      if(k >= 32 && k < 256 && (int)b.size() < max) { b += char(k); io << char(k); }
   }
   io << "\r\n";
   return b;
}

/* ---------------------------------------------------------- areas */
bool pbx_mc_can_read(MsgArea& ma)
{
   return check_access(ma.readLevel, ma.readFlags, ma.readFlagsNot) || ma.sysopAccess();
}
bool pbx_mc_can_write(MsgArea& ma)
{
   return check_access(ma.writeLevel, ma.writeFlags, ma.writeFlagsNot) || ma.sysopAccess();
}
bool pbx_mc_in_group(MsgArea& ma, int group)
{
   if(!group || ma.allGroups) return true;
   for(int g = 0; g < 4; g++) if(ma.groups[g] == group) return true;
   return false;
}

/* the message numbers in an area (in order), all of them or those past "after".
   Reads a header for each: ask only for what is needed, areas can be big */
std::vector<long> pbx_mc_numbers(int area, long after)
{
   std::vector<long> v;
   Message m;
   if(!m.setArea(area)) return v;
   long n = m.msgArea->lowMsg();
   if(n < 1) n = 1;
   if(n <= after) n = after + 1;
   long high = m.msgArea->highMsg();
   for(int guard = 0; n <= high && guard < 2000000; guard++)
   {
      long got = m.msgBase()->readMsg(m, n);
      if(got < 1 || got > high) break;
      if(got < n) { n++; continue; }
      v.push_back(got);
      n = got + 1;
   }
   return v;
}

/* PB-X: |00 to |31 in this area's messages are shown as colours (pbxcfg "Color codes"); the area record's
   last spare byte, bit 1, says no */
bool pbx_mc_codes(MsgArea& ma) { return (ma.extra[sizeof ma.extra - 1] & 2) == 0; }

static std::string wholeText(Message& m)
{
   std::string all;
   char buf[512];
   for(long off = 0;; off += 511)
   {
      word l = m.readText(buf, off, 511);
      if(!l) break;
      all.append(buf, l);
      if(l < 511) break;
   }
   return all;
}

/* the text of a message as lines (kludges out unless asked).  art: a message with ANSI codes comes back
   as the finished rows of its picture (pbx_msgart.cpp) */
struct ArtText
{
   PbxArtView view;
   bool is = false, ice = false;        /* it is one; it wants bright backgrounds */
};
static std::vector<std::string> messageText(Message& m, bool kludges, int width, ArtText *art)
{
   std::string all = wholeText(m);
   std::vector<std::string> out;
   std::string line;
   auto push = [&](std::string s)
   {
      bool kl = !s.empty() && s[0] == 1;
      if(!kl && s.compare(0, 8, "SEEN-BY:") == 0) kl = true;
      if(kl && !kludges) return;
      if(kl && s[0] == 1) s[0] = '@';
      else if(kl) s.insert(0, 1, '@');
      if(width < 10) width = 79;
      while((int)s.size() > width)
      {
         size_t cut = s.rfind(' ', size_t(width));
         if(cut == std::string::npos || cut < size_t(width / 2)) cut = size_t(width);
         out.push_back(s.substr(0, cut));
         s.erase(0, cut);
         if(!s.empty() && s[0] == ' ') s.erase(0, 1);
      }
      out.push_back(s);
   };
   if(art && (pbx_is_art(all) || (art->view.codes && pbx_has_codes(all))))
   {
      art->is = true;
      std::string pic;
      for(size_t i = 0; i < all.size(); )               /* the lines that aren't the writer's go first */
      {
         size_t e = std::min(all.find_first_of("\r\n", i), all.size()), next = std::min(e + 1, all.size());
         if(next < all.size() && all[e] == '\r' && all[next] == '\n') next++;
         if(all[i] == 1 || !all.compare(i, 8, "SEEN-BY:")) push(all.substr(i, e - i));
         else pic.append(all, i, next - i);
         i = next;
      }
      for(std::string& r : pbx_art_rows(pic, art->view, art->ice)) out.push_back(r);
      all.clear();
   }
   for(size_t i = 0; i < all.size(); i++)
   {
      char c = all[i];
      if(c == char(0x8D)) continue;                       /* soft return */
      if(c == '\n' && i && all[i - 1] == '\r') continue;  /* CR LF */
      if(c == '\r' || c == '\n') { push(line); line.clear(); continue; }
      if(c == 0) continue;
      line += c;
   }
   if(!line.empty()) push(line);
   while(!out.empty() && out.back().empty()) out.pop_back();
   std::vector<std::string> sub;
   if(kludges && m.msgBase()->readKludges(m, sub) && !sub.empty())   /* JAM keeps them out of the text */
   {
      std::vector<std::string> body;
      body.swap(out);
      auto tail = [](const std::string& s) { return !s.compare(0, 8, "SEEN-BY:") || !s.compare(0, 5, "PATH:") || !strnicmp(s.c_str(), "Via", 3); };
      for(auto& k : sub) if(!tail(k)) push("\x01" + k);
      if(!out.empty()) out.push_back("");
      out.insert(out.end(), body.begin(), body.end());
      bool gap = false;
      for(auto& k : sub) if(tail(k)) { if(!gap) { out.push_back(""); gap = true; } push("\x01" + k); }
   }
   return out;
}
std::vector<std::string> pbx_mc_text(Message& m, bool kludges, int width) { return messageText(m, kludges, width, nullptr); }
/* for a reply: characters only, what an ANSI message shows and not its codes */
std::vector<std::string> pbx_mc_quote(Message& m, int width, bool kludges)
{
   ArtText art;
   art.view.colors = false;
   std::vector<std::string> out;
   for(std::string s : messageText(m, kludges, width, &art))
   {
      for(char& c : s) if(c != '\t') c = pbx_safe_char(c);
      while(int(s.size()) > width)                          /* a row of a picture is cut, text goes on in the next line */
      {
         size_t cut = s.rfind(' ', size_t(width));
         if(cut == std::string::npos || cut < size_t(width / 2)) { s.resize(size_t(width)); break; }
         out.push_back(s.substr(0, cut));
         s.erase(0, cut + 1);
      }
      while(art.is && !s.empty() && s.back() == ' ') s.pop_back();
      out.push_back(s);
   }
   return out;
}

/* ------------------------------------------------------- the center */
namespace
{
std::string trim(std::string s)
{
   while(!s.empty() && s.back() == ' ') s.pop_back();
   size_t i = s.find_first_not_of(' ');
   return i == std::string::npos ? "" : s.substr(i);
}
std::string lower(std::string s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
std::string dateStr(Date d)
{
   char b[16];
   snprintf(b, sizeof b, "%02d %s %02d", d[0], months_short[d[1]], d[2] % 100);
   return b;
}
std::string timeStr(Time t) { char b[8]; snprintf(b, sizeof b, "%02d:%02d", t[0], t[1]); return b; }

bool toMe(Message& m)
{
   return !strcmpl(m.to, user.name) || (user.alias[0] && !strcmpl(m.to, user.alias));
}
/* the messages to the caller past "after" that they may read */
std::vector<long> newToMe(int area, long after)
{
   std::vector<long> maybe, v;
   Message m;
   if(!m.setArea(area)) return v;
   if(!m.msgBase()->maybeToUser(*m.msgArea, after, maybe)) maybe = pbx_mc_numbers(area, after);
   for(long n : maybe)
      if(n > after && m.read(n, area) && m.readAccess() && toMe(m)) v.push_back(n);
   return v;
}
bool fromMe(Message& m)
{
   if(strcmpl(m.from, user.name) && (!user.alias[0] || strcmpl(m.from, user.alias))) return false;
   return (m.attr & MSGATTR_LOCAL) || pbx_mc_kludge(m, "REPLYADDR").empty();      /* Internet mail that came in from somebody with the same name isn't the caller's */
}

/* a name or a subject: it can't do anything to the caller's screen either */
std::string field(const char *t) { std::string s = t; for(char& c : s) c = pbx_safe_char(c); return s; }

/* the whole screen, for pictures */
int allRows()
{
   int r = pbx_session_console ? pbx_session_console->termRows() : 0;
   return r > 10 ? r : pbx_mc_rows();
}
void artRow(const std::string& row, int y, int attr)
{
   pbx_mc_goto(1, y);
   io.fullcolor(byte(attr));
   io.clreol();                         /* first: after column 80 some terminals are on the next line already */
   pbx_mc_raw(y >= allRows() ? pbx_art_cut(row, pbx_mc_cols() - 1) : row);      /* the corner would scroll the screen */
}

/* Z in the reader: the picture alone, on the whole screen */
void artScreen(const std::vector<std::string>& rows)
{
   int top = 0, h = allRows();
   for(;;)
   {
      const int last = std::max(0, int(rows.size()) - h);
      top = std::max(0, std::min(top, last));
      for(int r = 0; r < h; r++) artRow(top + r < int(rows.size()) ? rows[size_t(top + r)] : "", 1 + r, 7);
      pbx_mc_goto(1, 1);
      int k = pbx_mc_key();
      if(k == MK_UP) top--;
      else if(k == MK_DOWN) top++;
      else if(k == MK_PGUP) top -= h;
      else if(k == MK_HOME) top = 0;
      else if(k == MK_END) top = last;
      else if((k == MK_PGDN || k == ' ' || k == 13) && top < last) top += h;
      else if(k != MK_PGDN) return;
   }
}

/* one comma-separated word of a prompt (status words) */
std::string word(const char *list, int n)
{
   std::string s = list;
   size_t a = 0;
   for(int i = 0; i < n; i++) { a = s.find(',', a); if(a == std::string::npos) return ""; a++; }
   size_t b = s.find(',', a);
   return s.substr(a, b == std::string::npos ? std::string::npos : b - a);
}
std::string status(Message& m)
{
   std::string r;
   auto add = [&](int i) { std::string w = word(S_MC_STATUS_WORDS, i); if(!w.empty()) { if(!r.empty()) r += ' '; r += w; } };
   if(m.msgArea->msgKind == MSG_LOCAL) add(0); else add(1);
   if(m.attr & MSGATTR_PRIVATE) add(2);
   if(m.attr & MSGATTR_SENT) add(3);
   if(m.attr & MSGATTR_DELETED) add(4);
   if(m.attr & MSGATTR_RECEIVED) add(5);
   return r;
}

/* the key the theme uses for a command (MC_READER_KEYS / MC_INDEX_KEYS) */
int key(const char *keys, const char *order, char cmd)
{
   const char *p = strchr(order, cmd);
   if(!p) return cmd;
   size_t i = size_t(p - order);
   return i < strlen(keys) ? toupper((unsigned char)keys[i]) : cmd;
}
const char *RD_ORDER = "NPAJGITHL[]+RDEFMXKQ?Z";
const char *IX_ORDER = "EJAGQ?";

enum { R_QUIT, R_NEXTAREA, R_LIST, R_NEXTMSG, R_PREVMSG };

struct Center
{
   PbxShownArea shown;                  /* |MB in the screens = this area */
   int area = 0;
   MsgArea ma;
   std::vector<long> nums;              /* the messages being read */
   bool scanning = false;               /* in a new-message scan (G, I) */
   bool filtered = false;
   bool toLast = false;                 /* the last of these is the area's last message: after it, ask about posting one */
   bool asked = false;                  /* ... asked: a single area is done then, back to the menu */
   bool single = false;                 /* the mailbox: one message, N/P go back to it */
   bool mailbox = false;                /* the mailbox: the receiver may delete too */
   long high = 0;

   bool open(int a)                     /* without the message numbers */
   {
      area = a;
      if(!ma.read(a)) return false;
      pbx_shown_area = a;
      seen = ma.highMsg();
      return true;
   }
   bool load(int a, long after = 0)
   {
      if(!open(a)) return false;
      nums = pbx_mc_numbers(a, after);
      return true;
   }
   long lastRead() { return ma.lastRead(user_recnr); }
   void setLastRead(long n) { if(n > lastRead()) ma.setLastRead(user_recnr, n); }

   bool readMsg(Message& m, long n) { return m.read(n, area) && m.readAccess(); }

   /* what came in since the area was opened goes at the end: in an area or a new-message scan everything,
      in a search or a scan for the caller's mail only what the caller wrote.  True: there was something */
   long seen = 0;                       /* looked at up to this number */
   bool wrote = false;                  /* the caller posted here */
   long added = 0;                      /* the first number that came later (0: none) */
   long ownShown = 0;                   /* the caller read their own ones up to here */
   bool addLater()
   {
      if(single || (!toLast && !wrote)) return false;
      const size_t before = nums.size();
      for(long n : pbx_mc_numbers(area, std::max(seen, nums.empty() ? 0L : nums.back())))
      {
         seen = n;
         Message m;
         if(!readMsg(m, n) || (!toLast && !fromMe(m))) continue;
         nums.push_back(n);
         if(!added) added = n;
      }
      return nums.size() > before;
   }
   /* the caller's own new messages that they haven't read yet: the place of the first, -1 = none */
   int ownUnread()
   {
      if(!wrote || single) return -1;
      addLater();
      for(size_t i = 0; added && i < nums.size(); i++)
      {
         Message m;
         if(nums[i] >= added && nums[i] > ownShown && readMsg(m, nums[i]) && fromMe(m)) return int(i);
      }
      return -1;
   }
   /* a message is on the screen.  One that came later can be read before older new ones: those stay new */
   void markRead(Message& m, long n)
   {
      if(added && n >= added)
      {
         if(fromMe(m)) ownShown = std::max(ownShown, n);
         for(long x : pbx_mc_numbers(area, lastRead()))
         {
            Message o;
            if(x >= n) break;
            if(readMsg(o, x)) return;
         }
      }
      setLastRead(n);
   }

   /* a new-message scan starts with the new ones; the older ones are read from the base when the caller goes
      up to them, a few at a time.  older: they start below this number (0: there are none to add) */
   long older = 0;
   bool olderToMe = false;              /* only the ones to the caller */
   /* puts up to "count" of them in front (or all from number "downTo" on); how many came */
   int loadOlder(int count, long downTo = 0)
   {
      if(older <= 1) return 0;
      std::vector<long> v;                                  /* newest first */
      if(olderToMe)
      {
         std::vector<long> all = newToMe(area, 0);          /* JAM's index makes this quick */
         for(size_t i = all.size(); i-- > 0; ) if(all[i] < older) v.push_back(all[i]);
         older = 0;
      }
      else
      {
         const long low = std::max(1L, ma.lowMsg());
         Message m;
         if(!m.setArea(area)) return 0;
         while(older > low && (downTo ? older > downTo : int(v.size()) < count))
         {
            long got = m.msgBase()->readMsg(m, -(older - 1));     /* that one, or the first before it */
            if(got < low || got >= older) { older = 0; break; }
            older = got;
            if(m.readAccess()) v.push_back(got);
         }
      }
      nums.insert(nums.begin(), v.rbegin(), v.rend());
      return int(v.size());
   }
   int find(long n)                     /* J: the first message from number n on; -1 = none */
   {
      if(n < older) loadOlder(0, std::max(1L, n));
      for(size_t i = 0; i < nums.size(); i++) if(nums[i] >= n) return int(i);
      return -1;
   }

   /* --------------------------------------------------------- index */
   int index(int start)
   {
      int sel = std::max(0, std::min(start, int(nums.size()) - 1));
      int top = 0;
      for(;;)
      {
         bool tmpl = pbx_mc_screen("ANSIMLST");
         int y1 = 3, y2 = pbx_mc_rows() - 2, yq = pbx_mc_rows();
         if(tmpl && pbx_screen_info[1].set) y1 = pbx_screen_info[1].y;
         if(tmpl && pbx_screen_info[2].set) y2 = pbx_screen_info[2].y;
         if(tmpl && pbx_screen_info[3].set) yq = pbx_screen_info[3].y;
         if(!tmpl) { pbx_mc_cls(); pbx_mc_goto(1, 1); pbx_say((char *)S_MC_INDEX_HEAD, { (char *)ma.name }); }
         if(y2 < y1) y2 = y1;
         int rows = y2 - y1 + 1;
         std::vector<Message> cache;
         bool redraw = true;
         for(;;)
         {
            if(sel < top) { top = sel; redraw = true; }
            if(sel >= top + rows) { top = sel - rows + 1; redraw = true; }
            if(redraw)
            {
               for(int r = 0; r < rows; r++) { drawLine(top + r, y1 + r, top + r == sel); }
               redraw = false;
            }
            pbx_mc_goto(1, yq);
            int k = pbx_mc_key();
            int ku = k < 256 ? toupper(k) : k;
            if(older && (((k == MK_UP || k == MK_HOME) && sel == 0) || ((k == MK_PGUP || k == MK_LEFT || k == 3) && top < rows)))
            {
               int n = k == MK_HOME ? loadOlder(0, 1) : loadOlder(rows);      /* Home once more: to the area's first message */
               if(n) { sel += n; top += n; redraw = true; }
            }
            int old = sel;
            if(k == MK_UP) sel--;
            else if(k == MK_DOWN) sel++;
            /* as Mystic's index: Left / Right turn the page too, and Ctrl-C / Ctrl-R */
            else if(k == MK_PGUP || k == MK_LEFT || k == 3)
            {
               sel -= rows;
               if(top > 0) { top = std::max(0, top - rows); redraw = true; }
            }
            else if(k == MK_PGDN || k == MK_RIGHT || k == 18)
            {
               sel += rows;
               const int last = std::max(0, int(nums.size()) - rows);
               if(top < last) { top = std::min(last, top + rows); redraw = true; }
            }
            else if(k == MK_HOME) sel = 0;
            else if(k == MK_END) sel = int(nums.size()) - 1;
            else if(k == 13)
            {
               atEnd = false;
               int r = reader(sel);
               if(atEnd) return scanning ? R_NEXTAREA : R_QUIT;     /* read to the end: not the list again */
               if(r == R_QUIT) return R_QUIT;
               if(r == R_NEXTAREA) return R_NEXTAREA;
               sel = std::max(0, std::min(lastPos, int(nums.size()) - 1));
               break;                       /* back to the index: redraw it */
            }
            else if(ku == key(S_MC_INDEX_KEYS, IX_ORDER, 'Q') || k == MK_ESC) { pbx_mc_goto(1, yq); return R_QUIT; }
            else if(ku == key(S_MC_INDEX_KEYS, IX_ORDER, 'G') && scanning) return R_NEXTAREA;
            else if(ku == key(S_MC_INDEX_KEYS, IX_ORDER, '?')) { pbx_mc_help("AMSGHLP1"); break; }
            else if(ku == key(S_MC_INDEX_KEYS, IX_ORDER, 'E'))
            {
               pbx_mc_post(area, nullptr);
               wrote = true;
               const int own = ownUnread();             /* the bar goes to it */
               if(own >= 0) sel = own;
               break;
            }
            else if(ku == key(S_MC_INDEX_KEYS, IX_ORDER, 'J'))
            {
               pbx_mc_goto(1, yq);
               pbx_mc_info({ std::to_string(nums.empty() ? 0 : nums.back()) });
               long n = atol(pbx_mc_ask(S_MC_JUMP_TO, 7, "").c_str());
               int at = find(n);
               if(at >= 0) sel = at;
               break;
            }
            else if(ku == key(S_MC_INDEX_KEYS, IX_ORDER, 'A')) { if(!fromAreas) pbx_mc_areas(); return R_QUIT; }     /* fromAreas: the area index is waiting for us */
            if(sel < 0) sel = 0;
            if(sel >= int(nums.size())) sel = int(nums.size()) - 1;
            if(sel != old && !redraw)
            {
               drawLine(old, y1 + old - top, false);
               if(sel >= top && sel < top + rows) drawLine(sel, y1 + sel - top, true);
            }
         }
      }
   }
   /* the list, or straight to the first message (caller setting "msgindex") */
   int start(int pos, bool noIndex = false)
   {
      if(!noIndex && pbx_caller_set(PBX_SET_MSGLIST)) return index(pos);
      for(;;)
      {
         atEnd = false;
         int r = reader(pos);
         if(r != R_LIST) return r;
         if(atEnd) return R_NEXTAREA;                /* read to the end */
         return index(std::max(0, std::min(lastPos, int(nums.size()) - 1)));      /* L */
      }
   }
   bool atEnd = false;
   bool fromAreas = false;              /* opened by the area index */
   int lastPos = 0;
   bool lastDeleted = false;

   void drawLine(int i, int y, bool bar)
   {
      pbx_mc_goto(1, y);
      if(i < 0 || i >= int(nums.size())) { io << "\x1b[0m"; io.clreol(); return; }
      Message m;
      if(!m.read(nums[size_t(i)], area)) { io.clreol(); return; }
      bool isNew = nums[size_t(i)] > lastRead();
      pbx_mc_info({ std::to_string(nums[size_t(i)]), m.readAccess() ? field(m.subj) : "-", field(m.from), field(m.to), isNew ? S_MC_NEW_MARK : " " });
      /* cut to the columns of the theme's line; a number that is too long for its own takes from the subject's */
      std::string line = pbx_narrow_line(bar ? S_MC_INDEX_LINE_BAR : S_MC_INDEX_LINE);
      const size_t n = line.find("|&1"), t = line.find("|&2");
      const int over = n >= 5 && n < line.size() && line.compare(n - 5, 2, "|$") == 0 ? int(pbx_prompt_info[1].size()) - atoi(line.c_str() + n - 2) : 0;
      if(over > 0 && t != std::string::npos && t >= 5 && line.compare(t - 5, 2, "|$") == 0)
      {
         line.replace(n - 2, 2, form("%02d", int(pbx_prompt_info[1].size())));
         line.replace(t - 2, 2, form("%02d", std::max(1, atoi(line.c_str() + t - 2) - over)));
      }
      pbx_show_fields(line);
      io << "\x1b[0m";
      io.clreol();
   }

   /* -------------------------------------------------------- reader */
   int reader(int pos)
   {
      bool kludges = false;
      const bool bar = pbx_caller_set(PBX_SET_READER);     /* off: the text goes by, page by page */
      for(;;)
      {
         if(pos < 0) pos = 0;
         if(pos >= int(nums.size()))
         {
            if(single) return R_NEXTMSG;
            if(addLater()) continue;                /* also what the caller wrote here: now the newest */
            if(asked) ;                             /* once is enough */
            else if(toLast && pbx_mc_can_write(ma) && !pbx_mail_area(area, ma))
            {
               pbx_mc_goto(1, pbx_mc_rows());
               io << S_MC_POST_ASK;
               asked = true;
               if(io.ask(0))
               {
                  pbx_mc_post_to(area, "");
                  wrote = true;
                  if(addLater()) continue;
               }
            }
            else if(!scanning) { pbx_mc_goto(1, pbx_mc_rows()); pbx_fit_line(S_MC_END_OF_AREA); }
            lastPos = int(nums.size()) - 1;
            atEnd = true;
            return scanning ? R_NEXTAREA : R_LIST;
         }
         lastPos = pos;
         Message m;
         if(!readMsg(m, nums[size_t(pos)])) { pos++; continue; }
         markRead(m, nums[size_t(pos)]);
         if(toMe(m) && !(m.attr & MSGATTR_RECEIVED)) { m.setFlag(MSGATTR_RECEIVED); }

         long highest = single ? ma.highMsg() : (nums.empty() ? 0 : nums.back());
         const std::string from = field(m.from), to = field(m.to), subj = field(m.subj);
         pbx_mc_info({ from, to, subj, dateStr(m.postDate), std::to_string(nums[size_t(pos)]),
                       std::to_string(highest), m.prev ? std::to_string(m.prev) : "",
                       m.next ? std::to_string(m.next) : "", status(m), timeStr(m.postTime) });
         std::string saved[15];
         for(int i = 0; i < 15; i++) saved[i] = pbx_prompt_info[i];
         PbxHdMenu hd;                           /* an HD picture over the heading */
         if(bar && pbx_hd_beside("ANSIMRD")) pbx_hd_ask();
         hd.begin();
         PbxHdFile::off = true;
         bool tmpl = bar && pbx_mc_screen("ANSIMRD");
         PbxHdFile::off = false;
         if(tmpl) hd.shown();
         int y1 = 7, y2 = pbx_mc_rows() - 1;
         if(tmpl && pbx_screen_info[1].set) y1 = pbx_screen_info[1].y;
         if(tmpl && pbx_screen_info[2].set) y2 = pbx_screen_info[2].y;
         int attr = tmpl && pbx_screen_info[1].set ? pbx_screen_info[1].attr : 7;
         if(!tmpl)
         {
            pbx_mc_cls();
            pbx_say((char *)S_MC_READ_HEAD, { from, std::to_string(nums[size_t(pos)]), std::to_string(nums.empty() ? 0L : long(nums.back())), to,
                                              dateStr(m.postDate), timeStr(m.postTime), subj, status(m) });
            y1 = 6;
         }
         if(y2 < y1) y2 = y1;
         int rows = y2 - y1 + 1;
         ArtText art;
         art.view.attr = attr; art.view.cols = pbx_mc_cols(); art.view.colors = ansi_mode || avatar; art.view.codes = pbx_mc_codes(ma);
         std::vector<std::string> text = messageText(m, kludges, pbx_mc_cols() - 1, &art);
         if(!art.is) for(std::string& l : text) for(char& c : l) if(c != '\t') c = pbx_safe_char(c);
         struct Ice { bool on = false; ~Ice() { if(on) pbx_mc_raw("\x1b[?33l"); } } ice;      /* off again with this message */
         if(art.ice && art.view.colors) { pbx_mc_raw("\x1b[?33h"); ice.on = !pbx_ice_colors; }
         int top = 0;
         bool drawn = false;
         for(;;)
         {
            io.fullcolor(byte(attr));
            if(!bar)
            {
               io << "\r\n";
               for(int r = 0; r < rows && top + r < int(text.size()); r++) 
               {
                  if(art.is) io.fullcolor(byte(attr));
                  pbx_mc_raw(art.is ? pbx_art_cut(text[size_t(top + r)], pbx_mc_cols() - 1) : text[size_t(top + r)]);
                  io << "\r\n";
               }
               linecounter(0);
            }
            else if(art.is) for(int r = 0; r < rows; r++) artRow(top + r < int(text.size()) ? text[size_t(top + r)] : "", y1 + r, attr);
            else for(int r = 0; r < rows; r++)
            {
               pbx_mc_goto(1, y1 + r);
               if(top + r < int(text.size()))
               {
                  const std::string& l = text[size_t(top + r)];
                  bool quote = l.find('>') != std::string::npos && l.find('>') < 6;
                  if(quote) io.fullcolor(byte(attr == 7 ? 14 : attr));
                  pbx_mc_raw(l);
                  if(quote) io.fullcolor(byte(attr));
               }
               io.clreol();
            }
            for(int i = 0; i < 15; i++) pbx_prompt_info[i] = saved[i];
            if(!tmpl || !pbx_screen_info[2].set)
            {
               if(bar) pbx_mc_goto(1, pbx_mc_rows());
               pbx_mc_info({ std::to_string(nums[size_t(pos)]), std::to_string(highest) });
               if(bar) pbx_fit_line(S_MC_READER_PROMPT); else io << S_MC_READER_PROMPT;
               io.clreol();
            }
            else pbx_mc_goto(pbx_screen_info[2].x, y2 + 1 <= pbx_mc_rows() ? y2 + 1 : y2);
            if(!drawn) { hd.draw({}, nullptr); drawn = true; }
            int k = pbx_mc_key();
            int ku = k < 256 ? toupper(k) : k;
            auto K = [&](char c) { return ku == key(S_MC_READER_KEYS, RD_ORDER, c); };
            if(k == 13 || k == ' ' || k == MK_PGDN)
            {
               if(top + rows < int(text.size())) { top += rows; continue; }
               if(k == MK_PGDN) continue;
               pos++; break;
            }
            if(k == MK_PGUP) { top = std::max(0, top - rows); continue; }
            if(k == MK_DOWN) { if(top + rows < int(text.size())) top++; continue; }
            if(k == MK_UP) { if(top > 0) top--; continue; }
            if(k == MK_RIGHT || K('N')) { pos++; break; }
            if(k == MK_LEFT || K('P')) { if(single && pos == 0) return R_PREVMSG; if(pos == 0) pos += loadOlder(1); if(pos > 0) pos--; break; }
            if(art.is && bar && art.view.colors && K('Z')) { artScreen(text); break; }
            if(art.is && (k == '<' || k == '>') && pbx_mc_cols() < 80)      /* a narrow screen: the rest of the picture */
            {
               int step = pbx_mc_cols() / 2;
               art.view.left = std::max(0, std::min(80 - pbx_mc_cols(), art.view.left + (k == '>' ? step : -step)));
               text = messageText(m, kludges, pbx_mc_cols() - 1, &art);
               continue;
            }
            if(K('A')) break;
            if(K('Q') || (K('G') && scanning))
            {
               const int own = ownUnread();             /* first what the caller wrote here; the same key again leaves */
               if(own >= 0) { pos = own; break; }
               return K('Q') ? R_QUIT : R_NEXTAREA;
            }
            if(K('L')) return R_LIST;
            if(K('?')) { pbx_mc_help("AMSGHLP2"); break; }
            if((K('K') || (ku == 'V' && !strchr(S_MC_READER_KEYS, 'V'))) && ma.sysopAccess())     /* V as in Mystic */
            { kludges = !kludges; break; }
            if(K('J'))
            {
               pbx_mc_goto(1, pbx_mc_rows());
               pbx_mc_info({ std::to_string(nums.empty() ? 0 : nums.back()) });
               long n = atol(pbx_mc_ask(S_MC_JUMP_TO, 7, "").c_str());
               int at = find(n);
               if(at >= 0) pos = at;
               break;
            }
            if(K('H'))
            {
               ma.setLastRead(user_recnr, nums[size_t(pos)]);
               pbx_mc_goto(1, pbx_mc_rows());
               pbx_mc_info({ std::to_string(nums[size_t(pos)]) });
               io << S_MC_SET_LASTREAD;
               pbx_mc_key();
               break;
            }
            if(K('I'))
            {
               long end = nums.empty() ? 0 : nums.back();
               if(!toLast && added) { end = 0; for(long n : nums) if(n < added) end = n; }     /* what they wrote during a search says nothing about the rest */
               if(end) ma.setLastRead(user_recnr, end);
               if(scanning)
               {
                  pbx_mc_goto(1, pbx_mc_rows());
                  pbx_mc_info({ (char *)ma.name });
                  io << S_MC_IGNORE_NEWSCAN;
                  if(io.ask(0)) user.combinedBoards.disconnect(area);
                  return R_NEXTAREA;
               }
               return R_LIST;
            }
            if(K('T'))
            {
               user.combinedBoards.toggle(area);
               pbx_mc_goto(1, pbx_mc_rows());
               pbx_mc_info({ (char *)ma.name });
               io << (user.combinedBoards.connected(area) ? S_MC_NEWSCAN_ON : S_MC_NEWSCAN_OFF);
               pbx_mc_key();
               break;
            }
            if(K('[') || K(']') || K('+'))
            {
               long to = K('[') ? m.prev : m.next;
               if(to && to < older) pos += loadOlder(0, to);
               auto it = std::find(nums.begin(), nums.end(), to);
               if(!to || it == nums.end())
               {
                  pbx_mc_goto(1, pbx_mc_rows());
                  io << (K('[') ? S_MC_NO_THREAD_BACK : S_MC_NO_THREAD_FWD);
                  pbx_mc_key();
               }
               else pos = int(it - nums.begin());
               break;
            }
            if(K('R'))
            {
               if(!pbx_mc_can_write(ma)) { pbx_mc_goto(1, pbx_mc_rows()); io << S_MC_NO_POST_ACCESS; pbx_mc_key(); break; }
               pbx_mc_post(area, &m, kludges);           /* V on: those lines can be quoted too */
               wrote = true;
               addLater();
               break;
            }
            bool owner = fromMe(m) || ma.sysopAccess() || (mailbox && toMe(m));
            if(K('D') && owner)
            {
               pbx_mc_goto(1, pbx_mc_rows());
               io << S_MC_DELETE_ASK;
               if(io.ask(0))
               {
                  m.remove();
                  nums.erase(nums.begin() + pos);
                  io << S_MC_DELETED;
                  if(single) { lastDeleted = true; return R_LIST; }
                  if(!scanning && !nums.empty() && pos >= int(nums.size())) { lastPos = int(nums.size()) - 1; return R_LIST; }     /* the last one: that isn't reading to the end */
               }
               break;
            }
            if(K('E') && owner) { pbx_mc_edit(area, m); break; }
            if((K('F') && owner) || (K('M') && ma.sysopAccess()))
            {
               bool move = K('M');
               pbx_mc_goto(1, pbx_mc_rows());
               int to = pickArea(move ? S_MC_MOVE_AREA : S_MC_FORWARD_AREA);
               if(to > 0) pbx_mc_copy(m, to, move);
               if(to > 0 && move)
               {
                  nums.erase(nums.begin() + pos);
                  if(!scanning && !nums.empty() && pos >= int(nums.size())) { lastPos = int(nums.size()) - 1; return R_LIST; }
               }
               break;
            }
            if(K('X') && !ma.sysopAccess())
            {
               /* PB-X: a caller gets the message as a text file to download */
               std::string dos = std::string(syspath) + "NODE" + std::to_string(node_number) + "\\EXPORT\\";
               char host[1024];
               pbx_host_path(dos.c_str(), host, sizeof host);
               {
                  std::string h = host, part;
                  for(size_t i = 0; i < h.size(); i++)
                     if((h[i] == '/' || h[i] == '\\') && i > 2) { part = h.substr(0, i); pbx_mkdir(part.c_str()); }
                  pbx_mkdir(h.c_str());
               }
               std::string name = "MSG" + std::to_string(nums[size_t(pos)]) + ".TXT";
               m.exportMsg((char *)(dos + name).c_str());
               download((char *)("/F=" + dos + name + " /T /I /N").c_str());
               unlink((std::string(host) + name).c_str());
               break;
            }
            if(K('X') && ma.sysopAccess())
            {
               pbx_mc_goto(1, pbx_mc_rows());
               std::string fn = trim(pbx_mc_ask(S_MC_EXPORT_FILE, 79, ""));
               if(!fn.empty())
               {
                  m.exportMsg((char *)fn.c_str());
                  pbx_mc_info({ fn });
                  io << S_MC_EXPORTED;
                  pbx_mc_key();
               }
               break;
            }
            if(k == MK_ESC)
            {
               /* PB-X: a theme with prompt MC_COMMANDS_LIST (432) empty has no
                  pop-up: Esc quits the reader, as Mystic's themes (sysop 2026-12-23) */
               if(!trim(std::string((char *)S_MC_COMMANDS_LIST)).size()) { g_pend = 'Q'; continue; }
               int c = escMenu(owner);
               if(c) { g_pend = c; }
               continue;
            }
         }
      }
   }

   /* Esc: Mystic's pop-up list of what the caller may do (prompt MC_COMMANDS_LIST) */
   int escMenu(bool owner)
   {
      std::string list = S_MC_COMMANDS_LIST, items;
      size_t a = 0;
      while(a <= list.size())
      {
         size_t b = list.find(',', a);
         std::string it = list.substr(a, b == std::string::npos ? std::string::npos : b - a);
         a = b == std::string::npos ? list.size() + 1 : b + 1;
         if(it.size() < 3) continue;
         char c = char(toupper((unsigned char)it[0]));
         const char *ord = strchr(RD_ORDER, c);
         char internal = ord ? *ord : c;
         if((internal == 'D' || internal == 'E' || internal == 'F') && !owner) continue;
         if((internal == 'M' || internal == 'K') && !ma.sysopAccess()) continue;   /* PB-X: X (export) for everyone */
         if(internal == 'G' && !scanning) continue;
         if(!items.empty()) items += ',';
         items += it;
      }
      return pbx_mc_popup(S_MC_COMMANDS_TITLE, items);
   }

   int pickArea(const char *prompt)
   {
      std::vector<int> to;                          /* the caller's numbers: 1, 2, 3 ... down the list */
      for(int i : pbx_msgareas_by_name()) { MsgArea x; if(i != area && x.read(i) && x.name[0] && pbx_mc_can_write(x)) to.push_back(i); }
      for(;;)
      {
         std::string a = trim(pbx_mc_ask(prompt, 30, ""));
         if(a.empty()) return 0;
         if(a == "?")
         {
            io << "\r\n";
            MsgArea x;
            for(size_t i = 0; i < to.size(); i++) if(x.read(to[i])) pbx_say((char *)S_MC_AREA_ROW, { std::to_string(i + 1), (char *)x.name });
            continue;
         }
         int n = pbx_shown_pick(to, atoi(a.c_str()));
         MsgArea x;
         if(!n)                                     /* or its echo tag */
            for(int i = 1; i <= MsgArea::highAreaNum(); i++)
               if(x.read(i) && !strcmpl(x.tag, a.c_str())) { n = i; break; }
         if(n > 0 && n != area && x.read(n) && pbx_mc_can_write(x)) return n;
         io << S_MC_AREA_NO_ACCESS;
      }
   }
};
} // namespace

/* the mailbox reads one message with the Message Center's reader:
   0 back to the list, 1 next, 2 previous, 3 quit; deleted: D was used */
int pbx_mc_read_one(int area, long num, bool& deleted)
{
   Center c;
   deleted = false;
   if(!c.ma.read(area)) return 0;
   c.area = area;
   pbx_shown_area = area;
   c.nums = { num };
   c.single = c.mailbox = c.filtered = true;
   int r = c.reader(0);
   deleted = c.lastDeleted;
   return r == R_NEXTMSG ? 1 : r == R_PREVMSG ? 2 : r == R_QUIT ? 3 : 0;
}
bool pbx_mc_to_me(Message& m)   { return toMe(m); }
bool pbx_mc_from_me(Message& m) { return fromMe(m); }
std::vector<long> pbx_mc_new_to_me(int area, long after) { return newToMe(area, after); }

/* ------------------------------------------------- pop-up box (|#V style) */
int pbx_mc_popup(const char *title, const std::string& items, int style, int px, int py)
{
   std::vector<std::string> v;
   size_t a = 0;
   while(a <= items.size())
   {
      size_t b = items.find(',', a);
      std::string it = items.substr(a, b == std::string::npos ? std::string::npos : b - a);
      a = b == std::string::npos ? items.size() + 1 : b + 1;
      if(!it.empty() && it != "-") v.push_back(it);     /* "-": Mystic's blank separator line */
   }
   if(v.empty()) return 0;
   size_t w = strlen(title);
   for(auto& s : v) w = std::max(w, s.size() > 2 ? s.size() - 2 : s.size());
   int width = int(w) + 4, height = int(v.size()) + 2;
   int x = std::max(1, (pbx_mc_cols() - width) / 2), y = std::max(1, (pbx_mc_rows() - height) / 2);
   if(px > 0 && px + width <= pbx_mc_cols()) x = px;
   if(py > 0 && py + height <= pbx_mc_rows()) y = py;
   PbxBox bx(style);
   bx.open(x, y, x + width - 1, y + height - 1, title);
   int sel = 0, r = 0;
   while(!r)
   {
      for(size_t i = 0; i < v.size(); i++)
      {
         std::string txt = " " + (v[i].size() > 2 ? v[i].substr(2) : v[i]);
         txt.resize(size_t(width - 2), ' ');
         pbx_mc_goto(x + 1, y + 1 + int(i));
         io.fullcolor(byte(int(i) == sel ? bx.high : bx.low));
         pbx_mc_raw(txt);
      }
      io.flush();
      int k = pbx_mc_key();
      if(k == MK_UP) { sel = sel ? sel - 1 : int(v.size()) - 1; continue; }
      if(k == MK_DOWN) { sel = (sel + 1) % int(v.size()); continue; }
      if(k == MK_ESC || k < 0) break;
      if(k == 13) r = toupper((unsigned char)v[size_t(sel)][0]);
      else for(auto& s : v) if(k < 256 && toupper(k) == toupper((unsigned char)s[0])) r = toupper(k);
   }
   bx.close();
   return r;
}

/* --------------------------------------------------- copy / move (F, M) */
void pbx_mc_copy(Message& m, int toArea, bool move)
{
   Message msg(&m, toArea);
   m.createMsgTextFile((char *)"MSGTMP", FALSE);
   if(!move)
   {
      /* a "forwarded" note in front (MC_FORWARDED_NOTE) */
      FILE *f = fopen("MSGTMP", "rb");
      std::string body;
      if(f) { char b[4096]; size_t n; while((n = fread(b, 1, sizeof b, f)) > 0) body.append(b, n); fclose(f); }
      MsgArea from;
      from.read(m.areaNum());
      pbx_mc_info({ (char *)from.name, user.name });
      std::string note;
      for(const char *p = S_MC_FORWARDED_NOTE; *p; p++)
      {
         if(*p == '|' && p[1] == '&' && p[2] >= '0' && p[2] <= '9') { note += pbx_prompt_info[p[2] - '0']; p += 2; continue; }
         note += *p;
      }
      f = fopen("MSGTMP", "wb");
      if(f) { fprintf(f, "%s\r\n\r\n", note.c_str()); fwrite(body.data(), 1, body.size(), f); fclose(f); }
      strncpy(msg.from, user.name, sizeof msg.from - 1);
   }
   msg.postDate.today();
   msg.postTime.now();
   if(msg.add() > 0 && move) m.remove();        /* the old one only goes when the new one is there */
   unlink("MSGTMP");
}

/* ------------------------------------------------------ the entry points */
static int areaArg(const std::string& d)
{
   size_t p = lower(d).find("/a=");
   if(p == std::string::npos) return user.msgArea;
   std::string v = d.substr(p + 3);
   size_t e = v.find(' ');
   if(e != std::string::npos) v.resize(e);
   int n = atoi(v.c_str());
   if(n) return n;
   MsgArea x;
   for(int i = 1; i <= MsgArea::highAreaNum(); i++) if(x.read(i) && !strcmpl(x.tag, v.c_str())) return i;
   return user.msgArea;
}

/* read: the read question first */
static void doRead(int area)
{
   Center c;
   if(!c.load(area) || !pbx_mc_can_read(c.ma)) { io << S_MC_AREA_NO_ACCESS; return; }
   if(c.nums.empty()) { io << S_MC_EMPTY_AREA; io << S_PRESS_ENTER_TO_CONTINUE; return; }
   io << S_MC_READ_QUESTION;
   const char *hk = K_MC_READ_QUESTION[0] ? K_MC_READ_QUESTION : "FNBYSQ";
   char keys[80];
   snprintf(keys, sizeof keys, "%s\r", hk);      /* Enter = Forward, whatever the theme's keys are */
   char k = io.wait(keys);
   int idx = int(strchr(hk, toupper(k)) ? strchr(hk, toupper(k)) - hk : 0);
   char what = k == '\r' ? 'F' : "FNBYSQ"[idx < 6 ? idx : 5];
   io << "\r\n";
   if(what == 'Q') return;
   int start = 0;
   if(what == 'F')
   {
      pbx_mc_info({ std::to_string(c.nums.back()) });
      std::string a = trim(pbx_mc_ask(S_MC_BEGIN_READING, 7, ""));
      long n = a.empty() ? c.nums.front() : atol(a.c_str());
      for(size_t i = 0; i < c.nums.size(); i++) if(c.nums[i] >= n) { start = int(i); break; }
   }
   else if(what == 'N')
   {
      long lr = c.lastRead();
      start = int(c.nums.size());
      for(size_t i = 0; i < c.nums.size(); i++) if(c.nums[i] > lr) { start = int(i); break; }
      if(start >= int(c.nums.size())) { io << S_MC_NO_NEW; io << S_PRESS_ENTER_TO_CONTINUE; return; }
   }
   else
   {
      std::string find;
      if(what == 'S') { find = lower(trim(pbx_mc_ask(S_MC_SEARCH_FOR, 60, ""))); if(find.empty()) return; }
      std::vector<long> keep;
      for(long n : c.nums)
      {
         Message m;
         if(!c.readMsg(m, n)) continue;
         bool ok = false;
         if(what == 'B') ok = fromMe(m);
         else if(what == 'Y') ok = toMe(m);
         else
         {
            ok = lower(m.from).find(find) != std::string::npos || lower(m.to).find(find) != std::string::npos
              || lower(m.subj).find(find) != std::string::npos;
            if(!ok) for(auto& l : pbx_mc_text(m, false, 200)) if(lower(l).find(find) != std::string::npos) { ok = true; break; }
         }
         if(ok) keep.push_back(n);
      }
      if(keep.empty()) { io << S_MC_NOTHING_FOUND; io << S_PRESS_ENTER_TO_CONTINUE; return; }
      c.nums = keep;
      c.filtered = true;
   }
   c.toLast = !c.filtered;
   c.start(start);
   pbx_mc_cls();
}

/* scans: every area of the scope with new messages, one after the other */
/* PB-X: a message area callers must read (pbxcfg "Mandatory read": the
   area record's last spare byte, bit 0) */
/* a help screen, then a key - unless the screen paused by itself (|PA) */
void pbx_mc_help(const char *name)
{
   pbx_paused = false;
   if(!pbx_mc_screen_fits(name)) { pbx_mc_cls(); showansasc((char *)name, NULL); }     /* a help screen isn't a template: it may be longer */
   else pbx_mc_screen(name);
   if(!pbx_paused) pbx_mc_key();
}

bool pbx_mc_mandatory(MsgArea& ma) { return (ma.extra[sizeof ma.extra - 1] & 1) != 0; }

/* 82 mandatory: every new message in the mandatory areas, one after another;
   quitting goes on to the next one (prompt 426 before each area) */
static void doMandatory()
{
   for(int a : pbx_areas_in_order(false))
   {
      Center c;
      if(!c.ma.read(a) || !pbx_mc_can_read(c.ma) || !pbx_mc_mandatory(c.ma)) continue;
      if(c.ma.lastRead(user_recnr) >= c.ma.highMsg()) continue;
      long lr = c.ma.lastRead(user_recnr);
      if(!c.load(a, lr)) continue;
      std::vector<long> fresh;
      for(long n : c.nums) if(n > lr) fresh.push_back(n);
      if(fresh.empty()) continue;
      pbx_mc_cls();
      pbx_mc_info({ (char *)c.ma.name, std::to_string(fresh.size()) });
      io << S_MC_MANDATORY;
      for(size_t i = 0; i < fresh.size(); )
      {
         bool del = false;
         int r = pbx_mc_read_one(a, fresh[i], del);
         MsgArea ma;
         if(ma.read(a) && ma.lastRead(user_recnr) < fresh[i]) ma.setLastRead(user_recnr, fresh[i]);
         if(r == 2 && i > 0) { i--; continue; }        /* previous */
         i++;                                          /* next, list or quit: on to the next one */
         if(i == fresh.size())                         /* and what the caller answered, now the newest */
            for(long n : pbx_mc_numbers(a, fresh.back())) fresh.push_back(n);
      }
   }
   pbx_mc_cls();
}

/* only: just these areas (scope 2) */
static void doScan(int scope, bool toMeOnly, const std::string& search, const std::vector<int> *only = nullptr)
{
   bool any = false;
   int group = user.msgGroup;
   std::string find = lower(search);
   for(int a : pbx_areas_in_order(false))
   {
      if(only && std::find(only->begin(), only->end(), a) == only->end()) continue;
      Center c;
      if(!c.ma.read(a) || !pbx_mc_can_read(c.ma)) continue;
      if(scope == 1 && !pbx_mc_in_group(c.ma, group)) continue;
      if(scope == 0 && a != user.msgArea) continue;
      if(search.empty() && !toMeOnly && scope != 0 && !user.combinedBoards.connected(a)
         && !pbx_mc_mandatory(c.ma)) continue;          /* PB-X: mandatory areas are always scanned */
      if(search.empty() && c.ma.lastRead(user_recnr) >= c.ma.highMsg()) continue;
      pbx_mc_info({ (char *)c.ma.name });
      io << S_MC_SCANNING_AREA;
      long lr = c.ma.lastRead(user_recnr);
      std::vector<long> keep;
      if(toMeOnly) { if(!c.open(a)) continue; keep = newToMe(a, lr); }
      else if(!c.load(a, search.empty() ? lr : 0)) continue;
      for(long n : c.nums)                              /* none with toMeOnly */
      {
         if(search.empty() && n <= lr) continue;
         Message m;
         if(!c.readMsg(m, n)) continue;
         if(!find.empty())
         {
            bool ok = lower(m.from).find(find) != std::string::npos || lower(m.to).find(find) != std::string::npos
                   || lower(m.subj).find(find) != std::string::npos;
            if(!ok) for(auto& l : pbx_mc_text(m, false, 200)) if(lower(l).find(find) != std::string::npos) { ok = true; break; }
            if(!ok) continue;
         }
         keep.push_back(n);
      }
      if(keep.empty()) continue;
      any = true;
      c.nums = keep;
      c.filtered = true;
      c.scanning = true;
      if(search.empty()) { c.older = keep.front(); c.olderToMe = toMeOnly; c.toLast = !toMeOnly; }      /* a search has looked at them all */
      int r = c.start(0);
      if(r == R_QUIT) { pbx_mc_cls(); return; }
   }
   if(!any) { io << (search.empty() ? S_MC_NO_NEW : S_MC_NOTHING_FOUND); io << S_PRESS_ENTER_TO_CONTINUE; }
   pbx_mc_cls();
}

void pbx_mc_search_areas(const std::vector<int>& areas, const std::string& text) { doScan(2, false, text, &areas); }

/* 82 setread: every area's last-read pointer to a date, or to the end */
static void doSetRead()
{
   std::string a = trim(pbx_mc_ask(S_SETREAD_ASK, 10, ""));
   if(a.empty()) return;
   bool all = toupper((unsigned char)a[0]) == 'A';
   int m = 0, d = 0, y = 0;
   if(!all && (sscanf(a.c_str(), "%d%*[/.-]%d%*[/.-]%d", &m, &d, &y) != 3 || m < 1 || m > 12 || d < 1 || d > 31 || y < 0)) { io << S_SETREAD_BAD; return; }
   if(y < 100) y += y < 70 ? 2000 : 1900;
   long upto = y * 10000L + m * 100L + d;
   int count = 0;
   for(int i = 1; i <= MsgArea::highAreaNum(); i++)
   {
      MsgArea ma;
      if(!ma.read(i) || !ma.name[0] || !pbx_mc_can_read(ma)) continue;
      long n = 0;
      if(all) n = ma.highMsg();
      else for(long x : pbx_mc_numbers(i))
      {
         Message msg;
         if(msg.read(x, i) && msg.postDate.year() * 10000L + msg.postDate[1] * 100L + msg.postDate[0] <= upto) n = x;
      }
      ma.setLastRead(user_recnr, n);
      count++;
   }
   LOG(2, "Last-read pointers set in %d areas", count);
   pbx_say((char *)S_SETREAD_DONE, { std::to_string(count) });
}

/* groups: a numbered list (MC_GROUP_LINE), pick one.  Over it the theme's screen MG_HEAD, if there is one */
static void doGroups()
{
   File f;
   if(!f.open(FileName(syspath, "MGROUPS.PB"))) return;
   pbx_mc_screen("MG_HEAD");                          /* clears the screen too, also without one */
   if(SCREEN.getX() > 1) io << "\r\n";                /* a screen that ends behind its last line, not under it */
   _AreaGroup g;
   const std::vector<int> groups = pbx_groups_shown(false);
   for(size_t i = 0; i < groups.size(); i++)
   {
      f.seek(long(groups[i] - 1) * long(sizeof g));
      if(f.read(&g, sizeof g) != sizeof g) break;
      pbx_mc_info({ std::to_string(i + 1), g.name });
      io << S_MC_GROUP_LINE << "\r\n";
   }
   f.close();
   int n = pbx_shown_pick(groups, atoi(pbx_mc_ask(S_MC_GROUP_ASK, 4, "").c_str()));
   if(n) { user.msgGroup = uint16_t(n); pbx_mc_cls(); pbx_msggroup_screen(); }   /* the group's own screen, on an empty one */
}

/* the area's messages, from the first new one (none new: the last one).
   noIndex: straight into the reader (MSG_INDEX.INI no_index); true: read to the end and asked about posting */
static bool openArea(int area, bool fromAreas, bool noIndex)
{
   Center c;
   if(!c.load(area) || !pbx_mc_can_read(c.ma)) { io << S_MC_AREA_NO_ACCESS; return false; }
   if(c.nums.empty()) { io << S_MC_EMPTY_AREA; io << S_PRESS_ENTER_TO_CONTINUE; return false; }
   long lr = c.lastRead();
   int start = int(c.nums.size()) - 1;
   for(size_t i = 0; i < c.nums.size(); i++) if(c.nums[i] > lr) { start = int(i); break; }
   c.fromAreas = fromAreas;
   c.toLast = true;
   if(fromAreas) c.start(start, noIndex); else c.index(start);
   pbx_mc_cls();
   return c.asked;
}
bool pbx_mc_open_area(int area, bool noIndex) { return openArea(area, true, noIndex); }

void pbx_mc_areas()
{
   pbx_mc_area_index("");
}

void pbx_msgcenter(char *data)
{
   std::string d = data ? data : "";
   std::string mode = lower(trim(d.substr(0, d.find(' '))));
   int area = areaArg(d);
   LOG(2, "Message center: %s", mode.c_str());
   if(mode.empty() || mode == "read") doRead(area);
   else if(mode == "list") openArea(area, false, false);
   else if(mode == "scan") doScan(1, false, "");
   else if(mode == "scanarea") doScan(0, false, "");
   else if(mode == "scanall") doScan(2, false, "");
   else if(mode == "scanme") doScan(2, true, "");
   else if(mode == "searchc" || mode == "searchg" || mode == "searcha")
   {
      std::string s = trim(pbx_mc_ask(S_MC_SEARCH_FOR, 60, ""));
      if(!s.empty()) doScan(mode == "searchc" ? 0 : mode == "searchg" ? 1 : 2, false, s);
   }
   else if(mode == "personal")                    /* login: "You have N new personal message(s)" */
   {
      long n = 0;
      for(int a = 1; a <= MsgArea::highAreaNum(); a++)
      {
         MsgArea ma;
         if(!ma.read(a) || !pbx_mc_can_read(ma)) continue;
         long lr = ma.lastRead(user_recnr);
         if(lr >= ma.highMsg()) continue;
         n += long(newToMe(a, lr).size());
      }
      if(n > 0)
      {
         pbx_mc_info({ std::to_string(n) });
         io << S_MC_PERSONAL_ASK;
         if(io.ask(1)) doScan(2, true, "");
      }
      else io << S_MC_NO_PERSONAL;
   }
   else if(mode == "mailbox") pbx_mailbox(d);
   else if(mode == "tagmode") pbx_tagline_mode_menu();
   else if(mode == "mandatory") doMandatory();
   else if(mode == "drafts") pbx_drafts(strstr(lower(d).c_str(), "/scan") != nullptr);   /* Mystic MF */                /* new messages in the mandatory areas */       /* the caller sets their tagline mode */
   else if(mode == "edittext") pbx_edit_text("", d.find(' ') == std::string::npos ? 0 : atoi(d.c_str() + d.find(' ')));           /* NEWS.PEX: write a news item */
   else if(mode == "editfile")                              /* NEWS.PEX: edit the whole news file */
   {
      size_t sp = d.find(' ');
      std::string f = sp == std::string::npos ? "" : trim(d.substr(sp));
      if(f.empty()) LOG("Message center: editfile without a file name");
      else pbx_edit_text(f, 0);
   }
   else if(mode == "groups") doGroups();
   else if(mode == "setread") doSetRead();                  /* Mystic: set all last-read pointers */
   else if(mode == "areas") pbx_mc_area_index(d.find(' ') == std::string::npos ? "" : trim(d.substr(d.find(' '))));   /* areas list / areas index */
   else if(mode == "post") pbx_mc_post(area, nullptr);
   else LOG("Message center: unknown mode \"%s\"", mode.c_str());
}
