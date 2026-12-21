/***************************************************************************
 form() function

 Compatibility: DOS, OS/2, Windows
 Models       : 16 bit - 32 bit
***************************************************************************/

#ifdef PEX
  #include <pb_sdk.h>
#else
  #include <string.h>
  #include <stdarg.h>
  #include <process.h>
  #include <stdlib.h>
  #include <stdio.h>
#endif

#include "tslib.hpp"

#ifndef PEX
char *
form(const char *s ...)
{
   // Ring buffer of formatted strings, so a few form() results can be
   // used in one expression.  PB-X: bounded writes; the original used
   // vsprintf and called _exit() if the result overflowed the buffer.
   static int index = 0;
   static char buffer[2048];
   va_list v;

   if(index >= 1024) index = 0;

   va_start(v,s);
   int l = vsnprintf(&buffer[index],sizeof(buffer) - index,s,v);
   va_end(v);

   if(l >= int(sizeof(buffer)) - index && index > 0)
   {
      index = 0;                       // didn't fit: start again at the front
      va_start(v,s);
      l = vsnprintf(buffer,sizeof(buffer),s,v);
      va_end(v);
   }

   if(l < 0) l = 0;

   char *ret = &buffer[index];

   index += l + 1;
   if(index >= int(sizeof(buffer))) index = 0;

   return ret;
}
#endif

