/*
 * pbx_glue.cpp - PB-X: 2.22 functions whose files aren't ported yet
 *
 * run_sdkfile() is 2.22's own code (LOADPEX.CPP), copied here because
 * the PEX loader itself is replaced by PB-X's PEX host.  Running the PEX itself is handed to whoever installed
 * pbx_run_pex (the PEX host).  The others are stand-ins, each saying
 * what is missing.
 */
#define Use_MsgBase
#define Use_Handlers

#include <thread>
#include <chrono>
#include "pbx_platform.h"
#include <string>
#include <string.h>

#include "proboard.hpp"
#include "desqview.hpp"
#include "session.hpp"
#include "pbx_lang.hpp"
#include "pbx_msgc.hpp"

int (*pbx_run_pex)(const char *pexFile, int argc, char *argv[]) = NULL;

char *pbx_shared_buf  = NULL;
int   pbx_shared_size = 0;

unsigned long
pbx_share_with_pex(char *buf, int size)
{
   if(!pbx_run_pex) return 0;
   pbx_shared_buf  = buf;
   pbx_shared_size = size < PBX_PEX_SHARED_MAX ? size : PBX_PEX_SHARED_MAX;
   return PBX_PEX_SHARED_FARPTR;
}

/* ---- 2.22 LOADPEX.CPP run_sdkfile() ------------------------------------
   "/I" = internal: no log entry when the PEX isn't there.  Returns -1 if
   the PEX couldn't be loaded, 0 otherwise. */
int
run_sdkfile(char *data)
{
   bool internal = FALSE;

   String param[20];
   FileName pexfullname;

   int npara = parse_data(data, param);

   int i;
   for(i = 0; i < npara; i++)
   {
      if(param[i][0] != '/') break;

      param[i].upperCase();
      switch(param[i][1])
      {
         case 'I': internal = TRUE;
                   break;
      }
   }

   param[i].trim();

   /* PB-X: DOES.PEX tells the others what this node is doing */
   if(pbx_invisible && pbx_invisible_skips(param[i])) return 0;

   if(strchr(param[i], '\\'))
   {
      if(param[i][0] != '\\' && param[i][1] != ':')
      {
         pexfullname = cfg.pexpath;
         pexfullname << param[i];
      }
      else
      {
         pexfullname = param[i];
      }
   }
   else
   {
      pexfullname = cfg.pexpath;
      pexfullname << param[i];
   }

   pexfullname.upperCase();
   pexfullname.changeExt("PEX");

   /* PB-X: no PEX host, or the file isn't there */
   File f;
   if(!pbx_run_pex || !f.open(pexfullname, fmode_read))
   {
      /* PB-X: no NAME.PEX - an add-on called NAME (ADDONS\NAME.DLL) */
      {
         String base = param[i];
         char *b = (char *)base;
         char *slash = strrchr(b, '\\'); if(slash) b = slash + 1;
         std::string name = b;
         size_t dot = name.find('.'); if(dot != std::string::npos) name.erase(dot);
         std::string args;
         for(int k = i + 1; k < npara; k++) { if(!args.empty()) args += ' '; args += (char *)param[k]; }
         int r = pbx_addon_run(name.c_str(), args.c_str());
         if(pbx_debug_on())
            pbx_debug("PEX %s: no such file; add-on %s %s", (char *)pexfullname, name.c_str(),
                      r >= 0 ? "ran" : "not loaded either");
         if(r >= 0) return 0;
      }
      if(!internal) LOG("Can't read file <%s>", (char *)pexfullname);
      return -1;
   }
   f.close();

   char *argv[10] = { pexfullname, param[i+1], param[i+2], param[i+3], param[i+4],
                      param[i+5], param[i+6], param[i+7], param[i+8], param[i+9] };

   if(pbx_debug_on())
   {
      std::string a;
      for(int k = i + 1; k < npara; k++) { a += ' '; a += (char *)param[k]; }
      pbx_debug("PEX %s start (args:%s)", (char *)pexfullname, a.c_str());
   }
   word oldWidth = user.screenWidth, width = word(pbx_mc_cols());   /* PB-X: the PEX sees how wide the screen is now */
   user.screenWidth = width;
   int retval = (*pbx_run_pex)(pexfullname, npara - i, argv);
   if(user.screenWidth == width) user.screenWidth = oldWidth;
   if(pbx_debug_on())
      pbx_debug("PEX %s end: result %d, returnvalue %d", (char *)pexfullname, retval, int(returnvalue));

   return retval == -2 ? -1 : 0;    /* -2: the host couldn't load it */
}

/* ---- stand-ins --------------------------------------------------------- */

/* DESQview time slice, called in the loops that wait for a key: sleep a
   moment (it did nothing, and every waiting node used a whole processor core) */
void DV_timeslice() { std::this_thread::sleep_for(std::chrono::milliseconds(5)); }

/* Registration (2.22 REGIS.CPP, keys): PB-X is free software, always
   registered */
void  CHECK_REG() {}
char *software_serial_number() { return (char *)"PB-X"; }
char *registered_user_name()   { return (char *)""; }   /* the intro says "Freeware" */

/* Local video modes (2.22 EGA.ASM): no local DOS screen */
void set43() {}
void setvideomode(unsigned) {}
unsigned getvideomode() { return 3; }   /* 80x25 colour */

/* Calling a PEX's hang-up / sysop-key handler (2.22 PEXCALL.ASM).
   PEX handlers are not wired to PB-X's PEX host yet. */
extern "C" int
CallPEX(PEXhandle *, ...)
{
   return 0;
}

/* ---- 2.22 proboard.cpp readconfig() ------------------------------------
   (the date-stamp "first use" bookkeeping left out) */
void
readconfig()
{
   File f;
   FileName fn(syspath, "CONFIG.PRO");

   if(!f.open(fn))
   {
      file_error(fn, f.error());
   }
   else
   {
      if(f.len() != sizeof(cfg) || f.read(&cfg, sizeof(cfg)) != sizeof(cfg))
         fatalerror(form("File <%s> is invalid.", (char *)fn));
   }

   f.close();

   char baseMenu[sizeof cfg.mnupath], baseText[sizeof cfg.txtpath];   // PB-X: fallback chain
   strcpy(baseMenu, cfg.mnupath);
   strcpy(baseText, cfg.txtpath);

   if(pb_curlang.menuPath[0])
      strcpy(cfg.mnupath, pb_curlang.menuPath);

   if(pb_curlang.txtPath[0])
      strcpy(cfg.txtpath, pb_curlang.txtPath);

   pbx_normalize_config();
   pbx_build_lang_chain(baseMenu, baseText);           // PB-X: language fallback

   pbx_set_old_user_dir(cfg.msgpath);                  // PB-X: the user files are in DATA
   User::setDir(cfg.msgpath);
}
