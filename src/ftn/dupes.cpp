/*
 * dupes.cpp - the dupe database FTN\DUPES.DAT (docs/FTN.md, Duplicates):
 * for pbxtoss, and for pbximport, which puts Mystic's old mail in it
 */
#include "tosser.hpp"
#include <cctype>
#include <cstdio>
#include <ctime>

/* ------------------------------------------------------------- dupes */

struct Fnv
{
   uint64_t h = 1469598103934665603ULL;
   void operator()(const std::string& s)
   {
      for(unsigned char c : s) { h ^= c; h *= 1099511628211ULL; }
      h ^= 0xFF; h *= 1099511628211ULL;
   }
};

static std::string
dupe_up(std::string t)
{
   for(char& c : t) c = char(toupper((unsigned char)c));
   return t;
}

uint64_t
ftn_dupe_text_hash(const std::string& tag, const FtnMsg& m)
{
   Fnv mix;
   mix(dupe_up(tag)); mix("TEXT");
   mix(m.from); mix(m.to); mix(m.subj); mix(m.date);
   for(std::string l : m.body)                          /* what systems on the way change: blanks, tear line */
   {
      while(!l.empty() && isspace((unsigned char)l.back())) l.pop_back();
      if(!l.empty() && l != "---" && l.compare(0, 4, "--- ") != 0) mix(l);
   }
   return mix.h;
}

uint64_t
ftn_dupe_hash(const std::string& tag, const FtnMsg& m)
{
   std::string id = m.kludge("MSGID");
   if(id.empty()) return ftn_dupe_text_hash(tag, m);      /* FTS-0009 says to use one; some old software doesn't */
   Fnv mix;
   mix(dupe_up(tag));
   mix("MSGID"); mix(id);
   if(tag.empty())
   {
      /* netmail: one MSGID can go to several people, and robots use one for all parts of an answer */
      mix(m.dest.str(false, true)); mix(m.to); mix(std::to_string(ftn_dupe_text_hash(tag, m)));
   }
   return mix.h;
}

bool
FtnDupes::load(const std::string& p, int days)
{
   all.clear();
   if(f) { fclose(f); f = nullptr; }
   uint32_t cut = uint32_t(time(NULL)) - uint32_t(days > 0 ? days : 365) * 86400u;
   std::string keep;
   bool rewrite = false;
   if(FILE *r = fopen(p.c_str(), "rb"))
   {
      unsigned char b[12];
      size_t n;
      while((n = fread(b, 1, 12, r)) == 12)
      {
         uint64_t h = 0;
         for(int i = 7; i >= 0; i--) h = h << 8 | b[i];
         uint32_t t = b[8] | b[9] << 8 | b[10] << 16 | uint32_t(b[11]) << 24;
         if(t < cut) { rewrite = true; continue; }
         all.insert(h);
         keep.append((char *)b, 12);
      }
      if(n) rewrite = true;                              /* a record that was cut off: what comes after it would be misread */
      fclose(r);
   }
   if(rewrite)
   {
      std::string tmp = p + ".new";
      if(FILE *o = fopen(tmp.c_str(), "wb"))
      {
         bool ok = fwrite(keep.data(), 1, keep.size(), o) == keep.size();
         if(fclose(o) == 0 && ok) { remove(p.c_str()); if(rename(tmp.c_str(), p.c_str()) != 0) return false; }
         else { remove(tmp.c_str()); return false; }
      }
      else return false;
   }
   f = fopen(p.c_str(), "ab");
   return f != nullptr;
}

bool
FtnDupes::add(uint64_t h)
{
   if(!all.insert(h).second) return true;
   uint32_t t = uint32_t(time(NULL));
   unsigned char b[12];
   for(int i = 0; i < 8; i++) b[i] = uint8_t(h >> (8 * i));
   for(int i = 0; i < 4; i++) b[8 + i] = uint8_t(t >> (8 * i));
   return f && fwrite(b, 1, 12, f) == 12 && fflush(f) == 0;
}
