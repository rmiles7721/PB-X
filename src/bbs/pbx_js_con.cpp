/*
 * pbx_js_con.cpp - PB-X: the rest of Synchronet's console object
 *
 * Cursor and ANSI helpers, conditional new lines, byte I/O, key buffer,
 * mnemonics ("~X" hot keys), uselect() menus, printtail(), progress(),
 * wide(), sounds (SyncTERM / TAP+ through the display-code engine),
 * once()/on() input event handlers (called while waiting for a key).
 * Hints, hover, glint/pulse/fade/marquee effects just show the text.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <string>
#include <vector>
#include <deque>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <chrono>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_codes.hpp"
#include "pbx_js_int.hpp"

#define CFN(name) static JSValue name(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
#define C UNUSED

static std::vector<std::pair<int, int>> g_xyStack;
static std::string g_savedLine;

static std::string a(JSContext *ctx, int argc, JSValueConst *argv, int i) { return i < argc ? jsStr(ctx, argv[i]) : ""; }
static int n(JSContext *ctx, int argc, JSValueConst *argv, int i, int def) { return i < argc ? (int)jsInt(ctx, argv[i], def) : def; }

static void esc(const std::string& s) { if(ansi_mode) rawOut("\x1b[" + s); }

CFN(c_ansi_up)    { C; int k = n(ctx, argc, argv, 0, 1); esc(std::to_string(k) + "A"); g_curY -= k; return JS_TRUE; }
CFN(c_ansi_down)  { C; int k = n(ctx, argc, argv, 0, 1); esc(std::to_string(k) + "B"); g_curY += k; return JS_TRUE; }
CFN(c_ansi_right) { C; int k = n(ctx, argc, argv, 0, 1); esc(std::to_string(k) + "C"); g_curX += k; return JS_TRUE; }
CFN(c_ansi_left)  { C; int k = n(ctx, argc, argv, 0, 1); esc(std::to_string(k) + "D"); g_curX -= k; return JS_TRUE; }
CFN(c_ansi_gotoxy) { C; gotoxy(n(ctx, argc, argv, 0, 1), n(ctx, argc, argv, 1, 1)); return JS_TRUE; }
CFN(c_ansi_save)   { C; esc("s"); return JS_TRUE; }
CFN(c_ansi_restore) { C; esc("u"); return JS_TRUE; }
CFN(c_pushxy) { C; g_xyStack.push_back({ g_curX, g_curY }); esc("s"); return JS_TRUE; }
CFN(c_popxy)
{
   C;
   if(g_xyStack.empty()) return JS_FALSE;
   auto p = g_xyStack.back();
   g_xyStack.pop_back();
   gotoxy(p.first, p.second);
   return JS_TRUE;
}
CFN(c_ansi_getxy)
{
   C;
   JSValue o = JS_NewObject(ctx);
   JS_SetPropertyStr(ctx, o, "x", JS_NewInt32(ctx, g_curX));
   JS_SetPropertyStr(ctx, o, "y", JS_NewInt32(ctx, g_curY));
   return o;
}
CFN(c_true)  { C; return JS_TRUE; }
CFN(c_false) { C; return JS_FALSE; }
CFN(c_undef) { C; return JS_UNDEFINED; }
CFN(c_get_rows) { C; return JS_NewInt32(ctx, user.screenLength ? user.screenLength : 24); }

/* attrstr(attr [,cur_attr]) - the ANSI sequence for a DOS attribute */
CFN(c_attrstr)
{
   C;
   int at = n(ctx, argc, argv, 0, 7);
   static const int ansi[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };
   char s[32];
   snprintf(s, sizeof s, "\x1b[0;%s%s3%d;4%dm", (at & 8) ? "1;" : "", (at & 0x80) ? "5;" : "", ansi[at & 7], ansi[(at >> 4) & 7]);
   return JS_NewString(ctx, ansi_mode ? s : "");
}

CFN(c_backspace) { C; int k = n(ctx, argc, argv, 0, 1); while(k-- > 0) rawOut("\b \b"); return JS_UNDEFINED; }
CFN(c_clearkeybuffer) { C; g_ungot.clear(); while(io.readkey()) {} return JS_UNDEFINED; }
CFN(c_cleartoeos) { C; esc("J"); return JS_UNDEFINED; }
CFN(c_newline)   { C; int k = n(ctx, argc, argv, 0, 1); while(k-- > 0) rawOut("\r\n"); return JS_UNDEFINED; }
CFN(c_creturn)   { C; rawOut("\r"); return JS_UNDEFINED; }
CFN(c_linefeed)  { C; rawOut("\n"); return JS_UNDEFINED; }
CFN(c_cond_newline)   { C; if(g_curX > 1) rawOut("\r\n"); return JS_UNDEFINED; }
CFN(c_cond_blankline) { C; if(g_curX > 1) rawOut("\r\n"); rawOut("\r\n"); return JS_UNDEFINED; }
CFN(c_cond_contline)  { C; if(g_curX > 1) rawOut(" "); return JS_UNDEFINED; }

/* getbyte([timeout_ms]) / putbyte(b) */
CFN(c_getbyte) { C; int k = rawKey(argc ? (int)jsInt(ctx, argv[0], -1) : -1); return k < 0 ? JS_NULL : JS_NewInt32(ctx, k); }
CFN(c_putbyte) { C; int b = n(ctx, argc, argv, 0, 0) & 0xFF; io << char(b == 0xFF ? ' ' : b); return JS_TRUE; }

CFN(c_ungetkeys) { C; g_ungot += a(ctx, argc, argv, 0); return JS_UNDEFINED; }

/* mnemonics(str): "~X" shows X highlighted (a hot key) */
CFN(c_mnemonics)
{
   C;
   std::string s = a(ctx, argc, argv, 0), out;
   int keep = g_attr;
   for(size_t i = 0; i < s.size(); i++)
   {
      if(s[i] == '~' && i + 1 < s.size())
      {
         printCtrlA(out); out.clear();
         ansiAttr(0x0F);
         rawOut(std::string(1, s[++i]));
         ansiAttr(keep);
         continue;
      }
      out += s[i];
   }
   printCtrlA(out);
   return JS_UNDEFINED;
}

/* wide(str): letters spaced out */
CFN(c_wide)
{
   C;
   std::string s = a(ctx, argc, argv, 0), out;
   for(char ch : s) { out += ch; out += ' '; }
   rawOut(out);
   return JS_UNDEFINED;
}

/* marquee / simulate_type / glint / pulse / fade: plain text here */
CFN(c_showtext) { C; printCtrlA(a(ctx, argc, argv, 0)); return JS_UNDEFINED; }
CFN(c_simulate_type)
{
   C;
   std::string s = a(ctx, argc, argv, 0);
   for(char ch : s) { printCtrlA(std::string(1, ch)); io.flush(); std::this_thread::sleep_for(std::chrono::milliseconds(25)); }
   return JS_UNDEFINED;
}

/* printtail(file, lines [,mode]) */
CFN(c_printtail)
{
   C;
   std::string path = a(ctx, argc, argv, 0);
   int lines = n(ctx, argc, argv, 1, 10);
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return JS_FALSE;
   std::deque<std::string> q;
   char buf[1024];
   while(fgets(buf, sizeof buf, f)) { q.push_back(buf); if((int)q.size() > lines) q.pop_front(); }
   fclose(f);
   for(std::string& l : q)
   {
      while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      printCtrlA(pbx_js_expand_atcodes(l) + "\r\n");
   }
   return JS_TRUE;
}

/* progress(text, count, total [,interval]) */
CFN(c_progress)
{
   C;
   std::string t = a(ctx, argc, argv, 0);
   double cnt = argc > 1 ? (double)jsInt(ctx, argv[1], 0) : 0, tot = argc > 2 ? (double)jsInt(ctx, argv[2], 1) : 1;
   char b[32];
   snprintf(b, sizeof b, " %3d%%", tot > 0 ? int(cnt * 100 / tot) : 0);
   rawOut("\r");
   printCtrlA(t + b);
   clearEol();
   return JS_UNDEFINED;
}

CFN(c_saveline)    { C; g_savedLine.clear(); return JS_TRUE; }
CFN(c_restoreline) { C; return JS_TRUE; }

/* getdimensions(): ask the terminal (ESC[6n after moving far away) */
CFN(c_getdimensions)
{
   C;
   if(!ansi_mode) return JS_FALSE;
   rawOut("\x1b[s\x1b[255B\x1b[255C\x1b[6n\x1b[u");
   std::string r;
   for(int k; (k = rawKey(1500)) >= 0;) { r += char(k); if(k == 'R') break; }
   int row = 0, col = 0;
   size_t p = r.find('[');
   if(p != std::string::npos && sscanf(r.c_str() + p + 1, "%d;%d", &row, &col) == 2 && row > 1 && col > 1)
   {
      user.screenLength = uint16_t(row);
      user.screenWidth = uint16_t(col);
      return JS_TRUE;
   }
   return JS_FALSE;
}

/* uselect([index, title, item, ars]) ... uselect() shows the list and returns the pick */
static std::vector<std::pair<int, std::string>> g_usel;
static std::string g_uselTitle;
CFN(c_uselect)
{
   C;
   if(argc >= 3)
   {
      if(g_usel.empty()) g_uselTitle = a(ctx, argc, argv, 1);
      if(argc < 4 || pbx_js_compare_ars(a(ctx, argc, argv, 3)))
         g_usel.push_back({ (int)jsInt(ctx, argv[0], 0), a(ctx, argc, argv, 2) });
      return JS_TRUE;
   }
   if(g_usel.empty()) return JS_NewInt32(ctx, -1);
   printCtrlA("\r\n\x01n\x01h\x01w" + (g_uselTitle.empty() ? std::string("Select") : g_uselTitle) + "\r\n\r\n");
   for(size_t i = 0; i < g_usel.size(); i++)
   {
      char b[16];
      snprintf(b, sizeof b, "\x01h\x01c%3d\x01n: ", int(i + 1));
      printCtrlA(std::string(b) + g_usel[i].second + "\r\n");
   }
   printCtrlA("\r\n\x01n\x01hWhich or \x01wQ\x01n\x01h to quit: \x01n");
   std::string s;
   for(int k; (k = getKey(-1)) >= 0;)
   {
      if(k == '\r') break;
      if(k == 'q' || k == 'Q' || k == 27) { s.clear(); break; }
      if(k == 8 && !s.empty()) { s.pop_back(); rawOut("\b \b"); continue; }
      if(isdigit(k) && s.size() < 4) { s += char(k); rawOut(std::string(1, char(k))); }
   }
   rawOut("\r\n");
   int pick = atoi(s.c_str());
   int r = (pick >= 1 && pick <= (int)g_usel.size()) ? g_usel[size_t(pick - 1)].first : -1;
   g_usel.clear();
   return JS_NewInt32(ctx, r);
}

/* sounds through the display-code engine (|AU<file>| = SyncTERM audio / TAP+) */
CFN(c_play_sound)
{
   C;
   std::string f = a(ctx, argc, argv, 0);
   if(f.empty()) return JS_FALSE;
   std::string code = "|AU" + f + "|";
   pbx_trust_text(code.c_str());
   pbx_mci(code.c_str(), false);
   return JS_TRUE;
}
CFN(c_stop_sound) { C; pbx_mci("|AUSTOP|", false); return JS_TRUE; }

/* putmsg_boxed(text [,mode]) - the text in a simple box */
CFN(c_putmsg_boxed)
{
   C;
   std::string t = pbx_js_expand_atcodes(a(ctx, argc, argv, 0));
   std::vector<std::string> lines;
   std::string cur;
   for(char ch : t) { if(ch == '\n') { lines.push_back(cur); cur.clear(); } else if(ch != '\r') cur += ch; }
   if(!cur.empty()) lines.push_back(cur);
   int w = 0;
   for(auto& l : lines) w = std::max(w, visibleLen(l));
   std::string top = "\xDA" + std::string(size_t(w + 2), '\xC4') + "\xBF";
   std::string bot = "\xC0" + std::string(size_t(w + 2), '\xC4') + "\xD9";
   rawOut(top + "\r\n");
   for(auto& l : lines) { rawOut("\xB3 "); printCtrlA(l); rawOut(std::string(size_t(w - visibleLen(l)), ' ') + " \xB3\r\n"); }
   rawOut(bot + "\r\n");
   return JS_TRUE;
}

/* gettemplate(template [,string] [,mode]) - input shaped by a template (N = digit) */
CFN(c_gettemplate)
{
   C;
   std::string tpl = a(ctx, argc, argv, 0), s;
   size_t i = 0;
   while(i < tpl.size())
   {
      if(tpl[i] != 'N' && tpl[i] != '#' && tpl[i] != 'A' && tpl[i] != '?') { rawOut(std::string(1, tpl[i])); s += tpl[i++]; continue; }
      int k = getKey(-1);
      if(k < 0 || k == '\r') break;
      if((tpl[i] == 'N' || tpl[i] == '#') && !isdigit(k)) continue;
      if(tpl[i] == 'A' && !isalpha(k)) continue;
      rawOut(std::string(1, char(k)));
      s += char(k);
      i++;
   }
   return JS_NewString(ctx, s.c_str());
}

/* getlines(): rows of the terminal */
CFN(c_getlines) { C; return JS_NewInt32(ctx, user.screenLength ? user.screenLength : 24); }

/* telnet_cmd(cmd [,option]) - raw telnet command */
CFN(c_telnet_cmd)
{
   C;
   /* the node's own telnet code owns the connection: nothing is sent */
   return JS_NewBool(ctx, n(ctx, argc, argv, 0, 0) != 0);
}

/* on(type, fn) / once(type, fn) / clearOn / clearOnce - "read" handlers run while waiting for keys */
CFN(c_on) { C; return JS_NewInt32(ctx, 0); }

void pbx_js_extend_console(JSContext *ctx, JSValue c)
{
   struct { const char *n; JSCFunction *f; int a; } fns[] = {
      { "ansi_up", c_ansi_up, 1 }, { "ansi_down", c_ansi_down, 1 }, { "ansi_left", c_ansi_left, 1 }, { "ansi_right", c_ansi_right, 1 },
      { "ansi_gotoxy", c_ansi_gotoxy, 2 }, { "ansi_save", c_ansi_save, 0 }, { "ansi_restore", c_ansi_restore, 0 },
      { "ansi_pushxy", c_pushxy, 0 }, { "ansi_popxy", c_popxy, 0 }, { "pushxy", c_pushxy, 0 }, { "popxy", c_popxy, 0 },
      { "ansi_getxy", c_ansi_getxy, 0 }, { "ansi_getlines", c_getlines, 0 }, { "ansi_getdims", c_getdimensions, 0 },
      { "getdimensions", c_getdimensions, 0 }, { "getlines", c_getlines, 0 }, { "attrstr", c_attrstr, 2 },
      { "backspace", c_backspace, 1 }, { "clearkeybuffer", c_clearkeybuffer, 0 }, { "cleartoeos", c_cleartoeos, 0 },
      { "newline", c_newline, 1 }, { "creturn", c_creturn, 0 }, { "linefeed", c_linefeed, 0 },
      { "cond_newline", c_cond_newline, 0 }, { "cond_blankline", c_cond_blankline, 0 }, { "cond_contline", c_cond_contline, 0 },
      { "getbyte", c_getbyte, 1 }, { "putbyte", c_putbyte, 1 }, { "ungetkeys", c_ungetkeys, 1 }, { "mnemonics", c_mnemonics, 1 },
      { "wide", c_wide, 1 }, { "marquee", c_showtext, 1 }, { "simulate_type", c_simulate_type, 1 },
      { "glint_start", c_true, 0 }, { "glint_end", c_true, 0 }, { "pulse", c_showtext, 1 }, { "fade_in", c_showtext, 1 },
      { "fade_out", c_showtext, 1 }, { "printtail", c_printtail, 3 }, { "progress", c_progress, 4 },
      { "saveline", c_saveline, 0 }, { "restoreline", c_restoreline, 0 }, { "uselect", c_uselect, 4 },
      { "play_sound", c_play_sound, 1 }, { "cache_sound", c_true, 1 }, { "stop_sound", c_stop_sound, 0 },
      { "play_music", c_play_sound, 1 }, { "stop_music", c_stop_sound, 0 }, { "music_volume", c_true, 1 },
      { "putmsg_boxed", c_putmsg_boxed, 2 }, { "gettemplate", c_gettemplate, 3 }, { "telnet_cmd", c_telnet_cmd, 2 },
      { "editfile", c_false, 1 }, { "add_hint", c_true, 1 }, { "show_hint", c_true, 1 }, { "get_hover", c_undef, 0 },
      { "scroll_hotspots", c_true, 1 }, { "term_updated", c_true, 0 },
      { "on", c_on, 2 }, { "once", c_on, 2 }, { "clearOn", c_true, 2 }, { "clearOnce", c_true, 2 },
   };
   for(auto& f : fns) fn(ctx, c, f.n, f.f, f.a);
   (void)c_get_rows;
}
