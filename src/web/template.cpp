/* template.cpp - see template.hpp.  Copyright (C) 2026 PB-X contributors.  GPL 3. */
#include "template.hpp"
#include "ansiscreen.hpp"

typedef std::vector<const Vars *> Scope;
typedef std::function<std::string(const std::string&)> FileFn;

static const std::string *value(const Scope& s, const std::string& k)
{
   for(size_t i = s.size(); i-- > 0;) { auto it = s[i]->v.find(k); if(it != s[i]->v.end()) return &it->second; }
   return nullptr;
}
static const std::vector<Vars> *list(const Scope& s, const std::string& k)
{
   for(size_t i = s.size(); i-- > 0;) { auto it = s[i]->lists.find(k); if(it != s[i]->lists.end()) return &it->second; }
   return nullptr;
}
static std::string trimT(const std::string& s)
{
   size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
   return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

/* where {{/name}} for the section that starts at i is; afterEnd = behind it */
static size_t sectionEnd(const std::string& t, size_t i, const std::string& name, size_t& afterEnd)
{
   int depth = 1;
   while((i = t.find("{{", i)) != std::string::npos)
   {
      size_t e = t.find("}}", i);
      if(e == std::string::npos) break;
      std::string tag = trimT(t.substr(i + 2, e - i - 2));
      if(tag.size() > 1 && trimT(tag.substr(1)) == name)
      {
         if(tag[0] == '#' || tag[0] == '^') depth++;
         else if(tag[0] == '/' && --depth == 0) { afterEnd = e + 2; return i; }
      }
      i = e + 2;
   }
   afterEnd = t.size();
   return t.size();
}

static void fill(const std::string& t, Scope& s, const FileFn& file, int depth, std::string& o)
{
   size_t i = 0;
   while(i < t.size())
   {
      size_t a = t.find("{{", i);
      if(a == std::string::npos) { o.append(t, i, std::string::npos); return; }
      o.append(t, i, a - i);
      bool raw = t.compare(a, 3, "{{{") == 0;
      size_t e = t.find(raw ? "}}}" : "}}", a);
      if(e == std::string::npos) return;
      std::string tag = trimT(t.substr(a + (raw ? 3 : 2), e - a - (raw ? 3 : 2)));
      i = e + (raw ? 3 : 2);
      if(tag.empty() || tag[0] == '!') continue;
      if(raw) { if(const std::string *v = value(s, tag)) o += *v; continue; }
      if(tag[0] == '>') { if(depth < 8) fill(file(trimT(tag.substr(1))), s, file, depth + 1, o); continue; }
      if(tag[0] == '#' || tag[0] == '^')
      {
         std::string name = trimT(tag.substr(1));
         size_t after, end = sectionEnd(t, i, name, after);
         std::string body = t.substr(i, end - i);
         const std::vector<Vars> *l = list(s, name);
         const std::string *v = value(s, name);
         bool any = (l && !l->empty()) || (v && !v->empty());
         if(tag[0] == '^') { if(!any) fill(body, s, file, depth, o); }
         else if(l) for(const Vars& x : *l) { s.push_back(&x); fill(body, s, file, depth, o); s.pop_back(); }
         else if(any) fill(body, s, file, depth, o);
         i = after;
         continue;
      }
      if(tag[0] == '/') continue;
      if(const std::string *v = value(s, tag)) o += html_escape(*v);
   }
}

std::string template_fill(const std::string& text, const Vars& vars, const FileFn& file)
{
   std::string o;
   Scope s = { &vars };
   fill(text, s, file, 0, o);
   return o;
}
