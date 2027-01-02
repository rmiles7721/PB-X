/*
 * pbx_anim.cpp - PB-X: prompts that move while PB-X waits for a key
 *
 *   |ANname|   in a menu prompt, a language prompt or a display file: plays
 *              NAME.ANM of the caller's theme (TXTFILES) until a key is
 *              pressed.  NAME.C40.ANM / NAME.C132.ANM for those widths.
 *
 * The file (Mystic's rcspause .anm works as it is):
 *   100                 a number alone: milliseconds between frames.  Another
 *                       number starts another animation beside the first
 *   text                a frame, drawn from where the cursor waits.  Any
 *                       display code or ANSI code; |[X## |[Y## go elsewhere.
 *                       The cursor and colour are put back after each frame
 *   :wait 500           nothing for so long (milliseconds)
 *   :stop 30            stand still after 30 seconds
 *   :end text           drawn once when a key is pressed (tidies up)
 *   ; remark            above the first number
 *
 * It starts when nothing has been sent for 0.15 seconds, and ends at a key or
 * when anything else writes to the caller.  Nothing for callers without ANSI.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_codes.hpp"
#include "pbx_lang.hpp"
#include "pbx_msgc.hpp"
#include "pbx_anim.hpp"
#include "pbx_hd.hpp"

typedef std::chrono::steady_clock Clock;
struct Track
{
   int delay = 100;
   struct Frame { std::string text; int wait; };          /* wait > 0: no drawing, only waiting */
   std::vector<Frame> frames;
   size_t at = 0;
   Clock::time_point next;
};
static std::vector<Track> g_tracks;
static std::string g_end;
static int g_stop = 0;
static enum { OFF, ARMED, RUNS, PICTURE } g_state = OFF;      /* PICTURE: an HD one stands there instead (pbx_hd.cpp) */
static std::string g_base;                                   /* the file played, without .ANM */
static int g_rows = 0, g_x = 1, g_cols = 0;
static bool g_drawing = false, g_held = false;
static Clock::time_point g_quiet, g_started;

static bool load(const std::string& name)
{
   g_tracks.clear(); g_end.clear(); g_stop = 0;
   if(name.empty() || name.find_first_of("\\/:*?") != std::string::npos || name.find("..") != std::string::npos) return false;
   std::vector<std::string> dirs = pbx_text_dirs;
   if(dirs.empty()) dirs.push_back(cfg.txtpath);
   const int cols = pbx_mc_cols();
   std::string base = name;
   if(base.size() > 4 && !stricmp(base.c_str() + base.size() - 4, ".anm")) base.resize(base.size() - 4);
   for(const std::string& d0 : dirs)
      for(const std::string& ext : { ".C" + std::to_string(cols) + ".ANM", std::string(".ANM") })
      {
         std::string d = d0;
         if(!d.empty() && d.back() != '\\' && d.back() != '/') d += '\\';
         File f;
         if(!f.open((d + base + ext).c_str(), fmode_read)) continue;
         g_base = d + base + ext.substr(0, ext.size() - 4);
         std::string line;
         size_t frames = 0;
         for(int c; frames < 5000;)
         {
            c = f.readByte();
            if(c >= 0 && c != '\n' && c != 26) { if(c != '\r') line += char(c); continue; }
            if(!line.empty())
            {
               bool number = line.find_first_not_of("0123456789 ") == std::string::npos && line.find_first_of("0123456789") != std::string::npos;
               if(number && g_tracks.size() < 10) { g_tracks.emplace_back(); g_tracks.back().delay = std::max(30, atoi(line.c_str())); }
               else if(line.compare(0, 5, ":end ") == 0) g_end = line.substr(5);
               else if(line.compare(0, 6, ":stop ") == 0) g_stop = atoi(line.c_str() + 6);
               else if(!g_tracks.empty())
               {
                  Track::Frame fr = { line, 0 };
                  if(line.compare(0, 6, ":wait ") == 0) fr = { "", std::max(30, atoi(line.c_str() + 6)) };
                  g_tracks.back().frames.push_back(fr);
                  frames++;
               }
            }
            line.clear();
            if(c < 0 || c == 26) break;
         }
         for(size_t i = 0; i < g_tracks.size();) if(g_tracks[i].frames.empty()) g_tracks.erase(g_tracks.begin() + long(i)); else i++;
         for(Track& t : g_tracks) for(auto& fr : t.frames) pbx_trust_text(fr.text.c_str());
         pbx_trust_text(g_end.c_str());
         return !g_tracks.empty();
      }
   LOG(1, "|AN%.60s|: no such animation in TXTFILES", name.c_str());
   return false;
}

static void draw(const std::string& s)
{
   int x = SCREEN.getX(), y = SCREEN.getY();
   byte a = SCREEN.attrib();
   g_drawing = true;
   io << (char *)s.c_str();
   io << form("\x1b[%d;%dH", y, x);
   io.fullcolor(a);
   io.flush();
   g_drawing = false;
}

void pbx_anim_start(const std::string& name)
{
   g_state = OFF;
   if(!ansi_mode || pbx_petscii || !io.baud) return;
   if(load(name)) { g_state = ARMED; g_quiet = Clock::now(); }
}

/* something is sent to the caller */
void pbx_anim_output()
{
   if(g_state == OFF || g_drawing) return;
   if(g_state == RUNS || g_state == PICTURE) g_state = OFF;
   else g_quiet = Clock::now();
}

/* the caller pressed a key */
void pbx_anim_key()
{
   if(g_held) return;
   if(g_state == PICTURE && !g_drawing)                                /* taken away: text in its place */
   {
      std::string s;
      const int y = SCREEN.getY();
      for(int r = 0; r < g_rows; r++) s += std::string(form("\x1b[%d;%dH", y + r, g_x)) + "\x1b[0m" + std::string(size_t(g_cols), ' ');
      draw(s);
   }
   if((g_state == RUNS || g_state == PICTURE) && !g_drawing && !g_end.empty()) draw(g_end);
   if(!g_drawing) g_state = OFF;
}

/* the terminal is asked something: its answer isn't a key, and nothing moves meanwhile */
void pbx_anim_hold(bool on) { g_held = on; }

/* the text without what it writes at places that are covered.  hit: there was some */
static std::string outside(const std::string& s, const std::function<bool(int, int)>& covered, bool& hit)
{
   std::string o;
   int x = SCREEN.getX(), y = SCREEN.getY();
   bool there = true;
   for(size_t i = 0; i < s.size(); i++)
   {
      if(s[i] == 27 && i + 1 < s.size() && s[i + 1] == '[')
      {
         size_t e = i + 2;
         while(e < s.size() && !(s[e] >= '@' && s[e] <= '~')) e++;
         if(e >= s.size()) break;
         int a = 0, b = 0;
         sscanf(s.c_str() + i + 2, "%d;%d", &a, &b);
         switch(s[e])
         {
            case 'H': case 'f': y = std::max(1, a); x = std::max(1, b); there = false; break;
            case 'A': y -= std::max(1, a); there = false; break;
            case 'B': y += std::max(1, a); there = false; break;
            case 'C': x += std::max(1, a); there = false; break;
            case 'D': x -= std::max(1, a); there = false; break;
            default: o += s.substr(i, e + 1 - i);
         }
         i = e;
         continue;
      }
      if(covered(x, y)) { hit = true; there = false; }
      else
      {
         if(!there) o += form("\x1b[%d;%dH", y, x);
         there = true;
         o += s[i];
      }
      x++;
   }
   return o;
}

/* a picture is drawn over the screen now (pbx_hd.cpp): an animation that plays once (its frames end in a :wait of a
   minute or more) is shown as it is at its end, so that it doesn't play over the picture */
void pbx_anim_finish()
{
   if(g_state == OFF || g_state == PICTURE || g_drawing) return;
   const auto art = pbx_hd_covers(true);                               /* there is one already: a prompt goes on it, moving eyes don't */
   bool hit = false;
   for(size_t i = 0; i < g_tracks.size();)
   {
      size_t n = 0;
      while(n < g_tracks[i].frames.size() && g_tracks[i].frames[n].wait < 60000) n++;
      if(n == g_tracks[i].frames.size()) { i++; continue; }           /* goes round and round */
      for(size_t k = 0; k < n; k++) if(!g_tracks[i].frames[k].wait) draw(art ? outside(g_tracks[i].frames[k].text, art, hit) : g_tracks[i].frames[k].text);
      g_tracks.erase(g_tracks.begin() + long(i));
   }
   if(!g_tracks.empty()) return;
   if(g_end.empty()) g_state = OFF; else { g_state = RUNS; g_started = Clock::now(); }
}

/* a picture is over the screen, except at some places: what would move on top of it stands still */
void pbx_anim_under(const std::function<bool(int, int)>& covered)
{
   if(g_state == OFF || g_state == PICTURE) return;
   if(pbx_hd_prompt_has(g_base))                                       /* the prompt has an HD picture, too: over its end */
   {
      pbx_anim_finish();
      io.flush();
      if(pbx_hd_prompt_over(g_base)) { g_state = OFF; return; }
   }
   if(!covered) return;
   for(size_t i = 0; i < g_tracks.size();)
   {
      bool hit = false;
      for(const Track::Frame& f : g_tracks[i].frames) if(!f.wait) outside(f.text, covered, hit);
      if(hit) g_tracks.erase(g_tracks.begin() + long(i)); else i++;
   }
   bool hit = false;
   g_end = outside(g_end, covered, hit);
   if(g_tracks.empty() && g_end.empty()) g_state = OFF;
}

/* nothing typed: time for a frame? */
void pbx_anim_tick()
{
   if(g_state == OFF || g_state == PICTURE || g_drawing || g_held) return;
   auto now = Clock::now();
   if(g_state == ARMED)
   {
      if(now - g_quiet < std::chrono::milliseconds(150)) return;
      g_held = true;
      g_rows = pbx_hd_prompt(g_base, g_x, g_cols);
      g_held = false;
      if(g_rows) { g_state = PICTURE; return; }
      if(pbx_hd_covers())                                              /* under it there is an HD picture: only what moves elsewhere goes on */
      {
         pbx_anim_finish();
         io.flush();
         pbx_anim_under(pbx_hd_covers());
         if(g_state != ARMED) return;
      }
      g_state = RUNS;
      g_started = now;
      for(Track& t : g_tracks) { t.at = 0; t.next = now; }
   }
   if(g_stop > 0 && now - g_started > std::chrono::seconds(g_stop)) return;
   std::string s;
   int x = SCREEN.getX(), y = SCREEN.getY();
   for(Track& t : g_tracks)
   {
      if(now < t.next) continue;
      const Track::Frame& f = t.frames[t.at];
      t.at = (t.at + 1) % t.frames.size();
      t.next = now + std::chrono::milliseconds(f.wait ? f.wait : t.delay);
      if(!f.wait) s += (s.empty() ? std::string() : std::string(form("\x1b[%d;%dH", y, x))) + f.text;
   }
   if(!s.empty()) draw(s);
}
