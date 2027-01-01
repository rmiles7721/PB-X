/*
 * editpbx.cpp - PB-X: pbxcfg's "PB-X Settings" (PBX.INI): servers, nodes
 * and the login theme picker
 */
#include <string.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include <stdio.h>
#include <tswin.hpp>
#include "procfg.hpp"
#include "pbx_settings.hpp"

void
edit_pbx_settings()
{
   PbxSettings s;
   s.load(syspath);

   bool    telnet  = s.telnetEnabled;
   int32_t tport   = s.telnetPort;                /* (16 bits: a port above 32767 was negative) */
   byte    cset    = byte(s.charset == 0 ? 1 : s.charset == 1 ? 2 : 0);
   static const char *csets[] = { "Auto", "CP437", "UTF-8", NULL };
   bool    rlogin  = s.rloginEnabled;
   int32_t rport   = s.rloginPort;
   int16_t first   = int16_t(s.firstNode);
   int16_t count   = int16_t(s.numNodes);
   bool    ask     = s.themeAsk;
   char    themes[80];
   char    header[9];
   char    prompt[80];
   char    tfolder[61];                         // PB-X: [Themes] Folder
   bool    cblock;
   char    only[60];
   char    bmsg[80];
   int16_t fcalls, fsecs;
   char    bot[9], botskip[23];                 // PB-X: [Login] BotCheck / BotCheckSkip

   themes[0] = 0;
   for(size_t i = 0; i < s.themes.size(); i++)
   {
      if(i) strncat(themes, " ", sizeof themes - strlen(themes) - 1);
      strncat(themes, s.themes[i].c_str(), sizeof themes - strlen(themes) - 1);
   }
   snprintf(header, sizeof header, "%s", s.themeHeader.c_str());
   snprintf(prompt, sizeof prompt, "%s", s.themePrompt.c_str());
   snprintf(tfolder, sizeof tfolder, "%s", s.themesFolder.c_str());
   {
      std::string cb = s.get("Access", "CountryBlock");
      cblock = cb.empty() || strchr("YyTt1", cb[0]);
   }
   snprintf(only, sizeof only, "%s", s.get("Access", "AllowCountries").c_str());
   snprintf(bmsg, sizeof bmsg, "%s", s.get("Access", "BlockedMessage").c_str());
   fcalls = int16_t(atoi(s.get("Access", "FloodCalls", "0").c_str()));
   fsecs  = int16_t(atoi(s.get("Access", "FloodSeconds", "60").c_str()));
   snprintf(bot, sizeof bot, "%s", s.get("Login", "BotCheck").c_str());
   snprintf(botskip, sizeof botskip, "%s", s.get("Login", "BotCheckSkip", "rlogin ssh local").c_str());
   static const char *mfmts[] = { "Hudson", "Squish", "Fido *.MSG", "JAM", NULL };
   static const char *mkeys[] = { "Hudson", "Squish", "MSG", "JAM" };
   byte mfmt = 3;
   {
      std::string f = s.get("Messages", "DefaultFormat", "JAM");
      for(int i = 0; i < 4; i++) if(!strcasecmp(f.c_str(), mkeys[i]) || !strcasecmp(f.c_str(), mfmts[i])) mfmt = byte(i);
   }

   Field frm[]=
   {
      { FRM_YESNO  , &telnet , 0,0 , 0 , 3  , 3  , 24,2  },
      { FRM_LONG   , &tport  , 0,0 , 0 , 5  , 6  , 24,3  },
      { FRM_CHOICE , &cset   , (void *)csets,0 , 0 , 5 , 5 , 47,3 },
      { FRM_YESNO  , &rlogin , 0,0 , 0 , 3  , 3  , 24,5  },
      { FRM_LONG   , &rport  , 0,0 , 0 , 5  , 6  , 24,6  },
      { FRM_INT    , &first  , 0,0 , 0 , 3  , 3  , 24,8  },
      { FRM_YESNO  , &ask    , 0,0 , 0 , 3  , 3  , 26,11 },
      { FRM_STRING , header  , 0,0 , 0 , 8  , 8  , 26,13 },
      { FRM_STRING , prompt  , 0,0 , 0 , 79 , 40 , 26,14 },
      { FRM_STRING , tfolder , 0,0 , 0 , 60 , 40 , 26,15 },
      { FRM_YESNO  , &cblock , 0,0 , 0 , 3  , 3  , 26,16 },
      { FRM_STRING , only    , 0,0 , 0 , 59 , 40 , 26,17 },
      { FRM_STRING , bmsg    , 0,0 , 0 , 79 , 40 , 26,18 },
      { FRM_INT    , &fcalls , 0,0 , 0 , 3  , 3  , 26,19 },
      { FRM_INT    , &fsecs  , 0,0 , 0 , 5  , 5  , 40,19 },
      { FRM_CHOICE , &mfmt   , (void *)mfmts,0 , 0 , 10 , 10 , 26,21 },
      { FRM_STRING , bot     , 0,0 , 0 , 8  , 8  , 26,22 },
      { FRM_STRING , botskip , 0,0 , 0 , 22 , 22 , 46,22 },
   };

   FormWindow w( 5, 1, 72, 24, 0x3F, SHADOW | BRACKETS | CENTERED_X, CHISEL_BORDER, 0x3B, NULL, 0x31 );
   w.define( frm, 18, 0x3E, 0x4E );
   w.escKeeps = true;
   w.open();
   w.attrib( 0x3F );
   w.title( "PB-X Settings (PBX.INI)", 0x3E );
   w << "\n"
        "   Telnet server   :\n"
        "            Port   :              Charset :\n"
        "\n"
        "   RLogin server   :\n"
        "            Port   :\n"
        "\n"
        "   First node      :\n"
        "   (how many nodes: Options, Site Info)\n"
        "\n"
        "   Pick theme at login:\n"
        "   (their order: Theme Options)\n"
        "   Header screen      :\n"
        "   Prompt             :\n"
        "   Themes folder      :\n"
        "   Country blocking   :\n"
        "   Only countries     :\n"
        "   Blocked message    :\n"
        "   Ban after (0 = off):      calls in       seconds\n"
        "\n"
        "   Default msg format :\n"
        "   Pre-login PEX      :           Skip for:";

   tsw_showfooter("Themes folder blank: LANG.   Pre-login PEX: not for these connection types", BAR_NORM, BAR_HIGH);
   for(;;)
   {
      tsw_cursoron();
      w.process();
      tsw_cursoroff();
      const bool bad1 = tport != s.telnetPort && (tport < 1 || tport > 65535), bad2 = rport != s.rloginPort && (rport < 1 || rport > 65535);
      if(!bad1 && !bad2) break;
      tsw_showfooter("\x1" "A port is a number from 1 to 65535" "\x1" "   - press a key", BAR_NORM, BAR_HIGH);
      KB.get();
      w.setField(bad1 ? 1 : 4);
   }

   /* Esc: if something changed, Save or Cancel */
   {
      std::string th;
      for(size_t i = 0; i < s.themes.size(); i++) th += (i ? " " : "") + s.themes[i];
      std::string th2;
      {
         char tmp[80];
         snprintf(tmp, sizeof tmp, "%s", themes);
         for(char *t = strtok(tmp, " ,"); t; t = strtok(NULL, " ,")) th2 += (th2.empty() ? "" : " ") + std::string(t);
      }
      std::string ocb = s.get("Access", "CountryBlock");
      bool ocblock = ocb.empty() || strchr("YyTt1", ocb[0]);
      std::string of = s.get("Messages", "DefaultFormat", "JAM");
      byte omf = 3;
      for(int i = 0; i < 4; i++) if(!strcasecmp(of.c_str(), mkeys[i]) || !strcasecmp(of.c_str(), mfmts[i])) omf = byte(i);
      bool changed =
            telnet != s.telnetEnabled || tport != s.telnetPort
         || cset != byte(s.charset == 0 ? 1 : s.charset == 1 ? 2 : 0)
         || rlogin != s.rloginEnabled || rport != s.rloginPort
         || first != int16_t(s.firstNode) || count != int16_t(s.numNodes)
         || ask != s.themeAsk || th != th2
         || s.themeHeader != header || s.themePrompt != prompt || s.themesFolder != tfolder
         || cblock != ocblock
         || s.get("Access", "AllowCountries") != only
         || s.get("Access", "BlockedMessage") != bmsg
         || fcalls != int16_t(atoi(s.get("Access", "FloodCalls", "0").c_str()))
         || fsecs != int16_t(atoi(s.get("Access", "FloodSeconds", "60").c_str()))
         || mfmt != omf
         || s.get("Login", "BotCheck") != bot
         || s.get("Login", "BotCheckSkip", "rlogin ssh local") != botskip;
      if(!changed || ask_save() != 0) return;
   }

   s.telnetEnabled = telnet;  s.telnetPort = tport;
   s.charset       = cset == 1 ? 0 : cset == 2 ? 1 : 2;
   s.rloginEnabled = rlogin;  s.rloginPort = rport;
   s.firstNode     = first;   s.numNodes   = count;
   s.themeAsk      = ask;
   s.themeHeader   = header;
   s.themePrompt   = prompt;
   s.themesFolder  = tfolder;
   s.themes.clear();
   for(char *t = strtok(themes, " ,"); t; t = strtok(NULL, " ,")) s.themes.push_back(t);
   s.set("Access", "CountryBlock", cblock ? "Yes" : "No");
   s.set("Access", "AllowCountries", only);
   s.set("Access", "BlockedMessage", bmsg);
   s.set("Access", "FloodCalls", std::to_string(fcalls < 0 ? 0 : fcalls));
   s.set("Access", "FloodSeconds", std::to_string(fsecs < 1 ? 60 : fsecs));
   s.set("Messages", "DefaultFormat", mkeys[mfmt < 4 ? mfmt : 3]);
   s.set("Login", "BotCheck", bot);
   s.set("Login", "BotCheckSkip", botskip);
   if(!s.save())
   {
      // nothing else to do: the window shows the old values next time
   }
}

