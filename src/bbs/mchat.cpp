#include <string.h>
#include <dos.h>
#include <time.h>
#include <ctype.h>
#include "proboard.hpp"
#include "pbx_fit.hpp"
#include <string>
#include <vector>
#include "pbx_prompt.hpp"
#include "pbx_msgc.hpp"
#include "pbx_callerset.hpp"

const int MAX_LOCK_TRIES = 500;
const int LOCK_PAUSE = 10;

static char *lock_err_msg = "CHAT FILE LOCKING ERROR (%d)";

class chatdata
  {
   int online;
   int head,tail;
   char data[240];
   static File f[2];
   static int  node[2];
  public:
   chatdata(int n1,int n2);
  ~chatdata();
   void queue(char x);
   int getnext(char *);
  };

File chatdata::f[2];

int chatdata::node[2];

chatdata::chatdata(int n1,int n2)
{
   node[0] = n1;
   node[1] = n2;

   if(!f[0].open(form("%sCHAT%d.DAT",syspath,node[0]),fmode_rw | fmode_shared | fmode_copen))
      return;

   memset(this,0,sizeof(*this));

   f[0].write(this,sizeof(*this));

   time_t t = time(NULL);

   for(;;)
   {
      if(f[1].open(form("%sCHAT%d.DAT",syspath,node[1]),fmode_rw | fmode_shared)) break;

      if((time(NULL)-t)>20)
      {
         LOG("File sharing error during chat!");
         break;
      }
   }
}


chatdata::~chatdata()
{
   f[0].close();
   f[1].close();
}

void
chatdata::queue(char c)
{
   int i;   // PB-X: was declared in for()
   for(i=0;i<MAX_LOCK_TRIES;i++)
   {
      if(f[0].lock(0,sizeof(*this))) break;
      msleep(LOCK_PAUSE);
   }

   if(i==MAX_LOCK_TRIES)
      LOG(lock_err_msg,f[0].error());

   f[0].seek(0);
   f[0].read(this,sizeof(*this));

   data[tail++]=c;

   if(tail==240)
      tail=0;

   f[0].seek(0);
   f[0].write(this,sizeof(*this));

   f[0].unlock(0,sizeof(*this));
}

int
chatdata::getnext(char *buffer)
{
   int i;   // PB-X: was declared in for()
   for(i=0;i<MAX_LOCK_TRIES;i++)
   {
      if(f[1].lock(0,sizeof(*this))) break;
      msleep(LOCK_PAUSE);
   }

   if(i==MAX_LOCK_TRIES)
      LOG(lock_err_msg,f[1].error());

   f[1].seek(0);
   f[1].read(this,sizeof(*this));

   for(i=0;i<240;i++)
   {
      if(head==tail)
         break;

      buffer[i] = data[head++];

      if(head==240)
         head=0;
   }

   f[1].seek(0);
   f[1].write(this,sizeof(*this));
   f[1].unlock(0,sizeof(*this));

   return i;
}

void chat_with_node(int node2);

void
multichat(char *data)
{
   int node2;

   io << "\n\n\f" << S_MCHAT_TITLE << "\n\n";

   show_users_online(String("/MC ") + data);

   io << "\n\n" << S_MCHAT_ENTER_NODE_NUMBER;

   if(io.read(node2,3)<0)
      return;

   chat_with_node(node2);
}

/* PB-X: ask the caller on that node for a chat, and chat (also from a node
   message, pbx_nodemsg.cpp) */
void
chat_with_node(int node2)
{
   if(node2 > 0 && node2 <= cfg.numnodes && node2 != node_number)      // PB-X: a caller who doesn't want to chat
   {
      user_online him;
      memset(&him, 0, sizeof him);
      him.read(node2);
      if(him.name[0] && !pbx_user_available(him.name))
      {
         pbx_say((char *)S_USER_UNAVAILABLE, { pbx_shown_name(him.name) });
         io << '\n' << S_PRESS_ENTER_TO_CONTINUE;
         return;
      }
   }

   io << "\n\n" << S_MCHAT_CALLING_OTHER_NODE << '\xFF';

   if(node2==node_number || node2>cfg.numnodes || node2<=0)
      return;

   user_online uo;
   uo.setstatus(UO_BROWSING);

   switch(uo.chatreq(node2))
   {
      case 1:
         uo.setstatus(UO_BUSY,node2);

      case 2:
         io << S_MCHAT_NODE_IS_NOT_AVAILABLE << "\n\n" << S_PRESS_ENTER_TO_CONTINUE;
         return;
   }

   io << S_MCHAT_STARTED << "\n\n\xFF";

   multilinechat(node2);

   uo.setstatus(UO_BROWSING);

   io << "\n\n" << S_MULTILINE_CHAT_ENDED << ' ' << S_PRESS_ENTER_TO_CONTINUE;
}

/* PB-X: full screen chat (caller setting "nodechat"): the caller writes in the
   upper half, the other one in the lower.  False = the other hung up or ended it. */
static bool
split_chat(chatdata& cd, user_online& uo, int node2)
{
   user_online him;
   memset(&him, 0, sizeof him);
   him.read(node2);
   int w = pbx_mc_cols() - 1, all = pbx_mc_rows(), half = all / 2;
   struct Half
   {
      int y1, y2, w;
      std::vector<std::string> l = { "" };
      void show(bool whole)
      {
         int h = y2 - y1 + 1;
         if(int(l.size()) > h) { l.erase(l.begin(), l.begin() + (int(l.size()) - h / 2)); whole = true; }   /* half of it stays */
         if(whole)
            for(int i = 0; i < h; i++) { pbx_mc_goto(1, y1 + i); if(i < int(l.size())) pbx_mc_raw(l[size_t(i)]); io.clreol(); }
         here();
      }
      void here() { pbx_mc_goto(int(l.back().size()) + 1, y1 + int(l.size()) - 1); }
      void put(unsigned char c)
      {
         if(c == 13) { l.push_back(""); show(false); return; }
         if(c == 8 || c == 127) { if(!l.back().empty()) { here(); io << "\b \b"; l.back().pop_back(); } return; }
         if(c < 32) return;
         here();
         if(int(l.back().size()) >= w)
         {
            std::string last = l.back(), next;
            size_t s = last.rfind(' ');
            if(s != std::string::npos && s > size_t(w / 2)) { next = last.substr(s + 1); last.resize(s); }
            l.back() = last;
            l.push_back(next);
            show(true);
         }
         l.back() += char(c);
         io << char(c);
      }
   } me, other;
   me.y1 = 2; me.y2 = half - 1; other.y1 = half + 1; other.y2 = all - 1; me.w = other.w = w;
   pbx_mc_cls();
   pbx_say((char *)S_CHAT_ME, { pbx_shown_name(user.name) }); io.clreol();
   pbx_mc_goto(1, half);
   pbx_say((char *)S_CHAT_OTHER, { him.name[0] ? pbx_shown_name(him.name) : "Node " + std::to_string(node2) }); io.clreol();
   io << "\x1b[0m";
   me.show(true);
   io.flush();
   for(int idle = 0;; idle++)
   {
      if(int k = (unsigned char)io.readkey())
      {
         if(k == 27) { pbx_mc_cls(); return true; }
         if(k == 13 || k == 8 || k == 127 || k >= 32)
         {
            io.fullcolor(11);
            me.put((unsigned char)k);
            io.flush();
            cd.queue(char(k == 127 ? 8 : k));
         }
         continue;
      }
      char b[240];
      int n = cd.getnext(b);
      if(n) io.fullcolor(7);
      for(int i = 0; i < n; i++)
      {
         if(b[i] == 1) { pbx_mc_cls(); return false; }
         other.put((unsigned char)b[i]);
      }
      if(n) { me.here(); io.flush(); }
      msleep(50);
      if(idle % 20 == 19 && uo.getstatus(node2) == UO_OFFLINE)
      {
         pbx_mc_cls();
         io << S_MCHAT_OTHER_NODE_HUNG_UP << '\xFF';
         return false;
      }
   }
}

void
multilinechat(int n)
{
   int node1,node2;
   char buffer[240];
   user_online uo;
   int last=0;
   String s;

   node1 = node_number;
   node2 = n;

   LOG(1,"Multiline chat started");

   chatdata cd(node1,node2);

   uo.setstatus(UO_CHATTING);

   if(pbx_caller_set(PBX_SET_FULLCHAT) && ansi_mode && pbx_mc_rows() >= 16)   // PB-X
   {
      if(split_chat(cd, uo, node2)) cd.queue(1);
      LOG(1,"Multiline chat ended");
      return;
   }

   for(int i=0;;i++)
   {
      char x;

      if((x=io.readkey())!=0)
      {
         if(x<8)
            continue;

         if(x==27)
            break;

         if(last!=1)
         {
            if(avatar)
               io << "\x16\x01\x0B\xFF";
            else
               if(ansi_mode)
                  io << "[1;36m\xFF";
         }

         last=1;

         if(x=='\t') x=' ';

         if(x!=8) io << x << char(0xFF);

         switch(x)
         {
            case 8:
               if(s.len()>0)
               {
                  s[s.len()-1]=0;
                  io << "\b \b\xFF";
               }
               break;

            case 13:
               io << '\n' << char(255);
               s="";
               break;

            default:
               s << (char)x;
         }

         if(s.len()>pbx_fit_width(78))
         {
            String wrap;

            int l = wordwrap(s,wrap,pbx_fit_width(78));

            for(int i=0;i<l;i++)
               io << "\b \b\xFF";

            s = wrap;

            io << '\n' << s << char(0xFF);
         }

         cd.queue(x);
         pbx_idle();
         msleep(10);
         continue;
      }

      pbx_idle();
      msleep(100);

      if(i>5)
      {
         i = uo.getstatus(node2);

         if(i==UO_OFFLINE)
         {
            io << "\n\n" << S_MCHAT_OTHER_NODE_HUNG_UP << '\xFF';
            return;
         }
         i=0;
      }

      int count = cd.getnext(buffer);

      for(int i=0;i<count;i++)
      {
         char x=buffer[i];

         if(last!=2)
         {
            if(avatar)
               io << "\x16\x01\x07\xFF";
            else
               if(ansi_mode)
                  io << "[0;37m\xFF";
         }

         last=2;

         if(x==1) return;

         if(x=='\t') x=' ';

         if(x!=8)
            io << x << char(0xFF);

         switch(x)
         {
            case 8:
               if(s.len()>0)
               {
                  s[s.len()-1]=0;
                  io << "\b \b\xFF";
               }
               break;

            case 13:
               io << "\n\xFF";
               s = "";
               break;

            default:
               s << (char)x;
         }

         if(s.len()>pbx_fit_width(78))
         {
            String wrap;
            int l=wordwrap(s,wrap,pbx_fit_width(78));
            for(int i=0;i<l;i++) io << "\b \b\xFF";
            s=wrap;
            io << '\n' << s << char(0xFF);
         }
      }
   }

   cd.queue(1);

   LOG(1,"Multiline chat ended");
}

