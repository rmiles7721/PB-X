#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_prompt.hpp"



void usereditor( char * )
{
     User  rec;
     int   cur_user;
     char *loglevels[]  =  { 
                                "Friend", 
                                "Normal", 
                                "Suspicious",
                                "Dangerous" };


     for ( cur_user = num_users ; ; )
     {
          rec.read(cur_user-1);
  
          pbx_say( (char *) S_UE_SCREEN,
                   { std::to_string( cur_user ),
                     rec.uFlags & UFLAG_DELETED ? (char *) S_UE_DELETED : "",
                     rec.uFlags & UFLAG_NOKILL  ? (char *) S_UE_NOKILL  : "",
                     rec.name, rec.city, rec.hasPassword() ? "********" : "",
                     std::to_string( rec.level ), (char *) loglevels[ rec.logLevel ], std::to_string( rec.timesCalled ),
                     (char *) form( "%02d-%s-%04d at %02d:%02d:%02d",
                                    rec.lastDate[ 0 ], months_short[ rec.lastDate[ 1 ] ], rec.lastDate[ 2 ] + 1900,
                                    rec.lastTime[ 0 ], rec.lastTime[ 1 ], rec.lastTime[ 2 ] ) } );

          io  <<  S_UE_ASK;

          int  ki  =  wait_language_hotkeys( K_UE_ASK, TRUE );
          char k   =  ki >= 0 && ki < 9 ? "S+-FLVQDN"[ ki ] : '\r';


          switch ( k )
          {
               case 'Q': 
               
                    return;


               case 'D': 
               
                    rec.uFlags ^= UFLAG_DELETED;

                    rec.write( FALSE );
                    
                    break;


               case 'N': 
               
                    rec.uFlags ^= UFLAG_NOKILL;

                    rec.write( FALSE );

                    break;


               case '+': 
               
                    if ( cur_user < num_users ) 
                    {
                         cur_user++; 
                    }
                    
                    break;


               case '-': 
               
                    if ( cur_user > 1 )
                    {
                         cur_user--; 
                    }
                    
                    break;


               case 'F': 
               
                    cur_user = 1;
                    
                    break;


               case 'L': 
               
                    cur_user = num_users;
                    
                    break;


               case 'V': 
               
                    io << S_UE_ASK_LEVEL;

                    {
                         // PB-X: was io.read( int( rec.level ) ), which reads
                         //       into a temporary and loses the new level
                         int lvl = rec.level;
                         io.read( lvl );
                         rec.level = lvl;
                    }

                    rec.write( FALSE );

                    break;


               case 'S': 
               {
                    char s[ 36 ];
                    int  i;


                    io << S_UE_ASK_SEARCH;

                    io.read( s, 
                             36,
                             READMODE_UPFIRST );

                    if ( ! s[ 0 ] ) 
                    {
                         break;
                    }


                    io << S_UE_SEARCHING;


                    for ( i = 0;  i < num_users;  i++ )
                    {
                         rec.read( i );


                         if ( strstrl( rec.name, s ) )
                         { 
                              cur_user  =  i + 1; 
                              
                              break; 
                         }
                    }


                    if ( i == num_users ) 
                    {
                         cur_user = 1;
                    }
               } 
                    break;
          }
     }
}



void edit_user()
{
     pbx_debug_where = "sysop user editor";
     user.write( FALSE );

     shell( String( form( "*Q*N*SPBXCFG.EXE UE %d",
                    user_recnr + 1 ) ) );

     user.read( user_recnr );
}

