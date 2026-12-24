#include <string>
#include <cstdio>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_platform.h"
#include "pbx_lang.hpp"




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



// PB-X: a PETSCII screen, byte for byte
static bool send_seq( const std::string& name )
{
     char host[1024];
     pbx_host_path( name.c_str(), host, sizeof host );
#ifndef _WIN32
     pbx_resolve_case( host, sizeof host );
#endif
     FILE *sq = fopen( host, "rb" );
     if ( ! sq )  return false;

     std::string raw;
     char buf[4096];
     size_t n;

     while ( ( n = fread( buf, 1, sizeof buf, sq ) ) > 0 )
          raw.append( buf, n );

     fclose( sq );
     io.flush();
     pbx_session_console->outRaw( raw );
     pbx_session_console->flush();
     return true;
}

bool pbx_petscii_template = false;


//--------------------------------------------------------  
// Show an AVT, ANS or ASC file with Avatar auto-detection
//--------------------------------------------------------  

char showansasc( char *data,
                 char *hotkeys )
{
     FileName f( cfg.txtpath, data );
     char     k;


     // PB-X: a PETSCII caller gets NAME.C40.SEQ / NAME.C80.SEQ or NAME.SEQ
     //       (Commodore PETSCII art) as it is, else the plain text, else the
     //       ANSI screen with its codes turned into PETSCII (80 columns).  The
     //       screens PB-X draws in (message list ...) are the ANSI ones
     if ( pbx_petscii && pbx_session_console )
     {
          if ( ! pbx_petscii_template )
          {
               std::string base = (char *)f;
               size_t dot = base.find_last_of( '.' );
               if ( dot != std::string::npos  &&  dot > base.find_last_of( "\\/" ) + 1 )  base.resize( dot );

               for ( const char *ext : { pbx_session_console->termCols() < 80 ? ".C40.SEQ" : ".C80.SEQ", ".SEQ" } )
               {
                    std::string name = base + ext;

                    if ( send_seq( name )  ||
                         ( pbx_lang_fallback( name, pbx_text_dirs )  &&  send_seq( name ) ) )
                         return 0;
               }

               f.changeExt( "ASC" );
               k  =  io.sendfile( f, hotkeys );
               if ( k != ANS_NOFILE )  return k;
          }

          if ( pbx_session_console->termCols() < 80 )  return ANS_NOFILE;

          f.changeExt( "ANS" );
          return io.sendfile( f, hotkeys );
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

