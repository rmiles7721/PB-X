#include <string.h>
#include "proboard.hpp"
#include "pbx_version.h"

// Menu function 8.  The full credits: pbx_credits.hpp and docs/CREDITS.md

static void
version_line(const char *colour, const char *text)
{
     io << "\7 \xB3 " << colour << text;

     for ( int i = strlen( text );  i < 71;  i++ ) io << ' ';

     io << "\7\xB3\n";
}


static void
version_rule(char left, char right)
{
     io << "\7 " << left;

     for ( int i = 0;  i < 72;  i++ ) io << '\xC4';

     io << right << '\n';
}


void
version_info(char *)
{
     LOG(2,"Version info requested");

     io << "\f\n";

     version_rule( '\xDA', '\xBF' );
     version_line( "\6", "PB-X version " PBX_VERSION );
     version_line( "\7", "" );
     version_line( "\7", "Kanged by Shadowscope Software" );
     version_line( "\7", "GPLv3 Open Source" );
     version_line( "\7", "" );
     version_line( "\7", "Original Developer Philippe Leybaert" );
     version_line( "\7", "Portions written by Alain Schellinck" );
     version_line( "\7", "ProBoard 2.22 source by John Riley and the ProBoard Ninja Team" );
     version_line( "\7", "PB-X developed by Claude" );
     version_rule( '\xC3', '\xB4' );
     // the JAM licence asks for this notice in the credits
     version_line( "\7", "JAM(mbp) - Copyright 1993 Joaquim Homrighausen, Andrew Milner," );
     version_line( "\7", "Mats Birch, Mats Wallin.  ALL RIGHTS RESERVED." );
     version_rule( '\xC0', '\xD9' );

     io << "\n  " << S_PRESS_ENTER_TO_CONTINUE;
}
