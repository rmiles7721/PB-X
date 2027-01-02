/*
 * sixel.cpp - see sixel.hpp.  Reading the files: stb_image (src/ext/stb).
 * Copyright (C) 2027 PB-X contributors.  GPL 3.
 */
#include "sixel.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS 8192
#if defined(__GNUC__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wunused-function"
#  if defined(__i386__) && !defined(__SSE2__)
#    define STBI_NO_SIMD
#  endif
#endif
#include "stb_image.h"
#if defined(__GNUC__)
#  pragma GCC diagnostic pop
#endif

namespace {
struct Pix { float c[3]; };

/* each new pixel = the mean of the part of the old picture it covers, or between four when it grows */
std::vector<Pix> scale(const unsigned char *p, int sw, int sh, int w, int h, unsigned back)
{
   const float bg[3] = { float(back >> 16 & 255), float(back >> 8 & 255), float(back & 255) };
   auto axis = [](int from, int to)                                        /* for each new place: first old one, weights */
   {
      std::vector<std::pair<int, std::vector<float>>> v;
      const double f = double(from) / to;
      for(int i = 0; i < to; i++)
      {
         std::vector<float> wt; int first;
         if(f > 1)
         {
            const double a = i * f, b = std::min<double>(from, a + f);
            first = int(a);
            for(int k = first; k < from && k < b; k++) wt.push_back(float(std::min<double>(k + 1, b) - std::max<double>(k, a)));
         }
         else
         {
            const double a = std::max(0.0, std::min<double>(from - 1, (i + 0.5) * f - 0.5));
            first = int(a);
            wt.push_back(float(1 - (a - first)));
            if(first + 1 < from) wt.push_back(float(a - first));
         }
         float s = 0; for(float x : wt) s += x;
         if(s <= 0) { wt.assign(1, 1.0f); s = 1; }
         for(float& x : wt) x /= s;
         v.push_back({ std::min(first, from - 1), wt });
      }
      return v;
   };
   const auto X = axis(sw, w), Y = axis(sh, h);
   std::vector<Pix> out(size_t(w) * size_t(h)), line(static_cast<size_t>(w));
   for(int y = 0; y < h; y++)
   {
      Pix *o = &out[size_t(y) * size_t(w)];
      for(size_t k = 0; k < Y[size_t(y)].second.size(); k++)
      {
         const unsigned char *r = p + (size_t(Y[size_t(y)].first) + k) * size_t(sw) * 4;
         const float wy = Y[size_t(y)].second[k];
         for(int x = 0; x < w; x++)
         {
            const auto& c = X[size_t(x)];
            for(size_t j = 0; j < c.second.size(); j++)
            {
               const unsigned char *q = r + (size_t(c.first) + j) * 4;
               const float a = q[3] / 255.0f, t = wy * c.second[j];
               for(int i = 0; i < 3; i++) o[x].c[i] += t * (q[i] * a + bg[i] * (1 - a));
            }
         }
      }
   }
   return out;
}

/* median cut over 32768 colours */
struct Palette
{
   struct Bin { int n = 0; double s[3] = { 0, 0, 0 }; };
   std::vector<Bin> bins;
   std::vector<std::array<int, 3>> col;
   std::vector<short> near;
   static int key(int r, int g, int b) { return (r >> 3) << 10 | (g >> 3) << 5 | b >> 3; }

   Palette(const std::vector<Pix>& im, int most) : bins(32768), near(32768, -1)
   {
      for(auto& p : im)
      {
         Bin& b = bins[size_t(key(int(p.c[0]), int(p.c[1]), int(p.c[2])))];
         b.n++; for(int i = 0; i < 3; i++) b.s[i] += p.c[i];
      }
      std::vector<int> all;
      for(int i = 0; i < 32768; i++) if(bins[size_t(i)].n) all.push_back(i);
      struct Box { size_t a, e; double err; int axis; };
      auto part = [](int k, int ax) { return k >> (10 - 5 * ax) & 31; };
      auto make = [&](size_t a, size_t e)
      {
         Box b { a, e, 0, 0 };
         for(int ax = 0; ax < 3; ax++)
         {
            double n = 0, s = 0, q = 0;
            for(size_t i = a; i < e; i++) { const double c = bins[size_t(all[i])].n, v = part(all[i], ax); n += c; s += c * v; q += c * v * v; }
            const double er = (q - s * s / n) * (ax == 1 ? 1.4 : ax == 2 ? 0.7 : 1);
            if(er > b.err) { b.err = er; b.axis = ax; }
         }
         return b;
      };
      std::vector<Box> box;
      if(!all.empty()) box.push_back(make(0, all.size()));
      while(int(box.size()) < most)
      {
         auto it = std::max_element(box.begin(), box.end(), [](const Box& x, const Box& y) { return x.err < y.err; });
         if(it == box.end() || it->err < 0.01 || it->e - it->a < 2) break;
         Box b = *it;
         std::sort(all.begin() + long(b.a), all.begin() + long(b.e), [&](int x, int y) { return part(x, b.axis) < part(y, b.axis); });
         double n = 0, s = 0;
         for(size_t i = b.a; i < b.e; i++) { n += bins[size_t(all[i])].n; s += double(bins[size_t(all[i])].n) * part(all[i], b.axis); }
         size_t m = b.a + 1;                                              /* cut at the mean */
         while(m < b.e - 1 && part(all[m], b.axis) <= s / n) m++;
         *it = make(b.a, m);
         box.push_back(make(m, b.e));
      }
      for(auto& b : box)
      {
         double n = 0, s[3] = { 0, 0, 0 };
         for(size_t i = b.a; i < b.e; i++) { const Bin& q = bins[size_t(all[i])]; n += q.n; for(int k = 0; k < 3; k++) s[k] += q.s[k]; }
         col.push_back({ { int(s[0] / n + .5), int(s[1] / n + .5), int(s[2] / n + .5) } });
      }
   }
   int find(int r, int g, int b)
   {
      short& k = near[size_t(key(r, g, b))];
      if(k >= 0) return k;
      r = (r & ~7) + 4; g = (g & ~7) + 4; b = (b & ~7) + 4;
      int best = 1 << 30;
      for(size_t i = 0; i < col.size(); i++)
      {
         const int dr = col[i][0] - r, dg = col[i][1] - g, db = col[i][2] - b, d = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
         if(d < best) { best = d; k = short(i); }
      }
      return k;
   }
};

/* a JPEG or PNG: 4 bytes for every pixel, to be given to stbi_image_free(); nullptr = not a picture */
unsigned char *read_picture(const std::string& file, int& sw, int& sh)
{
   int n = 0;
   if(file.size() > 32u << 20) return nullptr;
   const unsigned char *f = reinterpret_cast<const unsigned char *>(file.data());
   if(!stbi_info_from_memory(f, int(file.size()), &sw, &sh, &n) || sw < 1 || sh < 1 || double(sw) * sh > 2.5e7) return nullptr;
   return stbi_load_from_memory(f, int(file.size()), &sw, &sh, &n, 4);
}

/* see: which pixels are drawn, empty = all */
std::string encode(std::vector<Pix>& im, int w, int h, int colors, const std::vector<char>& see)
{
   std::vector<Pix> some;
   for(size_t i = 0; i < see.size(); i++) if(see[i]) some.push_back(im[i]);
   if(!see.empty() && some.empty()) return "";
   Palette pal(see.empty() ? im : some, std::max(2, std::min(256, colors)));
   auto drawn = [&](int x, int y) { return see.empty() || see[size_t(y) * size_t(w) + size_t(x)]; };

   /* half-strength error diffusion: no bands in a sky, and not twice the bytes */
   std::vector<unsigned char> ix(im.size());
   const float K = 0.5f;
   for(int y = 0; y < h; y++) for(int x = 0; x < w; x++)
   {
      if(!drawn(x, y)) continue;
      Pix& q = im[size_t(y) * size_t(w) + size_t(x)];
      int c[3]; for(int i = 0; i < 3; i++) c[i] = std::max(0, std::min(255, int(q.c[i] + .5f)));
      const int k = pal.find(c[0], c[1], c[2]);
      ix[size_t(y) * size_t(w) + size_t(x)] = static_cast<unsigned char>(k);
      for(int i = 0; i < 3; i++)
      {
         const float e = (float(c[i]) - float(pal.col[size_t(k)][size_t(i)])) * K / 16;
         if(x + 1 < w) (&q)[1].c[i] += e * 7;
         if(y + 1 < h) { Pix *d = &q + w; if(x) d[-1].c[i] += e * 3; d[0].c[i] += e * 5; if(x + 1 < w) d[1].c[i] += e; }
      }
   }
   std::string o = "\x1bP0;1;0q\"1;1;" + std::to_string(w) + ";" + std::to_string(h);
   for(size_t i = 0; i < pal.col.size(); i++)
   {
      o += "#" + std::to_string(i) + ";2";
      for(int k = 0; k < 3; k++) o += ";" + std::to_string((pal.col[i][size_t(k)] * 100 + 127) / 255);
   }
   std::vector<std::vector<unsigned char>> bits(pal.col.size());
   for(int y = 0; y < h; y += 6)
   {
      std::vector<int> used;
      for(int k = 0; k < 6 && y + k < h; k++) for(int x = 0; x < w; x++)
      {
         if(!drawn(x, y + k)) continue;
         const size_t c = ix[size_t(y + k) * size_t(w) + size_t(x)];
         if(bits[c].empty()) { bits[c].assign(size_t(w), 0); used.push_back(int(c)); }
         bits[c][size_t(x)] |= static_cast<unsigned char>(1 << k);
      }
      bool first = true;
      for(int c : used)
      {
         auto& b = bits[size_t(c)];
         if(!first) o += '$';
         first = false;
         o += "#" + std::to_string(c);
         int end = w; while(end && !b[size_t(end - 1)]) end--;
         for(int x = 0; x < end; )
         {
            int r = x; while(r < end && b[size_t(r)] == b[size_t(x)]) r++;
            const char ch = char(63 + b[size_t(x)]);
            if(r - x > 3) o += "!" + std::to_string(r - x) + ch; else o.append(size_t(r - x), ch);
            x = r;
         }
         b.clear();
      }
      o += '-';
   }
   o.pop_back();                                                           /* no new line after the last one */
   return o + "\x1b\\";
}
}

std::string sixel_from(const std::string& file, int maxW, int maxH, int colors, int& w, int& h, unsigned back)
{
   int sw = 0, sh = 0;
   w = h = 0;
   if(maxW < 8 || maxH < 8) return "";
   unsigned char *p = read_picture(file, sw, sh);
   if(!p) return "";
   const double z = std::min({ double(maxW) / sw, double(maxH) / sh, 2.0 });
   w = std::max(1, std::min(maxW, int(sw * z + .5))); h = std::max(1, std::min(maxH, int(sh * z + .5)));
   std::vector<Pix> im = scale(p, sw, sh, w, h, back);
   stbi_image_free(p);
   return encode(im, w, h, colors, {});
}

std::string sixel_over(const std::string& file, int cols, int rows, int cellW, int cellH, const std::vector<bool>& hole, int colors)
{
   int sw = 0, sh = 0, last = 0;
   if(cols < 1 || rows < 1 || cellW < 1 || cellH < 1 || hole.size() != size_t(cols) * size_t(rows) || double(cols * cellW) * (rows * cellH) > 2.5e7) return "";
   for(size_t i = 0; i < hole.size(); i++) if(!hole[i]) last = int(i) / cols + 1;
   if(!last) return "";
   unsigned char *p = read_picture(file, sw, sh);
   if(!p) return "";
   const int w = cols * cellW, h = last * cellH;
   std::vector<Pix> im = scale(p, sw, sh, w, rows * cellH, 0);
   stbi_image_free(p);
   im.resize(size_t(w) * size_t(h));
   std::vector<char> see(im.size());
   for(int y = 0; y < h; y++) for(int x = 0; x < w; x++) see[size_t(y) * size_t(w) + size_t(x)] = !hole[size_t(y / cellH) * size_t(cols) + size_t(x / cellW)];
   return encode(im, w, h, colors, see);
}
