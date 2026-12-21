/*
 * Squish MSGAPI on-disk structures must match the published Squish
 * format on every compiler.  These sizes come from the Squish/FTS
 * specifications; if one of them changes the build fails here.
 */
#define MSGAPI_HANDLERS     /* use api_sq.h's own struct _msgh */
#include <stdio.h>
#include "prog.h"
#include "old_msg.h"
#include "msgapi.h"
#include "api_sq.h"

_Static_assert(sizeof(struct _stamp)  ==   4, "SCOMBO date stamp must be 4 bytes");
_Static_assert(sizeof(NETADDR)        ==   8, "NETADDR must be 8 bytes");
_Static_assert(sizeof(XMSG)           == 238, "XMSG must be 238 bytes");
_Static_assert(sizeof(SQHDR)          ==  28, "SQHDR must be 28 bytes");
_Static_assert(sizeof(SQIDX)          ==  12, "SQIDX must be 12 bytes");
_Static_assert(sizeof(struct _sqbase) == 256, "SQBASE must be 256 bytes");
_Static_assert(sizeof(struct _omsg)   == 190, "FTS-0001 *.MSG header must be 190 bytes");

int pbx_squish_layout_ok = 1;
