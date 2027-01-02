#define Use_LinkedList
#define Use_TagList

#include <string.h>
#include <stdio.h>
#include <string>
#include <vector>
#include "proboard.hpp"
#include "pbx_platform.h"

static const char *
hp(const char *dos)
{
   static char buf[600];
   return pbx_host_path(dos, buf, sizeof buf);
}

// PB-X: tagged files with names that don't fit TAGLIST.PB's 8.3 record are
// kept in TAGLIST.PBX, one per line:  user name <TAB> area <TAB> file name
static void
write_long_tags()
{
   FileName fn(syspath, "TAGLIST.PBX");
   std::vector<std::string> keep;
   FILE *f = fopen(hp(fn), "rt");
   if(f)
   {
      char line[512];
      while(fgets(line, sizeof line, f))
      {
         char *tab = strchr(line, '\t');
         if(!tab) continue;
         *tab = 0;
         bool mine = !stricmp(line, user.name);
         *tab = '\t';
         if(!mine) keep.push_back(line);
      }
      fclose(f);
   }
   bool any = FALSE;
   for(taglist.rewind() ; !taglist.eol() ; taglist++)
      if(strlen(taglist.get().name) > 12) any = TRUE;
   if(!any && keep.empty()) { remove(hp(fn)); return; }
   f = fopen(hp(fn), "wt");
   if(!f) return;
   for(auto& l : keep) fputs(l.c_str(), f);
   for(taglist.rewind() ; !taglist.eol() ; taglist++)
      if(strlen(taglist.get().name) > 12)
         fprintf(f, "%s\t%u\t%s\n", user.name, unsigned(taglist.get().area), taglist.get().name);
   fclose(f);
}

static void
read_long_tags()
{
   FILE *f = fopen(hp(FileName(syspath, "TAGLIST.PBX")), "rt");
   if(!f) return;
   char line[512];
   while(fgets(line, sizeof line, f))
   {
      char *t1 = strchr(line, '\t');
      if(!t1) continue;
      *t1++ = 0;
      if(stricmp(line, user.name)) continue;
      char *t2 = strchr(t1, '\t');
      if(!t2) continue;
      *t2++ = 0;
      t2[strcspn(t2, "\r\n")] = 0;
      TagFile tf;
      tf.area = (uint16_t)atoi(t1);
      strncpy(tf.name, t2, 255);
      tf.name[255] = 0;
      taglist.add(tf);
   }
   fclose(f);
}

static
long
find_tagentry(File& f)
{
   char name[36];

   f.rewind();
   for(;;)
   {
      if(f.read(name,36) != 36)
         return -1;

      long p = f.pos();

      if(name[0] && !stricmp(name,user.name))
         return p;

      word n;

      if(f.read(&n,sizeof(n)) != sizeof(n))
         return -1;

      f.seek(long(n) * sizeof(FilesIdx),seek_cur);
   }
}

void
write_taglist()
{
   File f;

   if(!f.open(FileName(syspath,"TAGLIST.PB"),fmode_rw|fmode_copen))
      return;

   long p = find_tagentry(f);

   if(p > 0)
   {
      f.seek(p - 36);
      f.write("",1);        // Invalidate entry
   }

   if(taglist.count())
   {
      f.seek(0,seek_end);

      word n = 0;                                     // PB-X: 8.3 names only
      for(taglist.rewind() ; !taglist.eol() ; taglist++)
         if(strlen(taglist.get().name) <= 12) n++;

      if(n)
      {
         f.write(user.name,36);
         f << n;
         for(taglist.rewind() ; !taglist.eol() ; taglist++)
         {
            if(strlen(taglist.get().name) > 12) continue;
            FilesIdx fi;
            memset(&fi, 0, sizeof fi);
            strncpy(fi.name, taglist.get().name, 12);
            fi.area = taglist.get().area;
            f.write(&fi,sizeof(fi));
         }
      }
   }

   write_long_tags();
}

void
read_taglist()
{
   File f;

   taglist.kill();

   if(!f.open(FileName(syspath,"TAGLIST.PB"),fmode_read))
   {
      read_long_tags();
      return;
   }

   long p = find_tagentry(f);

   if(p < 0)
   {
      read_long_tags();
      return;
   }

   word n;

   f >> n;

   for(word i=0;i<n;i++)          // PB-X: add() needs no taglist++, which went past the end
   {
      FilesIdx fi;

      if(f.read(&fi,sizeof(fi)) != sizeof(fi))
         break;

      taglist.add(TagFile(fi));
   }

   read_long_tags();
}
