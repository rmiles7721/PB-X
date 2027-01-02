/*
 * pbx_sixel.cpp - PB-X: a picture that lies over a text screen, with holes for the words, as Sixel (pbx_hd.cpp)
 *
 * Reading, scaling and the choice of colours are the HA add-on's.  Its file is taken in whole, as it is: the add-on is
 * a package of its own with this source in it, and doesn't get a new version for something only PB-X needs.
 *
 * Copyright (C) 2027 PB-X contributors.  GPL 3.
 */
#include "../addons/haview/sixel.cpp"
#include "pbx_sixel.hpp"

namespace
{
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

std::string sixel_over(const std::string& file, int cols, int rows, int cellW, int cellH, const std::vector<bool>& hole, int colors)
{
   int sw = 0, sh = 0, comp = 0, last = 0;
   if(cols < 1 || rows < 1 || cellW < 1 || cellH < 1 || hole.size() != size_t(cols) * size_t(rows) || double(cols * cellW) * (rows * cellH) > 2.5e7) return "";
   for(size_t i = 0; i < hole.size(); i++) if(!hole[i]) last = int(i) / cols + 1;
   if(!last) return "";
   if(file.size() > 32u << 20) return "";
   const unsigned char *f = reinterpret_cast<const unsigned char *>(file.data());
   if(!stbi_info_from_memory(f, int(file.size()), &sw, &sh, &comp) || sw < 1 || sh < 1 || double(sw) * sh > 2.5e7) return "";
   unsigned char *p = stbi_load_from_memory(f, int(file.size()), &sw, &sh, &comp, 4);
   if(!p) return "";
   const int w = cols * cellW, h = last * cellH;
   std::vector<Pix> im = scale(p, sw, sh, w, rows * cellH, 0);
   stbi_image_free(p);
   im.resize(size_t(w) * size_t(h));
   std::vector<char> see(im.size());
   for(int y = 0; y < h; y++) for(int x = 0; x < w; x++) see[size_t(y) * size_t(w) + size_t(x)] = !hole[size_t(y / cellH) * size_t(cols) + size_t(x / cellW)];
   return encode(im, w, h, colors, see);
}
