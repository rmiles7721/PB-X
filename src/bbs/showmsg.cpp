#define Use_MsgBase

#include <ctype.h>
#include <string.h>
#include "proboard.hpp"
#include "pbx_msgc.hpp"
#include "pbx_fit.hpp"
#include "pbx_codes.hpp"

#define SEND_HEADER_LINE()         \
    {                              \
     { PbxFitFields fit; k = io.send(s,hotkeys); }  \
     switch(k)                     \
       {                           \
       case 0:  break;             \
       case 1:  return 'S';        \
       default: return k;          \
       }                           \
     if(/*!rip_mode &&*/ linecounter()) return 'S'; \
     s.clear();                    \
    }

byte
Message::show()
{
char hotkeys[] = "AN\r";   // PB-X: io.send() upper-cases it; literals are read-only now
String s;
char k;

s << '\r' << S_MSGHEADER_MESSAGENUM(form("%ld",msgNum()),msgArea->name) << " \7";

if(attr & MSGATTR_PRIVATE) s << S_MSGHEADER_PRIVATE << ' ';

if(msgArea->msgKind == MSG_NET)
  {
   if(attr & MSGATTR_CRASH) s << S_MSGHEADER_CRASH << ' ';
   if(attr & MSGATTR_KILL)  s << S_MSGHEADER_KILL << ' ';
   if(attr & MSGATTR_FILE)  s << S_MSGHEADER_FILE << ' ';
   if(attr & MSGATTR_SENT)  s << S_MSGHEADER_SENT << ' ';
  }


if(prev) s << form("\7[%ld <ÄÄ] ",msgArea->msgNum(prev));
if(next) s << form("\7[ÄÄ> %ld] ",msgArea->msgNum(next));

s << '\n';

SEND_HEADER_LINE();

String org(from);
String rip_org(from);
String dest(to);
String rip_dest(to);

org << "\7";
dest << "\7";

if(msgArea->msgKind == MSG_NET)
  {
   int pt_from = pointNum(0);
   int pt_to   = pointNum(1);

   org << form(" (%d:%d/%d",origZone,origNet,origNode);
   dest << form(" (%d:%d/%d",destZone,destNet,destNode);

   if(pt_from) org  << form(".%d",pointNum(0));
   if(pt_to)   dest << form(".%d",pointNum(1));

   org  << ')';
   dest << ')';

   rip_org << form(" (%d:%d/%d",origZone,origNet,origNode);
   rip_dest << form(" (%d:%d/%d",destZone,destNet,destNode);

   if(pt_from) rip_org  << form(".%d",pointNum(0));
   if(pt_to)   rip_dest << form(".%d",pointNum(1));

   rip_org  << ')';
   rip_dest << ')';
  }


  // Y2K FIXED!

  s << S_MSGHEADER_FROM( (char *) org,
                         form( "%2d %s %04d",
                               postDate[ 0 ],
                               months_short[ postDate[ 1 ] ],
                               postDate[ 2 ] + 1900 ),      

                         form( "%02d:%02d",
                               postTime[ 0 ],
                               postTime[ 1 ] )
                       ) << '\n';

  SEND_HEADER_LINE();

  s << S_MSGHEADER_TO((char *)dest) << ' ';

  if(attr & MSGATTR_RECEIVED)
  {
      if(recvDate.ok())
      {

          // Y2K FIX!

         s << S_MSGHEADER_RECEIVED_ON( form( "%2d %s %04d",
                                             recvDate[ 0 ],
                                             months_short[ recvDate[ 1 ] ],
                                             recvDate[ 2 ] + 1900 ),       

                                       form( "%02d:%02d",
                                             recvTime[ 0 ],
                                             recvTime[ 1 ] ) );

      }
      else
      {
         s << S_MSGHEADER_RECEIVED;
      }
  }

  s << '\n';

  SEND_HEADER_LINE();

  if(attr & MSGATTR_FILE) s << S_MSGHEADER_FILEATTACHED(subj) << '\n';
                   else   s << S_MSGHEADER_SUBJECT(subj) << '\n';

  SEND_HEADER_LINE();

s << "\n\7";

SEND_HEADER_LINE();

s = "";

   io.show_remote = TRUE;

io << "\7";

int inkludge=0;

String wrap;

int inquote=0;
int index=0;

char line[100];
memset(line,0,100);

bool msgdone = FALSE;

for(long txt_off = 0; !msgdone ;txt_off += 255)
  {
  char r[256];

  int l = msgBase()->readMsgText(*this,r,txt_off,255);

  if(l < 255) msgdone = TRUE;

  for(int j=0;j<l;j++)
    {
    byte x=toupper(pbx_poll_key());
    switch(x)
      {
      case 'S':
      case 'N':
      case '\r': return x;
      case 'P': io.wait("P\r");
      }

    x = r[j];

    if(x == '\t') x = ' ';
    if(x == 1)    inkludge=1;
    if(x == '\n' || x == 0x8D || x <= 8) continue;

    if(x == '\r')
      {
       x='\n';
       if(inkludge)
         {
          inkludge=0;
          continue;
         }
      }

    if(inkludge) continue;

    if(x=='\n')
      {
       inquote=0;
       for(int i=0;i<6 && i<index;i++) if(line[i]=='>') inquote=1;
       if(inquote)
         {
          io << S_READ_QUOTE_COLOR;
         }
       if(strncmp(line,"SEEN-BY",7))
         {
          pbx_caller_text = true; io << line; pbx_caller_text = false; io << '\n';
          if(linecounter()) return 'S';
         }
       if(inquote)
         {
          io << S_READ_TEXT_COLOR;
         }

       memset(line,0,100);
       index=0;
      }
     else
      {
       if(x>=' ' || x==0x1B) line[index++] = x;
      }

    if(index>pbx_fit_width(79))
       {
       wordwrap(line,wrap,pbx_fit_width(79));
       if(strncmp(line,"SEEN-BY",7))
         {
          pbx_caller_text = true; io << line; pbx_caller_text = false; io << '\n';
          if(linecounter()) return 'S';
         }
       memset(line,0,100);
       strcpy(line,wrap);
       index=strlen(line);
       }
    }
  }

if(index)
  if(strncmp(line,"SEEN-BY",7))
    {
     pbx_caller_text = true; io << line; pbx_caller_text = false; io << '\n';
     if(linecounter()) return 'S';
    }

return 0;
}

