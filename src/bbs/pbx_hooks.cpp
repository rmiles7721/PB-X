/*
 * pbx_hooks.cpp - see pbx_hooks.hpp
 */
#include "proboard.hpp"
#include "pbx_hooks.hpp"
#include "pbx_desc.hpp"
#include "pbx_platform.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
#ifdef _WIN32
#include <process.h>
#define GETPID _getpid
#define SEP "\\"
#else
#include <unistd.h>
#define GETPID getpid
#define SEP "/"
#endif

typedef std::string S;
S pbx_cp437_to_utf8(const S& s);

const PbxHookKind pbx_hook_kinds[] = {
   { "Logon",   true,  "{who} logged on" },
   { "Logoff",  false, "{who} logged off" },
   { "Post",    true,  "{who} wrote \"{subject}\" in {area}" },
   { "Upload",  true,  "{who} uploaded {file} to {area}: {about}" },
   { "Badge",   true,  "{who} earned the badge {badge}" },
   { "NewUser", false, "{who} is a new caller" },
   { "Page",    false, "{who} is paging the sysop" },
   { NULL, false, NULL }
};

static bool yes(const S& v, bool d) { return v.empty() ? d : strchr("YyTt1", v[0]) != NULL; }

S
pbx_hook_folder()
{
   const char *dd = pbx_data_dir();
   if(dd) return S(dd) + "HOOKS" SEP;
   char host[1024];
   pbx_host_path(FileName(syspath, "HOOKS"), host, sizeof host);
   return S(host) + SEP;
}

bool
pbx_hook_wants(const PbxSettings& st, int hook, const PbxHookKind& k)
{
   S sec = "Webhook " + std::to_string(hook);
   return yes(st.get(sec.c_str(), "Enabled"), false) && !st.get(sec.c_str(), "Url").empty() && yes(st.get(sec.c_str(), k.name), k.on);
}

void
pbx_hook(const char *kind, const PbxHookFields& f)
{
   PbxSettings st;
   st.load(syspath);
   bool wanted = false;
   for(const PbxHookKind *k = pbx_hook_kinds; k->name; k++)
      if(!strcmp(k->name, kind)) for(int i = 1; i <= PBX_WEBHOOKS; i++) wanted = wanted || pbx_hook_wants(st, i, *k);
   if(!wanted) return;
   static std::atomic<int> n(0);
   S d = pbx_hook_folder();
   pbx_mkdir(d.substr(0, d.size() - 1).c_str());
   char b[64];
   snprintf(b, sizeof b, "%010lld-%d-%06d", (long long)time(NULL), int(GETPID()), int(n++ % 1000000));     /* sorted = in order */
   FILE *o = fopen((d + b + ".tmp").c_str(), "wb");
   if(!o) { LOG(1, "Web hooks: can't write in %s", d.c_str()); return; }
   fprintf(o, "kind=%s\n", kind);
   for(const auto& x : f)
   {
      S t = x.second;
      for(char& c : t) if((unsigned char)c < 32) c = ' ';
      fprintf(o, "%s=%s\n", x.first.c_str(), pbx_cp437_to_utf8(t).c_str());
   }
   bool ok = !ferror(o);
   if(fclose(o)) ok = false;
   if(!ok || rename((d + b + ".tmp").c_str(), (d + b + ".evt").c_str())) { remove((d + b + ".tmp").c_str()); LOG(1, "Web hooks: can't write in %s", d.c_str()); }
}

/* who may read there: a level, or "flags" when it takes more than a level */
static S
level(uint16_t lv, const AccessFlags& flags) { AccessFlags none; return memcmp(&flags, &none, sizeof none) ? "flags" : std::to_string(lv); }

void
pbx_hook_post(const _MsgArea& ma, const char *realName, const char *subject, bool isPrivate)
{
   if(isPrivate || ma.msgType == MSG_PVT || (ma.msgKind != MSG_LOCAL && ma.msgKind != MSG_ECHO)) return;
   PbxSettings st;
   st.load(syspath);
   if(ma.areaNum && atoi(st.get("Email", "MailArea", "0").c_str()) == ma.areaNum) return;
   pbx_hook("Post", { { "who", pbx_public_name(realName) }, { "subject", subject }, { "area", ma.name },
                      { "level", level(ma.readLevel, ma.readFlags) }, { "newlevel", std::to_string(cfg.newuserlevel) } });
}

void
pbx_hook_file(const S& name, const S& dir, const S& realName, const S& description)
{
   auto key = [](S s) { for(char& c : s) c = c == '/' ? '\\' : char(toupper((unsigned char)c)); while(!s.empty() && (s.back() == '\\' || s.back() == ' ')) s.pop_back(); return s; };
   S d = key(dir);
   struct stat sb;
   char host[1024];
   pbx_host_path((S(syspath) + "FILECFG.PRO").c_str(), host, sizeof host);
#ifndef _WIN32
   pbx_resolve_case(host, sizeof host);
#endif
   if(d.empty() || stat(host, &sb)) return;                    /* opening it would end the program */
   FileArea fa;
   for(int i = 1; i <= FileArea::highAreaNum(); i++)
      if(fa.read(i) && key(fa.filepath) == d)
      {
         pbx_hook("Upload", { { "who", pbx_public_name(realName.c_str()) }, { "file", name }, { "area", fa.name }, { "about", pbx_desc_plain(description) },
                              { "level", level(fa.level, fa.flags) }, { "newlevel", std::to_string(cfg.newuserlevel) } });
         return;
      }
}
