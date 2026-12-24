/* The user files: moved from the message folder to DATA, and found under their old names afterwards */
#include "pbx_platform.h"
#include <stdio.h>
#include <string.h>
static char root[600]; static int bad;
static void mk(const char *n){ char p[900]; FILE *f; snprintf(p,sizeof p,"%s/%s",root,n); f=fopen(p,"wb"); if(!f){perror(p);bad++;return;} fputs(n,f); fclose(f); }
static int there(const char *n){ char p[900]; FILE *f; snprintf(p,sizeof p,"%s/%s",root,n); f=fopen(p,"rb"); if(f)fclose(f); return f!=NULL; }
static void is(const char *dos,const char *want){ char h[900],w[900],*c; pbx_host_path(dos,h,sizeof h); snprintf(w,sizeof w,"%s/%s",root,want);
  for(c=h;*c;c++)if(*c=='\\')*c='/'; for(c=w;*c;c++)if(*c=='\\')*c='/';
  if(strcmp(h,w)){printf("FAIL %s: %s, expected %s\n",dos,h,w);bad++;} }
static void ok(int c,const char *t){ if(!c){printf("FAIL %s\n",t);bad++;} }
#define M "C:\\PB\\MSGBASE\\"
int main(int argc,char **argv){ char p[900];
  if(argc<2) return 2;
  snprintf(root,sizeof root,"%s",argv[1]);
  snprintf(p,sizeof p,"%s/DATA",root); pbx_mkdir(p); snprintf(p,sizeof p,"%s/MSGBASE",root); pbx_mkdir(p);
  pbx_map_dir("C:\\PB",root); pbx_set_data_dir("C:\\PB\\"); pbx_set_old_user_dir(M);
  is(M "USERS.BBS","DATA/USERS.BBS");                       /* a new board */
  is(M "LASTREAD.BBS","MSGBASE/LASTREAD.BBS"); is("C:\\PB\\OTHER\\USERS.BBS","OTHER/USERS.BBS");
  ok(pbx_move_user_files(M)==0,"nothing to move");
  mk("MSGBASE/USERS.BBS"); mk("MSGBASE/USERSIDX.BBS"); mk("MSGBASE/USERSPB.BBS"); mk("MSGBASE/LASTREAD.BBS");
  is(M "USERS.BBS","MSGBASE/USERS.BBS"); is(M "USERSXI.BBS","MSGBASE/USERSXI.BBS");   /* not moved yet */
  mk("DATA/USERSPB.BBS"); ok(pbx_move_user_files(M)==-1,"half a set in DATA is left alone"); ok(there("MSGBASE/USERS.BBS"),"still there");
  snprintf(p,sizeof p,"%s/DATA/USERSPB.BBS",root); remove(p);
  ok(pbx_move_user_files(M)==1,"moved"); ok(pbx_move_user_files(M)==0,"once");
  ok(there("DATA/USERS.BBS")&&there("DATA/USERSIDX.BBS")&&there("DATA/USERSPB.BBS"),"in DATA");
  ok(!there("MSGBASE/USERS.BBS")&&there("MSGBASE/LASTREAD.BBS"),"only the user files");
  is(M "USERS.BBS","DATA/USERS.BBS"); is("C:\\PB\\USERSIDX.BBS","DATA/USERSIDX.BBS"); is(M "USERSXI.BBS","DATA/USERSXI.BBS");
  puts(bad?"FAILED":"ok"); return bad!=0; }
