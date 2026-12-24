/*
 * pbx_fileview.cpp - PB-X: look at a file from a file listing (V at the
 * "more" prompt; test report item 8, as Mystic's file listing)
 *
 * Archives (ZIP, ARC, ARJ, LZH, ZOO, RAR) show what is in them (zip.cpp);
 * text files are shown a page at a time, ANSI files with their colours.
 * The files may be a caller's uploads: nothing in them is read as a display
 * code (|PX, ^X, ESC ] ... would run programs or drive the terminal).
 * Prompts 492-494.  Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_LinkedList
#define Use_TagList
#include <string>
#include <cstring>
#include "proboard.hpp"
#include "pbx_msgc.hpp"

bool pbx_view_archive(const char *path, char *areaname);
void create_dirlist(int area, char *firstdir, LinkedList<String>& dirlist);   /* ul.cpp */

/* shows a text file; false = not text */
bool
pbx_view_text(const char *path)
{
   File f;
   if(!f.open(path, fmode_read, 4096)) return false;
   unsigned char head[1024];
   int n = f.read(head, sizeof head), odd = 0;
   for(int i = 0; i < n; i++)
   {
      if(head[i] == 26) break;                              /* Ctrl-Z: a SAUCE record follows */
      if(!head[i]) return false;
      if(head[i] < 32 && !strchr("\t\r\n\f\x1b", head[i])) odd++;
   }
   if(odd > n / 20) return false;
   f.seek(0);

   pbx_mc_cls();
   stopped = 0;
   io.enablestop();
   int c, col = 0;
   bool cr = false;
   while((c = f.readByte()) >= 0 && c != 26 && !stopped)
   {
      if(c == 27)                                           /* only ESC [ numbers letter */
      {
         std::string s = "\x1b";
         c = f.readByte();
         if(c != '[') { if(c < 0) break; continue; }
         s += '[';
         while((c = f.readByte()) >= 0 && s.size() < 32 && (isdigit(c) || c == ';' || c == '?' || c == '=')) s += char(c);
         if(c < 0) break;
         if(ansi_mode && strchr("ABCDHfJKmsu", c)) { s += char(c); pbx_mc_raw(s); }
         continue;
      }
      if(c == '\n' || c == '\r')
      {
         if(c == '\n' && cr) { cr = false; continue; }
         cr = c == '\r';
         io << '\n';
         col = 0;
         if(linecounter()) break;
         continue;
      }
      cr = false;
      if(c == '\t') { do { io << ' '; col++; } while(col % 8); continue; }
      if(c < 32) continue;
      io << char(c);
      if(++col == 80) { col = 0; if(linecounter()) break; }
   }
   io.disablestop();
   io.fullcolor(7);
   return true;
}

/* V in a file listing: the file with that tag */
void
pbx_view_tagged(TagFile& t)
{
   FileArea fa;
   if(!fa.read(t.area) || !check_access(fa.level, fa.flags, fa.flagsNot)) return;

   int (*more)() = io.more_func;                            /* pages here ask the normal "more" */
   bool shown = false;
   io.more_func = NULLFUNC;
   LinkedList<String> dirs;
   create_dirlist(t.area, fa.filepath, dirs);
   for(dirs.rewind(); !dirs.eol() && !shown; dirs++)
   {
      std::string path = std::string((char *)dirs.get()) + t.name;
      { File probe; if(!probe.open(path.c_str(), fmode_read)) continue; }
      LOG(2, "File viewed: %s", path.c_str());
      if(pbx_view_archive(path.c_str(), fa.name)) shown = true;      /* waits by itself */
      else if(pbx_view_text(path.c_str())) { io << "\n" << S_PRESS_ENTER_TO_CONTINUE; shown = true; }
      else break;
   }
   io.more_func = more;
   stopped = 0;
   if(!shown)
   {
      pbx_mc_info({ t.name });
      io << S_FV_CANT_VIEW;
      return;
   }
   pbx_mc_cls();
   io.enablestop();
}
