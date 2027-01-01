/* audio.c - the decoders behind the sound library (src/bbs/pbx_soundconv.cpp) */
#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis.c"
