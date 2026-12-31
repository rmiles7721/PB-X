#include <string.h>
#include "proboard.hpp"

int
aka::read(int n)
{
   File f(FileName(syspath,"AKA.PRO"));

   if(!f.opened())
   {
      CLEAR_OBJECT(*this);

      return -1;
   }

   CLEAR_OBJECT(*this);

   f.seek(long(n)*sizeof(aka));

   if(f.read(this,sizeof(aka)) != sizeof(aka))
   {
      CLEAR_OBJECT(*this);

      return -1;
   }
   return 0;
}

/* PB-X: pbxcfg renumbers the areas when an address is deleted, and a node keeps
   the area it is in in memory: the number comes from the file, not from ma */
int
aka::ofArea(const _MsgArea& ma)
{
   CLEAR_OBJECT(*this);

   _MsgArea now;
   File f;

   if(ma.areaNum < 1 || !f.open(FN_MSGAREAS_PRO,fmode_read)) return -1;

   f.seek(long(ma.areaNum-1) * sizeof(_MsgArea));

   if(f.read(&now,sizeof(now)) != sizeof(now) || now.aka == PBX_NO_AKA) return -1;

   return read(now.aka);
}

