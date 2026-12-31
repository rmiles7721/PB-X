#pragma once
/* PB-X: libarchive asks for zlib; miniz has the calls it uses */
#include "miniz.h"
#define z_stream mz_stream
#define inflateInit2 mz_inflateInit2
#define inflateReset mz_inflateReset
#define inflate mz_inflate
#define inflateEnd mz_inflateEnd
#define inflateInit mz_inflateInit
#define Z_OK MZ_OK
#define Z_STREAM_END MZ_STREAM_END
#define Z_NO_FLUSH MZ_NO_FLUSH
#define Z_SYNC_FLUSH MZ_SYNC_FLUSH
#define Z_MEM_ERROR MZ_MEM_ERROR
#define Z_VERSION_ERROR MZ_VERSION_ERROR
#define Z_BUF_ERROR MZ_BUF_ERROR
#define Z_DATA_ERROR MZ_DATA_ERROR
#define Z_STREAM_ERROR MZ_STREAM_ERROR
#define Z_NEED_DICT MZ_NEED_DICT
#define ZLIB_VERSION MZ_VERSION
#define Bytef unsigned char
#define uInt unsigned int
#define uLong unsigned long
static inline unsigned long pbx_crc32(unsigned long c, const void *p, unsigned n) { return (unsigned long)mz_crc32(c, (const unsigned char *)p, n); }
#define crc32 pbx_crc32
