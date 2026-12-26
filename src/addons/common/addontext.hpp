/*
 * addontext.hpp - for PB-X add-ons in C++: settings and words
 *
 *   AddonIni ini("VOTE");          ADDONS\VOTE\VOTE.INI, section [Vote]
 *   AddonWords w("VOTE");          ADDONS\VOTE\<theme>.LNG, and ENGLISH.LNG for
 *                                  what that one hasn't got
 *   w.say("Thanks", { "5" });      |&1 .. |&9 are the fields
 *
 * A .LNG file: Key = text; |CR is a new line, colours as in PB-X's prompts.
 * Text in quotes keeps the spaces at its ends.
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#pragma once
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>
#include "pbx_addon.h"

typedef std::string S;
static const PbxHost *H;
#ifdef _WIN32
#  define ADDON_SEP "\\"
#else
#  define ADDON_SEP "/"
#endif

static inline S trim(S s)
{
   while(!s.empty() && strchr(" \t\r\n", s.back())) s.pop_back();
   size_t a = s.find_first_not_of(" \t");
   return a == S::npos ? "" : s.substr(a);
}
static inline S lower(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static inline void addon_log(const S& s) { if(H && H->log) H->log(s.c_str()); }

/* Key = value lines; sections: section/key, in small letters */
static inline bool addon_read(const S& file, std::map<S, S>& m, bool over = true)
{
   FILE *f = fopen(file.c_str(), "rb");
   if(!f) return false;
   char b[2048]; S sec;
   while(fgets(b, sizeof b, f))
   {
      S l = trim(b);
      if(l.empty() || l[0] == ';') continue;
      if(l[0] == '[') { sec = lower(trim(l.substr(1, l.find(']') - 1))) + "/"; continue; }
      size_t e = l.find('=');
      if(e == S::npos) continue;
      S k = sec + lower(trim(l.substr(0, e))), v = trim(l.substr(e + 1));
      if(v.size() > 1 && v[0] == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
      if(over || !m.count(k)) m[k] = v;
   }
   fclose(f);
   return true;
}
static inline S addon_folder(const S& name) { return S(H->addon_dir ? H->addon_dir : "") + name + ADDON_SEP; }

struct AddonIni
{
   std::map<S, S> m;
   explicit AddonIni(const S& name) { addon_read(addon_folder(name) + name + ".INI", m); }
   S text(const S& key, const S& def = "") const { auto i = m.find(key); return i == m.end() || i->second.empty() ? def : i->second; }
   long num(const S& key, long def) const { S v = text(key); return v.empty() ? def : atol(v.c_str()); }
   bool yes(const S& key, bool def) const { S v = text(key); return v.empty() ? def : strchr("YyTt1", v[0]) != nullptr; }
};

struct AddonWords
{
   std::map<S, S> m;
   explicit AddonWords(const S& name)
   {
      char t[40] = "";
      if(H->user_theme) H->user_theme(t, sizeof t);
      if(t[0]) { S u = t; for(char& c : u) c = char(toupper((unsigned char)c)); addon_read(addon_folder(name) + u + ".LNG", m); }
      if(!addon_read(addon_folder(name) + "ENGLISH.LNG", m, false)) addon_log(name + ": no ENGLISH.LNG in ADDONS" ADDON_SEP + name);
   }
   S get(const S& key, std::initializer_list<S> v = {}) const
   {
      auto i = m.find(lower(key));
      S t = i == m.end() ? S() : i->second, o;
      for(size_t k = 0; k < t.size(); k++)
      {
         if(t[k] == '|' && k + 2 < t.size() && t[k + 1] == '&' && isdigit((unsigned char)t[k + 2]))
         {
            size_t n = size_t(t[k + 2] - '1');
            if(n < v.size()) o += *(v.begin() + long(n));
            k += 2;
         }
         else if(t.compare(k, 3, "|CR") == 0) { o += "\r\n"; k += 2; }
         else o += t[k];
      }
      return o;
   }
   void say(const S& key, std::initializer_list<S> v = {}) const { H->write(get(key, v).c_str()); }
};

/* a caller's own words inside ours: no colour or other codes */
static inline S addon_plain(S s)
{
   for(char& c : s) if((unsigned char)c < 32) c = ' ';
   for(size_t i = 0; (i = s.find('|', i)) != S::npos; ) s[i] = '!';
   return s;
}

/* language prompt n of the board, with its fields */
static inline int addon_prompt(int n, std::initializer_list<S> v = {})
{
   std::vector<const char *> p;
   for(auto& s : v) p.push_back(s.c_str());
   return H->prompt(n, p.empty() ? nullptr : p.data(), int(p.size()));
}
enum { PROMPT_PRESS_ENTER = 6, PROMPT_NET_CONNECTING = 563, PROMPT_NET_FAILED, PROMPT_NET_REFUSED, PROMPT_NET_NOT_SET_UP, PROMPT_NET_CLOSED };

static inline S addon_setting(const char *sec, const char *key, const char *def = "")
{
   char b[600];
   return H->setting(sec, key, b, sizeof b) > 0 ? S(b) : S(def);
}

#define ADDON_NEEDS_NEW(name) \
   if(!h || !PBX_HOST_HAS(h, msg_post)) { if(h && h->log) h->log(name ": this add-on needs a PB-X of 26 December 2026 or later"); return 1; }
