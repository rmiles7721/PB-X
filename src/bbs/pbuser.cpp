#define Use_MsgBase

#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_fit.hpp"
#include "pbx_userlist.hpp"
#include "pbx_badges.hpp"



/* PB-X: "06 May 20", or dashes for never */
static std::string short_date( Date& d )
{
     return (char *) ( d[ 1 ] ? form( "%02d %s %02d", d[ 0 ], months_short[ d[ 1 ] ], d[ 2 ] % 100 )
                              : form( "--  -  --" ) );
}

static std::string two( int n, bool known )  { return known ? (char *) form( "%02d", n ) : "--"; }


// PB-X: look = the theme's USERLIST.INI; NULL: prompts 198 and 538

void User::list( char *s,
                 bool  aliases,
                 PbxUserList *look )
{
     struct User tuser;


     const PbxFitTable fit( S_USERLIST_ROW, { 1, 2 } );           // PB-X: name and city on a narrow screen

     if ( look )
          look->head();
     else
     {
          {
               PbxFitTable::Row head( fit );
               io << S_USER_LIST_HEADER;
          }
          io << '\n';


          linecounter( 2 );
     }

     const bool badges = look  &&  look->uses( "badges" );        // PB-X: read only when the list shows them

     io.enablestop();
     
     
     for ( int rec = 0;  ;  rec++ )
     {
          if ( ! tuser.read( rec ) )
          {
               break;
          }


          if ( 
               tuser.uFlags  &  ( 
                                  UFLAG_DELETED  | 
                                  UFLAG_HIDDEN 
                                )
             )
          {
               continue;
          }


          char *shown = aliases && tuser.alias[ 0 ]  ?  tuser.alias  :  tuser.name;   // PB-X: no handle: the name, not nothing


          if ( s[ 0 ]  && 
               fuzzy_search( s,
                             shown,

                             75 )  <  0 ) 
          {
               continue;
          }


          if ( ( ! strcmpl( tuser.name, cfg.sysopname )  ||            // PB-X: by the real name with /H too
                 ( tuser.alias[ 0 ]  &&  ! strcmpl( tuser.alias, cfg.sysopname ) ) )  && 
                          
               cfg.discrete )
          {
               continue;
          }


          String id;


          for ( int i = 0;  i < num_limits;  i++ )
          {
               if ( limit[ i ].level  ==  tuser.level ) 
               {
                    id  =  limit[ i ].id;
               }
          }


          Date ld;                 // PB-X: not an invisible call
          Time lt;
          int  calls;
          pbx_shown_last_call( tuser, rec, ld, lt, calls );

          const std::string last = short_date( ld ), at = (char *) form( "%02d:%02d", lt[ 0 ], lt[ 1 ] );

          if ( look )
          {
               const bool ever = ld[ 1 ] != 0;

               if ( ! look->row( { { "name", shown }, { "city", tuser.city }, { "state", tuser.state }, { "country", tuser.country },
                                   { "id", (char *) id }, { "level", std::to_string( tuser.level ) }, { "calls", std::to_string( calls ) },
                                   { "date", last }, { "time", at },
                                   { "dd", two( ld[ 0 ], ever ) }, { "mm", two( ld[ 1 ], ever ) }, { "yy", two( ld[ 2 ] % 100, ever ) },
                                   { "mon", ever ? months_short[ ld[ 1 ] ] : "---" }, { "first", short_date( tuser.firstDate ) },
                                   { "posts", std::to_string( tuser.msgsPosted ) }, { "uploads", std::to_string( tuser.numUploads ) },
                                   { "downloads", std::to_string( tuser.numDownloads ) }, { "badges", badges ? pbx_badge_number( rec ) : "" } } ) )
                    break;

               continue;
          }

          PbxFitTable::Row *row = new PbxFitTable::Row( fit );
          pbx_say( (char *) S_USERLIST_ROW,
                   { (char *) shown, (char *) tuser.city,
                     last, at,
                     std::to_string( calls ), (char *) id } );
          delete row;

          if ( stopped )
          {
               break;
          }


          if ( linecounter() ) 
          {
               break;
          }
     }
}
