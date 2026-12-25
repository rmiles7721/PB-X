/*
 * pbx_filelist.cpp - PB-X: the lightbar file list (caller setting
 * "filelist", function 94; menu function 31 and the other listings that show
 * one whole area).  Screen FILELIST of the theme (|!1 first line of the list,
 * |!2 last line, |!3 where the cursor waits; |&1 area, |&2 files); without it
 * prompts FL_HEAD and FL_FOOT.  Lines: FL_LINE, FL_LINE_BAR.  Tagged files are
 * ProBoard's own (download with function 32, edit with 68).
 */
#define Use_TagList
#define Use_LinkedList
#include <string>
#include <vector>
#include <algorithm>
#include <cstring>
#include "pbx_desc.hpp"
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_codes.hpp"
#include "pbx_msgc.hpp"
#include "pbx_callerset.hpp"

void split_line(char *s, String& fname, Date& date, long& size, int& counter, String& desc, FileArea& fa);
void pbx_view_tagged(TagFile& t);
void remove_tag(char *name, int area);

namespace
{
struct Row
{
   std::string line;                 /* the file's line in the list */
   std::vector<std::string> more;    /* the rest of its description */
   bool split = false;
   std::string name, size, date, desc;
};

void fill(Row& r, FileArea& fa)
{
   if(r.split) return;
   r.split = true;
   String fname, desc;
   Date d;
   long size = 0;
   int counter = 0;
   std::vector<char> b(r.line.begin(), r.line.end());
   b.push_back(0);
   split_line(b.data(), fname, d, size, counter, desc, fa);
   r.name = (char *)fname;
   r.desc = (char *)desc;
   char s[24] = "-";
   if(size >= 10L * 1024 * 1024) snprintf(s, sizeof s, "%ldM", (size + 524288L) / 1048576L);
   else if(size >= 10000) snprintf(s, sizeof s, "%ldK", (size + 512) / 1024);
   else if(size > 0) snprintf(s, sizeof s, "%ld", size);
   r.size = s;
   r.date = size > 0 && d.ok() ? (char *)d.format(date_formats_long[user.dateFormat]) : "        ";
}

std::string plain(const std::string& s) { return pbx_desc_plain(s); }

/* a description line in its colours, wrapped */
void show_desc(const std::string& s)
{
   for(const std::string& l : pbx_desc_show(s, size_t(std::max(20, pbx_mc_cols() - 1))))
   {
      pbx_mc_raw(l + "\x1b[0m");
      io << "\r\n";
   }
}
}

bool
pbx_file_list(int area)
{
   if(!ansi_mode || pbx_mc_cols() < 40) return false;
   FileArea fa;
   if(!fa.read(area)) return false;
   File tf;
   if(!tf.open(fa.listpath, fmode_read | fmode_text)) return false;
   std::vector<Row> v;
   {
      std::vector<char> line(1000);
      while(tf.readLine(line.data(), 999))
      {
         strip_linefeed(line.data());
         const char *l = line.data();
         if(isalnum((unsigned char)*l) || (*l && strchr("_#$\"", *l)) || (*l == '!' && isalnum((unsigned char)l[1])))
         {
            if(v.size() >= 60000) break;
            v.push_back(Row());
            v.back().line = l;
            continue;
         }
         while(*l == ' ' || *l == '\t') l++;
         if((*l == '+' || *l == '|') && !v.empty()) v.back().more.push_back(l + 1);
      }
      tf.close();
   }
   if(v.empty()) { io << S_FL_EMPTY; return true; }
   LOG(2, "Files listed (%s)", fa.name);

   std::string keys = (char *)S_FL_KEYS;
   auto K = [&](int k, size_t i) { return k < 256 && i < keys.size() && toupper(k) == toupper((unsigned char)keys[i]); };
   int sel = 0, top = 0, n = int(v.size());
   for(;;)
   {
      pbx_mc_info({ fa.name, std::to_string(n) });
      bool tmpl = pbx_mc_screen("FILELIST");
      int y1 = 2, y2 = pbx_mc_rows() - 1, yq = pbx_mc_rows();
      if(tmpl && pbx_screen_info[1].set) y1 = pbx_screen_info[1].y;
      if(tmpl && pbx_screen_info[2].set) y2 = pbx_screen_info[2].y;
      if(tmpl && pbx_screen_info[3].set) yq = pbx_screen_info[3].y;
      if(!tmpl)
      {
         pbx_mc_goto(1, 1); pbx_say((char *)S_FL_HEAD, { fa.name, std::to_string(n) });
         pbx_mc_goto(1, yq); io << S_FL_FOOT;
      }
      if(y2 < y1) y2 = y1;
      int rows = y2 - y1 + 1;
      auto draw = [&](int i, bool bar) {
         pbx_mc_goto(1, y1 + i - top);
         io << "\x1b[0m";
         if(i < n)
         {
            Row& r = v[size_t(i)];
            fill(r, fa);
            int room = pbx_mc_cols() - 1 - 1 - std::max(14, int(r.name.size())) - 7 - 1 - int(r.date.size()) - 1;
            pbx_say((char *)(bar ? S_FL_LINE_BAR : S_FL_LINE),
                    { is_tagged((char *)r.name.c_str(), area) ? (char *)S_FL_TAG_MARK : " ", r.name, r.size, r.date,
                      plain(r.desc).substr(0, size_t(std::max(0, room))) });
            io << "\x1b[0m";
         }
         io.clreol();
      };
      bool all = true, again = false;
      while(!again)
      {
         if(sel < top) { top = sel; all = true; }
         if(sel >= top + rows) { top = sel - rows + 1; all = true; }
         if(all) for(int i = 0; i < rows; i++) draw(top + i, top + i == sel);
         all = false;
         pbx_mc_goto(1, yq);
         int k = pbx_mc_key(), old = sel;
         if(k == MK_UP) sel--;
         else if(k == MK_DOWN) sel++;
         else if(k == MK_PGUP) sel -= rows;
         else if(k == MK_PGDN) sel += rows;
         else if(k == MK_HOME) sel = 0;
         else if(k == MK_END) sel = n - 1;
         else if(k == MK_ESC || K(k, 3)) { pbx_mc_cls(); return true; }
         else if(k == ' ')
         {
            Row& r = v[size_t(sel)];
            if(r.size != "-")
            {
               if(is_tagged((char *)r.name.c_str(), area)) remove_tag((char *)r.name.c_str(), area);
               else
               {
                  TagFile t;
                  strncpy(t.name, r.name.c_str(), sizeof t.name - 1);
                  t.name[sizeof t.name - 1] = 0;
                  t.area = uint16_t(area);
                  taglist.add(t);
               }
            }
            draw(sel, sel + 1 >= n);
            if(sel + 1 < n) { sel++; old = -1; if(sel < top + rows) draw(sel, true); }
         }
         else if(k == 13)                                  /* the whole description */
         {
            Row& r = v[size_t(sel)];
            pbx_mc_cls();
            pbx_say((char *)S_FL_LINE, { " ", r.name, r.size, r.date, "" });
            io << "\r\n\r\n\x1b[0m";
            show_desc(r.desc);
            linecounter(4);
            for(auto& l : r.more) { show_desc(l); if(linecounter()) break; }
            io << "\r\n" << S_PRESS_ENTER_TO_CONTINUE;
            again = true;
         }
         else if(K(k, 0))                                  /* download: the tagged files, or this one */
         {
            Row& r = v[size_t(sel)];
            if(!taglist.count() && r.size != "-")
            {
               TagFile t;
               strncpy(t.name, r.name.c_str(), sizeof t.name - 1);
               t.name[sizeof t.name - 1] = 0;
               t.area = uint16_t(area);
               taglist.add(t);
            }
            pbx_mc_cls();
            download((char *)"");
            again = true;
         }
         else if(K(k, 1))
         {
            TagFile t;
            strncpy(t.name, v[size_t(sel)].name.c_str(), sizeof t.name - 1);
            t.name[sizeof t.name - 1] = 0;
            t.area = uint16_t(area);
            pbx_mc_cls();
            pbx_view_tagged(t);
            again = true;
         }
         else if(K(k, 2)) { pbx_mc_cls(); edit_taglist((char *)""); again = true; }
         if(sel < 0) sel = 0;
         if(sel >= n) sel = n - 1;
         if(!again && sel != old && old >= 0 && sel >= top && sel < top + rows) { draw(old, false); draw(sel, true); }
      }
   }
}
