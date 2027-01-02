#define Use_LinkedList
#define Use_TagList

#include <string.h>
#include <string>
#include <ctype.h>
#include <dos.h>
#include <stdlib.h>
#include <tswin.hpp>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include "pbx_desc.hpp"
#include "proboard.hpp"
#include "pbx_msgc.hpp"
#include "pbx_upload.hpp"
#include "pbx_callerset.hpp"
#include "pbx_prompt.hpp"
#include "pbx_areaorder.hpp"
#include "pbx_fit.hpp"
#include "pbx_listed.hpp"

static char *valid="ABCDEFGHIJKLMNOPQRSTUVWXYZ_1234567890#$";

static void near getfname(char *s,char *fn);
static bool near displayline(char *line,FileArea& fa);

const int MAX_TAGS = 52;

LinkedList<TagFile> taglist;

TagFile  local_tags[MAX_TAGS];   // PB-X: long names
int      num_local_tags;

static   int remember_area = 0;
static  long remember_pos  = -1;

static int last_tag = 0;

static std::string tag_line[MAX_TAGS];   // PB-X: each tagged file's line as shown, to show again after V
static int cur_tag = -1;                 // the file displayline() is showing

/* PB-X: a coloured description wider than the room next to the file's name
   (45) starts at the left instead, or its picture breaks.  desc_wide = the
   widest line of the description lines that follow, 0 = no colours in them */
static int desc_wide = 0;                // for the next file line
static int desc_left = -1;               // where the lines after it start, -1 = as always

static void
desc_look(const std::vector<std::string>& more)
{
   size_t w = 0;
   bool colour = false;
   for(const std::string& l0 : more)
   {
      size_t a = l0.find_first_not_of(" \t");
      if(a == std::string::npos || !strchr("+|", l0[a])) break;
      std::string l = l0.substr(a + 1);
      while(!l.empty() && strchr(" \t\r\n", l.back())) l.pop_back();
      if(pbx_desc_coloured(l)) colour = true;
      w = std::max(w, pbx_desc_plain(l).size());
   }
   desc_wide = colour ? int(w) : 0;
}

static void
desc_look(File& f, const char *line)      // the lines after a file line; the place in the file stays
{
   desc_wide = 0;
   if(!*line || !(strchr(valid, toupper((unsigned char)*line)) || *line == '"' || *line == '!')) return;
   long at = f.pos();
   std::vector<std::string> v;
   char b[500];
   while(v.size() < 100 && f.readLine(b, 499))
   {
      const char *p = b;
      while(*p == ' ' || *p == '\t') p++;
      if(!*p || !strchr("+|", *p)) break;
      v.push_back(b);
   }
   f.seek(at);
   desc_look(v);
}

char tag_chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890*#$!@%+=&?|></\~^";

static bool eol = FALSE;

void pbx_view_tagged(TagFile& t);          // PB-X: pbx_fileview.cpp

/* PB-X: the new files scan keeps the screens of the area it is in, so that the caller can go back to one and tag a
   file there.  Each has the letters it was shown with. */
namespace {
struct Page { std::string text; byte attr; std::vector<TagFile> tags; };
bool              paged = false;
std::vector<Page> pages;
std::string       page_text;             /* the one that is being shown */
byte              page_attr = 7;

void pages_end()
{
   paged = false;
   pages.clear();
   page_text.clear();
   pbx_io_record = nullptr;
}

/* an area starts: head = what is on its first screen already */
void pages_begin(const std::string& head, byte attr)
{
   pages_end();
   paged = true;
   page_text = head;
   page_attr = attr;
   pbx_io_record = &page_text;
}

void page_tags(const Page& p)
{
   num_local_tags = int(p.tags.size());
   std::copy(p.tags.begin(), p.tags.end(), local_tags);
}

void page_show(const Page& p, bool clear)
{
   const bool was = stopped;
   if(clear) io << (cls_mode ? "\f" : "\n");
   io.fullcolor(p.attr);
   for(char c : p.text) io << c;
   stopped = was;
   page_tags(p);
}
}

/* PB-X: the lines to keep free for what filelist_more() asks: on a narrow screen that can be more than one, and the top
   of the list would go out of sight */
static int
filelist_more_rows()
{
   if(!pbx_narrow()) return 1;
   const bool back = paged && !strchr(K_MORE_TAG, toupper(*K_FL_BACK ? *K_FL_BACK : 'P'));
   const char *more = strlen(K_MORE_TAG) == 5 ? (const char *)S_FV_VIEW_KEY : "", *end = strlen(K_END_OF_LIST_TAG) == 3 ? (const char *)S_FV_VIEW_KEY : "";
   return std::max({ pbx_fit_rows({ S_MORE_TAG, more, back ? (const char *)S_FL_BACK : "" }),
                     pbx_fit_rows({ S_END_OF_LIST_TAG, end, back ? (const char *)S_FL_BACK : "" }),
                     pbx_fit_rows({ S_ENTER_FILE_TAGS }), pbx_fit_rows({ S_FV_WHICH }), pbx_fit_rows({ S_X_FILES_TAGGED(form("99")) }) });
}

static int
filelist_more()
{
   // PB-X: the screen that is full now; "at" = the one the caller looks at
   std::string *const record = pbx_io_record;
   pbx_io_record = nullptr;
   size_t at = 0;
   if(paged)
   {
      if(!page_text.empty() || pages.empty()) pages.push_back({ page_text, page_attr, std::vector<TagFile>(local_tags, local_tags + num_local_tags) });
      page_text.clear();
      at = pages.size() - 1;
   }

   // PB-X: V = view a file.  A theme that puts its own key after Tag and Edit
   //       in prompts 134 / 347 has the word in its text already; for the
   //       others PB-X adds the key V and prompt 494.

   int rep;
   int i;

   byte oldcolor=SCREEN.attrib();

   for(;;)
   {
      const bool eol = ::eol && (!paged || at + 1 == pages.size());        // on an earlier screen there is more to come
      String keys = eol ? K_END_OF_LIST_TAG : K_MORE_TAG;
      const int viewkey = eol ? 3 : 5;
      bool addview = keys.len() == viewkey;
      if(addview) keys << 'V';

      int backkey = -1;
      pbx_back_key = 0;
      if(paged && at > 0)
      {
         char k = char(toupper(*K_FL_BACK ? *K_FL_BACK : 'P'));
         if(strchr(keys, k)) k = 1;                       // the theme has that key for something else: only the arrows
         backkey = keys.len();
         keys << k;
         pbx_back_key = k;
      }

      const int before = pbx_fit_lines;

      if(eol)
         io << S_END_OF_LIST_TAG;
      else
         io << S_MORE_TAG;

      if(addview) io << S_FV_VIEW_KEY;
      if(pbx_back_key > 1) io << S_FL_BACK;

      if(eol)
         rep = wait_language_hotkeys(keys);
      else
         rep = wait_language_hotkeys(keys, TRUE, TRUE);   // PB-X: Right, Down, PgDn = the next screen

      if(pbx_narrow()) pbx_fit_wipe(before);
      else io << '\r' << String(' ',79) << '\r';

      pbx_back_key = 0;

      if(rep == '\r') rep = 0;

      if(backkey >= 0 && rep == backkey)
      {
         io.show_remote = TRUE;
         page_show(pages[--at], true);
         continue;
      }

      if(rep == (eol ? 1 : 3))
      {
         io.show_remote = TRUE;

         String tagged;
         const int asked_at = pbx_fit_lines;
         int line_start = 0;                               // PB-X: a narrow screen: the letters that are in the lines above

         io << '\r' << S_ENTER_FILE_TAGS;

         byte tagcharcol = SCREEN.attrib();

         for(;;)
         {
            char c = toupper(io.wait());

            if(c == '\r') break;

            if(c == '\b' && tagged.len() > line_start)
            {
               io << "\b\b  \b\b";

               tagged.delLast();
            }

            if(tagged.len() >= 26) continue;

            for(i=0; tag_chars[i] ; i++)
            {
               if(c == tag_chars[i]) break;
            }

            if(tag_chars[i] && i < num_local_tags)
            {
               if(pbx_narrow() && SCREEN.getX() + 2 > pbx_mc_cols())
               {
                  io << '\n';
                  pbx_fit_lines++;
                  line_start = tagged.len();
               }
               io << c << "\7,";
               io.fullcolor(tagcharcol);
               tagged << c;
            }
         }

         for(i=0;i<tagged.len();i++)
         {
            int j;   // PB-X: was declared in for()
            for(j=0; tag_chars[j] ; j++)
            {
               if(tagged[i] == tag_chars[j]) break;
            }

            if(!tag_chars[j]) continue;

            if(j+1 > num_local_tags) continue;

            if(!is_tagged(local_tags[j].name , local_tags[j].area))
               taglist.add(local_tags[j]);
         }

         if(pbx_narrow()) pbx_fit_wipe(asked_at);
         const int tagged_at = pbx_fit_lines;
         io << '\r' << S_X_FILES_TAGGED(form("%d",taglist.count()));

         io.wait('\r');

         if(pbx_narrow()) pbx_fit_wipe(tagged_at);
         else io << "\7\r" << String(' ',language_string_length(S_X_FILES_TAGGED(form("%d",taglist.count())))) << '\r';

      }

      if(rep == viewkey)                     // PB-X: view a file
      {
         io.show_remote = TRUE;

         const int which = pbx_fit_lines;
         io << '\r' << S_FV_WHICH;

         char c = toupper(io.wait());
         int j = 0;
         while(tag_chars[j] && tag_chars[j] != c) j++;

         if(pbx_narrow()) pbx_fit_wipe(which);
         else io << '\r' << String(' ',79) << '\r';

         if(c != '\r' && tag_chars[j] && j < num_local_tags)
         {
            pbx_view_tagged(local_tags[j]);

            if(paged) { page_show(pages[at], true); continue; }

            // the files that were on the screen, with their letters again
            int first = num_local_tags > last_tag && last_tag > 0 ? last_tag : 0;   // the letters go round
            int show  = user.screenLength - 4;
            if(show < 5) show = 5;
            int skip  = num_local_tags > show ? num_local_tags - show : 0;
            for(int t = skip; t < num_local_tags; t++)
               io << (char *)tag_line[(first + t) % num_local_tags].c_str();
            linecounter(0);
         }

         continue;
      }

      if(rep == (eol ? 2:4))
      {
         io.show_remote = TRUE;

         edit_taglist();

         if(paged) { page_show(pages[at], true); continue; }

         io << "\f\7";

         rep = 0;

      }

      if(eol)
      {
         if(rep == 0) break;
      }
      else
      {
         if(rep == 0 && paged && at + 1 < pages.size())       // PB-X: from an earlier screen to the next
         {
            io.show_remote = TRUE;
            page_show(pages[++at], true);
            continue;
         }

         if(rep == 2 && paged)                                // PB-X: Continuous: the rest of what was shown, then on
         {
            io.show_remote = TRUE;
            while(at + 1 < pages.size()) page_show(pages[++at], false);
            pages_end();
            if(::eol) { rep = 0; continue; }
            pbx_io_record = nullptr;
            break;
         }

         if(rep >= 0 && rep <= 2) break;
      }

   }

   io.show_remote = TRUE;

   io.fullcolor(oldcolor);

   if(paged)
   {
      page_attr = SCREEN.attrib();
      pbx_io_record = record;
   }

   return rep;
}

void
clear_tags()
{
   last_tag       = 0;
   num_local_tags = 0;
}

static bool
is_whitespace(char c)
{
   return (c==' ' || c=='\t');
}

static char
first_nonblank( char *line )
{
   char f =*line;

   if(is_whitespace(*line))
   {
      int i;   // PB-X: was declared in for()
      for(i=0 ; line[i] != '\0' && is_whitespace(line[i]) ; i++) {}

      f = line[i];
   }

   return f;
}

static int
display_areaname(int areanum, char *areaname , int prevsize)
{
   PbxFitTable line;                             // PB-X: one line on a narrow screen
   PbxFitTable::Row one(line);
   pbx_say((char *)S_AREA_PROGRESS, { std::to_string(areanum), (char *)form("%*s",-prevsize,areaname) });
   io << "\r\xFF";

   return strlen(areaname);
}

void
list_files(char *data)
{
   FileArea fa;
   int areanum;

   io << "\f\n" << S_FILELIST_PRESS_S_TO_STOP << "\n\n\xFF";

   linecounter(2);
   io.enablestop();

   if(toupper(data[0])=='X')
      areanum = user.fileArea;
   else
      areanum = atoi(data);

   if(!fa.read(areanum)) return;

   if(!fa.allowed())                              // PB-X: the caller's area, or a menu's, was listed without a look at level and age
   {
      LOG(1,"File area refused (%s)",fa.name);
      io << S_ACCESS_DENIED << "\n\n" << S_PRESS_ENTER_TO_CONTINUE;
      return;
   }

   if(pbx_caller_set(PBX_SET_FILELIST) && pbx_file_list(areanum)) return;   // PB-X: the lightbar list

   LOG(2,"Files listed (%s)",fa.name);

   File tf;
   if(!tf.open(fa.listpath,fmode_read | fmode_text))
   {
      LOG("Can't open file list %s",fa.listpath);
      return;
   }

   eol = FALSE;
   io.more_func = filelist_more; pbx_more_rows = filelist_more_rows;
   clear_tags();

   char *line = new char[500];

   bool interrupted = FALSE;

   remember_area = fa.areaNum;
   remember_pos  = 0;

   while(tf.readLine(line,499))
   {
      strip_linefeed(line);
      desc_look(tf, line);

      if(!displayline(line,fa))
      {
         interrupted = TRUE;
         break;
      }

      remember_pos = tf.pos();
   }

   io.more_func = NULLFUNC; pbx_more_rows = nullptr;

   delete [] line;

   if(!interrupted)
   {
      if(num_local_tags)
      {
         eol = TRUE;
         filelist_more();
      }

   }
}

/* PB-X: every #tag in the areas searched, with how many files have it; FALSE = none */
static bool
show_tags(BitArray& arealist, int group)
{
   std::map<std::string,int> n;
   FileArea fa;
   char line[500];
   for(int z : pbx_areas_in_order(true))
   {
      if(!arealist[z] || !fa.read(z) || !fa.allowed()) continue;
      if(group && !fa.allGroups && fa.groups[0] != group && fa.groups[1] != group && fa.groups[2] != group && fa.groups[3] != group) continue;
      File tf;
      if(!tf.open(fa.listpath,fmode_read | fmode_text)) continue;
      while(tf.readLine(line,499))
         for(char *p = strchr(line,'#'); p; p = strchr(p + 1,'#'))
         {
            if(p == line || !strchr(" +!;|,",p[-1])) continue;      /* not in a file name */
            std::string t = "#";
            for(char *q = p + 1; isalnum((unsigned char)*q) || *q == '-' || *q == '_'; q++) t += char(tolower((unsigned char)*q));
            if(t.size() > 2 && t.size() < 22 && t.find_first_not_of("#0123456789") != std::string::npos) n[t]++;
         }
   }
   if(n.empty()) { pbx_say((char *)S_FS_NO_TAGS, {}); return FALSE; }
   std::vector<std::pair<int,std::string>> v;
   for(auto& x : n) v.push_back({ -x.second, x.first });
   std::sort(v.begin(), v.end());
   pbx_say((char *)S_FS_TAGS_HEAD, {});
   int per = std::max(1, pbx_mc_cols() / 29), k = 0;
   for(auto& x : v)
   {
      pbx_say((char *)S_FS_TAG, { x.second, std::to_string(-x.first) });
      if(++k % per == 0) io << '\n';
      if(k >= per * 18) break;
   }
   if(k % per) io << '\n';
   return TRUE;
}

void
keyword_search(char *data)
{
   FileArea fa;
   char item[41];

   io << "\f\n";
   pbx_say((char *)S_FS_HINT, {});
   io << S_KEYWORD_SEARCH_TITLE_AND_PROMPT;

   io.read(item,40,READMODE_UPALL);

   if(!*item) return;

   int group = 0;

   String param[40];
   BitArray arealist(MAX_FILE_AREAS,1);

   int npara=parse_data(data,param);

   create_arealist(param,npara,arealist);

   for(int i = 0;i<npara;i++)
   {
      if(param[i] == "/FG")
         group           = user.fileGroup;

      if(!strnicmp(param[i],"/FG=",4))
         group           = atoi(&param[i][4]);
   }

   if(!strcmp(item,"#"))                          // PB-X: the tags in use
   {
      if(!show_tags(arealist,group)) return;
      std::string q = pbx_mc_ask((char *)S_FS_ASK_TAG, 40, "#");
      if(q.empty() || q == "#") return;
      strcpy(item, q.c_str());
   }
   PbxQuery query;                                // PB-X: words, "phrases", -without, #tags - in the whole description
   query.parse(item);

   LOG(2,"Keyword search (%s)",item);

   io << "\n\f\n" << S_SEARCHING_FOR_KEYWORD(item) << "\n\n";

   linecounter(2);
   io.enablestop();
   File tf;

   char *line = new char[500];

   eol = FALSE;
   io.more_func = filelist_more; pbx_more_rows = filelist_more_rows;
   clear_tags();

   bool interrupted = FALSE;
   int nshown = 0;                              // PB-X: the areas are counted: 1, 2, 3 ...
   int prev_arealen = 1;

   for(int z : pbx_areas_in_order(true))
   {
      if(interrupted) break;
      bool linefeed = TRUE;

      if(!arealist[z] || !fa.read(z) || !fa.allowed()) continue;

      if(group && !fa.allGroups)
      {
         int g;   // PB-X: was declared in for()
         for(g=0;g<4;g++)
         {
            if(fa.groups[g] == group)
               break;
         }

         if(g==4)
            continue;
      }

      prev_arealen = display_areaname(++nshown,fa.name,prev_arealen);

      if(stopped) break;

      tf.close();
      if(!tf.open(fa.listpath,fmode_read | fmode_text))
      {
         LOG("Can't open file list %s",fa.listpath);
         continue;
      }

      std::vector<std::string> rec;               // PB-X: a file's name line and all its description lines
      auto show = [&]()
      {
         if(!rec.empty() && !interrupted)
         {
            std::string all;
            for(const std::string& l : rec) all += (all.empty() ? "" : " ") + (all.empty() ? l : l.substr(l.find_first_not_of(" \t+!;|") == std::string::npos ? l.size() : l.find_first_not_of(" \t+!;|")));
            if(query.match(pbx_desc_plain(all)))
            {
               if(linefeed) { io << '\n'; if(linecounter()) interrupted = TRUE; }
               linefeed = FALSE;
               for(size_t i = 0; i < rec.size() && !interrupted; i++)
               {
                  char out[500];                         /* not in "line": the next file's name is still in it */
                  strcpy(out, rec[i].c_str());
                  if(!i) desc_look(std::vector<std::string>(rec.begin() + 1, rec.end()));
                  if(!displayline(out,fa)) interrupted = TRUE;
               }
            }
         }
         rec.clear();
      };
      while(!interrupted && tf.readLine(line,499))
      {
         strip_linefeed(line);
         char fnb = first_nonblank(line);
         if(*line && (strchr(valid,toupper(*line)) || *line == '"')) { show(); if(!interrupted) rec.push_back(line); }
         else if(!rec.empty() && rec.size() < 60 && fnb && strchr("+!;|",fnb)) rec.push_back(line);
         else show();
      }
      show();
   }

   delete [] line;

   io.more_func = NULLFUNC; pbx_more_rows = nullptr;

   if(num_local_tags && !interrupted)
   {
      eol = TRUE;
      filelist_more();
   }
}



void new_files( char *data )
{
     int      group = 0;
     FileArea fa;
     Date     cmpdate;
     char     dateinput[ 9 ];
     String   param[ 40 ];
     BitArray arealist( MAX_FILE_AREAS, 1 );

     // PB-X: new is what came into the list since then, whatever the file's own date (it was the date on the
     //       disk, of the first 200 files, 12 characters)
     PbxListedDays listed;

     int npara  =  parse_data( data, param );


     for ( int i = 0;  i < npara;  i++ )
     {
          if ( param[ i ]  ==  "/FG" )
          {
               group  =  user.fileGroup;
          }


          if ( ! strnicmp( param[ i ],  
                           "/FG=",  
                           4 ) )
          {
               group  =  atoi( & param[ i ][ 4 ] );
          }
     }


     LOG( 2, "New files listed" );


     io << "\f\n" 
        << S_NEW_FILES_SEARCH_TITLE_AND_PROMPT( date_formats_long[ user.dateFormat ] );

     InputDate( cmpdate, user.dateFormat );


     if ( ! cmpdate.ok() )
     {
          cmpdate         = user.lastNewFilesCheck;
          newFilesChecked = TRUE;
     }


     io << "\n\f\n"
        << S_SEARCHING_FOR_NEW_FILES( form( "%d %s %4d",
                                            cmpdate[ 0 ],
                                            months_short[ cmpdate[ 1 ] ],
                                            cmpdate[ 2 ]  +  1900 ) )

                                            // Y2K LOOKS OKAY FOR 4-DIGIT
        << "\n\n\xFF";


     create_arealist( param,
                      npara,
                      arealist,
                      FALSE,
                      TRUE );                     // PB-X: without the areas that say "New files" = No

     // PB-X: /LIST=<file>, the areas a caller picked (FSCAN): a bit for each, the first is area 1.
     //       They count as they are.  Without the file it is the rest of the line.
     for ( int i = 0;  i < npara;  i++ )
     {
          if ( strnicmp( param[ i ], "/LIST=", 6 ) ) continue;

          File lf;
          uint8_t bits[ MAX_FILE_AREAS / 8 ];
          int n = lf.open( & param[ i ][ 6 ], fmode_read ) ? int( lf.read( bits, sizeof bits ) ) : 0;

          if ( n <= 0 ) { LOG( "Can't read the list of areas %s", & param[ i ][ 6 ] ); continue; }

          for ( int a = 1;  a < MAX_FILE_AREAS;  a++ )
          {
               if ( ( a - 1 ) / 8 < n  &&  ( bits[ ( a - 1 ) / 8 ] >> ( ( a - 1 ) % 8 ) & 1 ) ) arealist.set( a );
               else                                                                            arealist.clear( a );
          }
     }


     linecounter( 2 );

     io.enablestop();


     eol          = FALSE;
     io.more_func = filelist_more; pbx_more_rows = filelist_more_rows;

     clear_tags();


     char *line          =  new char[ 500 ];
     bool  interrupted   =  FALSE;
     int nshown = 0;                              // PB-X: the areas are counted: 1, 2, 3 ...
     bool shown = false;                          // PB-X: an area had new files
     int  go    = pause_mode ? 0 : 2;             // PB-X: linecounter_part(): 2 = no pauses
     int   prev_arealen  =  1;


     for ( int z : pbx_areas_in_order( true ) )
     {
          if ( interrupted ) break;
          bool linefeed = TRUE;


          if ( ! arealist[ z ]  || 
               ! fa.read( z )   || 
               ! fa.allowed() )
          {
               continue;
          }


          if ( group  && 
               ! fa.allGroups )
          {
               int g;   // PB-X: was declared in for()
               for(g = 0;  g < 4;  g++ )
               {
                    if ( fa.groups[ g ]  ==  group )
                    {
                         break;
                    }
               }              


               if ( g == 4 )
               {
                    continue;
               }
          }


          static std::string head;                    // PB-X: the heading, for the first screen of the area
          byte        head_attr = SCREEN.attrib();

          pbx_io_record = & head;
          prev_arealen  =  display_areaname( ++nshown,
                                             fa.name,
                                             prev_arealen );
          pbx_io_record = nullptr;

          if ( stopped )
          {
               interrupted = TRUE;
               
               break;
          }


          std::string why;

          if ( ! pbx_listed( fa, listed, why ) )
          {
               LOG( "New files of area %d: %s", z, why.c_str() );
          }


          const int since = pbx_day( cmpdate );
          bool any = FALSE;

          for ( auto& l : listed ) if ( l.second  &&  l.second >= since ) { any = TRUE; break; }

          if ( ! any )
          {
               continue;
          }


          File tf;


          if ( ! tf.open( fa.listpath,
                          fmode_read | fmode_text ) )
          {
               LOG( "Can't open file list %s",  fa.listpath );

               continue;
          }


          for ( bool found = FALSE;  tf.readLine( line, 499 ); )
          {
               strip_linefeed( line );


               if ( ( strchr( valid,  toupper( *line ) ) || *line == '"' )  &&    // PB-X
                    *line )
               {
                    char file[ 256 ];


                    found = FALSE;


                    getfname( line, file );

                    auto l = listed.find( pbx_listed_key( file ) );

                    if ( l != listed.end()  &&  l->second  &&  l->second >= since  &&
                         int( DirScan( FileName( fa.filepath, file ) ) ) )        // PB-X: and it is there
                    {
                         found = TRUE;


                         // PB-X: each area with new files has a screen of its own, unless the caller said Continuous
                         if ( linefeed  &&  shown )
                         {
                              if ( pbx_narrow() ) pbx_fit_wipe( pbx_fit_lines );
                              else                io << '\r' << String( ' ', 79 ) << '\r';

                              go = linecounter_part();

                              if ( go == 1 )
                              {
                                   interrupted = TRUE;

                                   break;
                              }

                              if ( go == 0 )
                              {
                                   clear_tags();
                                   io << ( cls_mode ? "\f" : "\n" );
                                   linecounter( 0 );
                              }

                              head.clear();
                              head_attr     = SCREEN.attrib();
                              pbx_io_record = & head;
                              prev_arealen  = display_areaname( nshown, fa.name, 1 );
                              pbx_io_record = nullptr;
                         }

                         if ( linefeed )
                         {
                              if ( go == 0 ) pages_begin( head, head_attr );
                              else           pages_end();
                         }

                         shown = true;


                         if ( linefeed )
                         {
                              io << '\n';


                              if ( linecounter() )
                              {
                                   interrupted = TRUE;

                                   break;
                              }
                         }
                    
                    
                         linefeed = FALSE;
                    
                    
                         desc_look( tf, line );
                         if ( ! displayline( line, fa ) )
                         {
                              interrupted = TRUE;

                              break;
                         }
                    }
               }
               else
               {
                    char fnb  =  first_nonblank( line );


                    if ( fnb    && 
                         found  && 
                         strchr( "+|!;", fnb ) )
                    {
                         if ( linefeed )
                         {
                              io << '\n';


                              if ( linecounter() )
                              {
                                   interrupted = TRUE;

                                   break;
                              }
                         }
                    
                    
                         linefeed = FALSE;

                    
                         desc_look( tf, line );
                         if ( ! displayline( line, fa ) )
                         {
                              interrupted = TRUE;

                              break;
                         }
                    }
               }
          }

          pbx_io_record = nullptr;                // PB-X: the names of the next areas aren't part of this one's screen
     }


     delete [] line;


     io.more_func = NULLFUNC; pbx_more_rows = nullptr;
     pbx_io_record = nullptr;


     if ( ! interrupted )
     {
          if ( num_local_tags )
          {
               eol = TRUE;

               filelist_more();
          }

     }

     pages_end();
}


void
filename_search(char *data)
{
   int group = 0;
   char search[61];   // PB-X: long names

   io << "\f\n" << S_FILENAME_SEARCH_TITLE_AND_PROMPT;

   io.read(search,60,READMODE_UPALL);

   if(!*search) return;

   FileArea fa;
   String param[40];
   BitArray arealist(MAX_FILE_AREAS,1);

   int npara = parse_data(data,param);

   for(int i = 0;i<npara;i++)
   {
      if(param[i] == "/FG")
         group           = user.fileGroup;

      if(!strnicmp(param[i],"/FG=",4))
         group           = atoi(&param[i][4]);
   }

   LOG(2,"Filename search (%s)",search);

   io << "\n\f\n" << S_SEARCHING_FOR_FILENAME(search) << "\n\n\xFF";

   create_arealist(param,npara,arealist);

   linecounter(2);
   io.enablestop();

   char *line = new char[500];

   bool interrupted = FALSE;
   int nshown = 0;                              // PB-X: the areas are counted: 1, 2, 3 ...
   int prev_arealen = 1;

   eol = FALSE;
   io.more_func = filelist_more; pbx_more_rows = filelist_more_rows;
   clear_tags();

   for(int z : pbx_areas_in_order(true))
   {
      if(interrupted) break;
      bool linefeed = TRUE;

      if(!arealist[z] || !fa.read(z) || !fa.allowed()) continue;

      if(group && !fa.allGroups)
      {
         int g;   // PB-X: was declared in for()
         for(g=0;g<4;g++)
         {
            if(fa.groups[g] == group)
               break;
         }

         if(g==4)
            continue;
      }

      prev_arealen = display_areaname(++nshown,fa.name,prev_arealen);

      File tf;

      if(!tf.open(fa.listpath,fmode_read | fmode_text))
      {
         LOG("Can't open file list %s",fa.listpath);
         continue;
      }

      if(stopped)
      {
         interrupted = TRUE;
         break;
      }

      for(bool found = FALSE ; tf.readLine(line,499) ; )
      {
         strip_linefeed(line);
         if((strchr(valid,toupper(*line)) || *line == '"') && *line)   // PB-X: "long name"
         {
            found=0;
            char file[256];
            getfname(line,file);
            if(!matchfile(search,file)) continue;

            found = TRUE;

            if(linefeed)
            {
               io << '\n';

               if(linecounter())
               {
                  interrupted = TRUE;
                  break;
               }
            }
            linefeed = FALSE;

            desc_look(tf, line);
            if(!displayline(line,fa))
            {
               interrupted = TRUE;
               break;
            }
         }
         else
         {
            char fnb = first_nonblank(line);

            if(fnb && found && strchr("+|!;",fnb))
            {
               if(linefeed)
               {
                  io << '\n';

                  if(linecounter())
                  {
                     interrupted = TRUE;
                     break;
                  }
               }

               linefeed = FALSE;

               desc_look(tf, line);
               if(!displayline(line,fa))
               {
                  interrupted = TRUE;
                  break;
               }
            }
         }
      }
   }

   delete [] line;

   io.more_func = NULLFUNC; pbx_more_rows = nullptr;

   if(!interrupted)
   {
      if(num_local_tags)
      {
         eol = TRUE;
         filelist_more();
      }

   }
}

// PB-X: a long file name is written in quotes: "Long Name (1990).zip"
static const char *
take_fname(const char *s, String& fn)
{
   fn = "";
   if(*s == '"')
   {
      for(s++ ; *s && *s != '"' ; s++) fn << *s;
      if(*s == '"') s++;
      return s;
   }
   while(!is_whitespace(*s) && *s) fn << (*s++);
   return s;
}

static void near
getfname(char *s,char *fn)
{
   String f;
   take_fname(s, f);
   strncpy(fn, f, 255);
   fn[255] = '\0';
}

// PB-X: "12-31-94", "1/2/1994", "31.12.94", "1994-12-31": not "3.11", "1.2.3" or "-"
static bool
looks_like_date(const char *t)
{
   int len[3] = { 0, 0, 0 }, n = 0;
   char sep = 0;

   for( ; *t ; t++)
   {
      if(*t >= '0' && *t <= '9') { len[n]++; continue; }
      if(!strchr("/-.",*t) || (sep && *t != sep) || ++n > 2) return false;
      sep = *t;
   }

   if(n != 2 || !len[0] || !len[1] || len[1] > 2) return false;

   return (len[0] <= 2 && (len[2] == 2 || len[2] == 4)) || (len[0] == 4 && len[2] >= 1 && len[2] <= 2);
}

// PB-X: rewritten.  Before the description there can be a date, a size or both, in any order, and then the
// counter "[n]".  A description can start with a number too ("10 games", "1999 was a good year", "3.11 for
// Workgroups"): a number alone is the size only before a counter or when the file has that size.
void
split_line( char *s , String& fname , Date& date , long& size , int& counter , String& desc , FileArea& fa)
{
   size = -1;
   counter = 0;
   date.set(0,0,0);

   s = (char *)take_fname(s, fname);   // PB-X: quoted long names

   while(is_whitespace(*s) && *s) s++;

   char *text = s;
   String datestr, sizestr;

   while(*s)
   {
      String token;
      char *e = s;

      while(!is_whitespace(*e) && *e) token << (*e++);

      if(!datestr.len() && looks_like_date(token))
         datestr = token;
      else if(!sizestr.len() && strspn(token,"0123456789") == strlen(token))
         sizestr = token;
      else
         break;

      for(s = e ; is_whitespace(*s) && *s ; s++) {}
   }

   char *e = s;
   bool counted = false;

   if(*s == '[')
   {
      for(e++ ; *e >= '0' && *e <= '9' ; e++) {}
      counted = (e > s + 1 && *e == ']');
   }

   DirScan *f = NULL;
   auto disk = [&]() -> DirScan& { if(!f) f = new DirScan(FileName(fa.filepath,fname)); return *f; };

   if(datestr.len()) parse_date(date,datestr,fa.dateFormat);

   bool front = counted || (datestr.len() && sizestr.len());

   if(!front && datestr.len()) front = date.ok();
   if(!front && sizestr.len()) front = int(disk()) && long(disk().size()) == atol(sizestr);

   if(front)
   {
      if(sizestr.len()) size = atol(sizestr);

      if(counted)
      {
         counter = atoi(s + 1);
         for(s = e + 1 ; is_whitespace(*s) && *s ; s++) {}
      }

      text = s;
   }
   else
      date.set(0,0,0);

   desc = text;

   if(size<0 || !date.ok())
   {
      if(!int(disk()))
      {
         size = 0;
         date(0,0,0);
      }
      else
      {
         if(!date.ok())
            date = disk().date();

         if(size < 0)
            size = disk().size();
      }
   }

   delete f;
}

static void
RemoveDangerousChars(String& s)
{
   if(strpbrk(s,"\x09\x18\x19"))
   {
      int i;

      while((i = s.find("\x09")) >= 0)
         s.del(i,1);
      while((i = s.find("\x18")) >= 0)
         s.del(i,1);
      while((i = s.find("\x19")) >= 0)
         s.del(i,1);
   }
}



static 
bool near displayline( char     *line,
                       FileArea &fa )
{
     String str;
     String wrap;
     String wrapcolor;
     int    left_margin;
     const int full = pbx_mc_cols() < 80 ? pbx_mc_cols() - 1 : 79;   // PB-X: narrow screens too


     if ( 
          (
            strchr( valid,  toupper( *line ) )  || 
            *line == '"'                        ||     // PB-X: "long name"

            (
              *line=='!'  && 
              strchr( valid,  toupper( line[ 1 ] ) )
            )
          )
          && *line )
     {
          Date   date;
          long   size;
          int    counter;
          String fname;
          String desc;


          split_line( line, 
                      fname, 
                      date, 
                      size, 
                      counter, 
                      desc, 
                      fa );

          RemoveDangerousChars( desc );


          str  =  fullcolor_string( cfg.listColorTag );

          local_tags[ last_tag ].area  =  fa.areaNum;


          strncpy( local_tags[ last_tag ].name,  fname, 255 );   // PB-X: long names
          local_tags[ last_tag ].name[ 255 ] = '\0';
          if ( fname.len() <= 12 )
               strupr( local_tags[ last_tag ].name );


          cur_tag = size ? last_tag : -1;                // PB-X


          if ( size )
          {
               str  <<  tag_chars[ last_tag ] 
                    <<  ' ';


               if ( last_tag >= num_local_tags ) 
               {
                    num_local_tags  =  last_tag + 1;
               }


               last_tag  =  ( ++last_tag )  %  
                            min( MAX_TAGS,
                                 (
                                  /* rip_mode 
                                    ? rip_screenlines
                                    : */
                                         user.screenLength 
                                 )
                               );
          }
          else
          {
               str << "  ";
          }


          str  <<  fullcolor_string( cfg.listColorFileName );

          if ( fname.len() > 12 )                        // PB-X: long name on
          {                                              // its own line
               str  <<  (char *) fname  <<  "\n"  <<  String( ' ', 15 );
          }
          else
               str  <<  form( "%-12s ",  (char *) fname );


          if ( size )
          {
               str  <<  fullcolor_string( cfg.listColorDate );

               str  <<  date.format( date_formats_long[ user.dateFormat ] );


            // form( "%02d/%02d/%02d",
            //       date[ ( cfg.europe ? 0 : 1 ) ],
            //       date[ ( cfg.europe ? 1 : 0 ) ],
            //       date[ 2 ] % 100 );                // Y2K FIXED!
            //       date[ 2 ] );                      // Y2K BUG!


               str  <<  fullcolor_string( cfg.listColorSize );


               // PB-X: always a space before it: "28.7M" and "1000k" ran into the date
               if ( size  >=  1000L * 1024L * 1024L )
               {
                    str  <<  form( "%2ld.%1ldG ",
                                   size  /  1073741824L,
                                   size  %  1073741824L  /  1024L  *  10L  /  1048576L );
               }
               else if ( size  >=  10L * 1024L * 1024L )
               {
                    str  <<  form( "%4ldM ",
                                   ( size + 524288L )  /  1048576L );
               }
               else if ( ( size + 512L )  /  1024L  >=  1000L )
               {
                    str  <<  form( "%2ld.%1ldM ",
                                   ( size + 512L )  /    1024L / 1024L,
                                 ( ( size + 512L )  %  ( 1024L * 1024L ) )  /  
                                     1024L * 10L / 1024L );
               }
               else
               {
                    if ( size >= 1000L )
                    {
                         str  <<  form( "%4ldk ", 
                                        ( size + 512L )  /  1024L );
                    }
                    else
                    {
                         str  <<  form( "%4ldb ",  size );
                    }
               }
          }
          else
          {
               str  <<  fullcolor_string( cfg.listColorMissing );
               str  <<  "  <MISSING>   ";
          }


          if ( ! cfg.hideFileCounter )
          {
               str  <<  fullcolor_string( cfg.listColorCounter );
               str  <<  form( "[%02d]",  counter );


               if ( counter < 100 )
               {
                    str << ' ';
               }
          }


          wrapcolor  =  fullcolor_string( cfg.listColorDesc );
          
          
          str << wrapcolor;
          io  << str;

          if ( fname.len() > 12 )                        // PB-X: its own line counts for the page
               linecounter( -2 );

          if ( cur_tag >= 0 )
               tag_line[ cur_tag ] = (char *) str;       // PB-X


          if ( stopped ) 
          {
               return FALSE;
          }


          left_margin  =  34  -  5 * cfg.hideFileCounter;

          str = desc;

          desc_left = -1;                                // PB-X
          if ( full < 79 )                               // the description goes below the name
          {
               left_margin = desc_left = 3;
               io << '\n' << "   ";
               if ( cur_tag >= 0 ) { tag_line[ cur_tag ] += "\n"; cur_tag = -1; }
               if ( linecounter()  ||  stopped ) return FALSE;
          }
          else if ( desc_wide )
          {
               int w = std::max( desc_wide, int( pbx_desc_plain( (char *) desc ).size() ) );
               if ( w > full - left_margin  &&  w <= 77 )
               {
                    left_margin = desc_left = 1;
                    io << '\n' << ' ';
                    if ( cur_tag >= 0 ) { tag_line[ cur_tag ] += "\n"; cur_tag = -1; }
                    if ( linecounter()  ||  stopped ) return FALSE;
               }
          }
          desc_wide = 0;
     }
     else
     {
          char fnb  =  first_nonblank( line );

          cur_tag = -1;                                  // PB-X


          if ( fnb  && 
               strchr( "+|", fnb ) )
          {
               line  =  strchr( line, fnb );
          }


          switch ( *line )
          {
               case '|':
               case '+':

                    line++;

                    while ( is_whitespace( *line )  && 
                            *line != '\0' )
                    {
                         line++;
                    }


                    left_margin  =  desc_left >= 0 ? desc_left : 34  -  5 * cfg.hideFileCounter;
                    wrapcolor    =  fullcolor_string( cfg.listColorDesc );

                    io.fullcolor( cfg.listColorDesc );

                    io  <<  String( ' ', left_margin );
               
                    break;


               case '!':
               
                    left_margin = 0;

                    io.fullcolor( cfg.listColorDesc );

                    wrapcolor  =  fullcolor_string( cfg.listColorDesc );

                    line++;
               
                    break;


               case ';':
               
                    left_margin = 0;

                    io.fullcolor( cfg.listColorDesc );

                    wrapcolor  =  fullcolor_string( cfg.listColorDesc );

                    line++;
               
                    break;


               default :
               
                    left_margin = 0;

                    io.fullcolor( cfg.listColorSeperator );

                    wrapcolor  =  fullcolor_string( cfg.listColorSeperator );
               
                    break;
          }


          str = line;

          RemoveDangerousChars( str );
     }


     str.replace( "\t", " " );


     if ( stopped ) 
     {
          return FALSE;
     }


     // PB-X: a description with colours (ANSI, |00 to |23): only those are
     // sent, and they don't count for the width
     if ( pbx_desc_coloured( (char *) str ) )
     {
          std::vector<std::string> part;

          if ( ansi_mode )
               part  =  pbx_desc_show( (char *) str, full - left_margin );
          else
          {
               std::string t = pbx_desc_plain( (char *) str );
               size_t w = size_t( full - left_margin );
               for ( size_t i = 0;  i == 0 || i < t.size();  i += w )
                    part.push_back( t.substr( i, w ) );
          }

          for ( size_t i = 0;  i < part.size();  i++ )
          {
               if ( i )
                    io  <<  wrapcolor  <<  String( ' ', left_margin );

               if ( ansi_mode )
                    part[ i ] += "\x1b[0m";

               for ( char c : part[ i ] ) io << c;

               io << '\n';

               if ( cur_tag >= 0 )
               {
                    tag_line[ cur_tag ] += part[ i ] + "\n";
                    cur_tag = -1;
               }

               if ( linecounter()  ||  stopped )
                    return FALSE;
          }

          io.flush();

          return TRUE;
     }


     for ( ; ; )
     {
          int l  =  wordwrap( str,
                              wrap,
                              full - left_margin );

          if ( l )                                       // PB-X: wordwrap() cuts the text, String keeps the old
               str  =  String( (char *) str );           // length and the new line would go behind the cut

          str << '\n';
          io  << str;

          if ( cur_tag >= 0 )                            // PB-X
          {
               tag_line[ cur_tag ] += (char *) str;
               cur_tag = -1;
          }


          if ( linecounter()  || 
               stopped ) 
          {
               return FALSE;
          }


          if ( ! l ) 
          {
               break;
          }


          io  <<  wrapcolor 
              <<  String( ' ', left_margin );

          if ( stopped ) 
          {
               return FALSE;
          }


          str = wrap;
     }


     io.flush();


     return TRUE;
}


