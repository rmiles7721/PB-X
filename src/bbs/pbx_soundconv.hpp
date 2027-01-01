/* pbx_soundconv.hpp - PB-X: sound files for a caller's terminal (pbx_soundconv.cpp) */
#pragma once
#include <string>

struct PbxSoundInfo
{
   double seconds = 0;                        /* 0 = not known without reading it all (MP3) */
   int rate = 0, channels = 0, bits = 0;
   std::string comment;                       /* what the file says it is (WAV: description, comment or title) */
};

bool pbx_sound_plays(const std::string& name);             /* by its ending: a kind that can be played */
bool pbx_sound_file(const std::string& name);              /* ... or a sound at all */
bool pbx_sound_info(const std::string& path, PbxSoundInfo& i);
/* the first maxSeconds as a small WAV (16 bit, mono, 22050 Hz or less), which every terminal with sound takes.
   false: can't be read.  whole: nothing was cut off */
bool pbx_sound_preview(const std::string& path, int maxSeconds, std::string& wav, double& seconds, bool& whole);
