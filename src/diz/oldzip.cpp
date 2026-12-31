/*
 * oldzip.cpp - see oldzip.hpp.  Copyright (C) 2026 PB-X contributors.  GPL 3.
 *
 * The input is a stranger's file: every read, table index and copy is checked,
 * and each step of a loop either takes input or writes output.
 */
#include <algorithm>
#include <vector>
#include "miniz.h"
#include "oldzip.hpp"

namespace {
struct Bits                                                /* the lowest bit of a byte comes first */
{
   const std::string& s;
   size_t at = 0;                                          /* in bits */
   bool bad = false;                                       /* it wanted more than there is */
   explicit Bits(const std::string& t) : s(t) {}
   unsigned get(unsigned n)
   {
      unsigned v = 0;
      for(unsigned i = 0; i < n; i++, at++)
      {
         if(at / 8 >= s.size()) { bad = true; return 0; }
         v |= ((unsigned char)s[at / 8] >> (at % 8) & 1u) << i;
      }
      return v;
   }
};

/* n bytes from dist back; before the beginning there are zeros */
void
copy(std::string& out, size_t dist, size_t n, size_t want)
{
   for(; n && out.size() < want; n--) out += dist <= out.size() ? out[out.size() - dist] : '\0';
}

/* ---------------------------------------------------------------- Shrink */
/* LZW with codes of 9 to 13 bits; code 256 makes them longer or frees the codes nothing is built on */
bool
unshrink(Bits& in, size_t want, std::string& out)
{
   enum { CODES = 8192, NONE = -1, FREE = -2 };
   std::vector<int> parent(CODES, FREE);
   std::vector<char> value(CODES);
   for(int i = 0; i < 256; i++) { parent[i] = NONE; value[i] = char(i); }
   unsigned width = 9;
   int last = 256;                                         /* the code given out last */
   if(!want) return true;
   int old = int(in.get(width));
   if(in.bad || old > 255) return false;
   char first = char(old);
   out += first;
   std::string piece;
   while(out.size() < want)
   {
      int code = int(in.get(width));
      if(in.bad) return false;
      if(code == 256)
      {
         unsigned what = in.get(width);
         if(in.bad) return false;
         if(what == 1) { if(++width > 13) return false; }
         else if(what == 2)
         {
            std::vector<bool> used(CODES);
            for(int i = 257; i < CODES; i++) if(parent[i] > 256) used[size_t(parent[i])] = true;
            for(int i = 257; i < CODES; i++) if(!used[size_t(i)]) parent[i] = FREE;
            last = 256;
         }
         else return false;
         continue;
      }
      piece.clear();
      int c = code;
      if(parent[c] == FREE) { piece += first; c = old; }   /* the code that is made just now */
      while(c >= 0 && parent[c] != FREE && piece.size() <= CODES) { piece += value[c]; c = parent[c]; }
      if(c != NONE) return false;                          /* a code nobody made, or a circle */
      first = piece.back();
      std::reverse(piece.begin(), piece.end());
      out += piece;
      do last++; while(last < CODES && parent[last] != FREE);
      if(last < CODES) { parent[last] = old; value[last] = first; }
      else last = CODES - 1;
      old = code;
   }
   out.resize(want);
   return true;
}

/* ---------------------------------------------------------------- Reduce */
/* for each letter the letters that often follow it, and on top of that repeats */
bool
unreduce(Bits& in, int factor, size_t want, std::string& out)
{
   std::vector<std::string> next(256);
   for(int i = 255; i >= 0; i--)
   {
      size_t n = in.get(6);
      if(n > 32) return false;
      for(size_t k = 0; k < n; k++) next[size_t(i)] += char(in.get(8));
   }
   const unsigned lens = 0xFFu >> factor;
   unsigned last = 0, v = 0, len = 0;
   int state = 0;
   while(out.size() < want)
   {
      const std::string& f = next[last];
      unsigned c;
      if(f.empty() || in.get(1)) c = in.get(8);
      else
      {
         unsigned b = 1;
         while((1u << b) < f.size()) b++;
         size_t i = in.get(b);
         if(i >= f.size()) return false;
         c = (unsigned char)f[i];
      }
      if(in.bad) return false;
      last = c;
      switch(state)
      {
         case 0: if(c == 144) state = 1; else out += char(c); break;
         case 1:
            if(!c) { out += char(144); state = 0; break; }
            v = c;
            len = v & lens;
            state = len == lens ? 2 : 3;
            break;
         case 2: len += c; state = 3; break;
         default: copy(out, ((v >> (8 - factor)) << 8) + c + 1, len + 3, want); state = 0;
      }
   }
   return true;
}

/* --------------------------------------------------------------- Implode */
/* a tree of Shannon and Fano: the shortest codes have the highest numbers */
struct Tree
{
   std::vector<int> value;                                 /* sorted by the length of their codes */
   unsigned first[17] = {}, count[17] = {}, end[17] = {};

   bool read(Bits& in, size_t n)
   {
      std::vector<unsigned> len;
      for(unsigned k = in.get(8) + 1; k; k--)
      {
         unsigned b = in.get(8);
         len.insert(len.end(), (b >> 4) + 1, (b & 15) + 1);
         if(in.bad || len.size() > n) return false;
      }
      if(len.size() != n) return false;
      for(unsigned l = 1; l < 17; l++)
      {
         for(size_t i = 0; i < n; i++) if(len[i] == l) { value.push_back(int(i)); count[l]++; }
         end[l] = unsigned(value.size());
      }
      unsigned code = 0;                                   /* as if all had 16 bits */
      for(unsigned l = 16; l; l--)
      {
         first[l] = code >> (16 - l);
         if(code & ((1u << (16 - l)) - 1)) return false;
         code += count[l] << (16 - l);
         if(code > 65536) return false;
      }
      return true;
   }
   int get(Bits& in) const
   {
      unsigned code = 0;
      for(unsigned l = 1; l < 17; l++)
      {
         code = code << 1 | in.get(1);
         if(in.bad) return -1;
         if(code >= first[l] && code - first[l] < count[l]) return value[end[l] - 1 - (code - first[l])];
      }
      return -1;
   }
};

bool
explode(Bits& in, unsigned flags, unsigned shortest, size_t want, std::string& out)
{
   const unsigned low = flags & 2 ? 7 : 6;                 /* a window of 8 or 4 KB */
   Tree letters, lengths, places;
   if((flags & 4 && !letters.read(in, 256)) || !lengths.read(in, 64) || !places.read(in, 64)) return false;
   while(out.size() < want)
   {
      if(in.get(1))
      {
         int c = flags & 4 ? letters.get(in) : int(in.get(8));
         if(in.bad || c < 0) return false;
         out += char(c);
         continue;
      }
      unsigned d = in.get(low);
      int high = places.get(in), len = lengths.get(in);
      if(high < 0 || len < 0) return false;
      unsigned n = unsigned(len) + shortest;
      if(len == 63) n += in.get(8);
      if(in.bad) return false;
      copy(out, (size_t(high) << low) + d + 1, n, want);
   }
   return true;
}
}

bool
pbx_unzip_old(int method, unsigned flags, const std::string& packed, size_t size, uint32_t crc, size_t most, std::string& out)
{
   const size_t want = std::min(size, most);
   /* PKZIP 1.01 took the shortest repeat from the size of the window, not from the number of trees */
   const bool two = method == 6 && !(flags & 2) != !(flags & 4);
   for(int turn = 0; turn < (two ? 2 : 1); turn++)
   {
      Bits in(packed);
      out.clear();
      bool ok = false;
      if(method == 1) ok = unshrink(in, want, out);
      else if(method >= 2 && method <= 5) ok = unreduce(in, method - 1, want, out);
      else if(method == 6) ok = explode(in, flags, flags & (turn ? 2 : 4) ? 3 : 2, want, out);
      if(ok && (want < size || mz_crc32(MZ_CRC32_INIT, (const unsigned char *)out.data(), out.size()) == crc)) return true;
   }
   out.clear();
   return false;
}
