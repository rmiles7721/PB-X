#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_scr.hpp"



#define HELP 1
#define USER 2
#define MACRO 3


static int    status = 0;
static Window win;
static int    WINSIZE;

static 
void near show()
{
     int   maxx        =  SCREEN.maxX;
     word *buf         =  new word[ tsw_vsize * maxx ];
     int   x           =  SCREEN.getX();
     int   cursorline  =  SCREEN.getY();
     int   caplines    =  ( cursorline  >  tsw_vsize  -  ( WINSIZE + 2 ) ) 
                             ?  tsw_vsize  -  ( WINSIZE + 2 ) 
                             :  cursorline;


     tsw_gettext( buf,
                  1,
                  cursorline - caplines + 1,
                  maxx,
                  cursorline + 1 );


     if ( cursorline  >  tsw_vsize  -  ( WINSIZE + 2 ) )
     {
          cursorline  =  tsw_vsize  -  ( WINSIZE + 2 );
     }


     byte  att = SCREEN.attrib();


     SCREEN.attrib( 7 );
     SCREEN.clear();
     SCREEN.change( 1,
                    1,
                    maxx,
                    tsw_vsize  -  ( WINSIZE + 1 ) );


     tsw_puttext( buf,
                  1,
                  1,
                  maxx,
                  caplines );

//     win.open( 1,
//               tsw_vsize - WINSIZE,
//               maxx,
//               tsw_vsize - 1,
//               0x17,
//               0,
//               SINGLE_BORDER );

     win.open( 1,
               tsw_vsize - WINSIZE,
               maxx,
               tsw_vsize - 1,
               0x70,
               0,
               CHISEL_BORDER,
               0x7F,
               NULL,
               0x78 );

     SCREEN.setPos( x, cursorline );
     SCREEN.attrib( att );


     delete [] buf;
}



static 
void near hide()
{
     int maxx = SCREEN.maxX;


     win.close();


     word  *buf  =  new word[ tsw_vsize * maxx ];


     tsw_gettext( buf,
                  1,
                  1,
                  maxx,
                  tsw_vsize  -  ( WINSIZE + 1 ) );


     byte att = SCREEN.attrib();


     SCREEN.saveCursor();

     SCREEN.attrib( 7 );
     SCREEN.change( 1,
                    1,
                    maxx,
                    tsw_vsize - 1 );

     SCREEN.clear();
     SCREEN.restoreCursor();
     SCREEN.attrib( att );


     tsw_puttext( buf,
                  1,
                  1,
                  maxx,
                  tsw_vsize  -  ( WINSIZE + 1 ) );


     delete [] buf;
}



void toggle_help()
{
     switch ( status )
     {
          case HELP: 
               
               hide(); 

               status = 0; 
               
               break;


          case 0: 
          
               WINSIZE = 7; 
               
               show();


          default:
          
               if ( WINSIZE != 7 ) 
               { 
                    hide(); 
                    
                    WINSIZE = 7; 
                    
                    show(); 
               }


               win.clear();
               win.attrib( 0x71 );

               for ( int i = 0;  i < 5;  i++ )
               {
                    win.setPos( 1, i + 1 );
                    win  <<  pbx_scr( SCR_KEYS + i ).c_str();
               }

               SCREEN.setPos( SCREEN.getX(),
                              SCREEN.getY() );

               status = HELP;
          
               break;
  }
}



void toggle_macrohelp()
{
     switch ( status )
     {
          case MACRO: 
          
               hide(); 
               
               status = 0; 
               
               break;


          case 0: 
          
               WINSIZE = 7; 
               
               show();


          default:
          
               if ( WINSIZE != 7 ) 
               { 
                    hide(); 

                    WINSIZE = 7; 
                    
                    show(); 
               }


               win.clear();


               for ( int i = 0;  i < 10;  i++ )
               {
                    win.setPos( ( i / 5 )  *  38  +  2,
                                i % 5  +  1 );
                    

                    win  <<  form( "[0;34;47mAF%-2d - [0;31;47m%-27.27s[1;33;47m",
                                   i + 1,
                                   cfg.sysopkeys[ i ] );
               }


               SCREEN.setPos( SCREEN.getX(),
                              SCREEN.getY() );

               status = MACRO;
          
          
               break;
          }
}
