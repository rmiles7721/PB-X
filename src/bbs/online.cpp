#include <string.h>
#include <dos.h>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_settings.hpp"
bool pbx_rlogin_session();

/* PB-X: invisible logon.  ONLINE.PRO keeps an empty name for that node (who's
   online, node messages, the JavaScript node list, doors: they all read it);
   the real record is in ONLINEX.PRO, for the sysop and the console. */
bool pbx_invisible = false;

static void
onlinex(int node, user_online *rec)
{
   FileName fn(syspath, "ONLINEX.PRO");
   File f(fn, fmode_rw);
   if(!f.opened())
   {
      if(!rec) return;
      if(!f.open(fn, fmode_create | fmode_rw)) return;
   }
   user_online none;
   memset(&none, 0, sizeof none);
   f.seek(f.len());
   while(f.len() < long(node) * long(sizeof none)) if(f.write(&none, sizeof none) != sizeof none) return;
   f.seek(long(node - 1) * sizeof none);
   f.write(rec ? rec : &none, sizeof none);
}

bool
pbx_sees_invisible()
{
   return user.level >= 255 || !strcmpl(user.name, cfg.sysopname);
}

bool
user_online::readAny(int node)
{
   memset(this, 0, sizeof(*this));
   read(node);
   if(name[0] || !pbx_sees_invisible()) return FALSE;
   File f(FileName(syspath, "ONLINEX.PRO"));
   if(!f.opened()) return FALSE;
   user_online x;
   f.seek(long(node - 1) * sizeof x);
   if(f.read(&x, sizeof x) != sizeof x || !x.name[0]) return FALSE;
   int st = status;
   *this = x;
   status = st;
   return TRUE;
}

/* after the password, before anyone is told: callers of [Login]
   InvisibleLevel and up are asked (0 = off).  Not rlogin (no prompts). */
void
pbx_ask_invisible()
{
   PbxSettings st;
   st.load(syspath);
   int lvl = atoi(st.get("Login", "InvisibleLevel", "0").c_str());
   if(lvl < 1 || int(user.level) < lvl || pbx_rlogin_session()) return;
   io << S_ASK_INVISIBLE;
   if(!io.ask(0)) return;
   pbx_invisible = true;
   LOG(1, "Invisible logon");
}

void
user_online::write()
{
   memset(this,0,sizeof(*this));

   File f(FN_ONLINE_PRO,fmode_rw);

   if(!f.opened())
     {
      f.open(FN_ONLINE_PRO,fmode_create | fmode_rw);
      for(int i=0;i<cfg.numnodes;i++) f.write(this,sizeof(*this));
     }

   strcpy(name,user.name);
   strncpy(city,user.city,15);
   city[15]=0;
   baud=io.baud;
   status=0;

   onlinex(node_number, pbx_invisible ? this : NULL);
   if(pbx_invisible)          // PB-X: ONLINE.PRO (read by everything) shows nobody here
   {
      memset(name,0,sizeof name);
      memset(city,0,sizeof city);
      baud=0;
   }

   f.seek(long(node_number-1)*sizeof(*this));
   f.write(this,sizeof(*this));
}


void
user_online::clear()
{
if(pbx_invisible) onlinex(node_number, NULL);
File f(FN_ONLINE_PRO,fmode_rw);

memset(this,0,sizeof(*this));

if(!f.opened())
  {
   f.open(FN_ONLINE_PRO,fmode_rw | fmode_create);
   for(int i=0;i<cfg.numnodes;i++) f.write(this,sizeof(*this));
   return;
  }

status=-2;
f.seek(long(node_number-1)*sizeof(*this));
f.write(this,sizeof(*this));
}

void
show_users_online(char *data)
{
   String param[5];
   File f(FN_ONLINE_PRO);
   user_online uo;
   bool mchat = FALSE;
   bool handles = FALSE;

   int npara = parse_data(data,param);

   int i;   // PB-X: was declared in for()
   for(i=0;i<npara && i<5;i++)
   {
      if(param[i] == "/MC")
         mchat = TRUE;
      if(param[i] == "/H")
         handles = TRUE;
   }

   if(!mchat) io << "\n\n\f";

   io << S_SHOW_USERS_ONLINE_HEADER << '\n';

   char *status[5];

   status[0] = S_USER_ONLINE_STATUS_BROWSING;
   status[1] = S_USER_ONLINE_STATUS_CHATTING;
   status[2] = S_USER_ONLINE_STATUS_ONLINE  ;
   status[3] = S_USER_ONLINE_STATUS_INSHELL ;
   status[4] = S_USER_ONLINE_STATUS_BUSY    ;

   for(i=0;i<cfg.numnodes;i++)
      {
      CLEAR_OBJECT(uo);
      f.read(&uo,sizeof(uo));
      bool invis = !uo.name[0] && uo.readAny(i+1);          // PB-X: only for the sysop
      if(uo.name[0] && handles)
      {
         User x;
         if(x.search(uo.name))
         {
            if(x.alias[0])
               strcpy(uo.name,x.alias);
         }
      }

      if(uo.name[0] && (strcmpl(uo.name,cfg.sysopname) || !cfg.discrete))
            pbx_say((char *)S_ONLINE_ROW, { std::to_string(i+1), uo.name, uo.city }), io << (invis ? S_INVISIBLE_STATUS : status[(uo.status<=0)?(-uo.status):1]) << '\n';
         else pbx_say((char *)S_ONLINE_ROW_FREE, { std::to_string(i+1) }), io << S_USER_ONLINE_NO_USER_ONLINE << '\n';
      }

   f.close();

   if(!mchat) io << '\n' << S_PRESS_ENTER_TO_CONTINUE;
}

void
user_online::setstatus(int s,int node)
{
File f(FN_ONLINE_PRO,fmode_rw | fmode_excl);

if(!f.opened()) return;

if(!node) node=node_number;

f.seek(long(node-1)*sizeof(*this));
f.read(this,sizeof(*this));

status=s;

f.seek(long(node-1)*sizeof(*this));
f.write(this,sizeof(*this));
}

int
user_online::getstatus(int node)
{
File f(FN_ONLINE_PRO);

CLEAR_OBJECT(*this);

if(!f.opened()) return 0;

if(!node) node=node_number;

f.seek(long(node-1)*sizeof(*this));
f.read(this,sizeof(*this));

return status;
}

int
user_online::chatreq(int node)
{
if(getstatus(node)) return 2;

setstatus(node_number,node);

for(int i=0;i<20;i++)
  {
  int req=getstatus(node);

  if(req>=0) { sleep(1); continue; }

  switch(req)
    {
    case UO_CHATTING: setstatus(UO_CHATTING);
                      return 0;
    default:          return 2;
    }
  }
return 1;
}

int
user_online::check_chat()
{
int x=getstatus();

return (x>0)?x:0;
}

void
user_online::read(int node)
{
   File f(FN_ONLINE_PRO);
   if(!f.opened()) return;

   if(!node) node=node_number;

   f.seek(long(node-1)*sizeof(*this));
   f.read(this,sizeof(*this));
}
