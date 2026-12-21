/*
 * pbx_glue.cpp - PB-X: 2.22 functions whose files aren't ported yet
 *
 * run_sdkfile() and logoff() are 2.22's own code (LOADPEX.CPP and
 * MENU.CPP), copied here because the rest of those files isn't needed
 * yet.  Running the PEX itself is handed to whoever installed
 * pbx_run_pex (the PEX host).  The others are stand-ins, each saying
 * what is missing.
 */
#define Use_MsgBase

#include <string.h>

#include "proboard.hpp"
#include "desqview.hpp"
#include "session.hpp"

int (*pbx_run_pex)(const char *pexFile, int argc, char *argv[]) = NULL;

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
      if(!internal) LOG("Can't read file <%s>", (char *)pexfullname);
      return -1;
   }
   f.close();

   char *argv[10] = { pexfullname, param[i+1], param[i+2], param[i+3], param[i+4],
                      param[i+5], param[i+6], param[i+7], param[i+8], param[i+9] };

   int retval = (*pbx_run_pex)(pexfullname, npara - i, argv);

   return retval == -2 ? -1 : 0;    /* -2: the host couldn't load it */
}

/* ---- 2.22 MENU.CPP logoff() -------------------------------------------- */
void
logoff(char *data)
{
   if(data == NULL || data[0] != '/') io.cls();

   run_sdkfile("/I GOODBYE");
   showansascrip("GOODBYE");
   run_sdkfile("/I GOODBYE2");

   LOG("User logged off");

   if(io.baud) sleep(2);

   exit_proboard();
}

/* ---- stand-ins --------------------------------------------------------- */

/* Sysop keys (Alt-C chat, Alt-J shell ...) on the local keyboard: PB-X
   has no local console yet */
void sysopkey(word) {}

/* The local status line with the caller's details */
void update_user_window() {}

/* DESQview time slice: nothing to give up */
void DV_timeslice() {}

/* File download (2.22 DL.CPP, not ported yet); RIP uses it to send icons */
void
download(char *data)
{
   LOG("PB-X: download \"%s\" requested - downloads are not ported yet", data ? data : "");
}

/* Multi-node chat (2.22 MCHAT.CPP, not ported yet) */
void
multilinechat(int node)
{
   LOG("PB-X: multi-node chat with node %d requested - not ported yet", node);
}

/* Run an external program (2.22 SHELL.CPP/EXEC.ASM: DOS only, not
   ported yet).  Used for an external message editor. */
void
shell(char *data)
{
   LOG("PB-X: shell \"%s\" requested - running external programs is not ported yet", data ? data : "");
}
