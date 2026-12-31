#define Use_MsgBase

#include <string.h>
#include <stdlib.h>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_areaorder.hpp"
#include "pbx_msgc.hpp"
#include "pbx_fit.hpp"
void pbx_msggroup_screen();

void select_filegroup(char *);
void select_msggroup(char *);

static std::vector<int> listed;      // PB-X: the message areas set_msgarea showed, in the caller's order: number 1 is the first
int pbx_listed_msgarea(int n) { return pbx_shown_pick(listed, n); }

void
set_msgarea(char *data)
{
   MsgArea ma;
   int areanum = 0;
   String param[50];
   word group = 0;
   int  columns = 2;
   bool group_specified = FALSE;
   bool listareas = FALSE;
   bool show_lastread = TRUE;
   bool list_specified = FALSE;

   BitArray arealist(MAX_MSG_AREAS,1);

   int npara = parse_data(data,param);

   int i;   // PB-X: was declared in for()
   for(i=0;i<npara;i++)
   {
      param[i].upperCase();

      if(param[i] == "/L")
         listareas     = TRUE;

      if(param[i] == "/N")
         show_lastread = FALSE;

      if(!strnicmp(param[i],"/C=",3))
      {
         columns = atoi(&param[i][3]);
      }

      if(param[i] == "/MG")
      {
         group           = user.msgGroup;
         group_specified = TRUE;
      }

      if(!strnicmp(param[i],"/MG=",4))
      {
         group           = atoi(&param[i][4]);
         group_specified = TRUE;
      }

      if(param[i][0] != '/') list_specified = TRUE;
   }

   if(list_specified)
   {
      create_arealist(param,npara,arealist,TRUE);
   }
   else
   {
      for(i = 1 ; i <= MAX_MSG_AREAS ; i++)
         arealist.set(i);
   }

   if(group_specified && group == 0)
   {
      select_msggroup("");

      group = user.msgGroup;

      if(!group)
         return;

      io << '\n';
   }

   if(pbx_narrow() || columns < 1) columns = 1;
   const int width = pbx_narrow() ? pbx_mc_cols() - 10 : 80/columns-10;

   listed.clear();
   for(int a : pbx_msgareas_shown(group)) if(arealist[a]) listed.push_back(a);

   for(bool shown=FALSE;;shown=TRUE)
   {
      if(!listareas)
      {
         {
            PbxFitScope one;                     // PB-X: one text on a narrow screen
            io << '\n' << S_ENTER_MESSAGE_AREA_NUMBER;
            if(!shown) io << S_PRESS_ENTER_TO_LIST;
            io << ": ";
         }
         if(io.read(areanum,5)>=0) break;

         if(shown) return;

         io << "\n\f\n" << S_SELECT_MESSAGE_AREA_TITLE << "\n\n";

         linecounter(3);
      }

      io.enablestop();

      int count = 0;   // PB-X: was declared in for()

      if(pbx_debug_on())
         pbx_debug("msg area list: data \"%s\" areas %d columns %d", data ? data : "", MsgArea::highAreaNum(), columns);

      if(pbx_debug_on())
         for(int i : pbx_msgareas_by_name())
         {
            bool rd = ma.read(i);
            pbx_debug("msg area list %d: inlist %d read %d name \"%s\" readLevel %u readAccess %d sysopAccess %d "
                      "(user \"%s\" level %u, sysop \"%s\", group %d, allGroups %d groups %d,%d,%d,%d)",
                      i, int(bool(arealist[i])), int(rd), rd ? (char *)ma.name : "", rd ? unsigned(ma.readLevel) : 0u,
                      rd ? int(check_access(ma.readLevel,ma.readFlags,ma.readFlagsNot)) : -1, rd ? int(ma.sysopAccess()) : -1,
                      user.name, unsigned(user.level), cfg.sysopname, group, rd ? int(ma.allGroups) : -1,
                      rd ? ma.groups[0] : 0, rd ? ma.groups[1] : 0, rd ? ma.groups[2] : 0, rd ? ma.groups[3] : 0);
         }

      for(size_t at = 0; at < listed.size(); at++)
      {
         String newmail = " ";

         if(!ma.read(listed[at])) continue;

         if(!listareas && show_lastread)
            if(ma.lastRead(user_recnr) < ma.highMsg())
               newmail = S_NEWMAIL_MARK;

         pbx_say((char *)S_MSGAREA_ITEM, { std::to_string(at + 1), (char *)newmail, (char *)form("%-*.*s",width,width,ma.name) });

         if(stopped) break;

         if(!((++count)%columns))
         {
            io << '\n';
            MoreNumber n(!listareas);
            if(linecounter()) break;
         }
      }

      if(count%columns) io << '\n';

      if(listareas) break;
   }

   if(!listareas)
   {
      io << '\n';

      if(pbx_debug_on())
         pbx_debug("msg area picked %d: area %d (was %d)", areanum, pbx_listed_msgarea(areanum), int(user.msgArea));

      areanum = pbx_listed_msgarea(areanum);         // PB-X: the number in the list -> the area's own

      if(!areanum || !ma.read(areanum))
      {
         io << '\n' << S_UNKNOWN_MESSAGE_AREA << ' ' << S_PRESS_ENTER_TO_CONTINUE;
         return;
      }

      user.msgArea = areanum;

      updatemenu = TRUE;
   }
}

void
set_filearea(char *data)
{
   FileArea fa;
   word group = 0;
   int areanum = 0;
   bool group_specified = FALSE;
   bool list_specified = FALSE;
   int  columns = 2;
   String param[50];
   BitArray arealist(MAX_FILE_AREAS , 1);

   int npara=parse_data(data,param);

   for(int i=0;i<npara;i++)
   {
      param[i].upperCase();

      if(param[i] == "/FG")
      {
         group         = user.fileGroup;
         group_specified = TRUE;
      }
      if(!strnicmp(param[i],"/FG=",4))
      {
         group = atoi(&param[i][4]);
         group_specified = TRUE;
      }

      if(!strnicmp(param[i],"/C=",3))
      {
         columns = atoi(&param[i][3]);
      }

      if(param[i][0] != '/') list_specified = TRUE;
   }


if(group_specified && group == 0)
{
   select_filegroup("");

   group = user.fileGroup;

   if(!group)
      return;

   io << '\n';
}

// PB-X: the caller's numbers: 1, 2, 3 ... down the list.  Built before the
//       question, so a number typed without looking is the one in the list
create_arealist(param,npara,arealist);

if(pbx_narrow() || columns < 1) columns = 1;
const int width = pbx_narrow() ? pbx_mc_cols() - 8 : 80/columns-8;

std::vector<int> areas;
for(int a : pbx_fileareas_shown(group)) if(!list_specified || arealist[a]) areas.push_back(a);

for(bool shown=FALSE;;shown=TRUE)
  {
   {
      PbxFitScope one;                           // PB-X: one text on a narrow screen
      io << '\n' << S_ENTER_FILE_AREA_NUMBER;
      if(!shown) io << S_PRESS_ENTER_TO_LIST;
      io << ": ";
   }
   if(io.read(areanum,4)>=0) break;

   if(shown) return;

   io << "\f\n" << S_SELECT_FILE_AREA_TITLE << "\n\n";

   linecounter(3);
   io.enablestop();

   int count = 0;   // PB-X: was declared in for()

   for(size_t at = 0; at < areas.size(); at++)
     {
      if(!fa.read(areas[at])) continue;

      pbx_say((char *)S_FILEAREA_ITEM, { std::to_string(at + 1), (char *)form("%-*.*s",width,width,fa.name) });

      if(stopped) break;
      if(!((++count)%columns))
        {
         io <<'\n';
         MoreNumber n;
         if(linecounter()) break;
        }
     }

   if(count%columns) io << '\n';
  }

io << '\n';

areanum = pbx_shown_pick(areas, areanum);

if(!areanum || !fa.read(areanum))
  {
   io << '\n' << S_UNKNOWN_FILE_AREA << ' ' << S_PRESS_ENTER_TO_CONTINUE;
   return;
  }

user.fileArea = areanum;

updatemenu = TRUE;
}

void
select_filegroup(char *)
{
   File f;
   AreaGroup group;

   f.open(FileName(syspath,"FGROUPS.PB"));

   io << "\f\n" << S_SELECT_FILE_AREA_GROUP_TITLE << "\n\n";

   linecounter(3);
   io.enablestop();

   int count = 0;   // PB-X: was declared in for()
   const int per = pbx_narrow() ? 1 : 2;

   const std::vector<int> groups = pbx_groups_shown(true);   // PB-X: the caller's numbers: 1, 2, 3 ... down the list

   for(size_t at = 0; at < groups.size(); at++)
   {
      f.seek(long(groups[at]-1) * sizeof(group));
      if(f.read(&group,sizeof(group)) != sizeof(group))
         break;

      pbx_say((char *)S_GROUP_ITEM, { std::to_string(at + 1), group.name });

      if(stopped) break;

      if((count++)%per == per-1)
      {
         io <<'\n';
         MoreNumber n;
         if(linecounter()) break;
      }
   }

   if(count%per) io << '\n';

   int groupnum = 0;

   io << '\n' << S_ENTER_FILE_GROUP;

   if(io.read(groupnum,3) < 0) return;

   io << '\n';

   groupnum = pbx_shown_pick(groups, groupnum);

   if(!groupnum)
   {
      io << '\n' << S_UNKNOWN_GROUP << ' ' << S_PRESS_ENTER_TO_CONTINUE;
      return;                       // PB-X: went on and took the wrong group
   }

   f.seek(long(groupnum-1) * sizeof(group));

   if(f.read(&group,sizeof(group)) != sizeof(group) || !check_access(group.level,group.flags,group.flagsNot))
   {
      io << '\n' << S_UNKNOWN_GROUP << ' ' << S_PRESS_ENTER_TO_CONTINUE;
      return;                       // PB-X: went on and took the wrong group
   }

   user.fileGroup = groupnum;

   updatemenu = TRUE;
}

void
select_msggroup(char *)
{
   File f;
   AreaGroup group;

   f.open(FileName(syspath,"MGROUPS.PB"));

   io << "\f\n" << S_SELECT_MSG_AREA_GROUP_TITLE << "\n\n";

   linecounter(3);
   io.enablestop();

   int count = 0;   // PB-X: was declared in for()
   const int per = pbx_narrow() ? 1 : 2;

   const std::vector<int> groups = pbx_groups_shown(false);   // PB-X: the caller's numbers: 1, 2, 3 ... down the list

   for(size_t at = 0; at < groups.size(); at++)
   {
      f.seek(long(groups[at]-1) * sizeof(group));
      if(f.read(&group,sizeof(group)) != sizeof(group))
         break;

      pbx_say((char *)S_GROUP_ITEM, { std::to_string(at + 1), group.name });

      if(stopped) break;

      if((count++)%per == per-1)
      {
         io <<'\n';
         MoreNumber n;
         if(linecounter()) break;
      }
   }

   if(count%per) io << '\n';

   int groupnum = 0;

   io << '\n' << S_ENTER_GROUP_NUMBER;

   if(io.read(groupnum,3) < 0) return;

   io << '\n';

   groupnum = pbx_shown_pick(groups, groupnum);

   if(!groupnum)
   {
      io << '\n' << S_UNKNOWN_GROUP << ' ' << S_PRESS_ENTER_TO_CONTINUE;
      return;
   }

   f.seek(long(groupnum-1) * sizeof(group));

   if(f.read(&group,sizeof(group)) != sizeof(group) || !check_access(group.level,group.flags,group.flagsNot))
   {
      io << '\n' << S_UNKNOWN_GROUP << ' ' << S_PRESS_ENTER_TO_CONTINUE;
      return;
   }

   user.msgGroup = groupnum;
   pbx_msggroup_screen();

   updatemenu = TRUE;
}

/* PB-X: the screen of the message group the caller just changed to:
   MGROUP<n> or the group's name (letters and digits: "fsxNet" = FSXNET.ANS).
   No such file: nothing is shown. */
void
pbx_msggroup_screen()
{
   File f;
   AreaGroup g;
   if(user.msgGroup < 1 || !f.open(FileName(syspath, "MGROUPS.PB"))) return;
   f.seek(long(user.msgGroup - 1) * sizeof(g));
   if(f.read(&g, sizeof(g)) != sizeof(g)) return;
   f.close();
   char name[sizeof(g.name) + 1];
   int n = 0;
   for(const char *p = g.name; *p && n < int(sizeof(g.name)); p++)
      if(isalnum((unsigned char)*p)) name[n++] = char(toupper((unsigned char)*p));
   name[n] = 0;
   if(showansasc(form("MGROUP%d", int(user.msgGroup)), NULL) == ANS_NOFILE && n) showansasc(name, NULL);
}


