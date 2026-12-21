/*
 * sqcompat.c - PB-X replacements for the MSGAPI assembler routines
 *
 * SQASM.ASM (farread, farwrite) and FLUSHA.ASM (flush_handle2) called
 * DOS directly through INT 21h.  On 32/64-bit systems the C runtime does
 * the same job.  (shareloaded() is a macro returning TRUE off DOS.)
 */
#include <stdio.h>
#include "pbx_platform.h"

#if defined(PBX_WINDOWS)
  #include <io.h>
  #define pbx_fsync(fd) _commit(fd)
#else
  #include <unistd.h>
  #define pbx_fsync(fd) fsync(fd)
#endif

#include "prog.h"
#include "msgapi.h"

sword far pascal farread(sword handle, byte far *buf, word len)
{
    return (sword)read(handle, buf, len);
}

sword far pascal farwrite(sword handle, byte far *buf, word len)
{
    return (sword)write(handle, buf, len);
}

void pascal far flush_handle2(int fh)
{
    pbx_fsync(fh);
}
