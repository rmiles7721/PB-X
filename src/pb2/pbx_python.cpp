/*
 * pbx_python.cpp - PB-X: where Python is
 *
 * PBX.INI [Paths] Python (pbxcfg, System Options, Paths) names python.exe or
 * its folder.  When that is empty or not there: the PATH, then the usual
 * places.  The folder found goes in front of this program's PATH, so doors,
 * batch files, events and prompts that just say "python" all get that one.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define PBX_NO_UNLINK_MAP
#include "pbx_settings.hpp"
#include "pbx_platform.h"
#include "pbx_python.hpp"
#include <sys/stat.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#endif
typedef std::string S;
#ifdef _WIN32
static const char SEP = '\\', LIST = ';';
static const char *const NAMES[] = { "python.exe", "python3.exe", NULL };
#else
static const char SEP = '/', LIST = ':';
static const char *const NAMES[] = { "python3", "python", NULL };
#endif

static bool isFile(const S& p) { struct stat st; return !p.empty() && !stat(p.c_str(), &st) && !(st.st_mode & S_IFDIR); }
static S inFolder(S d)
{
   while(d.size() > 1 && (d.back() == '/' || d.back() == '\\')) d.pop_back();
   if(d.empty()) return "";
   for(int i = 0; NAMES[i]; i++) if(isFile(d + SEP + NAMES[i])) return d + SEP + NAMES[i];
   return "";
}
#ifdef _WIN32
/* the newest PythonNNN folder in a folder */
static S newest(const S& base)
{
   WIN32_FIND_DATAA fd;
   HANDLE h = FindFirstFileA((base + "\\Python3*").c_str(), &fd);
   if(h == INVALID_HANDLE_VALUE) return "";
   std::vector<std::pair<int, S>> v;
   do if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) v.push_back({ atoi(fd.cFileName + 6), fd.cFileName }); while(FindNextFileA(h, &fd));
   FindClose(h);
   std::sort(v.rbegin(), v.rend());
   for(auto& x : v) { S p = inFolder(base + "\\" + x.second); if(!p.empty()) return p; }
   return "";
}
#endif

/* the program, or "" ; how: "set", "PATH", "found" */
S
pbx_find_python(const char *sysDir, S *how)
{
   S dummy;
   if(!how) how = &dummy;
   PbxSettings st;
   st.load(sysDir);
   S p = st.get("Paths", "Python");
   if(p.size() > 1 && p[0] == '"' && p.back() == '"') p = p.substr(1, p.size() - 2);
   if(!p.empty())
   {
      char h[1024];
      pbx_host_path(p.c_str(), h, sizeof h);
      *how = "set";
      if(isFile(h)) return h;
      S f = inFolder(h);
      if(!f.empty()) return f;
   }
   *how = "PATH";
   S path = getenv("PATH") ? getenv("PATH") : "";
   for(size_t a = 0; a <= path.size(); )
   {
      size_t b = path.find(LIST, a);
      if(b == S::npos) b = path.size();
      S d = path.substr(a, b - a), l = d;
      a = b + 1;
      for(char& c : l) c = char(tolower((unsigned char)c));
      if(l.find("windowsapps") != S::npos) continue;      /* Windows' "get Python from the Store" stand-in */
      S f = inFolder(d);
      if(!f.empty()) return f;
   }
   *how = "found";
#ifdef _WIN32
   static const char *const vars[] = { "LOCALAPPDATA", "ProgramFiles", "ProgramW6432", "ProgramFiles(x86)", "SystemDrive", NULL };
   for(int i = 0; vars[i]; i++)
   {
      const char *e = getenv(vars[i]);
      if(!e) continue;
      S f = newest(i ? S(e) : S(e) + "\\Programs\\Python");
      if(!f.empty()) return f;
   }
#else
   for(const char *d : { "/usr/bin", "/usr/local/bin" }) { S f = inFolder(d); if(!f.empty()) return f; }
#endif
   *how = "";
   return "";
}

/* at the start of pbx and pbxd */
void
pbx_use_python(const char *sysDir)
{
   S how, p = pbx_find_python(sysDir, &how);
   if(p.empty() || how == "PATH") return;
   S d = p.substr(0, p.find_last_of("/\\")), path = getenv("PATH") ? getenv("PATH") : "";
   if(path.compare(0, d.size(), d) == 0 && (path.size() == d.size() || path[d.size()] == LIST)) return;      /* pbxd did it */
#ifdef _WIN32
   _putenv_s("PATH", (d + LIST + path).c_str());
#else
   setenv("PATH", (d + LIST + path).c_str(), 1);
#endif
}
