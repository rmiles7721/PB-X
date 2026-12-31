#define Use_MsgBase

#include <stdio.h>
#include <string.h>
#include <io.h>
#include "proboard.hpp"

long
post_message(char *from,char *to,char *subj,int area,int pvt)
{
   Message msg;

   if(!msg.setArea(area)) return -1;

   if(msg.msgArea->msgKind == MSG_NET) return -1;

   snprintf(msg.from, sizeof msg.from, "%s", from);      // PB-X: a PEX or a script may pass a longer name or subject
   snprintf(msg.to  , sizeof msg.to  , "%s", to);
   snprintf(msg.subj, sizeof msg.subj, "%s", subj);

   if(pvt) msg.attr = MSGATTR_PRIVATE;

   msg.postDate.today();
   msg.postTime.now();

   long nr = msg.add();

   if(nr>0)
      if(msg.msgArea->msgKind == MSG_PVTECHO || msg.msgArea->msgKind == MSG_ECHO)
         echo_entered = TRUE;   // PB-X: bool++ is gone in C++17

   unlink("MSGTMP");

   return nr;
}


long
post_netmail_message(char *from,char *to,char *subj,int area,int zone,int net,int node,int point,bool crash,bool attach,bool kill)
{
   Message msg;

   if(!msg.setArea(area)) return -1;

   if(msg.msgArea->msgKind != MSG_NET) return -1;

   snprintf(msg.from, sizeof msg.from, "%s", from);
   snprintf(msg.to  , sizeof msg.to  , "%s", to);
   snprintf(msg.subj, sizeof msg.subj, "%s", subj);

   msg.destZone = zone;
   msg.destNet  = net;
   msg.destNode = node;
   msg.origNode = point;

   msg.attr = MSGATTR_PRIVATE;
   msg.attr |=  (crash  ? MSGATTR_CRASH : 0)
            | (attach ? MSGATTR_FILE  : 0)
            | (kill   ? MSGATTR_KILL  : 0);

   msg.postDate.today();
   msg.postTime.now();

   long nr = msg.add();

   unlink("MSGTMP");

   return nr;
}

