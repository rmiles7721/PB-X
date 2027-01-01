/*
 * pbx_settings.cpp - PBX.INI (see pbx_settings.hpp)
 */
#include <strings.h>
#include <ctype.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cstdarg>
#include "pbx_inifile.hpp"
#include "pbx_settings.hpp"
#include "pb_lib.hpp"
#include "pbx_platform.h"

static std::string
trim(const std::string& s)
{
   size_t a = 0, b = s.size();
   while(a < b && isspace((unsigned char)s[a])) a++;
   while(b > a && isspace((unsigned char)s[b - 1])) b--;
   return s.substr(a, b - a);
}

static bool
same(const std::string& a, const char *b)
{
#ifdef _WIN32
   return !_stricmp(a.c_str(), b);
#else
   return !strcasecmp(a.c_str(), b);
#endif
}

static bool
yes(const std::string& v)
{
   return !v.empty() && strchr("YyTt1", v[0]);
}

std::string
PbxSettings::get(const char *section, const char *key, const char *def) const
{
   for(const Line& l : lines)
      if(!l.key.empty() && same(l.section, section) && same(l.key, key)) return l.value;
   return def;
}

int
PbxSettings::number(const char *section, const char *key, int def, int from, int to) const
{
   std::string v = get(section, key);
   while(!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
   if(v.empty() || v.size() > 6 || v.find_first_not_of("0123456789") != std::string::npos) return def;
   const int n = atoi(v.c_str());
   return n < from || n > to ? def : n;
}

std::vector<std::string>
PbxSettings::getAll(const char *section, const char *key) const
{
   std::vector<std::string> v;
   for(const Line& l : lines)
      if(!l.key.empty() && same(l.section, section) && same(l.key, key)) v.push_back(l.value);
   return v;
}

void
PbxSettings::set(const char *section, const char *key, const std::string& value)
{
   std::string raw = std::string(key) + " = " + value;
   int lastInSection = -1;
   for(size_t i = 0; i < lines.size(); i++)
   {
      Line& l = lines[i];
      if(!same(l.section, section)) continue;
      lastInSection = int(i);
      if(!l.key.empty() && same(l.key, key)) { l.value = value; l.raw = raw; return; }
   }
   Line l; l.section = section; l.key = key; l.value = value; l.raw = raw;
   if(lastInSection >= 0) { lines.insert(lines.begin() + lastInSection + 1, l); return; }
   Line h; h.section = section; h.raw = std::string("[") + section + "]";
   lines.push_back(h);
   lines.push_back(l);
}

void
PbxSettings::setAll(const char *section, const char *key, const std::vector<std::string>& values)
{
   int pos = -1;
   for(size_t i = 0; i < lines.size(); )
   {
      if(!lines[i].key.empty() && same(lines[i].section, section) && same(lines[i].key, key))
      {
         if(pos < 0) pos = int(i);
         lines.erase(lines.begin() + i);
         continue;
      }
      i++;
   }
   if(pos < 0)
   {
      for(const std::string& v : values) { set(section, key, v); pos = -2; break; }
      if(pos == -2)
      {
         /* set() added the first one; put the rest right after it */
         for(size_t i = 0; i < lines.size(); i++)
            if(!lines[i].key.empty() && same(lines[i].section, section) && same(lines[i].key, key)) { pos = int(i) + 1; break; }
         for(size_t k = 1; k < values.size(); k++)
         {
            Line l; l.section = section; l.key = key; l.value = values[k];
            l.raw = std::string(key) + " = " + values[k];
            lines.insert(lines.begin() + pos++, l);
         }
      }
      return;
   }
   for(const std::string& v : values)
   {
      Line l; l.section = section; l.key = key; l.value = v; l.raw = std::string(key) + " = " + v;
      lines.insert(lines.begin() + pos++, l);
   }
}

std::vector<std::string>
PbxSettings::sections() const
{
   std::vector<std::string> out;
   for(const Line& l : lines)
   {
      if(l.section.empty()) continue;
      bool have = false;
      for(const std::string& s : out) if(same(l.section, s.c_str())) { have = true; break; }
      if(!have) out.push_back(l.section);
   }
   return out;
}

void
PbxSettings::removeSection(const char *section)
{
   for(size_t i = 0; i < lines.size(); )
      if(same(lines[i].section, section)) lines.erase(lines.begin() + i); else i++;
}

void
PbxSettings::remove(const char *section, const char *key)
{
   for(size_t i = 0; i < lines.size(); )
      if(!lines[i].key.empty() && same(lines[i].section, section) && same(lines[i].key, key))
         lines.erase(lines.begin() + i);
      else i++;
}

std::vector<std::string>
PbxSettings::differs(const PbxSettings& b) const
{
   auto text = [](const PbxSettings& s, const std::string& sec) {
      std::string t;
      for(const Line& l : s.lines) if(!l.key.empty() && same(l.section, sec.c_str())) t += l.key + "=" + l.value + "\n";
      return t;
   };
   std::vector<std::string> all = sections(), v;
   for(const std::string& x : b.sections()) all.push_back(x);
   for(const std::string& x : all)
   {
      bool had = false;
      for(const std::string& y : v) had = had || same(y, x.c_str());
      if(!had && text(*this, x) != text(b, x)) v.push_back(x);
   }
   return v;
}

bool
PbxSettings::load(const char *sysPath)
{
   char host[1024];
   std::string dos = std::string(sysPath ? sysPath : "");
   if(!dos.empty() && dos.back() != '\\' && dos.back() != '/') dos += '\\';
   dos += "PBX.INI";
   pbx_host_path(dos.c_str(), host, sizeof host);
#ifndef _WIN32
   pbx_resolve_case(host, sizeof host);
#endif
   path = host;
   lines.clear();
   pbx_encrypt_passwords = true;                /* [Login] EncryptPasswords, below */

   FILE *f = fopen(host, "rt");
   if(!f) return false;

   char buf[1024];
   std::string section;
   while(fgets(buf, sizeof buf, f))
   {
      Line l;
      l.raw = buf;
      while(!l.raw.empty() && (l.raw.back() == '\n' || l.raw.back() == '\r')) l.raw.pop_back();
      std::string t = trim(l.raw);
      if(t.size() > 1 && t[0] == '[' && t.back() == ']')
         section = trim(t.substr(1, t.size() - 2));
      else if(!t.empty() && t[0] != ';' && t[0] != '#' && t.find('=') != std::string::npos)
      {
         size_t eq = t.find('=');
         l.key = trim(t.substr(0, eq));
         l.value = trim(t.substr(eq + 1));
      }
      l.section = section;
      lines.push_back(l);
   }
   fclose(f);

   std::string v;
   if(!(v = get("Login", "EncryptPasswords")).empty()) pbx_encrypt_passwords = yes(v);
   if(!(v = get("Telnet", "Enabled")).empty()) telnetEnabled = yes(v);
   if(!(v = get("Telnet", "Port")).empty())    telnetPort    = atoi(v.c_str());
   if(!(v = get("Telnet", "Charset")).empty())
   {
      std::string u; for(char c : v) if(isalnum((unsigned char)c)) u += char(toupper((unsigned char)c));
      charset = (u == "UTF8") ? 1 : (u == "CP437" || u == "IBM" || u == "DOS") ? 0 : 2;
   }
   if(!(v = get("RLogin", "Enabled")).empty()) rloginEnabled = yes(v);
   if(!(v = get("RLogin", "Port")).empty())    rloginPort    = atoi(v.c_str());
   rloginTrusted = get("RLogin", "TrustedHosts");
   if(!(v = get("Nodes", "First")).empty())    firstNode     = atoi(v.c_str());
   if(!(v = get("Nodes", "Count")).empty())    numNodes      = atoi(v.c_str());
   themes = getAll("Themes", "Theme");
   if(!(v = get("Themes", "Ask")).empty())     themeAsk      = yes(v);
   themeHeader = get("Themes", "Header");
   themePrompt = get("Themes", "Prompt");
   themesFolder = get("Themes", "Folder");
   if(!(v = get("Themes", "Picker")).empty())  themePicker = !strncasecmp(v.c_str(), "built", 5);
   if(!(v = get("Themes", "Preview")).empty()) themePreview = v;
   if(!(v = get("Themes", "BarColor")).empty())     themeBar     = atoi(v.c_str());
   if(!(v = get("Themes", "BarHighColor")).empty()) themeBarHigh = atoi(v.c_str());
   if(!(v = get("Themes", "ListRow")).empty())   themeListRow   = atoi(v.c_str());
   if(!(v = get("Themes", "ListColumn")).empty()) themeListCol  = atoi(v.c_str());
   if(!(v = get("Themes", "ListWidth")).empty()) themeListWidth = atoi(v.c_str());
   if(firstNode < 1) firstNode = 1;
   if(numNodes < 1) numNodes = 1;
   if(numNodes > 255) numNodes = 255;
   return true;
}

bool
PbxSettings::save() const
{
   if(path.empty()) return false;
   std::string text;
   auto out = [&text](const char *fmt, ...) {
      va_list a, b;
      va_start(a, fmt);
      va_copy(b, a);
      const int n = vsnprintf(nullptr, 0, fmt, a);
      va_end(a);
      std::vector<char> t(size_t(n > 0 ? n : 0) + 1);
      vsnprintf(t.data(), t.size(), fmt, b);
      va_end(b);
      text += t.data();
   };

   out("; PBX.INI - PB-X settings that CONFIG.PRO has no room for.\n"
              "; Edited by pbxcfg (Shift-F7 PB-X Settings); read by pbxd and pbx.\n\n");
   out("[Telnet]\nEnabled = %s\nPort    = %d\n", telnetEnabled ? "Yes" : "No", telnetPort);
   out("; Charset: Auto (test each caller), UTF-8 or CP437\nCharset = %s\n\n",
           charset == 1 ? "UTF-8" : charset == 0 ? "CP437" : "Auto");
   out("[RLogin]\nEnabled = %s\nPort    = %d\n",
           rloginEnabled ? "Yes" : "No", rloginPort);
   if(!rloginTrusted.empty())
      out("; TrustedHosts: addresses (also 2001:db8:1:2::/64) whose rlogin callers\n"
                 "; log in by user name alone, without a password\nTrustedHosts = %s\n",
              rloginTrusted.c_str());
   out("\n");
   out("[Nodes]\nFirst = %d\nCount = %d\n\n", firstNode, numNodes);
   out("[Themes]\n; The theme picker at login: one Theme line per language (NAME.PBL),\n"
              "; in the order they are listed.  No Theme lines: every language.\n"
              "Ask    = %s\n", themeAsk ? "Yes" : "No");
   if(!themeHeader.empty()) out("Header = %s\n", themeHeader.c_str());
   if(!themePrompt.empty()) out("Prompt = %s\n", themePrompt.c_str());
   if(!themesFolder.empty())
      out("; Folder: where the themes are, one folder each (NAME\\NAME.PBL, MENUS, TXTFILES)\nFolder = %s\n",
              themesFolder.c_str());
   out("; Picker: Built-in (PB-X's lightbar list with a preview of each theme) or PEX\n"
              ";   (_LOGIN.PEX shows its own list).  Preview: screen in each theme's TXTFILES.\n"
              ";   Bar colours are PC attributes; ListRow/ListColumn/ListWidth place the list.\n"
              "Picker = %s\nPreview = %s\nBarColor = %d\nBarHighColor = %d\nListRow = %d\nListColumn = %d\nListWidth = %d\n",
           themePicker ? "Built-in" : "PEX", themePreview.c_str(), themeBar, themeBarHigh, themeListRow, themeListCol, themeListWidth);
   for(const std::string& t : themes) out("Theme  = %s\n", t.c_str());

   /* everything else (other sections, comments in them) as it was */
   static const char *known[] = { "Telnet", "RLogin", "Nodes", "Themes", NULL };
   std::string cur;
   bool open = false;
   for(const Line& l : lines)
   {
      bool isKnown = false;
      for(int i = 0; known[i]; i++) if(same(l.section, known[i])) isKnown = true;
      if(isKnown || l.section.empty()) continue;
      if(l.section != cur)
      {
         out("\n[%s]\n", l.section.c_str());
         cur = l.section;
         open = true;
         std::string t = trim(l.raw);
         if(t.size() > 1 && t[0] == '[') continue;        /* the header line itself */
      }
      if(!trim(l.raw).empty()) out("%s\n", l.raw.c_str());
   }
   (void)open;
#ifdef _WIN32
   for(size_t p = 0; (p = text.find('\n', p)) != std::string::npos; p += 2) text.insert(p, 1, '\r');
#endif
   return pbx_write_file(path, text);
}
