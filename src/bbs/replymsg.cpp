#define Use_MsgBase

#include <io.h>
#include <string.h>
#include "proboard.hpp"
#include "pbx_hooks.hpp"
#include "pbx_prompt.hpp"
#include "pbx_msgc.hpp"

void
replymsg(Message& orgmsg)
{
   Message msg;
   MsgArea ma;
   bool diff_area = FALSE;

   strcpy(msg.to,orgmsg.from);
   strcpy(msg.from,user.name);
   strcpy(msg.subj,orgmsg.subj);

   ma = *orgmsg.msgArea;

   msg.setArea(ma.replyBoard);

   if(ma.replyBoard && ma.replyBoard != ma.areaNum) diff_area = TRUE;

   ma = *msg.msgArea;

   if(ma.flags == 3)
      strcpy(msg.from,user.alias[0] ? user.alias : user.name);     // PB-X: no handle: the name
   else
      if(ma.flags && (ma.flags!=2 || user.alias[0]))
      {
         if(ma.flags == 2)
            io << "\n\n" << S_REPLY_TO_MSG_USING_YOUR_ALIAS;
         else
            io << "\n\n" << S_REPLY_TO_MSG_USING_AN_ALIAS;

         if(io.ask(0))
         {
            if(ma.flags==2)
            {
               if(user.alias[0] == '\0') strcpy(user.alias,user.name);
               strcpy(msg.from,user.alias);
            }
            else
               for(;;)
               {
                  User tmpuser;

                  io << "\n\n" << S_ENTER_ALIAS_TO_USE;
                  io.read(msg.from,35);
                  if(!msg.from[0]) return;
                  if(tmpuser.search(msg.from,TRUE,FALSE,TRUE)) continue;
                  if(!tmpuser.search(msg.from)) break;
               }

            io << '\n';
         }
      }

    if(pbx_mail_leaves(msg.areaNum(), msg.to, &orgmsg) && !pbx_internet_mail_ask()) return;

    io << "\n\n" << S_SHOW_MESSAGE_SUBJECT(msg.subj);

    io << "\n\n" << S_DO_YOU_WANT_TO_CHANGE_THE_SUBJECT;

    if(io.ask(FALSE))
    {
        io << "\n\n" << S_ENTER_MESSAGE_SUBJECT;
        io.read(msg.subj,63);
        if(!msg.subj[0]) return;
    }

switch(ma.msgType)
 {
  case MSG_BOTH: {
                 io << "\n\n" << S_ASK_PRIVATE_MESSAGE;
                 if(io.ask(0)) msg.attr |= MSGATTR_PRIVATE;
                 } break;
  case MSG_PVT:  msg.attr |= MSGATTR_PRIVATE; break;
 }

if(ma.msgKind==MSG_NET)
  {
  msg.destZone = orgmsg.origZone;
  msg.destNet  = orgmsg.origNet;
  msg.destNode = orgmsg.origNode;
  msg.destPoint= orgmsg.pointNum(0);

  if(check_access(cfg.crashlevel,cfg.crashflags))
    {
    io << "\n\n" << S_ASK_SEND_CRASH;
    if(io.ask(0)) msg.attr |= MSGATTR_CRASH;
    }

  if(cfg.killsent) msg.attr |= MSGATTR_KILL;
  }

unlink("MSGTMP");

if(pbx_new_message_editor() || (fsed_mode && (ansi_mode || avatar)))
  {
  String quote;

  io << "\n\n" << S_QUOTING_MESSAGE << '\xFF';

  if(!cfg.quotestring[0]) strcpy(cfg.quotestring,">>");

  for(int i=0;i<strlen(cfg.quotestring);i++)
    {
    if(cfg.quotestring[i]=='@')
      {
      quote << orgmsg.from[0];
      for(int i=1;i<strlen(orgmsg.from);i++)
        if(orgmsg.from[i]==' ')
          if(orgmsg.from[i+1]) quote << orgmsg.from[i+1];
      }
     else quote << cfg.quotestring[i];
    }
  quote << ' ';

  File tmpf;
  if(!tmpf.open("MSGTMP",fmode_create)) return;

  int inkludge=0;
  String line;

  if((ma.msgKind==MSG_ECHO || ma.msgKind==MSG_PVTECHO)
      && strcmpl(orgmsg.to,user.name))
    tmpf << (char *)pbx_fill((char *)S_QUOTE_HEADER, { (char *)form("%02d %s",orgmsg.postDate[0],months_short[orgmsg.postDate[1]]),
                                                       (char *)form("%02d:%02d",orgmsg.postTime[0],orgmsg.postTime[1]), orgmsg.from, orgmsg.to }).c_str();

  int l = 255;

  for(long off=0;l==255;off+=255)
   {
   char s[256];

   l = orgmsg.readText(s,off,255);

   for(int j=0;j<l;j++)
     {
     byte x=s[j];
     if(x=='\n' || x==0x8D) continue;
     if(x==1) inkludge=1;
     if(x=='\r') { x='\n'; if(inkludge) { inkludge=0; continue; } }
     if(inkludge) continue;

     if(x=='\n')
        {
        tmpf << quote << line << "\r\n";
        line="";
        continue;
        }
     line << char(x);

     if(line.len()>78-quote.len())
        {
        String wrap;
        wordwrap(line,wrap,78-quote.len());
        tmpf << quote << line << "\r\n";
        line=wrap;
        }
     }
   }

  if(line.len()) tmpf << quote << line << "\r\n";

  tmpf.close();
  }

write_msginf( msg.from , msg.to , msg.subj , ma.highMsg()+1 , ma.name , (msg.attr & MSGATTR_PRIVATE) ? "YES":"NO");

if(pbx_debug_on())
   pbx_debug("reply to #%ld from \"%s\" (returnvalue %d before editor)", long(orgmsg.num), orgmsg.from, int(returnvalue));
if(pbx_new_message_editor())                          // PB-X: the same editor as in the message center
   pbx_edit_new_message(msg.areaNum(), ma.msgKind == MSG_NET, msg.to, msg.subj, sizeof msg.subj, true);
else
   edit_message();
if(pbx_debug_on())
   pbx_debug("reply: after editor MSGTMP %s", access("MSGTMP",0) ? "missing (aborted)" : "exists (saving)");

unlink("MSGINF");

if(!access("MSGTMP",0))
  {
  io << "\n\n" << S_SAVING_MESSAGE;

  msg.postDate.today();
  msg.postTime.now();

  pbx_mail_reply_to(msg, orgmsg);

  long nr=msg.add();

  if(nr >= 1)
  {
   nr = msg.msgBase()->msgNum(*msg.msgArea,nr);
  }

  if(nr<1) io << S_SAVING_MESSAGE_ERROR;
       else
        {
        pbx_say((char *)S_MSG_NUMBER, { std::to_string(nr) });

        if(!diff_area) msg.addReply(orgmsg);

        user.msgsPosted++;
        pbx_hook_post(*msg.msgArea, user.name, msg.subj, msg.attr & MSGATTR_PRIVATE);     // PB-X: web hooks

        LOG(1,"Msg #%ld, Rep to #%ld from %s",msg.num,orgmsg.num,orgmsg.from);
        }
  }
 else
  LOG(1,"Msg aborted. Reply to #%ld from %s",orgmsg.num,orgmsg.from);
}

