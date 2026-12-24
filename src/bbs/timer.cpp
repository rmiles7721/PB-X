#define Use_MsgBase

#include <stdio.h>
#include <dos.h>
#include <time.h>
#include <tswin.hpp>
#include <string.h>
#include "proboard.hpp"
#include "pbx_scr.hpp"
#include <string>



//**************************************************************************
//
// Update the main console's user display area
//
//     Prototype:  void update_display();
//
//    Parameters:  None
//
//       Returns:  Nothing
//
//       Remarks:
//
// This routine is primarly used to update the status bar.
//
// -------------------------------------------------------------------------
//
//    Created on:  ??/??/???? (Philippe Leybaert)
// Last modified:  08/05/1999 (Jeff Reeder)   Modified to change the color
//                            of the status bar, and fix the DOB Y2K glitch.
//
//**************************************************************************

// PB-X: the status line's texts are prompts (SCR_..., pbx_scr.cpp)
static std::string left( std::string t )
{
     tsw_mputs( 2, tsw_vsize, (char *) t.c_str() );
     return t;
}
static void right( std::string t, int less = 0 )
{
     tsw_mputs( tsw_hsize - int( t.size() ) - less, tsw_vsize, (char *) t.c_str() );
}
static void middle( std::string t )
{
     tsw_centerline( tsw_vsize, (char *) t.c_str() );
}

void update_display()
{
     static int oldmode = 0;

     update_user_window();

     
     if ( user_recnr >= 0 )
     {
          char s[ 100 ];
          
          
          if ( oldmode != display_mode )
          {
               tsw_clearrect( 1,
                              tsw_vsize,
                              tsw_hsize,
                              tsw_vsize,
                              BAR_COLOR );

               oldmode = display_mode;
          }


          tsw_maputs( 1,
                      tsw_vsize,
                      BAR_COLOR,
                      String( ' ', tsw_hsize ) );


          if ( num_yells ) 
          {
               tsw_changeatt( BAR_COLOR | 0x80,
                              1,
                              tsw_vsize,
                              tsw_hsize,
                              tsw_vsize );
          }


          switch ( display_mode )
          {
               case 1: 
               {
                    std::string t = left( pbx_scr( SCR_USER, { user.name, std::to_string( user.level ) } ) );

                    if ( sysop_next )
                         tsw_changeatt( BAR_COLOR | 0x80, 1, tsw_vsize, int( t.size() ) + 1, tsw_vsize );

                    right( pbx_scr( SCR_TIME, { std::to_string( io.baud ), std::to_string( timer.online() ), std::to_string( timer.left() ) } ), rip_mode ? 2 : 0 );

                    if ( rip_mode )
                         tsw_maputc( tsw_hsize - 1, tsw_vsize, BAR_COLOR | 0x80, 'R' );
                    break;
               }

               case 2: 
                    user.aFlags.flagstostr( s );
                    left( pbx_scr( SCR_HANDLE, { user.alias } ) );
                    right( pbx_scr( SCR_FLAGS, { s } ) );
                    break;

               case 3: 
                    left( pbx_scr( SCR_CITY, { std::string( user.city ) + ( user.country[ 0 ] ? ", " : "" ) + user.country } ) );
                    right( pbx_scr( SCR_PHONES, { user.dataPhone, user.voicePhone } ) );
                    break;

               case 4: 
                    middle( pbx_scr( SCR_TOTALS, { std::to_string( user.timesCalled ), std::to_string( user.numDownloads ), std::to_string( user.kbDownloaded ),
                                                   std::to_string( user.numUploads ), std::to_string( user.kbUploaded ) } ) );
                    break;

               case 5: 
                    middle( pbx_scr( SCR_COMMENT, { user.comment } ) );
                    break;

               case 6: 
                    middle( pbx_scr( SCR_SYSTEM, { std::to_string( totalcalls ), std::to_string( msgbase.totalMsgs() ), std::to_string( num_users ) } ) );
                    break;

               case 7: 
                    middle( pbx_scr( SCR_CHAT, { page_reason } ) );
                    break;

               case 8: 
               {
                    char a[ 20 ], b[ 20 ];
                    int  m  =  lastcaller.date[ 1 ];

                    snprintf( s, sizeof s, "%d-%s-%04d", lastcaller.date[ 0 ], months_short[ m >= 1 && m <= 12 ? m : 0 ], m ? lastcaller.date[ 2 ] + 1900 : 0 );
                    snprintf( a, sizeof a, "%02d:%02d", lastcaller.timeIn [ 0 ], lastcaller.timeIn [ 1 ] );
                    snprintf( b, sizeof b, "%02d:%02d", lastcaller.timeOut[ 0 ], lastcaller.timeOut[ 1 ] );
                    left ( pbx_scr( SCR_LASTCALLER, { lastcaller.name } ) );
                    right( pbx_scr( SCR_LASTTIME, { s, a, b } ) );
                    break;
               }

               case 9: 
               {
                    int  m  =  user.birthDate[ 1 ];

                    snprintf( s, sizeof s, "%02d-%s-%04d", user.birthDate[ 0 ], months_short[ m >= 1 && m <= 12 ? m : 0 ], user.birthDate[ 2 ] + 1900 );
                    middle( pbx_scr( SCR_TODAY, { s, std::to_string( long( user.timeUsed + timer.used() ) ), std::to_string( user.kbToday ) } ) );
                    break;
               }
          }
     }
     else 
     {
          tsw_selbar( tsw_vsize,
                      1,
                      tsw_hsize,
                      BAR_COLOR );
     }
}



void
usertimer::decrease()
{
 suspendedtime--;
 check();
}

void
usertimer::increase()
{
 suspendedtime++;
 check();
}

usertimer::usertimer()
{
 started = (time_t)0;
 suspended = 0;
 suspendedtime = 0;
 fixedtime = 0;
}

void
usertimer::start(int min)
{
 started       = time(NULL);
 suspended     = FALSE;
 suspendedtime = 0;
 fixedtime     = 0;

 time_limit    = min;
}

void
usertimer::suspend()
{
 if(!suspended) suspend_start = time(NULL);

 suspended++;
}

void
usertimer::restart()
{
 if(!suspended) return;

 suspended--;
 if(!suspended) suspendedtime += int((time(NULL)-suspend_start)/60L);
}

int
usertimer::online()
{
 if(!started) return 0;
         else return (int)((time(NULL)-started)/60L);
}

int
usertimer::left()
{
 int x = time_limit - online() + suspendedtime + fixedtime;

 if(suspended) x += int((time(NULL)-suspend_start)/60L);

 return x;
}

void
usertimer::changeleft(int l)
{
 fixedtime = l - time_limit - suspendedtime + online();
}

int
usertimer::used()
{
 return online() - suspendedtime;
}



void
usertimer::check()
{
static bool warning = FALSE;

if(!started) return;

int l=left();

if(l>2) warning = FALSE;

if(l<0)
  {
   io << '\n' << S_TIME_LIMIT_EXCEEDED << '\xFF';

   LOG("Time limit! User thrown out.");
   sleep(2);
   exit_proboard();
  }

if(l<=2 && !warning)
  {
   io << '\7' << '\7' << '\n' << S_TIME_LIMIT_WARNING("2") << "\n\xFF";

   warning = TRUE;
  }
}

void
usertimer::checkinactivity()
{
static bool warning = FALSE;

if(!io.baud || !cfg.inactivity_time) return;

int inactive=(int)(time(NULL)-inactivity_start);

if(inactive > cfg.inactivity_time+1000)
  {
   clearinactivity();
   return;
  }

if(inactive < cfg.inactivity_time-20)
  {
   warning = FALSE;
   return;
  }

if(inactive >= cfg.inactivity_time)
   {
      io << '\n' << S_INACTIVITY_TIMEOUT(form("%d",cfg.inactivity_time)) << "\n\xFF";

    LOG("Inactivity. User thrown out.");
    sleep(2);
    exit_proboard();
   }

 if(warning) return;

 io << '\7';
 io << '\7' << '\n' << S_INACTIVITY_WARNING("20") << "\n\xFF";

 LOG(2,"Inactivity warning");

 warning = TRUE;
}

void
usertimer::clearinactivity()
{
inactivity_start=time(NULL);
}
