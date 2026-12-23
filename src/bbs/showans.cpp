#include <string>
#include <cstdio>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"




//---------------------  
// Show ANS or ASC file
//---------------------  

void showansasc( char *data )
{
     showansasc( data, NULL );
}



//--------------------------  
// Show ANS, ASC or RIP file
//--------------------------  

char showansascrip( char *data )
{
     if ( ! show_rip( data, FALSE ) )
     {
          return  showansasc( data, NULL );
     }
     else
     {
          return 0;
     }
}



//----------------------------  
// View ANS file, with a pause
//----------------------------  

void view_ans_wait( char *data )
{
     showansasc( data, NULL );


     io << '\n' 
        << S_PRESS_ENTER_TO_CONTINUE;
}



//--------------------------------------------------------  
// Show an AVT, ANS or ASC file with Avatar auto-detection
//--------------------------------------------------------  

char showansasc( char *data,
                 char *hotkeys )
{
     FileName f( cfg.txtpath, data );
     char     k;


     // PB-X: a PETSCII caller gets NAME.SEQ (Commodore PETSCII art) as it is
     if ( pbx_petscii && pbx_session_console )
     {
          f.changeExt( "SEQ" );

          char host[1024];
          pbx_host_path( f, host, sizeof host );
#ifndef _WIN32
          pbx_resolve_case( host, sizeof host );
#endif
          FILE *sq = fopen( host, "rb" );

          if ( sq )
          {
               std::string raw;
               char buf[4096];
               size_t n;

               while ( ( n = fread( buf, 1, sizeof buf, sq ) ) > 0 )
                    raw.append( buf, n );

               fclose( sq );
               io.flush();
               pbx_session_console->outRaw( raw );
               pbx_session_console->flush();

               return 0;
          }
     }


     if ( avtplus )
     {
          f.changeExt( "AVP" );

          k  =  io.sendfile( f, hotkeys );


          if ( k != ANS_NOFILE ) 
          {
               return k;
          }
     }


     if ( avatar )
     {
          f.changeExt( "AVT" );

          k  =  io.sendfile( f, hotkeys );


          if ( k != ANS_NOFILE ) 
          {
               return k;
          }
     }


     if ( ansi_mode )
     {
          f.changeExt( "ANS" );

          k  =  io.sendfile( f, hotkeys );


          if ( k != ANS_NOFILE ) 
          {
               return k;
          }
     }


     io.color( COLOR_WHITE );


     f.changeExt( "ASC" );

     k  =  io.sendfile( f, hotkeys );

     return k;
}

