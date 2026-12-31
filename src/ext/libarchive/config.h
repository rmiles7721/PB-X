/* PB-X: the config.h that libarchive's own CMake made for each system, without
   any library or program it could have found there; what PB-X gives it is below */
#ifdef _WIN32
#include "config_windows.h"
#else
#include "config_linux.h"
#endif
#define HAVE_ZLIB_H 1            /* zlib.h here = miniz */
#define HAVE_LIBZ 1
#define HAVE_BZLIB_H 1
#define HAVE_LIBBZ2 1
#define HAVE_LZMA_H 1
#define HAVE_LIBLZMA 1
