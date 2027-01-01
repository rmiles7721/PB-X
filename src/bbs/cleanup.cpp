#define Use_LinkedList
#define Use_Handlers

#include <stdlib.h>
#include <string.h>
#include <dos.h>
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_sounds.hpp"
#include "pbx_hooks.hpp"
#include "pbx_social.hpp"
#include "pbx_msgc.hpp"
#include "pbx_codes.hpp"
#include "session.hpp"
#include "pbx_msgc.hpp"

void pbx_ftn_signal(const char *name);   // PB-X: msg.cpp

void
exit_proboard(int level)
{
 pbx_editor_emergency_draft();     // PB-X: dropped while writing a message: keep a draft
 pbx_ai_unpin();                   // PB-X: dropped or out of time in an AI chat: the whole screen scrolls again
 if(net_entered || echo_entered) pbx_ftn_signal("FTNLOGOFF.SEM");   // PB-X: pbxd sends it (SendMail = AtLogoff)
 if(pbx_debug_on())
   pbx_debug("exit_proboard(%d): user \"%s\", net %d echo %d", level, user.name, int(net_entered), int(echo_entered));
 if(sysop_next)
 {
   playsong("SYSOPNXT","\x1b",0);
   File f;
   f.open(FileName(syspath,"SYSOPNXT.SEM"),fmode_write|fmode_create);
   f.close();
 }

 tsw_cursoron();
 SCREEN.enableCursor();

 // PB-X: throw instead of exit(), so the node program (or the PEX host)
 //       unwinds, runs cleanup() and exits with this errorlevel itself
 if(level)
   throw PbxExit(level);

 if( net_entered && echo_entered ) throw PbxExit(5);
 if( net_entered                 ) throw PbxExit(3);
 if( echo_entered                ) throw PbxExit(4);

 throw PbxExit(0);
}

void
nomemory()
{
   fatalerror("OUT OF MEMORY!!");
}

extern "C" void
cleanup()
{
   // PB-X: user_recnr is set as soon as the name is found.  A caller who never
   //       gave the right password is not that user: no logoff, no call counted,
   //       nothing in the record (theme, last call, time, lists of callers)
   const bool logged_in = password_ok && user_recnr >= 0;

   if(!fatal && logged_in)                       // PB-X: TAP+ stopall at logoff
   {
      try { pbx_tapplus_event(PBX_TAP_LOGOFF); } catch(...) {}
   }

   io.hangup();

   // PB-X: add-ons (e.g. Telegram logoff post)
   if(!fatal && logged_in)
   {
      if(!pbx_invisible) try { { pbx_logout_alert(); pbx_hook("Logoff", { { "who", pbx_public_name(user.name) }, { "node", std::to_string(node_number) } }); pbx_social_call(false); pbx_addon_event("logoff", user.name); } } catch(...) {}
   }

   if(!fatal)
   {
      for( hangup_handlers.rewind() ; !hangup_handlers.eol() ; hangup_handlers++)
      {
         CallPEX( &hangup_handlers.get() );
      }
   }

   SCREEN.clear();

   tsw_cursoroff();

   Window w(tsw_hsize/2 - 14 , tsw_vsize/2 - 1 , tsw_hsize/2 + 16 , tsw_vsize/2 + 1 , 0x70 , 0);
   w.open();

   tsw_centerline(tsw_vsize/2,"UPDATING DATA FILES",0x70);

   if(!fatal && logged_in)
   {
      timelog tl;
      tl.update();

      user_online uo;
      uo.clear();

      try { pbx_hide_last_call(pbx_invisible); } catch(...) {}   // PB-X: the user list shows the call before

      user.lastDate       = login_date;   // PB-X: 2.22 had this commented out, so LastDate
                                          //       never changed and the daily time used
                                          //       was reset at every call (login.cpp)
      user.lastTime       = login_time;
      user.timeUsed      += timer.used();
      user.totalTimeUsed += timer.online();
      user.timesCalled++;

      if(newFilesChecked)
         user.lastNewFilesCheck = user.lastDate;

      pbx_debug_where = "logoff (cleanup)";
      user.write(FALSE);

      BinLog bl;

      strcpy( bl.name    , user.name    );
      strcpy( bl.alias   , user.alias   );
      strcpy( bl.city    , user.city    );
      strcpy( bl.country , user.country );

      bl.timeOut.now();

      bl.date   = login_date;
      bl.timeIn = login_time;
      bl.baud   = io.baud;
      bl.node   = node_number;
      bl.kbDown = 0;
      bl.kbUp   = 0;
      bl.yells  = num_yells;
      bl.uflags = user.uFlags;

      /* PB-X: an invisible call goes in its own log: last callers (_LC.PEX),
         callers today, doors ... all read BINLOG.PB */
      if(io.baud || cfg.binloglocal) bl.append(pbx_invisible ? (char *)FileName(syspath, "INVISLOG.PB") : NULL);

      write_taglist();
      try { pbx_sounds_cleanup(); } catch(...) {}
   }

   if(!quiet && io.baud>0 && !fatal)
   {
      tsw_beep(1500,50);
      msleep(50);
      tsw_beep(1000,50);
   }

   w.close();

   tsw_cursoron();

   SCREEN.change(1,1,tsw_hsize,tsw_vsize);
   SCREEN.attrib(7);
   SCREEN.clear();

}
