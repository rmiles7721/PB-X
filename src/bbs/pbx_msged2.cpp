/*
 * pbx_msged2.cpp - PB-X: Message Center posting and the built-in
 * Mystic-style full-screen editor.
 *
 * Screens and settings from the theme's TXTFILES, as Mystic 1.12 has them:
 *   MSG_EDITOR (.ANS)        the editor screen
 *   MSG_EDITOR.INI           [Options] text_attr quote_attr
 *                            [Coords]  Coord1 = left,top of the text window
 *                                      Coord2 = right,bottom of the text window
 *                                      Coord3 = 0,last text row while the quote window is open
 *                                      Coord4 = 0,first quote row,colour
 *                                      Coord5 = 0,last quote row,bar colour
 *                                      Coord6 = x,row,colour of the status line
 *                            [Prompts] str1 To field (&1), str2 Subject field (&2),
 *                                      str3 / str4 insert on / off, str6 no quote data,
 *                                      str7 Esc menu (keys, then a |#V box), str8 help,
 *                                      str10 abort question (|#Y box), str11 new subject
 *   MSG_EDITOR_QUOTE         drawn when the quote window opens
 *   MSG_EDITOR_HELP          help (str8)
 * Keys: arrows, Home, End, PgUp, PgDn, Ins, Del, Backspace, Enter, Ctrl-Y
 * (delete line), Ctrl-Q (quote), Ctrl-Z (save), Esc (the str7 menu: C
 * continue, S save, A abort, Q quote, H help, B subject).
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
#include <algorithm>
#include "proboard.hpp"
#include "pbx_codes.hpp"
#include "pbx_msgc.hpp"
#include "pbx_msgc_ini.hpp"

namespace
{
std::string initials(const std::string& name)
{
   std::string r;
   bool start = true;
   for(char c : name)
   {
      if(c == ' ') { start = true; continue; }
      if(start && isalpha((unsigned char)c)) r += char(toupper((unsigned char)c));
      start = false;
   }
   if(r.size() > 3) r = r.substr(0, 3);
   return r.empty() ? "?" : r;
}

/* parse "|#V#style#x#y# Title #K-text,K-text#" or "|#Y#style#y#Title#Text#" */
std::vector<std::string> hashFields(const std::string& s)
{
   std::vector<std::string> f;
   size_t p = s.find("|#");
   if(p == std::string::npos) return f;
   p += 2;
   while(p < s.size())
   {
      size_t e = s.find('#', p);
      if(e == std::string::npos) { f.push_back(s.substr(p)); break; }
      f.push_back(s.substr(p, e - p));
      p = e + 1;
   }
   return f;
}

bool yesNoBox(const std::string& def, const char *fallbackText)
{
   std::vector<std::string> f = hashFields(def);
   std::string title = f.size() > 3 ? f[3] : "Confirm", text = f.size() > 4 ? f[4] : fallbackText;
   int c = pbx_mc_popup((" " + title + " ").c_str(), "Y-Yes,N-No");
   (void)text;
   return c == 'Y';
}

struct Editor
{
   PbxIni ini;
   std::vector<std::string> lines { "" };
   int cx = 0, cy = 0, top = 0;
   bool insert = true;
   int x1 = 1, y1 = 6, x2 = 79, y2 = 22;
   int qTopText = 12, qy1 = 15, qy2 = 22, qAttr = 7, qBar = 27;
   int sx = 1, sy = 24, sAttr = 7;
   int textAttr = 7, quoteAttr = 9;
   bool quoting = false;
   std::vector<std::string> quote;
   std::string quoteHead;
   bool quoteHeadDone = false;
   int qsel = 0, qtop = 0;
   std::string to, subj;
   bool tmpl = false;

   std::string str(int n, const char *def = "") { return ini.get("prompts", (std::string("str") + std::to_string(n)).c_str(), def); }
   int width() { return std::max(10, x2 - x1 + 1); }
   int bottom() { return quoting ? std::min(qTopText, y2) : y2; }
   int rows() { return std::max(1, bottom() - y1 + 1); }

   void setup()
   {
      ini.load("MSG_EDITOR.INI");
      int a;
      ini.coord("Coord1", x1, y1, a);
      ini.coord("Coord2", x2, y2, a);
      int dummy;
      if(ini.coord("Coord3", dummy, qTopText, a)) {}
      if(ini.coord("Coord4", dummy, qy1, a) && a >= 0) qAttr = a;
      if(ini.coord("Coord5", dummy, qy2, a) && a >= 0) qBar = a;
      if(ini.coord("Coord6", sx, sy, a) && a >= 0) sAttr = a;
      textAttr = ini.num("options", "text_attr", 7);
      quoteAttr = ini.num("options", "quote_attr", 9);
      if(x1 < 1) x1 = 1;
      if(x2 < x1) x2 = 79;
      if(y2 < y1) y2 = pbx_mc_rows() - 2;
   }

   void fields()
   {
      pbx_mc_info({ to, subj });
      io << (char *)str(1, "").c_str();
      io << (char *)str(2, "").c_str();
      io << (char *)str(insert ? 3 : 4, "").c_str();
      io << (char *)str(15, "").c_str();
   }

   void drawScreen()
   {
      tmpl = pbx_mc_screen("MSG_EDITOR");
      if(!tmpl)
      {
         pbx_mc_cls();
         io << (char *)form("\x1b[0;36m  To: \x1b[1;37m%s\r\n\x1b[0;36mSubj: \x1b[1;37m%s\r\n\x1b[0;34m", to.c_str(), subj.c_str());
         for(int i = 0; i < 79; i++) io << char(0xC4);
         x1 = 1; y1 = 4; x2 = 79; y2 = pbx_mc_rows() - 1;
         if(qTopText > y2) qTopText = y2 - 9;
      }
      else fields();
      if(quoting) drawQuote(true);
      drawText(0);
   }

   bool isQuote(const std::string& l) { size_t g = l.find('>'); return g != std::string::npos && g < 6; }

   void drawLine(int i)
   {
      int y = y1 + i - top;
      if(y < y1 || y > bottom()) return;
      pbx_mc_goto(x1, y);
      if(i < int(lines.size()))
      {
         io.fullcolor(byte(isQuote(lines[size_t(i)]) ? quoteAttr : textAttr));
         pbx_mc_raw(lines[size_t(i)]);
      }
      io.fullcolor(byte(textAttr));
      int len = i < int(lines.size()) ? int(lines[size_t(i)].size()) : 0;
      if(x1 + len <= x2) { for(int k = x1 + len; k <= x2; k++) io << ' '; }
   }
   void drawText(int from)
   {
      for(int i = std::max(from, top); i < top + rows(); i++) drawLine(i);
   }
   void place()
   {
      if(cy < top) { top = cy; drawText(top); }
      if(cy >= top + rows()) { top = cy - rows() + 1; drawText(top); }
      pbx_mc_goto(x1 + cx, y1 + cy - top);
   }

   void status(const std::string& s)
   {
      pbx_mc_goto(sx > 0 ? sx : 1, sy);
      io.fullcolor(byte(sAttr));
      pbx_mc_raw(s);
      io.clreol();
   }

   /* word wrap from line i on */
   void wrap(int i)
   {
      int w = width() - 1;
      while(i < int(lines.size()) && int(lines[size_t(i)].size()) > w)
      {
         std::string& l = lines[size_t(i)];
         size_t cut = l.rfind(' ', size_t(w));
         if(cut == std::string::npos || cut == 0) cut = size_t(w);
         std::string rest = l.substr(cut);
         l.resize(cut);
         if(!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
         bool cursorMoves = cy == i && cx > int(cut);
         if(cursorMoves) { cx -= int(cut) + 1; if(cx < 0) cx = 0; cy++; }
         lines.insert(lines.begin() + i + 1, rest);
         i++;
      }
   }

   /* --------------------------------------------------- quote window */
   void drawQuote(bool frame)
   {
      if(frame)
      {
         if(!pbx_mc_screen("MSG_EDITOR_QUOTE"))
         {
            pbx_mc_goto(1, qy1 - 1);
            io << "\x1b[0;34m";
            for(int i = 0; i < 79; i++) io << char(0xC4);
         }
         drawText(top);
      }
      int h = std::max(1, qy2 - qy1 + 1);
      if(qsel < qtop) qtop = qsel;
      if(qsel >= qtop + h) qtop = qsel - h + 1;
      for(int r = 0; r < h; r++)
      {
         int i = qtop + r;
         pbx_mc_goto(1, qy1 + r);
         io.fullcolor(byte(i == qsel ? qBar : qAttr));
         std::string l = i < int(quote.size()) ? quote[size_t(i)] : "";
         l.resize(79, ' ');
         pbx_mc_raw(l);
      }
      io.fullcolor(byte(textAttr));
   }

   void quoteMode()
   {
      if(quote.empty()) { io << (char *)str(6, "|#B#2#10#Status#No quote data available#").c_str(); pbx_mc_key(); drawScreen(); return; }
      quoting = true;
      if(cy >= top + rows()) top = cy - rows() + 1;
      drawQuote(true);
      for(;;)
      {
         drawQuote(false);
         int k = pbx_mc_key();
         if(k == MK_UP && qsel > 0) qsel--;
         else if(k == MK_DOWN && qsel + 1 < int(quote.size())) qsel++;
         else if(k == MK_PGUP) qsel = std::max(0, qsel - (qy2 - qy1 + 1));
         else if(k == MK_PGDN) qsel = std::min(int(quote.size()) - 1, qsel + (qy2 - qy1 + 1));
         else if(k == 13 || k == ' ')
         {
            if(!quoteHeadDone && !quoteHead.empty())
            {
               lines.insert(lines.begin() + cy, quoteHead);
               lines.insert(lines.begin() + cy + 1, "");
               cy += 2;
               quoteHeadDone = true;
            }
            lines.insert(lines.begin() + cy, quote[size_t(qsel)]);
            cy++;
            cx = 0;
            if(qsel + 1 < int(quote.size())) qsel++;
            if(cy >= top + rows()) top = cy - rows() + 1;
            drawText(top);
         }
         else if(k == MK_ESC || k == 'q' || k == 'Q') break;
      }
      quoting = false;
      drawScreen();
   }

   /* ---------------------------------------------------------- run */
   int run()          /* 1 save, 0 abort */
   {
      setup();
      drawScreen();
      for(;;)
      {
         if(cy >= int(lines.size())) cy = int(lines.size()) - 1;
         if(cx > int(lines[size_t(cy)].size())) cx = int(lines[size_t(cy)].size());
         place();
         int k = pbx_mc_key();
         std::string& l = lines[size_t(cy)];
         if(k == MK_UP) { if(cy > 0) cy--; }
         else if(k == MK_DOWN) { if(cy + 1 < int(lines.size())) cy++; }
         else if(k == MK_LEFT) { if(cx > 0) cx--; else if(cy > 0) { cy--; cx = int(lines[size_t(cy)].size()); } }
         else if(k == MK_RIGHT) { if(cx < int(l.size())) cx++; else if(cy + 1 < int(lines.size())) { cy++; cx = 0; } }
         else if(k == MK_HOME) cx = 0;
         else if(k == MK_END) cx = int(l.size());
         else if(k == MK_PGUP) cy = std::max(0, cy - rows());
         else if(k == MK_PGDN) cy = std::min(int(lines.size()) - 1, cy + rows());
         else if(k == MK_INS) { insert = !insert; if(tmpl) io << (char *)str(insert ? 3 : 4, "").c_str(); }
         else if(k == 13)
         {
            std::string rest = l.substr(size_t(cx));
            l.resize(size_t(cx));
            lines.insert(lines.begin() + cy + 1, rest);
            cy++; cx = 0;
            drawText(cy - 1);
         }
         else if(k == 8)
         {
            if(cx > 0) { l.erase(size_t(cx - 1), 1); cx--; drawLine(cy); }
            else if(cy > 0)
            {
               cx = int(lines[size_t(cy - 1)].size());
               lines[size_t(cy - 1)] += l;
               lines.erase(lines.begin() + cy);
               cy--;
               wrap(cy);
               drawText(cy);
            }
         }
         else if(k == MK_DEL || k == 127)
         {
            if(cx < int(l.size())) { l.erase(size_t(cx), 1); drawLine(cy); }
            else if(cy + 1 < int(lines.size())) { l += lines[size_t(cy + 1)]; lines.erase(lines.begin() + cy + 1); wrap(cy); drawText(cy); }
         }
         else if(k == 25)                                    /* Ctrl-Y */
         {
            if(lines.size() > 1) lines.erase(lines.begin() + cy); else lines[0].clear();
            cx = 0;
            drawText(cy);
         }
         else if(k == 17) quoteMode();                       /* Ctrl-Q */
         else if(k == 26) return 1;                          /* Ctrl-Z */
         else if(k == MK_ESC)
         {
            std::string m = str(7, "?ACDHQSB |#V#2#28#7# Editor Commands #C-Continue Message,S-Save Message,A-Abort Message,Q-Quote Message,H-Help,B-Change Subject,-#");
            std::vector<std::string> f = hashFields(m);
            std::string title = f.size() > 4 ? f[4] : " Editor Commands ";
            std::string items = f.size() > 5 ? f[5] : "C-Continue Message,S-Save Message,A-Abort Message";
            std::string keep;                                /* only what PB-X does */
            size_t a = 0;
            while(a <= items.size())
            {
               size_t b = items.find(',', a);
               std::string it = items.substr(a, b == std::string::npos ? std::string::npos : b - a);
               a = b == std::string::npos ? items.size() + 1 : b + 1;
               if(it.size() > 2 && strchr("CSAQHB", toupper((unsigned char)it[0]))) { if(!keep.empty()) keep += ','; keep += it; }
            }
            int c = pbx_mc_popup(title.c_str(), keep);
            if(c == 'S') return 1;
            if(c == 'A')
            {
               if(yesNoBox(str(10, "|#Y#2#10#Confirm#Abort message?#"), "Abort message?")) return 0;
            }
            else if(c == 'Q') { quoteMode(); continue; }
            else if(c == 'H') { std::string h = str(8, "|DFmsg_editor_help|"); io << (char *)h.c_str(); pbx_mc_key(); }
            else if(c == 'B')
            {
               io << (char *)str(11, "").c_str();
               char b[80];
               strncpy(b, subj.c_str(), sizeof b - 1); b[sizeof b - 1] = 0;
               io.read(b, 60, READMODE_NOFIELD);
               if(b[0]) subj = b;
            }
            drawScreen();
         }
         else if(k >= 32 && k < 256)
         {
            if(insert || cx >= int(l.size())) l.insert(size_t(cx), 1, char(k)); else l[size_t(cx)] = char(k);
            cx++;
            if(int(l.size()) >= width()) { wrap(cy); drawText(std::max(0, cy - 1)); }
            else drawLine(cy);
         }
      }
   }
};
} // namespace

bool pbx_mystic_editor(const std::string& to, std::string& subj, const std::vector<std::string>& quote,
                       const std::string& quoteFrom, const std::string& quoteDate, bool startFromMsgtmp)
{
   Editor e;
   e.to = to;
   e.subj = subj;
   std::string pre = " " + initials(quoteFrom) + "> ";
   for(const std::string& l : quote) e.quote.push_back(l.empty() ? "" : pre + l);
   if(!quoteFrom.empty())
   {
      pbx_mc_info({ quoteDate, quoteFrom });
      std::string h;
      for(const char *p = S_MC_QUOTE_HEADER; *p; p++)
      {
         if(*p == '|' && p[1] == '&' && p[2] >= '0' && p[2] <= '9') { h += pbx_prompt_info[p[2] - '0']; p += 2; continue; }
         h += *p;
      }
      e.quoteHead = h;
   }
   if(startFromMsgtmp)
   {
      FILE *f = fopen("MSGTMP", "rb");
      if(f)
      {
         e.lines.clear();
         std::string l;
         int c;
         while((c = fgetc(f)) != EOF)
         {
            if(c == '\n') continue;
            if(c == '\r') { e.lines.push_back(l); l.clear(); continue; }
            l += char(c);
         }
         if(!l.empty()) e.lines.push_back(l);
         fclose(f);
         if(e.lines.empty()) e.lines.push_back("");
      }
   }
   int r = e.run();
   pbx_mc_cls();
   if(!r) { unlink("MSGTMP"); return false; }
   while(e.lines.size() > 1 && e.lines.back().empty()) e.lines.pop_back();
   bool empty = true;
   for(auto& l : e.lines) if(!l.empty()) empty = false;
   if(empty) { unlink("MSGTMP"); return false; }
   FILE *f = fopen("MSGTMP", "wb");
   if(!f) return false;
   for(auto& l : e.lines) fprintf(f, "%s\r\n", l.c_str());
   fclose(f);
   subj = e.subj;
   return true;
}

/* ---------------------------------------------------------------- posting */
static std::string trimS(std::string s)
{
   while(!s.empty() && s.back() == ' ') s.pop_back();
   size_t i = s.find_first_not_of(' ');
   return i == std::string::npos ? "" : s.substr(i);
}

static long postWith(int area, Message *orig, const std::string& presetTo);

void pbx_mc_post(int area, Message *orig) { postWith(area, orig, ""); }
long pbx_mc_post_to(int area, const std::string& to) { return postWith(area, nullptr, to); }

/* returns the new message's number, 0 if none was saved */
static long postWith(int area, Message *orig, const std::string& presetTo)
{
   MsgArea ma;
   if(!ma.read(area)) return 0;
   if(!pbx_mc_can_write(ma)) { io << S_MC_NO_POST_ACCESS; pbx_mc_key(); return 0; }
   if(ma.msgKind == MSG_NET && !orig && presetTo.empty())   /* new netmail: ProBoard's own questions (address) */
   {
      writemsg((char *)form("%d", area));
      return 0;
   }
   int target = (orig && ma.replyBoard) ? ma.replyBoard : area;
   Message msg(target);
   MsgArea& ta = *msg.msgArea;

   strncpy(msg.from, user.name, sizeof msg.from - 1);
   if(ta.flags == 3 || (ta.flags == 2 && user.alias[0]))
   {
      if(ta.flags == 2) { io << "\r\n" << S_ASK_WRITE_MSG_USING_YOUR_ALIAS; if(io.ask(0)) strncpy(msg.from, user.alias, sizeof msg.from - 1); }
      else strncpy(msg.from, user.alias[0] ? user.alias : user.name, sizeof msg.from - 1);
   }

   pbx_mc_cls();
   std::string to = orig ? orig->from : !presetTo.empty() ? presetTo : trimS(pbx_mc_ask(S_MC_ASK_TO, 35, ""));
   if(to.empty()) to = (ta.msgType == MSG_PVT) ? "" : "All";
   if(to.empty()) { io << S_MC_POST_ABORTED; pbx_mc_key(); return 0; }
   if(orig || !presetTo.empty()) { io << S_MC_ASK_TO; pbx_mc_raw(to); io << "\r\n"; }
   std::string subj = trimS(pbx_mc_ask(S_MC_ASK_SUBJECT, 63, orig ? orig->subj : ""));
   if(subj.empty()) { io << S_MC_POST_ABORTED; pbx_mc_key(); return 0; }
   strncpy(msg.to, to.c_str(), sizeof msg.to - 1);

   if(!presetTo.empty()) msg.attr |= MSGATTR_PRIVATE;      /* the mailbox: mail is private */
   else switch(ta.msgType)
   {
      case MSG_BOTH: io << "\r\n" << S_ASK_PRIVATE_MESSAGE; if(io.ask(orig && (orig->attr & MSGATTR_PRIVATE))) msg.attr |= MSGATTR_PRIVATE; break;
      case MSG_PVT:  msg.attr |= MSGATTR_PRIVATE; break;
   }
   if(orig && ta.msgKind == MSG_NET)
   {
      msg.destZone = orig->origZone; msg.destNet = orig->origNet; msg.destNode = orig->origNode; msg.destPoint = orig->pointNum(0);
      if(cfg.killsent) msg.attr |= MSGATTR_KILL;
   }

   std::vector<std::string> q;
   std::string qd;
   if(orig)
   {
      q = pbx_mc_text(*orig, false, 72);
      char b[32];
      snprintf(b, sizeof b, "%02d %s %d", orig->postDate[0], months_short[orig->postDate[1]], orig->postDate.year());
      qd = b;
   }
   unlink("MSGTMP");
   if(!pbx_mystic_editor(to, subj, q, orig ? orig->from : "", qd, false)) { io << S_MC_POST_ABORTED; LOG(1, "Msg aborted (Area %d)", target); pbx_mc_key(); return 0; }
   pbx_add_tagline("MSGTMP");                               /* PB-X: Mystic's taglines (pbx_taglines.cpp) */
   strncpy(msg.subj, subj.c_str(), sizeof msg.subj - 1);
   msg.postDate.today();
   msg.postTime.now();
   long nr = msg.add();
   unlink("MSGTMP");
   if(nr < 1) { io << S_SAVING_MESSAGE_ERROR; pbx_mc_key(); return 0; }
   if(orig && target == area) msg.addReply(*orig);
   user.msgsPosted++;
   LOG(1, "Msg #%ld entered (Area %d)%s", msg.msgBase()->msgNum(*msg.msgArea, nr), target, orig ? " (reply)" : "");
   io << S_MC_SAVED;
   return msg.msgBase()->msgNum(*msg.msgArea, nr);
}

/* E: the author or sysop edits a message (its text is replaced) */
void pbx_mc_edit(int area, Message& m)
{
   (void)area;
   m.createMsgTextFile((char *)"MSGTMP", FALSE);
   std::string subj = m.subj;
   if(!pbx_mystic_editor(m.to, subj, {}, "", "", true)) return;
   Message copy(&m, m.areaNum());
   strncpy(copy.subj, subj.c_str(), sizeof copy.subj - 1);
   m.remove();
   copy.add();
   unlink("MSGTMP");
   io << S_MC_SAVED;
}
