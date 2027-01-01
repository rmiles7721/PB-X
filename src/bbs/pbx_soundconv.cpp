/*
 * pbx_soundconv.cpp - PB-X: a sound file made small enough to send to a
 * caller's terminal (the sound library, menu function 104)
 *
 * A film sound is 24 bits and 48000 Hz: five megabytes, and the web terminal
 * doesn't take it.  WAV, MP3 and Ogg Vorbis are read, mixed to mono and
 * brought down to 22050 Hz; each new sample is the average of the old ones
 * it stands for.  Only as much is read as is sent.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "pbx_soundconv.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "dr_wav.h"
#include "dr_mp3.h"
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

static std::string
ending(const std::string& n)
{
   size_t p = n.find_last_of('.');
   std::string e = p == std::string::npos ? "" : n.substr(p + 1);
   for(char& c : e) c = char(tolower((unsigned char)c));
   return e;
}

bool pbx_sound_plays(const std::string& n) { std::string e = ending(n); return e == "wav" || e == "mp3" || e == "ogg"; }
bool pbx_sound_file(const std::string& n)
{
   if(pbx_sound_plays(n)) return true;
   std::string e = ending(n);
   for(const char *k : { "flac", "opus", "aif", "aiff", "voc", "au", "mid", "m4a" }) if(e == k) return true;
   return false;
}

namespace {
/* one of the three readers: frames of float samples */
struct Reader
{
   drwav w; drmp3 m; stb_vorbis *v = nullptr;
   char kind = 0;
   int channels = 0, rate = 0;
   double length = 0;                         /* seconds, 0 = not known */
   bool open(const std::string& path)
   {
      std::string e = ending(path);
      if(e == "wav" && drwav_init_file(&w, path.c_str(), nullptr))
      {
         kind = 'w'; channels = w.channels; rate = int(w.sampleRate);
         if(rate > 0) length = double(w.totalPCMFrameCount) / rate;
      }
      else if(e == "mp3" && drmp3_init_file(&m, path.c_str(), nullptr)) { kind = 'm'; channels = int(m.channels); rate = int(m.sampleRate); }
      else if(e == "ogg" && (v = stb_vorbis_open_filename(path.c_str(), nullptr, nullptr)) != nullptr)
      {
         stb_vorbis_info i = stb_vorbis_get_info(v);
         kind = 'v'; channels = i.channels; rate = int(i.sample_rate);
         length = stb_vorbis_stream_length_in_seconds(v);
      }
      return kind && channels > 0 && channels <= 32 && rate >= 1000 && rate <= 768000;
   }
   size_t read(float *to, size_t frames)
   {
      if(kind == 'w') return size_t(drwav_read_pcm_frames_f32(&w, frames, to));
      if(kind == 'm') return size_t(drmp3_read_pcm_frames_f32(&m, frames, to));
      return size_t(stb_vorbis_get_samples_float_interleaved(v, channels, to, int(frames) * channels));
   }
   ~Reader()
   {
      if(kind == 'w') drwav_uninit(&w);
      if(kind == 'm') drmp3_uninit(&m);
      if(v) stb_vorbis_close(v);
   }
};
}

/* the texts a WAV file carries: "bext" (broadcast), LIST INFO ICMT, INAM */
static std::string
wav_comment(const std::string& path)
{
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return "";
   std::string bext, cmt, nam;
   unsigned char h[12];
   auto u32 = [](const unsigned char *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; };
   auto clean = [](std::string s)
   {
      s = s.substr(0, s.find('\0'));
      for(char& c : s) if((unsigned char)c < 32) c = ' ';
      size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
      return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
   };
   if(fread(h, 1, 12, f) == 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4))
      for(int n = 0; n < 40 && fread(h, 1, 8, f) == 8; n++)
      {
         uint32_t len = u32(h + 4);
         long at = ftell(f);
         if(len > 0x7FFFFFF0u) break;
         bool isBext = !memcmp(h, "bext", 4), isList = !memcmp(h, "LIST", 4);
         if(isBext || isList)
         {
            std::string d(std::min<uint32_t>(len, isBext ? 256 : 65536), '\0');
            d.resize(fread(&d[0], 1, d.size(), f));
            if(isBext) bext = clean(d);
            else if(d.compare(0, 4, "INFO") == 0)
               for(size_t p = 4; p + 8 <= d.size();)
               {
                  uint32_t k = u32((const unsigned char *)d.data() + p + 4);
                  if(k > d.size()) break;
                  std::string t = clean(d.substr(p + 8, k));
                  if(d.compare(p, 4, "ICMT") == 0) cmt = t;
                  if(d.compare(p, 4, "INAM") == 0) nam = t;
                  p += 8 + k + (k & 1);
               }
         }
         if(fseek(f, at + long(len) + long(len & 1), SEEK_SET)) break;
      }
   fclose(f);
   return !bext.empty() ? bext : !cmt.empty() ? cmt : nam;
}

bool
pbx_sound_info(const std::string& path, PbxSoundInfo& i)
{
   Reader r;
   if(!r.open(path)) return false;
   i.seconds = r.length; i.rate = r.rate; i.channels = r.channels;
   if(r.kind == 'w') { i.bits = r.w.bitsPerSample; i.comment = wav_comment(path); }
   return true;
}

bool
pbx_sound_preview(const std::string& path, int maxSeconds, std::string& wav, double& seconds, bool& whole)
{
   Reader r;
   if(!r.open(path)) return false;
   const int rate = std::min(r.rate, 22050);
   const size_t most = size_t(rate) * size_t(std::max(1, maxSeconds));
   const double step = double(r.rate) / rate;
   std::vector<float> in(4096 * size_t(r.channels));
   std::vector<int16_t> out;
   double sum = 0, next = step;               /* the source frame where the next new sample is complete */
   long long pos = 0;
   int have = 0;
   whole = true;
   for(size_t n; out.size() <= most && (n = r.read(in.data(), 4096)) > 0;)
      for(size_t k = 0; k < n; k++)
      {
         double s = 0;
         for(int c = 0; c < r.channels; c++) s += double(in[k * size_t(r.channels) + size_t(c)]);
         sum += s / r.channels; have++; pos++;
         if(double(pos) + 1e-9 < next) continue;
         double v = std::isfinite(sum) ? sum / have : 0;
         out.push_back(int16_t(std::lround(std::max(-1.0, std::min(1.0, v)) * 32767)));
         sum = 0; have = 0; next += step;
      }
   if(out.empty()) return false;
   if(out.size() > most)                      /* cut: faded out, a sudden end clicks */
   {
      whole = false;
      out.resize(most);
      size_t f = std::min(out.size(), size_t(rate / 4));
      for(size_t k = 0; k < f; k++) { int16_t& s = out[out.size() - 1 - k]; s = int16_t(double(s) * double(k) / double(f)); }
   }
   seconds = double(out.size()) / rate;
   const uint32_t bytes = uint32_t(out.size() * 2);
   auto put = [&](uint32_t v, int n) { while(n--) { wav += char(v & 255); v >>= 8; } };
   wav.clear();
   wav.reserve(44 + bytes);
   wav += "RIFF"; put(36 + bytes, 4); wav += "WAVEfmt ";
   put(16, 4); put(1, 2); put(1, 2); put(uint32_t(rate), 4); put(uint32_t(rate * 2), 4); put(2, 2); put(16, 2);
   wav += "data"; put(bytes, 4);
   for(int16_t s : out) put(uint16_t(s), 2);
   return true;
}
