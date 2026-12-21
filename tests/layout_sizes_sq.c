/*
 * Squish and *.MSG on-disk record sizes must match the published Squish
 * format and FTS-0001.  Husky SMAPI reads and writes these records field
 * by field (structrw.c) using the sizes below; if one of them changes
 * the build fails here.
 */
#include <stdio.h>
#include <huskylib/compiler.h>
#define MSGAPI_HANDLERS
#define MSGAPI_NO_OLD_TYPES
#include <huskylib/huskylib.h>
#include "old_msg.h"
#include "msgapi.h"
#include "api_sq.h"

_Static_assert(XMSG_SIZE   == 238, "Squish XMSG must be 238 bytes on disk");
_Static_assert(SQHDR_SIZE  ==  28, "SQHDR must be 28 bytes");
_Static_assert(SQIDX_SIZE  ==  12, "SQIDX must be 12 bytes");
_Static_assert(SQBASE_SIZE == 256, "SQBASE must be 256 bytes");
_Static_assert(OMSG_SIZE   == 190, "FTS-0001 *.MSG header must be 190 bytes");

int pbx_squish_layout_ok = 1;
