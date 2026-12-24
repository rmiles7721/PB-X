/***********************************************************************/
/* NEWS.PEX - Shadowscope News for ProBoard 2.30                       */
/*                                                                     */
/* Port of XQ-ABOARD.MPS (news board by XQTR, as set up on Shadowscope */
/* BBS under Mystic).  Same NEWS.TXT format: one line per screen line, */
/* Mystic |xx colour codes allowed.                                    */
/*                                                                     */
/*   NEWS SHOW  [file]  - show the news (arrow keys / PgUp / PgDn /    */
/*                        Home / End, ESC or ENTER to leave)           */
/*   NEWS LOGIN [file]  - same, but only if the news changed since the */
/*                        caller last saw it (sysops always see it)    */
/*   NEWS EDIT  [file]  - sysop news editor                            */
/*                                                                     */
/* [file] defaults to NEWS.TXT in the ProBoard system directory.       */
/* Background screen: NEWSBG.ANS in the text files directory.         */
/*                                                                     */
/* 12-23-2026 (PB-X): sysop keys while reading, as Mystic's xq-aboard: */
/*   E = A)dd news item / E)dit whole file / Q)uit, A = add at once.   */
/*   Both use PB-X's full-screen editor (menu function 82 edittext /   */
/*   editfile).  Sysop = level 255, as Mystic's s255.                  */
/***********************************************************************/

#include "pb_sdk.h"

#define WIN_X       7
#define WIN_Y       6
#define WIN_W       67
#define WIN_H       16
#define MAX_LINES   1000
#define LINE_LEN    160
#define WRAP        50
#define SYSOP_LEVEL 255

#define K_UP    1001
#define K_DN    1002
#define K_PGUP  1003
#define K_PGDN  1004
#define K_HOME  1005
#define K_END   1006

static char newsfile[80];
static char seenfile[80];
static char *line[MAX_LINES + 1];       /* each line is malloc()ed */
static char rbuf[LINE_LEN];
static int  nlines;

/*---------------------------------------------------------------------*/
/* Output                                                              */
/*---------------------------------------------------------------------*/

/* print with Mystic |xx codes; returns number of visible characters  */
static int Pipe( const char *s )
{
     int fg = 7, bg = 0, n, vis = 0;

     while ( *s )
     {
          if ( s[0] == '|' && s[1] >= '0' && s[1] <= '9' && s[2] >= '0' && s[2] <= '9' )
          {
               n = ( s[1] - '0' ) * 10 + ( s[2] - '0' );
               if ( n < 16 )       fg = n;
               else if ( n < 24 )  bg = n - 16;
               SetFullColor( (byte) ( fg | ( bg << 4 ) ) );
               s += 3;
               continue;
          }
          if ( s[0] == '|' && s[1] == 'C' && s[2] == 'R' )
          {
               putchar( '\n' );
               s += 3;
               continue;
          }
          putchar( *s++ );
          vis++;
     }
     return vis;
}

static void Spaces( int n )
{
     while ( n-- > 0 ) putchar( ' ' );
}

static bool IsSysop( void )
{
     return (bool) ( CurUser->level >= SYSOP_LEVEL );
}

/*---------------------------------------------------------------------*/
/* News file                                                           */
/*---------------------------------------------------------------------*/

static char *NewLine( const char *s )
{
     char *p = (char *) malloc( strlen( s ) + 1 );
     if ( p != NULL ) strcpy( p, s );
     return p;
}

static void Load( void )
{
     FILE *f;
     char *p;

     while ( nlines > 0 ) free( line[ --nlines ] );
     f = fopen( newsfile, "rt" );
     if ( f == NULL ) return;

     while ( nlines < MAX_LINES && fgets( rbuf, LINE_LEN, f ) != NULL )
     {
          p = strchr( rbuf, '\n' );  if ( p ) *p = '\0';
          p = strchr( rbuf, '\r' );  if ( p ) *p = '\0';
          line[ nlines ] = NewLine( rbuf );
          if ( line[ nlines ] == NULL ) break;
          nlines++;
     }
     fclose( f );

     while ( nlines > 0 && line[ nlines - 1 ][ 0 ] == '\0' ) free( line[ --nlines ] );
}

static void Save( void )
{
     FILE *f;
     int   i;

     strcpy( rbuf, newsfile );
     strcat( rbuf, ".bak" );
     remove( rbuf );
     rename( newsfile, rbuf );                        /* the old news = .bak */
     f = fopen( newsfile, "wt" );
     if ( f == NULL ) { rename( rbuf, newsfile ); return; }
     for ( i = 0; i < nlines; i++ )
     {
          fputs( line[ i ], f );
          fputs( "\n", f );
     }
     fclose( f );
}

/* fingerprint of the news text (changes whenever the news changes) */
static void FileStamp( unsigned *d, unsigned *t )
{
     int   i;
     char *p;

     *d = 0;  *t = nlines;
     for ( i = 0; i < nlines; i++ )
          for ( p = line[ i ]; *p; p++ )
          {
               *d = ( *d << 1 ) + ( *d >> 15 ) + (byte) *p;
               *t += (byte) *p;
          }
}

/* has the caller seen this version of the news?  (and remember it)    */
static bool AlreadySeen( void )
{
     FILE    *f;
     unsigned d, t, rec[ 2 ];
     long     pos;
     bool     seen = FALSE;

     FileStamp( &d, &t );
     pos = l_mul( (long) UserRecNr, 4L );

     f = fopen( seenfile, "r+b" );
     if ( f == NULL ) f = fopen( seenfile, "w+b" );
     if ( f == NULL ) return FALSE;

     rec[ 0 ] = rec[ 1 ] = 0;
     if ( fseek( f, pos, SEEK_SET ) == 0 && fread( rec, sizeof( unsigned ), 2, f ) == 2 )
          if ( rec[ 0 ] == d && rec[ 1 ] == t ) seen = TRUE;

     if ( !seen )
     {
          rec[ 0 ] = d;  rec[ 1 ] = t;
          fseek( f, pos, SEEK_SET );
          fwrite( rec, sizeof( unsigned ), 2, f );
     }
     fclose( f );
     return seen;
}

/*---------------------------------------------------------------------*/
/* Keyboard: remote ANSI cursor keys + local keyboard                  */
/*---------------------------------------------------------------------*/

static unsigned long Ticks( void )
{
     return *( (unsigned long far *) 0x0040006CL );
}

/* next character within ~0.5 s, or 0 */
static int NextChar( void )
{
     unsigned long start = Ticks();
     char c;

     while ( Ticks() - start < 9 )
     {
          c = PeekChar();
          if ( c ) return (byte) c;
     }
     return 0;
}

static int GetKey( void )
{
     int  c, c2, c3;
     KEY  k;

     for ( ;; )
     {
          c = (byte) PeekChar();
          if ( c == 0 )
          {
               k = ScanKey();
               switch ( k )
               {
                    case KEY_UP:   return K_UP;
                    case KEY_DN:   return K_DN;
                    case KEY_PGUP: return K_PGUP;
                    case KEY_PGDN: return K_PGDN;
                    case KEY_HOME: return K_HOME;
                    case KEY_END:  return K_END;
               }
               continue;
          }

          ResetInactivity();

          if ( c != 27 ) return c;

          c2 = NextChar();
          if ( c2 != '[' && c2 != 'O' ) return 27;

          c3 = NextChar();
          switch ( c3 )
          {
               case 'A': return K_UP;
               case 'B': return K_DN;
               case 'H': return K_HOME;
               case 'F':
               case 'K': return K_END;
               case 'V': return K_PGUP;
               case 'U': return K_PGDN;
               case '1': case '7': NextChar(); return K_HOME;
               case '4': case '8': NextChar(); return K_END;
               case '5': NextChar(); return K_PGUP;
               case '6': NextChar(); return K_PGDN;
          }
          return 0;
     }
}

/*---------------------------------------------------------------------*/
/* Viewer                                                              */
/*---------------------------------------------------------------------*/

static void DrawPage( int top )
{
     int i, v;

     for ( i = 0; i < WIN_H; i++ )
     {
          GotoXY( WIN_X, WIN_Y + i );
          SetFullColor( 0x07 );
          v = ( top + i < nlines ) ? Pipe( line[ top + i ] ) : 0;
          SetFullColor( 0x07 );
          Spaces( WIN_W - v );
     }
}

/*---------------------------------------------------------------------*/
/* Editor (sysop)                                                      */
/*---------------------------------------------------------------------*/

static bool IsItemStart( int i )
{
     /* item lines look like "|07 MM/DD/YYYY |08.. |15text"; continuation */
     /* lines have blanks where the date is                               */
     char *s = line[ i ];
     if ( s[0] == '|' && s[1] >= '0' && s[1] <= '9' ) s += 3;
     return (bool) ( s[0] == ' ' && s[1] >= '0' && s[1] <= '9' );
}

static int ItemList( int *start )
{
     int i, n = 0;

     for ( i = 0; i < nlines; i++ )
          if ( IsItemStart( i ) ) start[ n++ ] = i;
     start[ n ] = nlines;
     return n;
}

static bool Insert( int at, const char *s )
{
     int   i;
     char *p;

     if ( nlines >= MAX_LINES ) return FALSE;
     p = NewLine( s );
     if ( p == NULL ) return FALSE;
     for ( i = nlines; i > at; i-- ) line[ i ] = line[ i - 1 ];
     line[ at ] = p;
     nlines++;
     return TRUE;
}

/* one line of the new item: the date on the first, blanks on the rest  */
static int  itemAt;
static char itemDate[ 12 ];

static void Emit( const char *s )
{
     char full[ LINE_LEN ];

     sprintf( full, "|07 %s |08%c |15%s", itemAt == 0 ? itemDate : "          ", 219, s );
     if ( Insert( itemAt, full ) ) itemAt++;
}

/* Sysop: write an item in the full-screen editor; it gets today's date */
/* and goes on top.  Typed lines stay lines; longer ones are wrapped.   */
static void AddItem( void )
{
     char       out[ LINE_LEN ];
     char      *p;
     int        n, cut, blank = 0;
     time_t     now;
     struct tm *tm;
     FILE      *f;

     MenuFunction( 82, "edittext 50" );               /* the text -> MSGTMP */
     f = fopen( "MSGTMP", "rt" );
     if ( f == NULL ) return;                         /* aborted or empty   */

     now = time( NULL );
     tm  = localtime( &now );
     sprintf( itemDate, "%02d/%02d/%04d", tm->tm_mon + 1, tm->tm_mday, tm->tm_year + 1900 );
     itemAt = 0;

     while ( fgets( rbuf, LINE_LEN - 40, f ) != NULL )
     {
          p = rbuf + strlen( rbuf );
          while ( p > rbuf && ( p[ -1 ] == '\n' || p[ -1 ] == '\r' || p[ -1 ] == ' ' ) ) *--p = '\0';
          p = rbuf;
          if ( *p == '\0' ) { blank++; continue; }
          if ( itemAt > 0 )
               while ( blank > 0 ) { Emit( "" ); blank--; }
          blank = 0;
          while ( ( n = strlen( p ) ) > WRAP )
          {
               cut = WRAP;
               while ( cut > 0 && p[ cut ] != ' ' ) cut--;
               if ( cut == 0 ) cut = WRAP;
               strncpy( out, p, cut );
               out[ cut ] = '\0';
               Emit( out );
               p += cut;
               while ( *p == ' ' ) p++;
          }
          if ( *p ) Emit( p );
     }
     fclose( f );
     remove( "MSGTMP" );

     if ( itemAt == 0 ) return;
     {
          char sep[ LINE_LEN ];
          sprintf( sep, "|07            |08%c |15", 219 );
          Insert( itemAt, sep );
     }
     Save();
     Log( 1, "News item added" );
}

static void DeleteItem( void )
{
     static int start[ MAX_LINES + 1 ];
     char       buf[ 6 ];
     int        n, i, k, a, b;

     n = ItemList( start );
     if ( n == 0 ) { Pipe( "|CR|12There are no news items.|CR" ); return; }

     putchar( '\n' );
     for ( i = 0; i < n; i++ )
     {
          SetFullColor( 0x0F );  printf( "%3d ", i + 1 );
          SetFullColor( 0x07 );
          Pipe( line[ start[ i ] ] );
          putchar( '\n' );
          if ( i == 17 && n > 18 ) { Pipe( "|08    ...|CR" ); break; }
     }

     Pipe( "|CR|07Delete which item |08(|151|08-|15" );
     printf( "%d", n );
     Pipe( "|08, |15Enter|08=|07cancel|08)|07: " );
     Input( buf, 3, INPUT_DIGITS );
     k = atoi( buf );
     if ( k < 1 || k > n ) return;

     a = start[ k - 1 ];
     b = start[ k ];
     for ( i = a; i < b; i++ ) free( line[ i ] );
     for ( i = b; i < nlines; i++ ) line[ a + i - b ] = line[ i ];
     nlines -= b - a;

     Save();
     Pipe( "|CR|15News item deleted.|CR" );
}

static void Viewer( void )
{
     int  top = 0, k, more, lastmore = -1;
     char *help = "Use Arrow Keys to Navigate. ESC/ENTER to Continue";
     int  maxtop;
     char cmd[ 100 ];

redraw:
     maxtop = nlines > WIN_H ? nlines - WIN_H : 0;
     top = 0;
     lastmore = -1;
     printf( "\f" );
     MenuFunction( 5, "NEWSBG" );

     GotoXY( 40 - strlen( help ) / 2, 25 );
     SetFullColor( 0x07 );
     printf( "%s", help );

     DrawPage( top );

     for ( ;; )
     {
          more = ( top > 0 ? 1 : 0 ) + ( top < maxtop ? 2 : 0 );
          if ( more != lastmore )
          {
               lastmore = more;
               GotoXY( 35, 22 );
               SetFullColor( 0x08 );
               printf( " (%c%c more) ", ( more & 1 ) ? 244 : ' ', ( more & 2 ) ? 245 : ' ' );
          }

          GotoXY( 80, 25 );
          k = GetKey();

          if ( k == 27 || k == 13 ) break;

          if ( IsSysop() && ( k == 'e' || k == 'E' || k == 'a' || k == 'A' ) )
          {
               k = toupper( k );
               if ( k == 'E' )
               {
                    GotoXY( 1, 25 );
                    SetFullColor( 0x07 );
                    Spaces( 79 );
                    GotoXY( 14, 25 );
                    Pipe( "|15A|07)dd news item   |15E|07)dit whole file   |15Q|07)uit |08: |15" );
                    k = WaitKeys( "AEQ\r\033" );
               }
               if ( k == 'A' ) AddItem();
               else if ( k == 'E' )
               {
                    sprintf( cmd, "editfile %s", newsfile );
                    MenuFunction( 82, cmd );
               }
               if ( k == 'A' || k == 'E' ) Load();
               goto redraw;
          }

          switch ( k )
          {
               case K_UP:   if ( top > 0 ) top--;                         else continue; break;
               case K_DN:   if ( top < maxtop ) top++;                    else continue; break;
               case K_PGUP: top = top > WIN_H - 1 ? top - ( WIN_H - 1 ) : 0;              break;
               case K_PGDN: top = top + ( WIN_H - 1 ) < maxtop ? top + ( WIN_H - 1 ) : maxtop; break;
               case K_HOME: top = 0;                                                      break;
               case K_END:  top = maxtop;                                                 break;
               default:     continue;
          }
          DrawPage( top );
     }

     SetFullColor( 0x07 );
     printf( "\f" );
}

static void Editor( void )
{
     char c;

     if ( !IsSysop() ) return;

     for ( ;; )
     {
          Load();
          Pipe( "|CR|CR|08- |04Shadowscope News Editor |08-|CR|CR" );
          Pipe( "|08[|15A|08] |07Add a news item (dated today, goes on top)|CR" );
          Pipe( "|08[|15E|08] |07Edit the whole news file|CR" );
          Pipe( "|08[|15D|08] |07Delete a news item|CR" );
          Pipe( "|08[|15V|08] |07View the news|CR" );
          Pipe( "|08[|15Q|08] |07Quit|CR|CR|04Selection|08: |15" );

          c = WaitKeys( "AEDVQ\r\033" );
          printf( "%c\n", c >= ' ' ? c : ' ' );

          if ( c == 'A' ) AddItem();
          else if ( c == 'E' ) { char cmd[ 100 ]; sprintf( cmd, "editfile %s", newsfile ); MenuFunction( 82, cmd ); }
          else if ( c == 'D' ) DeleteItem();
          else if ( c == 'V' ) Viewer();
          else break;
     }
}

/*---------------------------------------------------------------------*/

main( int argc, char *argv[] )
{
     char mode;
     int  l;

     strcpy( seenfile, SysPath );
     l = strlen( seenfile );
     if ( l && seenfile[ l - 1 ] != '\\' ) strcat( seenfile, "\\" );
     strcpy( newsfile, seenfile );
     strcat( newsfile, "NEWS.TXT" );
     strcat( seenfile, "NEWSSEEN.DAT" );

     if ( argc > 2 ) strcpy( newsfile, argv[ 2 ] );

     mode = argc > 1 ? argv[ 1 ][ 0 ] : 'S';
     if ( mode >= 'a' ) mode -= 32;

     if ( mode == 'E' ) { Editor(); return 0; }

     if ( !( CurUser->uFlags & UFLAG_ANSI ) ) return 0;     /* needs ANSI, like the Mystic one */

     Load();
     if ( nlines == 0 ) return 0;

     if ( mode == 'L' && AlreadySeen() && !IsSysop() ) return 0;
     if ( mode != 'L' ) AlreadySeen();                        /* viewing counts as seen */

     Viewer();
     return 0;
}
